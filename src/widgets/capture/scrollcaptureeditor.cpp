// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "capturewidget.h"
#include "notifierbox.h"
#include "overlaymessage.h"
#include "scrollcapturesession.h"
#include "utils/colorutils.h"
#include "utils/globalvalues.h"
#include "widgets/panel/sidepanelwidget.h"

#include <QApplication>
#include <QScreen>
#include <QScrollArea>
#include <QStyle>
#include <utility>

namespace {
// Only the image scrolls. The toolbar, palette and notifications all use
// window coordinates, including when the image is narrower than the toolbar.
class ScrollCaptureEditor final : public QWidget
{
public:
    ScrollCaptureEditor(QScreen* screen,
                        CaptureWidget* canvas,
                        QSize imageSize,
                        ButtonHandler* toolbar)
      : m_area(new QScrollArea(this))
      , m_toolbar(toolbar)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_QuitOnClose, false);
        setWindowIcon(QIcon(GlobalValues::iconPath()));
        setScreen(screen);

        auto colors = palette();
        const bool dark = ColorUtils::colorIsDark(colors.window().color());
        colors.setColor(QPalette::Window,
                        dark ? QColor("#191e26") : QColor("#e9edf3"));
        setPalette(colors);
        m_area->setBackgroundRole(QPalette::Window);
        m_area->setFrameShape(QFrame::NoFrame);
        m_area->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        m_toolbar->dockInEditor(this);
        m_area->setWidget(canvas);
        canvas->setFixedSize(imageSize);
        canvas->setFocusPolicy(Qt::StrongFocus);
        canvas->setFocus();

        const QRect available = screen->availableGeometry();
        const QSize limit = available.size() - QSize(48, 80);
        setMinimumSize(QSize(460, 380).boundedTo(limit));
        m_toolbar->layoutButtons(limit.width() - 2 * margin);
        const int bar = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
        const QSize extent(
          qMax(imageSize.width() + bar, m_toolbar->width() + 2 * margin),
          imageSize.height() + m_toolbar->height() + 2 * margin);
        QRect bounds(QPoint(),
                     extent.boundedTo(limit).expandedTo(minimumSize()));
        bounds.moveCenter(available.center());
        setGeometry(bounds);
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        if (auto* options =
              findChild<SidePanelWidget*>(Qt::FindDirectChildrenOnly)) {
            options->hide();
        }
        m_toolbar->layoutButtons(width() - 2 * margin);
        m_toolbar->move((width() - m_toolbar->width()) / 2,
                        height() - margin - m_toolbar->height());
        m_area->setGeometry(0, 0, width(), m_toolbar->y() - margin);
        OverlayMessage::instance()->setTargetArea(m_area->geometry());
    }

private:
    static constexpr int margin = 8;
    QScrollArea* m_area;
    ButtonHandler* m_toolbar;
};
}

void CaptureWidget::startScrollCapture()
{
    if (m_scrollSession || editingScroll() || !m_selection->isVisible() ||
        !m_buttonHandler->isVisible() || m_mouseIsClicked ||
        !m_screens.singleScreen(m_context.selection)) {
        return;
    }
    // The content can move between the initial screenshot and the first
    // scroll frame. Never silently drop or misplace a redaction.
    if (m_captureToolObjects.size() || m_toolWidget) {
        m_notifierBox->showMessage(
          tr("Undo your annotations before starting a scrolling capture."),
          screenBounds(m_selection->selectionRect()));
        return;
    }
    const QRect native = m_context.selection.translated(m_screens.origin());
    m_scrollSession = new ScrollCaptureSession(this);
    // Return to the editor only after the button and the session have both
    // finished processing their current event.
    connect(
      m_scrollSession,
      &ScrollCaptureSession::finished,
      this,
      [this](const QImage& image) { finishScrollCapture(image, {}); },
      Qt::QueuedConnection);
    connect(
      m_scrollSession,
      &ScrollCaptureSession::canceled,
      this,
      [this](const QString& reason) { finishScrollCapture({}, reason); },
      Qt::QueuedConnection);
    hide();
    m_scrollSession->start(native);
}

void CaptureWidget::stopScrollCapture()
{
    disconnect(m_scrollSession, nullptr, this, nullptr);
    m_scrollSession->cancel();
    m_scrollSession->deleteLater();
    m_scrollSession = nullptr;
}

void CaptureWidget::finishScrollCapture(const QImage& image,
                                        const QString& reason)
{
    if (!m_scrollSession) {
        return;
    }
    m_scrollSession->deleteLater();
    m_scrollSession = nullptr;
    m_adjustmentButtonPressed = false;
    auto* screen = m_screens.singleScreen(m_context.selection);
    if (!screen) {
        close();
        return;
    }
    auto result = QPixmap::fromImage(image);
    if (result.isNull()) {
        showCapture();
        setFocus(Qt::ActiveWindowFocusReason);
        m_context.mousePos = m_screens.cursor();
        updateCursor();
        if (!reason.isEmpty() || !image.isNull()) {
            m_notifierBox->showMessage(
              image.isNull() ? reason
                             : ScrollCaptureSession::tr(
                                 "Could not create the long screenshot."),
              screenBounds(m_selection->selectionRect()));
        }
        return;
    }

    // Keep the original physical selection for "use last region". The new
    // image has its own coordinate space and can extend well past the desktop.
    m_scrollSource = m_context.selection;
    m_context.widgetOffset = m_screens.origin() + m_scrollSource.topLeft();
    const auto scale = screen->devicePixelRatio();
    result.setDevicePixelRatio(scale);
    m_context.screenshot = std::move(result);
    m_context.selection = m_context.screenshot.rect();
    m_context.fullscreen = false;
    m_selectedScreen = nullptr;
    m_screens = {};
    m_spanScreens = false;
    if (m_activeButton) {
        uncheckActiveTool();
    }
    // Annotations must be undone before starting. Their redo history and
    // saved desktop pixels must never be applied to the new image.
    m_undoStack.clear();
    m_originalPixels = {};
    m_underlay = {};
    m_underlayArea = {};
    m_sizeIndicator.hide();
    delete m_magnifier;
    m_magnifier = nullptr;
    m_helpMessage.clear();
    m_previewEnabled = true;

    // Transfer the existing canvas to the scroll area so editing, shortcuts
    // and full-resolution export all continue through the same CaptureWidget.
    setAttribute(Qt::WA_DeleteOnClose, false);
    auto* editor = new ScrollCaptureEditor(
      screen,
      this,
      QSize(qCeil(image.width() / scale), qCeil(image.height() / scale)),
      m_buttonHandler);
    editor->setWindowTitle(tr("Scrolling capture · %1 × %2 · SparkShot")
                             .arg(image.width())
                             .arg(image.height()));
    m_selection->lockToCanvas();
    m_notifierBox->setParent(editor);
    OverlayMessage::instance()->setParent(editor);
    if (m_options) {
        m_options->setParent(editor);
    }
    editor->show();
    editor->activateWindow();
    updateCursor();
}
