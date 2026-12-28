// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

// Based on Lightscreen areadialog.cpp, Copyright 2017  Christian Kaiser
// <info@ckaiser.com.ar> released under the GNU GPL2
// <https://www.gnu.org/licenses/gpl-2.0.txt>

// Based on KDE's KSnapshot regiongrabber.cpp, revision 796531, Copyright 2007
// Luca Gugelmann <lucag@student.ethz.ch> released under the GNU LGPL
// <http://www.gnu.org/licenses/old-licenses/library.txt>

#include "capturewidget.h"
#include "config/cacheutils.h"
#include "core/flameshot.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/abstracttwopointtool.h"
#include "tools/copy/copytool.h"
#include "tools/pencil/penciltool.h"
#include "tools/text/texttool.h"
#include "utils/abstractlogger.h"
#include "utils/screengrabber.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/hovereventfilter.h"
#include "widgets/capture/modificationcommand.h"
#include "widgets/capture/notifierbox.h"
#include "widgets/capture/overlaymessage.h"
#include "widgets/panel/sidepanelwidget.h"

#include <QApplication>
#include <QBitArray>
#include <QCheckBox>
#include <QDateTime>
#include <QMessageBox>
#include <QPaintEvent>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QWindow>
#include <utility>

#if !defined(DISABLE_UPDATE_CHECKER)
#include "widgets/updatenotificationwidget.h"
#endif

#define MOUSE_DISTANCE_TO_START_MOVING 3

auto const MOUSE_WHEEL_TRESHOLD = 60;

// CaptureWidget is the main component used to capture the screen. It contains
// an area of selection with its respective buttons.

CaptureWidget::CaptureWidget(const CaptureRequest& req,
                             bool fullScreen,
                             QWidget* parent)
  : QWidget(parent)
  , m_toolSizeByKeyboard(0)
  , m_mouseIsClicked(false)
  , m_captureDone(false)
  , m_previewEnabled(true)
  , m_adjustmentButtonPressed(false)
  , m_configError(false)
  , m_configErrorResolved(false)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_updateNotificationWidget(nullptr)
#endif
  , m_lastMouseWheel(0)
  , m_activeButton(nullptr)
  , m_activeTool(nullptr)
  , m_activeToolIsMoved(false)
  , m_toolWidget(nullptr)
  , m_sizeIndicator(*this,
                    m_config.showSelectionGeometry(),
                    m_config.showSelectionGeometryHideTime())
  , m_selection(nullptr)
  , m_magnifier(nullptr)
  , m_existingObjectIsChanged(false)
  , m_clipboardWorkaroundDone(false)

{
    m_undoStack.setUndoLimit(m_config.undoLimit());
    m_context.circleCount = 1;

    // Base config of the widget
    m_eventFilter = new HoverEventFilter(this);
    connect(m_eventFilter,
            &HoverEventFilter::hoverIn,
            this,
            &CaptureWidget::childEnter);
    connect(m_eventFilter,
            &HoverEventFilter::hoverOut,
            this,
            &CaptureWidget::childLeave);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    m_opacity = m_config.contrastOpacity();
    m_uiColor = m_config.uiColor();
    m_contrastUiColor = m_config.contrastUiColor();
    setMouseTracking(true);
    initContext(fullScreen, req);

    if (fullScreen) {
        const int preSelectedMonitor =
          req.hasSelectedMonitor() ? req.selectedMonitor() : -1;
#ifdef Q_OS_WIN
        m_selectedScreen =
          m_screens.freeze(this, preSelectedMonitor, m_context.screenshot);
        if (!m_selectedScreen) {
            close();
            return;
        }
        m_spanScreens =
          m_screens.multiple() && m_config.allowCrossScreenSelection();
        m_context.widgetOffset = m_screens.origin();
        m_context.mousePos = m_screens.cursor();
#else
        ScreenGrabber grabber;
        bool ok = true;
        m_context.screenshot =
          grabber.grabEntireDesktop(ok, preSelectedMonitor);
        if (!ok) {
            close();
        }
#if defined(Q_OS_MACOS)
        if (!m_config.useNativeFullscreen()) {
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
        QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
        move(currentScreen->geometry().x(), currentScreen->geometry().y());
        resize(currentScreen->size());
// LINUX
#else
// Call cmake with -DFLAMESHOT_DEBUG_CAPTURE=ON to enable easier debugging
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        if (DesktopInfo().waylandDetected()) {
            setWindowFlags(Qt::BypassWindowManagerHint |
                           Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        } else {
            // Note: Qt::BypassWindowManagerHint is removed to fix x11 gnome
            // crash. It's needed on Cosmic
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
#endif

        // Always display on the selected screen (not spanning entire desktop)
        auto* selectedScreen = grabber.getSelectedScreen();
        if (selectedScreen == nullptr) {
            selectedScreen = QGuiApplication::primaryScreen();
        }
        QRect screenGeom = selectedScreen->geometry();
        move(screenGeom.topLeft());
        resize(screenGeom.size());

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
        m_selectedScreen = selectedScreen;
#endif
#endif
    }

    m_buttonHandler = new ButtonHandler(this);
    m_buttonHandler->installEventFilter(m_eventFilter);
    initButtons();
    initSelection(); // button handler must be initialized before
    initShortcuts(); // must be called after initSelection
    // init magnify
    if (m_config.showMagnifier()) {
        m_magnifier = new MagnifierWidget(
          m_context.screenshot, m_uiColor, m_config.squareMagnifier(), this);
        m_magnifier->updatePosition(m_context.mousePos, screenBounds());
    }

    m_notifierBox = new NotifierBox(this);

    // Init tool size sigslots
    connect(this,
            &CaptureWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);

    m_notifierBox->hide();

    m_config.checkAndHandleError();
    if (m_config.hasError()) {
        m_configError = true;
    }
    connect(
      ConfigHandler::getInstance(), &ConfigHandler::error, this, [=, this]() {
          m_configError = true;
          m_configErrorResolved = false;
          OverlayMessage::instance()->update();
      });
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::errorResolved,
            this,
            [=, this]() {
                m_configError = false;
                m_configErrorResolved = true;
                OverlayMessage::instance()->update();
            });

    if (m_config.showHelp()) {
        initHelpMessage();
    }

    OverlayMessage::init(this, screenBounds());
    if (!m_helpMessage.isEmpty() && m_selection->isHidden()) {
        OverlayMessage::push(m_helpMessage);
    }
    updateCursor();
}

#ifdef Q_OS_WIN
void CaptureWidget::showCapture()
{
    // Manual selection can be cancelled, and --accept-on-select can finish
    // an initial region without ever displaying the editor.
    if (!m_selection || m_captureDone) {
        return;
    }
    show();
    activateWindow();
}
#endif

CaptureWidget::~CaptureWidget()
{
    // Write the final values once, after the last interactive frame. Slider
    // movement and live colour changes must never wait for the settings file.
    for (auto it = m_pendingToolSettings.cbegin();
         it != m_pendingToolSettings.cend();
         ++it) {
        if (m_config.value(it.key()) != it.value()) {
            ConfigHandler::getInstance()->setValue(it.key(), it.value());
        }
    }
#if defined(Q_OS_MACOS)
    for (QWidget* widget : qApp->topLevelWidgets()) {
        QString className(widget->metaObject()->className());
        if (0 ==
            className.compare(CaptureWidget::staticMetaObject.className())) {
            widget->showNormal();
            widget->hide();
            break;
        }
    }
#endif
    if (m_captureDone) {
        setLastRegion(editingScroll() ? m_scrollSource : m_context.selection);
#ifdef Q_OS_WIN
        QRect geometry = m_context.selection.isNull()
                           ? m_context.screenshot.rect()
                           : m_context.selection;
        geometry.translate(m_context.widgetOffset);
#else
        QRect geometry(m_context.selection);
        geometry.setTopLeft(geometry.topLeft() + m_context.widgetOffset);
#endif
        Flameshot::instance()->exportCapture(
          pixmap(), geometry, m_context.request);
    } else {
        emit Flameshot::instance() -> captureFailed();
    }
}

void CaptureWidget::initButtons()
{
    auto allButtonTypes = CaptureToolButton::getIterableButtonTypes();
    auto visibleButtonTypes = m_config.buttons();
    if ((m_context.request.tasks() == CaptureRequest::NO_TASK) ||
        (m_context.request.tasks() == CaptureRequest::PRINT_GEOMETRY)) {
        allButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
        visibleButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
    } else {
        // Remove irrelevant buttons from both lists
        for (auto* buttonList : { &allButtonTypes, &visibleButtonTypes }) {
            buttonList->removeOne(CaptureTool::TYPE_SAVE);
            buttonList->removeOne(CaptureTool::TYPE_COPY);
#ifdef ENABLE_IMGUR
            buttonList->removeOne(CaptureTool::TYPE_IMAGEUPLOADER);
#endif
            buttonList->removeOne(CaptureTool::TYPE_OPEN_APP);
            buttonList->removeOne(CaptureTool::TYPE_PIN);
        }
    }
    QVector<CaptureToolButton*> vectorButtons;

    // Add all buttons but hide those that were disabled in the Interface config
    // This will allow keyboard shortcuts for those buttons to work
    for (CaptureTool::Type t : allButtonTypes) {
        auto* b = new CaptureToolButton(t, this);
#ifdef Q_OS_WIN
        if (t == CaptureTool::TYPE_SCROLL_CAPTURE) {
            m_scrollButton = b;
        }
#endif
        b->setColor(m_uiColor);
        b->hide();
        if (t == CaptureTool::TYPE_UNDO || t == CaptureTool::TYPE_REDO) {
            const bool undo = t == CaptureTool::TYPE_UNDO;
            b->setEnabled(undo ? m_undoStack.canUndo() : m_undoStack.canRedo());
            connect(&m_undoStack,
                    undo ? &QUndoStack::canUndoChanged
                         : &QUndoStack::canRedoChanged,
                    b,
                    &QWidget::setEnabled);
        } else if (!b->shortcutText().isEmpty()) {
            const auto shortcuts =
              newShortcut(b->shortcutText(), this, nullptr);
            for (auto* sc : shortcuts) {
                connect(sc, &QShortcut::activated, this, [this, b] {
                    if (!b->isEnabled() || (b->tool()->isSelectable() &&
                                            !m_selection->isVisible())) {
                        return;
                    }
                    hideToolOptions();
                    setState(b);
                });
            }
        }

        m_tools[t] = b->tool();

        connect(b->tool(),
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        if (visibleButtonTypes.contains(t)) {
            connect(b,
                    &CaptureToolButton::pressedButtonLeftClick,
                    this,
                    &CaptureWidget::handleButtonLeftClick);

            if (b->hasOptions()) {
                connect(b,
                        &CaptureToolButton::pressedButtonRightClick,
                        this,
                        &CaptureWidget::handleButtonRightClick);
            }

            vectorButtons << b;
        }
    }
    m_buttonHandler->setButtons(vectorButtons);
}

void CaptureWidget::handleButtonRightClick(CaptureToolButton* button)
{
    if (m_activeButton != button) {
        setState(button);
    } else if (m_options && m_options->isVisible() && m_options->expanded()) {
        hideToolOptions();
        return;
    }
    showToolOptions(true);
}

void CaptureWidget::handleButtonLeftClick(CaptureToolButton* button)
{
    hideToolOptions();
    setState(button);
    if (m_activeButton == button && button->hasOptions()) {
        showToolOptions(false);
    }
}

void CaptureWidget::hideToolOptions()
{
    if (m_options && m_options->isVisible()) {
        m_options->hide();
    }
}

void CaptureWidget::showToolOptions(bool expanded)
{
    if (!m_buttonHandler->isVisible()) {
        return;
    }
    auto* tool = activeButtonTool();
    QRect anchor = m_buttonHandler->geometry();
    if (m_activeButton && m_activeButton->isVisible()) {
        const auto center = m_activeButton->mapTo(
          m_buttonHandler->parentWidget(), m_activeButton->rect().center());
        anchor.moveCenter(QPoint(center.x(), anchor.center().y()));
    }
    if (m_activeLayer >= 0) {
        tool = m_captureToolObjects.at(m_activeLayer);
    } else if (m_toolWidget && m_activeTool) {
        tool = m_activeTool;
    }
    if (m_activeButton && !m_activeButton->hasOptions()) {
        return;
    }
    m_notifierBox->hide();
    auto* options = toolOptions();
    options->onColorChanged(m_context.color);
    options->onToolSizeChanged(m_context.toolSize);
    options->showForButton(
      anchor,
      tool,
      expanded,
      m_activeLayer,
      m_captureToolObjects.size(),
      !editingScroll() && anchor.top() > m_selection->selectionRect().bottom(),
      editingScroll() ? window()->rect()
                      : screenBounds(m_buttonHandler->geometry()));
}

QRect CaptureWidget::screenBounds(const QRect& area) const
{
#ifdef Q_OS_WIN
    if (m_selectedScreen) {
        const auto pointer = m_selection
                               ? m_selection->cursorPosition(m_context.mousePos)
                               : m_context.mousePos;
        return m_screens.screenFor(area, pointer);
    }
#endif
    return rect();
}

void CaptureWidget::positionToolbar()
{
    if (editingScroll()) {
        return;
    }
#ifdef Q_OS_WIN
    if (m_scrollButton) {
        m_scrollButton->setEnabled(
          m_screens.singleScreen(m_context.selection) != nullptr);
    }
#endif
    const auto area = m_selection->selectionRect();
    m_buttonHandler->updatePosition(area, screenBounds(area));
}

void CaptureWidget::onDisplayGridChanged(bool display)
{
    m_displayGrid = display;
    update();
}

void CaptureWidget::onGridSizeChanged(int size)
{
    m_gridSize = qMax(1, size);
    update();
}

void CaptureWidget::startColorGrab()
{
    toolOptions()->onColorChanged(m_context.color);
    m_options->startColorGrab();
}

void CaptureWidget::initHelpMessage()
{
    QList<std::pair<QString, QString>> keyMap;
    keyMap << std::pair(tr("Mouse"), tr("Select screenshot area"));
    using CT = CaptureTool;
    for (auto toolType : { CT::TYPE_ACCEPT, CT::TYPE_SAVE, CT::TYPE_COPY }) {
        if (!m_tools.contains(toolType)) {
            continue;
        }
        auto* tool = m_tools[toolType];
        QString shortcut =
          m_config.shortcut(QVariant::fromValue(toolType).toString());
        shortcut.replace("Return", "Enter");
        if (!shortcut.isEmpty()) {
            keyMap << std::pair(shortcut, tool->description());
        }
    }
    keyMap << std::pair(tr("Mouse Wheel"), tr("Change tool size"));
    keyMap << std::pair(tr("Right Click"), tr("Tool options"));
    const auto toggle = m_config.shortcut("TYPE_TOGGLE_PANEL");
    if (!toggle.isEmpty()) {
        keyMap << std::pair(toggle, tr("Toggle tool options"));
    }
    keyMap << std::pair(tr("Esc"), tr("Exit"));

    m_helpMessage = OverlayMessage::compileFromKeyMap(keyMap);
}

QPixmap CaptureWidget::pixmap()
{
    auto result = m_context.selectedScreenshotArea();
#ifdef Q_OS_WIN
    if (m_screens.multiple()) {
        m_screens.prepareExport(
          result, m_context.selection, m_captureToolObjects.size() > 0);
    }
#endif
    return result;
}

// Finish whatever the current tool is doing, if there is a current active
// tool.
bool CaptureWidget::commitCurrentTool()
{
    if (!m_activeTool) {
        return false;
    }
    if (m_activeTool->editMode()) {
        const auto change =
          m_captureToolObjects.differenceFrom(m_captureToolObjectsBackup);
        releaseActiveTool();
        drawToolsData(change.bounds, m_activeLayer);
    } else if (m_activeTool->isValid()) {
        pushToolToStack();
    } else {
        releaseActiveTool();
    }
    return true;
}

void CaptureWidget::initQuitPrompt()
{
    m_quitPrompt = new QMessageBox;
    makeChild(m_quitPrompt);

    QString baseSheet = "QDialog { background-color: %1; }"
                        "QLabel, QCheckBox { color: %2 }"
                        "QPushButton { background-color: %1; color: %2 }";
    QColor text = ColorUtils::colorIsDark(m_uiColor) ? Qt::white : Qt::black;
    QString styleSheet = baseSheet.arg(m_uiColor.name(), text.name());

    m_quitPrompt->setStyleSheet(styleSheet);
    m_quitPrompt->setWindowTitle(tr("Quit Capture"));
    m_quitPrompt->setText(tr("Are you sure you want to quit capture?"));
    m_quitPrompt->setIcon(QMessageBox::Icon::Question);
    m_quitPrompt->setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    m_quitPrompt->setDefaultButton(QMessageBox::No);

    auto* check = new QCheckBox(tr("Do not show this again"));
    m_quitPrompt->setCheckBox(check);

    // Call show() first, otherwise the correct geometry cannot be fetched
    // for centering the window on the screen
    m_quitPrompt->show();
    QRect position = m_quitPrompt->frameGeometry();
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    position.moveCenter(currentScreen->availableGeometry().center());
    m_quitPrompt->move(position.topLeft());
    m_quitPrompt->hide();

    QObject::connect(check, &QCheckBox::clicked, this, [](bool checked) {
        ConfigHandler().setShowQuitPrompt(!checked);
    });
}

bool CaptureWidget::promptQuit()
{
    return m_quitPrompt->exec() == QMessageBox::Yes;
}

void CaptureWidget::deleteToolWidgetOrClose()
{
    if (m_options && m_options->isVisible()) {
        hideToolOptions();
    } else if (m_activeButton) {
        uncheckActiveTool();
    } else if (m_activeLayer >= 0) {
        updateActiveLayer(-1);
    } else if (m_toolWidget) {
        releaseActiveTool();
    } else {
        // close CaptureWidget
        if (m_config.showQuitPrompt()) {
            // need to show prompt
            if (!m_quitPrompt) {
                initQuitPrompt();
            }
            if (m_quitPrompt->isHidden() && promptQuit()) {
                close();
            }
        } else {
            close();
        }
    }
}

void CaptureWidget::releaseActiveTool()
{
    // TextTool can destroy its editor before the guarded pointer below is
    // inspected. Keep keyboard navigation on the scrollable canvas.
    const bool restoreFocus = editingScroll() && m_toolWidget;
    if (m_activeTool) {
        if (m_activeTool->editMode()) {
            // Object shouldn't be deleted here because it is in the undo/redo
            // stack, just set current pointer to null
            m_activeTool->setEditMode(false);
            disconnect(m_activeTool, nullptr, this, nullptr);
            if (m_activeTool->isChanged()) {
                finishLayerChange();
            } else {
                m_existingObjectIsChanged = false;
                m_captureToolObjectsBackup.clear();
            }
        } else {
            delete m_activeTool;
        }
        m_activeTool = nullptr;
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
    if (restoreFocus) {
        setFocus();
    }
}

void CaptureWidget::uncheckActiveTool()
{
    // uncheck active tool
    hideToolOptions();
    m_activeButton->setActive(false);
    updateTool(activeButtonTool());
    m_activeButton = nullptr;
    releaseActiveTool();
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::closeEvent(QCloseEvent* event)
{
#ifdef Q_OS_WIN
    if (m_scrollSession) {
        stopScrollCapture();
    }
    if (editingScroll() && !isWindow()) {
        window()->close();
    }
    if (m_captureDone && m_screens.multiple() && m_context.selection.isNull()) {
        m_context.selection = m_screens.toPixels(screenBounds());
    }
#endif
#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    /* GNOME copy problem workaround, copy
       operation seems to work only when there
       is a visible window to retrieve the
       data from. On GNOME, the GUI should
       handle the copy operation, not the
       daemon.
    */
    const bool copyRequested =
      (m_context.request.tasks() & CaptureRequest::COPY);

    if (m_captureDone && copyRequested) {
        DesktopInfo desktopInfo;
        const bool needGnomeWorkaround =
          desktopInfo.waylandDetected() &&
          desktopInfo.windowManager() == DesktopInfo::GNOME;

        if (needGnomeWorkaround && !m_clipboardWorkaroundDone) {
            event->ignore();
            m_clipboardWorkaroundDone = true;
            m_context.request.removeTask(CaptureRequest::COPY);
            AbstractLogger::info()
              << "GNOME Wayland detected; keeping capture window alive until "
                 "clipboard data is fetched.";
            saveToClipboardGnomeWorkaround(pixmap(), this);
            return;
        }
    }
#endif

    QWidget::closeEvent(event);
}

void CaptureWidget::paintEvent(QPaintEvent* paintEvent)
{
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }
    painter.save();
    // A live redaction is opaque. Restore only the uncovered part of the
    // previous frame, leaving a pixel of overlap for fractional scaling.
    if (m_mouseIsClicked && m_activeTool &&
        m_activeTool->type() == CaptureTool::TYPE_PIXELATE &&
        !m_config.insecurePixelate()) {
        const auto covered =
          m_activeTool->boundingRect().adjusted(1, 1, -1, -1);
        if (covered.isValid()) {
            painter.setClipRegion(paintEvent->region() - covered);
        }
    }
    // Replace the previous frame. On Windows a combined desktop can have
    // transparent gaps, but every pixel on a physical display is opaque.
    if (m_context.screenshot.hasAlphaChannel() &&
        testAttribute(Qt::WA_OpaquePaintEvent)) {
        painter.setCompositionMode(QPainter::CompositionMode_Source);
    }
    painter.drawPixmap(0, 0, m_context.screenshot);
    if (m_displayGrid && m_selection->isVisible()) {
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        QColor color = m_uiColor;
        color.setAlpha(120);
        painter.setPen(QPen(color, 2));
        // Snap and paint in the same logical coordinates, even at 125% DPI.
        const QRect area =
          paintEvent->rect().intersected(m_selection->selectionRect());
        const QPoint first = snapToGrid(area.topLeft());
        for (int y = first.y(); y <= area.bottom(); y += m_gridSize) {
            for (int x = first.x(); x <= area.right(); x += m_gridSize) {
                painter.drawPoint(x, y);
            }
        }
    }

    painter.restore();
    painter.save();
    if (m_activeTool && m_mouseIsClicked) {
        painter.setRenderHint(QPainter::Antialiasing);
        m_activeTool->process(painter, m_context.screenshot);
    } else if (m_previewEnabled && activeButtonTool() &&
               m_selection->selectionRect().contains(m_context.mousePos) &&
               m_activeButton->tool()->showMousePreview()) {
        m_activeButton->tool()->paintMousePreview(painter, m_context);
    }
    painter.restore();
    if (auto* selected = m_captureToolObjects.at(m_activeLayer);
        selected && !selected->editMode()) {
        painter.save();
        selected->drawObjectSelection(painter);
        painter.restore();
    }
    drawInactiveRegion(painter, paintEvent->rect());
    if (m_selection->isVisible()) {
        m_sizeIndicator.paint(painter, paintEvent->region());
    }

    if (!isActiveWindow() && !editingScroll()) {
        drawErrorMessage(
          tr("SparkShot has lost focus. Keyboard shortcuts won't "
             "work until you click somewhere."),
          &painter);
    } else if (m_configError) {
        drawErrorMessage(m_config.errorMessage(), &painter);
    } else if (m_configErrorResolved) {
        drawErrorMessage(tr("Configuration error resolved. Launch `sparkshot "
                            "gui` again to apply it."),
                         &painter);
    }
}

bool CaptureWidget::startDrawObjectTool(const QPoint& pos)
{
    if (activeButtonToolType() != CaptureTool::NONE &&
        activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        if (commitCurrentTool()) {
            return false;
        }
        m_activeTool = m_activeButton->tool()->copy(this);

        connect(this,
                &CaptureWidget::colorChanged,
                m_activeTool,
                &CaptureTool::onColorChanged);
        connect(this,
                &CaptureWidget::toolSizeChanged,
                m_activeTool,
                &CaptureTool::onSizeChanged);
        connect(m_activeTool,
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        m_context.mousePos = m_displayGrid ? snapToGrid(pos) : pos;
        update(m_lastPreviewRect);
        m_lastPreviewRect = {};
        m_activeTool->drawStart(m_context);

        return true;
    }
    return false;
}

void CaptureWidget::pushObjectsStateToUndoStack()
{
    m_undoStack.push(new ModificationCommand(
      this, m_captureToolObjects, m_captureToolObjectsBackup));
    m_captureToolObjectsBackup.clear();
}

int CaptureWidget::selectToolItemAtPos(const QPoint& pos)
{
    const auto side = m_selection->getMouseSide(pos);
    if (m_activeButton || m_captureToolObjects.size() == 0 ||
        (side != SelectionWidget::NO_SIDE && side != SelectionWidget::CENTER)) {
        return -1;
    }
    auto* current = m_captureToolObjects.at(m_activeLayer);
    const int hit = m_captureToolObjects.find(pos, size());
    if (hit >= 0 || !current || !current->boundingRect().contains(pos)) {
        updateActiveLayer(hit);
    }
    return m_activeLayer;
}

void CaptureWidget::mousePressEvent(QMouseEvent* e)
{
    m_context.mousePos = e->pos();
    m_mousePressedPos = e->pos();
#ifdef Q_OS_WIN
    if (e->button() == Qt::LeftButton && !m_spanScreens &&
        m_screens.multiple() && !m_selection->isVisible()) {
        m_selection->setCaptureBounds(screenBounds());
    }
    if (e->button() == Qt::RightButton && (m_toolWidget || m_mouseIsClicked)) {
        return;
    }
#endif
    const bool optionsOpen = m_options && m_options->isVisible();
    hideToolOptions();
    // reset object selection if capture area selection is active
    if (m_selection->getMouseSide(e->pos()) != SelectionWidget::CENTER) {
        updateActiveLayer(-1);
    }
    if (e->button() == Qt::RightButton) {
        if (m_activeTool && m_activeTool->editMode()) {
            return;
        }
        if (!optionsOpen) {
            selectToolItemAtPos(m_mousePressedPos);
#ifdef Q_OS_WIN
            if (!m_activeButton && m_activeLayer < 0 &&
                m_config.rightClickToCancel()) {
                deleteToolWidgetOrClose();
                return;
            }
#endif
            showToolOptions(true);
        }
        return;
    } else if (e->button() == Qt::LeftButton) {
        m_mouseIsClicked = true;

        // Click using a tool excluding tool MOVE
        if (startDrawObjectTool(m_mousePressedPos)) {
            // return if success
            return;
        }
    }

    // Commit current tool if it has edit widget and mouse click is outside
    // of it
    if (m_toolWidget && !m_toolWidget->geometry().contains(e->pos())) {
        commitCurrentTool();
    }

    selectToolItemAtPos(m_mousePressedPos);
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    int activeLayerIndex = m_activeLayer;
    if (activeLayerIndex != -1) {
        // Start object editing
        auto activeTool = m_captureToolObjects.at(activeLayerIndex);
        if (activeTool && activeTool->type() == CaptureTool::TYPE_TEXT) {
            finishLayerChange();
            beginLayerChange();
            m_activeTool = m_captureToolObjects.at(activeLayerIndex);
            m_mouseIsClicked = false;
            m_context.mousePos = *m_activeTool->pos();
            m_activeTool->setEditMode(true);
            connect(m_activeTool,
                    &CaptureTool::requestAction,
                    this,
                    &CaptureWidget::handleToolSignal);
            drawToolsData(m_activeTool->boundingRect(), m_activeLayer);
            handleToolSignal(CaptureTool::REQ_ADD_CHILD_WIDGET);
        }
    } else if (m_selection->selectionRect().contains(event->pos())) {
        if ((event->button() == Qt::LeftButton) &&
            (m_config.copyOnDoubleClick())) {
            CopyTool copyTool;
            connect(&copyTool,
                    &CopyTool::requestAction,
                    this,
                    &CaptureWidget::handleToolSignal);
            copyTool.pressed(m_context);
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    }
}

void CaptureWidget::mouseMoveEvent(QMouseEvent* e)
{
    m_context.mousePos = e->pos();
#ifdef Q_OS_WIN
    if (m_screens.multiple() && !m_helpMessage.isEmpty()) {
        OverlayMessage::instance()->setTargetArea(screenBounds());
    }
#endif
    if (m_magnifier) {
        if (!m_activeButton) {
            m_magnifier->updatePosition(e->position(), screenBounds());
            m_magnifier->show();
        } else {
            m_magnifier->hide();
        }
    }

    if (e->buttons() != Qt::LeftButton) {
        updateTool(activeButtonTool());
        updateCursor();
        return;
    }

    if (m_mouseIsClicked) {
        dragTo(e->pos());
    }
    updateCursor();
}

void CaptureWidget::dragTo(const QPoint& pos)
{
    if (!m_activeButton && m_activeLayer >= 0 && !m_activeTool) {
        if (!m_activeToolIsMoved) {
            if ((pos - m_mousePressedPos).manhattanLength() <=
                MOUSE_DISTANCE_TO_START_MOVING) {
                return;
            }
            beginLayerChange();
            m_activeToolOffsetToMouseOnStart =
              m_mousePressedPos -
              *m_captureToolObjects.at(m_activeLayer)->pos();
            m_activeToolIsMoved = true;
        }
        auto* item = m_captureToolObjects.at(m_activeLayer);
        const QPoint destination = pos - m_activeToolOffsetToMouseOnStart;
        const QPoint delta = destination - *item->pos();
        if (!delta.isNull()) {
            const auto previous = item->boundingRect();
            item->move(destination);
            drawToolsData(previous.united(previous.translated(delta)),
                          m_activeLayer);
        }
    } else if (m_activeTool && !m_toolWidget) {
        if (m_adjustmentButtonPressed) {
            m_activeTool->drawMoveWithAdjustment(pos);
        } else {
            m_activeTool->drawMove(m_displayGrid ? snapToGrid(pos) : pos);
        }
        if (auto* pen = qobject_cast<PencilTool*>(m_activeTool)) {
            update(pen->lastSegmentBounds());
        } else {
            updateTool(m_activeTool);
        }
        if (m_buttonHandler->buttonsAreInside()) {
            if (m_buttonHandler->contains(pos)) {
                m_buttonHandler->hide();
            } else if (m_selection->isVisible()) {
                m_buttonHandler->show();
            }
        }
    }
}

void CaptureWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        return;
    }
    if (m_mouseIsClicked) {
        if (m_context.mousePos != e->pos()) {
            m_context.mousePos = e->pos();
            dragTo(e->pos());
        }
        if (m_activeTool) {
            // end draw/edit
            m_activeTool->drawEnd(m_context.mousePos);
            if (m_activeTool->isValid()) {
                pushToolToStack();
            } else if (!m_toolWidget) {
                releaseActiveTool();
            }
        } else if (m_activeToolIsMoved) {
            finishLayerChange();
        }
        if (m_selection->isVisible() && m_buttonHandler->buttonsAreInside() &&
            m_buttonHandler->isHidden()) {
            m_buttonHandler->show();
        }
    }
    m_mouseIsClicked = false;
    m_activeToolIsMoved = false;

    // The release frame paints a brush preview at the endpoint. Remember
    // its location so the first hover move erases the preview.
    updateTool(activeButtonTool());
    updateSelectionState();
    updateCursor();
}

QVariant CaptureWidget::toolSetting(const QString& key) const
{
    const auto it = m_pendingToolSettings.constFind(key);
    return it == m_pendingToolSettings.cend() ? m_config.value(key)
                                              : it.value();
}

int CaptureWidget::toolSizeOffset() const
{
    const auto* selected = m_captureToolObjects.at(m_activeLayer);
    const auto type = selected ? selected->type() : activeButtonToolType();
    return type == CaptureTool::TYPE_TEXT ? TextTool::basePointSize : 0;
}

void CaptureWidget::setToolSize(int size)
{
    const int value = qBound(1, size, maxToolSize);
    if (value != m_context.toolSize) {
        emit toolSizeChanged(value);
    }
    if (!m_options || !m_options->isVisible()) {
        m_notifierBox->showMessage(QString::number(value + toolSizeOffset()));
    }
}

void CaptureWidget::keyPressEvent(QKeyEvent* e)
{
    if (editingScroll() &&
        (e->key() == Qt::Key_PageUp || e->key() == Qt::Key_PageDown ||
         e->key() == Qt::Key_Home || e->key() == Qt::Key_End ||
         (e->key() >= Qt::Key_Left && e->key() <= Qt::Key_Down))) {
        e->ignore();
        return;
    }
    bool ok;
    const int digit = e->text().toInt(&ok);
    if (ok && (e->modifiers() == Qt::NoModifier ||
               e->modifiers() == Qt::KeypadModifier)) {
        // Digits refer to the number displayed next to the slider.
        const int offset = toolSizeOffset();
        if (!m_lastDigit.isValid() || m_lastDigit.hasExpired(600) ||
            m_toolSizeByKeyboard * 10 + digit > maxToolSize + offset) {
            m_toolSizeByKeyboard = 0;
        }
        m_lastDigit.start();
        m_toolSizeByKeyboard = 10 * m_toolSizeByKeyboard + digit;
        setToolSize(m_toolSizeByKeyboard - offset);
    } else {
        m_lastDigit.invalidate();
    }

    if (!m_selection->isVisible()) {
        return;
    } else if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = true;
        updateCursor();
    } else if (e->key() == Qt::Key_Enter) {
        // Make no difference for Return and Enter keys
        QCoreApplication::postEvent(
          this,
          new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier));
    }
}

void CaptureWidget::keyReleaseEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = false;
        updateCursor();
    }
}

void CaptureWidget::wheelEvent(QWheelEvent* e)
{
    if (editingScroll() && !(e->modifiers() & Qt::ControlModifier)) {
        // Let QScrollArea handle wheel and touchpad navigation, even with
        // a drawing tool selected.
        e->ignore();
        return;
    }
    /* Mouse scroll usually gives value 120, not more or less, just how many
     * times.
     * Touchpad gives the value 2 or more (usually 2-8), it doesn't give
     * too big values like mouse wheel on normal scrolling, so it is almost
     * impossible to scroll. It's easier to calculate number of requests and do
     * not accept events faster that one in 200ms.
     * */
    int toolSizeOffset = 0;
    if (qAbs(e->angleDelta().y()) >= MOUSE_WHEEL_TRESHOLD) {
        auto const delta =
          qMax(qMin(e->angleDelta().y() / MOUSE_WHEEL_TRESHOLD, 1), -1);
        if (activeButtonTool() &&
            activeButtonTool()->handleMouseWheelEvent(
              delta, m_adjustmentButtonPressed, m_context)) {
            updateTool(activeButtonTool());
            return;
        }
        toolSizeOffset = delta;
    } else {
        // touchpad scroll
        qint64 current = QDateTime::currentMSecsSinceEpoch();
        if ((current - m_lastMouseWheel) > 200) {
            if (e->angleDelta().y() > 0) {
                toolSizeOffset = 1;
            } else if (e->angleDelta().y() < 0) {
                toolSizeOffset = -1;
            }
            m_lastMouseWheel = current;
        } else {
            return;
        }
    }

    setToolSize(m_context.toolSize + toolSizeOffset);
}

void CaptureWidget::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    // Avoid clearing the entire backing store before drawing the desktop.
    const auto& capture = m_context.screenshot;
    const auto ratio = devicePixelRatioF();
    bool opaque = !capture.hasAlphaChannel();
#ifdef Q_OS_WIN
    opaque = opaque || m_screens.multiple();
#endif
    setAttribute(Qt::WA_OpaquePaintEvent,
                 opaque && capture.devicePixelRatio() == ratio &&
                   capture.size() == size() * ratio);
    updateWidgetOffset();
    if (m_buttonHandler && m_selection && m_selection->isVisible()) {
        hideToolOptions();
        positionToolbar();
    }
}

void CaptureWidget::moveEvent(QMoveEvent* e)
{
    QWidget::moveEvent(e);
    updateWidgetOffset();
    if (editingScroll() && !m_mouseIsClicked) {
        m_context.mousePos = mapFromGlobal(QCursor::pos());
        updateTool(activeButtonTool());
    }
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // If a compositor moved the window to the wrong screen, move it back
    if (m_context.fullscreen && m_selectedScreen &&
        geometry().topLeft() != m_selectedScreen->geometry().topLeft()) {
        move(m_selectedScreen->geometry().topLeft());
    }
#endif
}

void CaptureWidget::updateWidgetOffset()
{
#ifdef Q_OS_WIN
    if (editingScroll()) {
        return;
    }
    if (m_selectedScreen) {
        m_context.widgetOffset = m_screens.origin();
        return;
    }
#endif
    m_context.widgetOffset = mapToGlobal(QPoint());
}

void CaptureWidget::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange) {
        QPoint bottomRight = rect().bottomRight();
        // Update the message in the bottom right corner. A rough estimate is
        // used for the update rect
        update(QRect(bottomRight - QPoint(1000, 200), bottomRight));
    }
}

void CaptureWidget::initContext(bool fullscreen, const CaptureRequest& req)
{
    m_context.color = m_config.drawColor();
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    m_context.toolSize = m_config.drawThickness();
    m_context.fullscreen = fullscreen;

    // initialize m_context.request
    m_context.request = req;
}

SidePanelWidget* CaptureWidget::toolOptions()
{
    if (m_options) {
        return m_options;
    }
    m_options = new SidePanelWidget(&m_context.screenshot, this);
    if (editingScroll()) {
        m_options->setParent(window());
    }
    m_options->installEventFilter(m_eventFilter);
    connect(m_options,
            &SidePanelWidget::colorChanged,
            this,
            &CaptureWidget::setDrawColor);
    connect(m_options,
            &SidePanelWidget::toolSizeChanged,
            this,
            &CaptureWidget::toolSizeChanged);
    connect(this,
            &CaptureWidget::colorChanged,
            m_options,
            &SidePanelWidget::onColorChanged);
    connect(this,
            &CaptureWidget::toolSizeChanged,
            m_options,
            &SidePanelWidget::onToolSizeChanged);
    connect(m_options,
            &SidePanelWidget::displayGridChanged,
            this,
            &CaptureWidget::onDisplayGridChanged);
    connect(m_options,
            &SidePanelWidget::gridSizeChanged,
            this,
            &CaptureWidget::onGridSizeChanged);
    connect(m_options,
            &SidePanelWidget::moveLayer,
            this,
            &CaptureWidget::moveActiveLayer);
    connect(m_options,
            &SidePanelWidget::deleteLayer,
            this,
            &CaptureWidget::deleteCurrentTool);
    return m_options;
}

#if !defined(DISABLE_UPDATE_CHECKER)
void CaptureWidget::showAppUpdateNotification(const QString& appLatestVersion,
                                              const QString& appLatestUrl)
{
    if (!m_config.checkForUpdates()) {
        // option check for updates disabled
        return;
    }
    if (nullptr == m_updateNotificationWidget) {
        m_updateNotificationWidget =
          new UpdateNotificationWidget(this, appLatestVersion, appLatestUrl);
    }
#if defined(Q_OS_MACOS)
    int ax = (width() - m_updateNotificationWidget->width()) / 2;
#else
    QRect helpRect;
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    if (currentScreen) {
        helpRect = currentScreen->geometry();
    } else {
        helpRect = QGuiApplication::primaryScreen()->geometry();
    }
    int ax = helpRect.left() +
             ((helpRect.width() - m_updateNotificationWidget->width()) / 2);
#endif
    m_updateNotificationWidget->move(ax, 0);
    makeChild(m_updateNotificationWidget);
    m_updateNotificationWidget->show();
}
#endif

void CaptureWidget::initSelection()
{
    // Be mindful of the order of statements, so that slots are called properly
    m_selection = new SelectionWidget(m_uiColor, this);
#ifdef Q_OS_WIN
    auto border = m_config.selectionBorderColor();
    border.setAlpha(m_config.selectionBorderOpacity());
    m_selection->setBorder(border, m_config.selectionBorderWidth());
    if (m_selectedScreen && m_config.snapToWindow()) {
        m_selection->setWindowRegions(m_screens.windowRegions(m_spanScreens),
                                      m_context.mousePos);
    }
#endif
    connect(m_selection, &SelectionWidget::geometryChanged, this, [this]() {
        m_context.selection = selectionPixels();

        if (!m_buttonHandler->isHidden()) {
            hideToolOptions();
            m_buttonHandler->hide();
        }
        updateCursor();
        const auto area = m_selection->selectionRect();
        m_sizeIndicator.update(area, m_context.selection, screenBounds(area));
    });
    connect(m_selection, &SelectionWidget::geometrySettled, this, [this]() {
        if (m_selection->isVisibleTo(this)) {
            auto& req = m_context.request;
            if (req.tasks() & CaptureRequest::ACCEPT_ON_SELECT) {
                req.removeTask(CaptureRequest::ACCEPT_ON_SELECT);
                m_captureDone = true;
                close();
                return;
            }
            positionToolbar();
            m_buttonHandler->show();
        } else {
            m_buttonHandler->hide();
            m_sizeIndicator.hide();
            m_context.selection = {};
        }
    });
    connect(m_selection, &SelectionWidget::visibilityChanged, this, [this]() {
        if (!m_helpMessage.isEmpty()) {
            if (m_selection->isVisible()) {
                OverlayMessage::pop();
            } else {
                OverlayMessage::push(m_helpMessage);
            }
        }
    });
    QRect initialPixels;
    auto initialSelection = m_context.request.initialSelection();
#ifdef Q_OS_WIN
    if (m_selectedScreen && !initialSelection.isEmpty()) {
        // Cached coordinates already belong to the frozen desktop. Explicit
        // --region coordinates are relative to the requested monitor.
        if (!m_context.request.hasCachedSelection()) {
            initialSelection.translate(m_selectedScreen->geometry().topLeft() -
                                       m_screens.origin());
        }
        if (!m_spanScreens) {
            m_selection->setCaptureBounds(
              screenBounds(m_screens.toLogical(initialSelection)));
        }
        initialPixels = initialSelection.intersected(
          m_screens.toPixels(m_selection->captureBounds()));
        initialSelection = initialPixels;
    }
#endif
    if (!initialSelection.isEmpty()) {
        const qreal scale = m_context.screenshot.devicePixelRatio();
        const auto start = initialSelection.topLeft() / scale;
        const auto end =
          (initialSelection.bottomRight() + QPoint(1, 1)) / scale;
        initialSelection = QRect(start, end - QPoint(1, 1)).intersected(rect());
    }
    m_selection->setSelectionRect(initialSelection);
    m_selection->setVisible(!initialSelection.isNull());
    if (!initialSelection.isNull()) {
        m_context.selection =
          initialPixels.isValid() ? initialPixels : selectionPixels();
        emit m_selection->geometrySettled();
    }
}

QRect CaptureWidget::selectionPixels() const
{
    const auto area = m_selection->selectionRect().intersected(rect());
#ifdef Q_OS_WIN
    if (m_selectedScreen) {
        return m_screens.toPixels(area);
    }
#endif
    return extendedRect(area);
}

void CaptureWidget::setState(CaptureToolButton* b)
{
    if (!b || !b->isEnabled() || (editingScroll() && b->requiresDesktop())) {
        return;
    }
    m_lastDigit.invalidate();
    m_notifierBox->hide();

    m_sizeIndicator.hide();
    commitCurrentTool();
    finishLayerChange();
    if (m_activeButton != b) {
        auto backup = m_activeTool;
        // The tool is active during the pressed().
        // This must be done in order to handle tool requests correctly.
        m_activeTool = b->tool();
        m_activeTool->pressed(m_context);
        m_activeTool = backup;
    }

    if (b->tool()->isSelectable()) {
        if (m_activeButton != b) {
            if (m_activeButton) {
                m_activeButton->setActive(false);
                updateTool(activeButtonTool());
            }
            updateActiveLayer(-1);
            m_activeButton = b;
            m_activeButton->setActive(true, m_contrastUiColor);
        } else if (m_activeButton) {
            m_activeButton->setActive(false);
            m_activeButton = nullptr;
        }
        m_context.toolSize =
          toolSetting(ConfigHandler::toolSizeKey(activeButtonToolType()))
            .toInt();
        if (m_options) {
            m_options->onToolSizeChanged(m_context.toolSize);
        }
        updateCursor();
        updateSelectionState();
        updateTool(b->tool());
    }
}

void CaptureWidget::handleToolSignal(CaptureTool::Request r)
{
    switch (r) {
#ifdef Q_OS_WIN
        case CaptureTool::REQ_SCROLL_CAPTURE:
            startScrollCapture();
            break;
#endif
        case CaptureTool::REQ_CLOSE_GUI:
            close();
            break;
        case CaptureTool::REQ_HIDE_GUI:
            window()->hide();
            break;
        case CaptureTool::REQ_UNDO_MODIFICATION:
            undo();
            break;
        case CaptureTool::REQ_REDO_MODIFICATION:
            redo();
            break;
        case CaptureTool::REQ_SHOW_COLOR_PICKER:
            // TODO
            break;
        case CaptureTool::REQ_CAPTURE_DONE_OK:
            m_captureDone = true;
            break;
        case CaptureTool::REQ_CLEAR_SELECTION:
            if (m_activeLayer >= 0) {
                updateActiveLayer(-1);
            }
            break;
        case CaptureTool::REQ_ADD_CHILD_WIDGET:
            if (!m_activeTool) {
                break;
            }
            if (m_toolWidget) {
                m_toolWidget->hide();
                delete m_toolWidget;
                m_toolWidget = nullptr;
            }
            m_toolWidget = m_activeTool->widget();
            if (m_toolWidget) {
                makeChild(m_toolWidget);
                m_toolWidget->move(m_context.mousePos);
                m_toolWidget->show();
                m_toolWidget->setFocus();
            }
            break;
        case CaptureTool::REQ_ADD_EXTERNAL_WIDGETS:
            if (!m_activeTool) {
                break;
            } else {
                QWidget* w = m_activeTool->widget();
                w->setAttribute(Qt::WA_DeleteOnClose);
                w->activateWindow();
                w->show();
                Flameshot::instance()->setExternalWidget(true);
            }
            break;
        case CaptureTool::REQ_INCREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize + 1);
            break;
        case CaptureTool::REQ_DECREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize - 1);
            break;
        case CaptureTool::REQ_COMMIT_CURRENT_TOOL:
            commitCurrentTool();
            break;
        default:
            break;
    }
}

void CaptureWidget::onToolSizeChanged(int size)
{
    m_context.toolSize = size;
    if (m_activeLayer >= 0) {
        beginLayerChange();
        auto* selected = m_captureToolObjects.at(m_activeLayer);
        const auto previous = selected->boundingRect();
        selected->onSizeChanged(size);
        auto dirty = previous.united(selected->boundingRect());
        if (selected->type() == CaptureTool::TYPE_ARROW) {
            dirty.adjust(-size, -size, size, size);
        }
        drawToolsData(dirty, m_activeLayer);
        return;
    }
    m_pendingToolSettings.insert(
      ConfigHandler::toolSizeKey(activeButtonToolType()), size);
    if (auto* tool = activeButtonTool()) {
        tool->onSizeChanged(size);
        updateTool(tool);
    }
    if (m_activeTool) {
        updateTool(m_activeTool);
    }
}

void CaptureWidget::setDrawColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    m_context.color = color;
    emit colorChanged(color);
    if (m_activeLayer >= 0) {
        beginLayerChange();
        auto* selected = m_captureToolObjects.at(m_activeLayer);
        selected->onColorChanged(color);
        drawToolsData(selected->boundingRect(), m_activeLayer);
    } else {
        m_pendingToolSettings.insert(QStringLiteral("drawColor"), color);
        updateTool(activeButtonTool());
    }
}

void CaptureWidget::beginLayerChange()
{
    if (!m_existingObjectIsChanged) {
        m_captureToolObjectsBackup = m_captureToolObjects;
        m_captureToolObjects.edit(m_activeLayer);
        m_existingObjectIsChanged = true;
    }
}

void CaptureWidget::finishLayerChange()
{
    if (m_existingObjectIsChanged) {
        m_existingObjectIsChanged = false;
        pushObjectsStateToUndoStack();
    }
}

void CaptureWidget::updateActiveLayer(int layer)
{
    if (layer == m_activeLayer) {
        return;
    }
    if (m_activeTool && m_activeTool->editMode()) {
        commitCurrentTool();
    }
    finishLayerChange();
    hideToolOptions();
    if (auto* old = m_captureToolObjects.at(m_activeLayer)) {
        update(paddedUpdateRect(old->boundingRect()));
    }
    m_activeLayer = layer;
    if (auto* selected = m_captureToolObjects.at(layer)) {
        m_context.toolSize = selected->size();
        if (selected->drawColor().isValid()) {
            m_context.color = selected->drawColor();
        }
        update(paddedUpdateRect(selected->boundingRect()));
    } else {
        m_context.toolSize =
          toolSetting(ConfigHandler::toolSizeKey(activeButtonToolType()))
            .toInt();
        m_context.color =
          toolSetting(QStringLiteral("drawColor")).value<QColor>();
    }
    updateSelectionState();
}

void CaptureWidget::moveActiveLayer(int offset)
{
    const int destination = m_activeLayer + offset;
    if (m_activeLayer < 0 || destination < 0 ||
        destination >= m_captureToolObjects.size()) {
        return;
    }
    finishLayerChange();
    m_captureToolObjectsBackup = m_captureToolObjects;
    m_captureToolObjects.move(m_activeLayer, destination);
    m_activeLayer = destination;
    const auto change =
      m_captureToolObjects.differenceFrom(m_captureToolObjectsBackup);
    drawToolsData(change.bounds);
    pushObjectsStateToUndoStack();
    showToolOptions(true);
}

void CaptureWidget::selectAll()
{
    if (editingScroll()) {
        return;
    }
    auto area = rect();
#ifdef Q_OS_WIN
    if (m_screens.multiple() &&
        !(m_spanScreens && m_config.selectAllScreens())) {
        area = screenBounds();
        if (!m_spanScreens) {
            m_selection->setCaptureBounds(area);
        }
    }
#endif
    m_selection->show();
    m_selection->setSelectionRect(area);
    // An odd native --region can round to the same logical rectangle.
    m_context.selection = selectionPixels();
    emit m_selection->geometrySettled();
    m_buttonHandler->show();
    updateSelectionState();
}

void CaptureWidget::removeToolObject(int index)
{
    if (index >= 0 && index < m_captureToolObjects.size()) {
        // in case this tool is circle counter
        const CaptureTool::Type currentToolType =
          m_captureToolObjects.at(index)->type();
        m_captureToolObjectsBackup = m_captureToolObjects;
        if (currentToolType == CaptureTool::TYPE_CIRCLECOUNT) {
            int removedCircleCount = m_captureToolObjects.at(index)->count();
            --m_context.circleCount;
            // Decrement circle counter numbers starting from deleted circle
            for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
                auto toolItem = m_captureToolObjects.at(cnt);
                if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
                    continue;
                }
                if (toolItem->count() > removedCircleCount) {
                    m_captureToolObjects.edit(cnt)->setCount(toolItem->count() -
                                                             1);
                }
            }
        }
        m_captureToolObjects.removeAt(index);
        const auto change =
          m_captureToolObjects.differenceFrom(m_captureToolObjectsBackup);
        drawToolsData(change.bounds);
        pushObjectsStateToUndoStack();
    }
}

void CaptureWidget::initShortcuts()
{
    newShortcut(
      QKeySequence(m_config.shortcut("TYPE_UNDO")), this, SLOT(undo()));

    newShortcut(
      QKeySequence(m_config.shortcut("TYPE_REDO")), this, SLOT(redo()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_TOGGLE_PANEL")),
                this,
                SLOT(togglePanel()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_GRAB_COLOR")),
                this,
                SLOT(startColorGrab()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_RESIZE_LEFT")),
                m_selection,
                SLOT(resizeLeft()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_RESIZE_RIGHT")),
                m_selection,
                SLOT(resizeRight()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_RESIZE_UP")),
                m_selection,
                SLOT(resizeUp()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_RESIZE_DOWN")),
                m_selection,
                SLOT(resizeDown()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_SYM_RESIZE_LEFT")),
                m_selection,
                SLOT(symResizeLeft()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_SYM_RESIZE_RIGHT")),
                m_selection,
                SLOT(symResizeRight()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_SYM_RESIZE_UP")),
                m_selection,
                SLOT(symResizeUp()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_SYM_RESIZE_DOWN")),
                m_selection,
                SLOT(symResizeDown()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_MOVE_LEFT")),
                m_selection,
                SLOT(moveLeft()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_MOVE_RIGHT")),
                m_selection,
                SLOT(moveRight()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_MOVE_UP")),
                m_selection,
                SLOT(moveUp()));
    newShortcut(QKeySequence(m_config.shortcut("TYPE_MOVE_DOWN")),
                m_selection,
                SLOT(moveDown()));

    newShortcut(
      QKeySequence(m_config.shortcut("TYPE_CANCEL")), this, SLOT(cancel()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_DELETE_CURRENT_TOOL")),
                this,
                SLOT(deleteCurrentTool()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_COMMIT_CURRENT_TOOL")),
                this,
                SLOT(commitCurrentTool()));

    newShortcut(QKeySequence(m_config.shortcut("TYPE_SELECT_ALL")),
                this,
                SLOT(selectAll()));

    newShortcut(Qt::Key_Escape, this, SLOT(deleteToolWidgetOrClose()));
}

void CaptureWidget::deleteCurrentTool()
{
    const int selected = m_activeLayer;
    updateActiveLayer(-1);
    removeToolObject(selected);
}

void CaptureWidget::updateCursor()
{
    Qt::CursorShape shape = Qt::CrossCursor;
    if (!m_activeButton ||
        activeButtonToolType() == CaptureTool::TYPE_MOVESELECTION) {
        if (m_selection->getMouseSide(m_context.mousePos) !=
            SelectionWidget::NO_SIDE) {
            shape = m_activeToolIsMoved ? Qt::ClosedHandCursor
                                        : m_selection->cursor().shape();
        } else if (m_activeButton) {
            shape = Qt::OpenHandCursor;
        }
    }
    if (cursor().shape() != shape) {
        setCursor(shape);
    }
}

void CaptureWidget::updateSelectionState()
{
    auto toolType = activeButtonToolType();
    if (toolType == CaptureTool::TYPE_MOVESELECTION) {
        m_selection->setIdleCentralCursor(Qt::OpenHandCursor);
        m_selection->setIgnoreMouse(false);
    } else {
        m_selection->setIdleCentralCursor(Qt::ArrowCursor);
        if (toolType == CaptureTool::NONE) {
            m_selection->setIgnoreMouse(m_activeLayer != -1);
        } else {
            m_selection->setIgnoreMouse(true);
        }
    }
}

namespace {
// Walk a long diagonal in short sections so neither preview nor undo
// needs to copy the empty corners of a screen-sized bounding rectangle.
template<typename Visit>
void visitLine(QPoint from, QPoint to, int pad, const Visit& visit)
{
    const QLineF line(from, to);
    const int steps = qMax(1, qCeil(line.length() / 96));
    QPoint start = from;
    for (int i = 1; i <= steps; ++i) {
        const auto end = line.pointAt(qreal(i) / steps).toPoint();
        const auto part = QRect(start, start).united(QRect(end, end));
        visit(part.adjusted(-pad, -pad, pad, pad));
        start = end;
    }
}

QRegion strokeRegion(const AbstractTwoPointTool& tool)
{
    const auto bounds = tool.boundingRect();
    if (bounds.isEmpty()) {
        return {};
    }
    const auto outer = bounds.adjusted(-3, -3, 3, 3);
    const int inset = tool.size() * 2 + 6;
    switch (tool.type()) {
        case CaptureTool::TYPE_SELECTION:
            return QRegion(outer) -
                   bounds.adjusted(inset, inset, -inset, -inset);
        case CaptureTool::TYPE_CIRCLE: {
            // An ellipse inset by the same scale on both axes stays safely
            // inside the stroke even for very wide or very tall ellipses.
            const int shorter = qMin(bounds.width(), bounds.height());
            if (shorter <= 2 * inset) {
                return outer;
            }
            const int dx = qCeil(inset * double(bounds.width()) / shorter);
            const int dy = qCeil(inset * double(bounds.height()) / shorter);
            return QRegion(outer) -
                   QRegion(bounds.adjusted(dx, dy, -dx, -dy), QRegion::Ellipse);
        }
        case CaptureTool::TYPE_DRAWER:
        case CaptureTool::TYPE_MARKER:
        case CaptureTool::TYPE_ARROW: {
            const auto [from, to] = tool.points();
            // Include the arrowhead even before the first preview paint.
            const int pad =
              tool.size() + (tool.type() == CaptureTool::TYPE_ARROW ? 12 : 3);
            QRegion region;
            visitLine(
              from, to, pad, [&](const QRect& part) { region += part; });
            return region;
        }
        default:
            return outer;
    }
}
}

void CaptureWidget::updateTool(CaptureTool* tool)
{
    if (!tool || !tool->showMousePreview()) {
        return;
    }

    QRect previewRect;
    if (!m_mouseIsClicked && m_previewEnabled) {
        previewRect = tool->mousePreviewRect(m_context);
        previewRect += QMargins(previewRect.width(),
                                previewRect.height(),
                                previewRect.width(),
                                previewRect.height());
    }

    QRegion region;
    if (tool == m_activeTool && m_mouseIsClicked) {
        const auto* shape = qobject_cast<AbstractTwoPointTool*>(tool);
        region = shape ? strokeRegion(*shape)
                       : QRegion(paddedUpdateRect(tool->boundingRect()));
    }
    const auto dirty =
      region + m_lastToolRegion + previewRect + m_lastPreviewRect;
    if (tool->type() == CaptureTool::TYPE_PIXELATE ||
        tool->type() == CaptureTool::TYPE_INVERT) {
        // A split clip can shift the nearest-neighbour sampling by one row
        // when a scaled image changes aspect ratio.
        update(dirty.boundingRect());
    } else {
        update(dirty);
    }

    m_lastPreviewRect = previewRect;
    m_lastToolRegion = region;
}

void CaptureWidget::pushToolToStack()
{
    if (!m_activeTool || !m_activeButton) {
        return;
    }
    m_captureToolObjectsBackup = m_captureToolObjects;
    // A new stroke is always on top. The existing composite already contains
    // every previous stroke, without handles or a selection outline.
    paintTool(m_activeTool, true);
    m_lastToolRegion = {};
    m_captureToolObjects.append(m_activeTool);
    pushObjectsStateToUndoStack();
    releaseActiveTool();
}

void CaptureWidget::drawToolsData(QRect dirty, int changedLayer)
{
    if (changedLayer >= 0 && changedLayer == m_captureToolObjects.size() - 1 &&
        restoreUnderlay()) {
        paintTool(m_captureToolObjects.at(changedLayer), true);
        return;
    }
    m_underlayArea = {};
    dirty = paddedUpdateRect(dirty).intersected(rect());
    if (dirty.isEmpty()) {
        return;
    }

    // Clipping through an antialiased stroke changes its edge pixels. Restore
    // complete overlapping strokes, including the fringe read by redactions.
    QRegion restore(dirty);
    QBitArray affected(m_captureToolObjects.size());
    bool expanded;
    do {
        expanded = false;
        for (int i = 0; i < m_captureToolObjects.size(); ++i) {
            if (affected.testBit(i)) {
                continue;
            }
            const auto bounds = m_captureToolObjects.at(i)
                                  ->boundingRect()
                                  .adjusted(-2, -2, 2, 2)
                                  .intersected(rect());
            if (restore.intersects(bounds)) {
                restore += bounds;
                affected.setBit(i);
                expanded = true;
            }
        }
    } while (expanded);

    m_originalPixels.restore(m_context.screenshot, restore);
    for (int i = 0; i < m_captureToolObjects.size(); ++i) {
        if (affected.testBit(i)) {
            paintTool(m_captureToolObjects.at(i),
                      i == m_captureToolObjects.size() - 1);
        }
    }
    update(restore);
}

void CaptureWidget::saveUnderlay(const QRect& bounds)
{
    // Reuse one native-pixel buffer for the top layer, bounded to 1 MiB.
    m_underlayArea = paddedUpdateRect(bounds).intersected(rect());
    const auto pixels = extendedRect(m_underlayArea);
    if (pixels.isEmpty() ||
        qint64(pixels.width()) * pixels.height() > 256 * 1024) {
        m_underlay = {};
        return;
    }
    const QRect target(QPoint(), pixels.size());
    if (!m_underlay.rect().contains(target)) {
        m_underlay = QImage(target.size(), QImage::Format_ARGB32_Premultiplied);
    }
    if (!m_underlay.isNull()) {
        QPainter copy(&m_underlay);
        copy.setCompositionMode(QPainter::CompositionMode_Source);
        copy.drawPixmap(target, m_context.screenshot, pixels);
    }
}

void CaptureWidget::paintTool(CaptureTool* tool, bool top)
{
    const auto bounds = tool->boundingRect();
    if (top) {
        saveUnderlay(bounds);
    }
    const auto save = [this](const QRect& area) {
        m_originalPixels.save(m_context.screenshot, extendedRect(area));
    };
    QRegion region;
    if (const auto* shape = qobject_cast<AbstractTwoPointTool*>(tool)) {
        region = strokeRegion(*shape);
        for (const auto& part : std::as_const(region)) {
            save(part);
        }
    } else if (const auto* pencil = qobject_cast<PencilTool*>(tool);
               pencil && bounds.width() > 128 && bounds.height() > 128) {
        const auto& points = pencil->points();
        for (int i = 1; i < points.size(); ++i) {
            visitLine(points.at(i - 1), points.at(i), pencil->size() + 3, save);
        }
    } else {
        save(paddedUpdateRect(bounds));
    }
    QPainter painter(&m_context.screenshot);
    painter.setRenderHint(QPainter::Antialiasing);
    tool->process(painter, m_context.screenshot);
    if (top) {
        // Arrowheads can acquire their final bounds during painting.
        const auto painted = tool->boundingRect().adjusted(-2, -2, 2, 2);
        if (!m_underlayArea.contains(painted.intersected(rect()))) {
            m_underlayArea = {};
        }
        // A selected layer also has handles outside the stroke itself.
        if (m_activeLayer < 0 && !region.isEmpty()) {
            update(region);
        } else {
            update(paddedUpdateRect(tool->boundingRect()));
        }
    }
}

bool CaptureWidget::restoreUnderlay()
{
    if (m_underlay.isNull() || m_underlayArea.isEmpty()) {
        return false;
    }
    const auto pixels = extendedRect(m_underlayArea);
    QPainter painter(&m_context.screenshot);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    const auto scale = 1 / m_context.screenshot.devicePixelRatio();
    painter.scale(scale, scale);
    painter.drawImage(
      pixels.topLeft(), m_underlay, QRect(QPoint(), pixels.size()));
    update(m_underlayArea);
    m_underlayArea = {};
    return true;
}

CaptureTool* CaptureWidget::activeButtonTool() const
{
    if (m_activeButton == nullptr) {
        return nullptr;
    }
    return m_activeButton->tool();
}

CaptureTool::Type CaptureWidget::activeButtonToolType() const
{
    auto* activeTool = activeButtonTool();
    if (activeTool == nullptr) {
        return CaptureTool::NONE;
    }
    return activeTool->type();
}

QPoint CaptureWidget::snapToGrid(const QPoint& point) const
{
    QPoint snapPoint = mapToGlobal(point);

    snapPoint.setX((qRound(snapPoint.x() / double(m_gridSize)) * m_gridSize));
    snapPoint.setY((qRound(snapPoint.y() / double(m_gridSize)) * m_gridSize));

    return mapFromGlobal(snapPoint);
}

void CaptureWidget::makeChild(QWidget* w)
{
    w->setParent(this);
    w->installEventFilter(m_eventFilter);
}

void CaptureWidget::restoreCircleCountState()
{
    int largest = 0;
    for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
        auto toolItem = m_captureToolObjects.at(cnt);
        if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
            continue;
        }
        if (toolItem->count() > largest) {
            largest = toolItem->count();
        }
    }
    m_context.circleCount = largest + 1;
}

/**
 * @brief Wrapper around `new QShortcut`, properly handling Enter/Return.
 */
QList<QShortcut*> CaptureWidget::newShortcut(const QKeySequence& key,
                                             QWidget* parent,
                                             const char* slot)
{
    QList<QShortcut*> shortcuts;
    QString strKey = key.toString();
    if (key.isEmpty() || strKey.isEmpty()) {
        return shortcuts;
    }
    if (strKey.contains("Enter") || strKey.contains("Return")) {
        strKey.replace("Enter", "Return");
        shortcuts << new QShortcut(strKey, parent, slot);
        strKey.replace("Return", "Enter");
        shortcuts << new QShortcut(strKey, parent, slot);
    } else {
        shortcuts << new QShortcut(key, parent, slot);
    }
    return shortcuts;
}

void CaptureWidget::togglePanel()
{
    if (m_options && m_options->isVisible()) {
        hideToolOptions();
    } else {
        showToolOptions(true);
    }
}

void CaptureWidget::childEnter()
{
    m_previewEnabled = false;
    updateTool(activeButtonTool());
}

void CaptureWidget::childLeave()
{
    m_previewEnabled = true;
    updateTool(activeButtonTool());
}

void CaptureWidget::setCaptureToolObjects(
  const CaptureToolObjects& captureToolObjects)
{
    // QUndoStack::push immediately calls redo on the already-applied state.
    if (m_captureToolObjects == captureToolObjects) {
        return;
    }
    const auto [dirty, shared] =
      captureToolObjects.differenceFrom(m_captureToolObjects);
    const int oldCount = m_captureToolObjects.size();
    const int newCount = captureToolObjects.size();
    const bool topOnly =
      shared >= newCount - 1 &&
      (shared == oldCount || (shared == oldCount - 1 && restoreUnderlay()));
    m_captureToolObjects = captureToolObjects;
    if (!topOnly) {
        drawToolsData(dirty);
    } else if (shared < newCount) {
        paintTool(m_captureToolObjects.at(newCount - 1), true);
    }
    restoreCircleCountState();
}

void CaptureWidget::undo()
{
    hideToolOptions();
    updateActiveLayer(-1);
    m_undoStack.undo();
}

void CaptureWidget::redo()
{
    hideToolOptions();
    updateActiveLayer(-1);
    m_undoStack.redo();
}

void CaptureWidget::cancel()
{
    if (editingScroll()) {
        return;
    }
    if (m_activeButton != nullptr) {
        uncheckActiveTool();
    }
    hideToolOptions();
    updateActiveLayer(-1);
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
    m_selection->hide();
    emit m_selection->geometrySettled();
#ifdef Q_OS_WIN
    if (m_selectedScreen) {
        m_context.mousePos = m_screens.cursor();
        m_selection->previewAt(m_context.mousePos);
    }
#endif
}

QRect CaptureWidget::extendedRect(const QRect& r) const
{
    if (r.isEmpty()) {
        return {};
    }
    // Round both edges once. A fractional scale can leave a partial logical
    // pixel at the right or bottom edge of the captured display.
    const auto& image = m_context.screenshot;
    const auto scale = image.devicePixelRatio();
    const QPoint start = r.topLeft() * scale;
    const int xEnd = r.right() == rect().right()
                       ? image.width()
                       : qRound((r.right() + 1) * scale);
    const int yEnd = r.bottom() == rect().bottom()
                       ? image.height()
                       : qRound((r.bottom() + 1) * scale);
    return QRect(start, QPoint(xEnd - 1, yEnd - 1)).intersected(image.rect());
}

QRect CaptureWidget::paddedUpdateRect(const QRect& r) const
{
    if (r.isNull()) {
        return r;
    } else {
        return r + QMargins(20, 20, 20, 20);
    }
}

void CaptureWidget::drawErrorMessage(const QString& msg, QPainter* painter)
{
    auto textRect = painter->fontMetrics().boundingRect(msg);
    int w = textRect.width(), h = textRect.height();
    textRect = {
        size().width() - w - 10, size().height() - h - 5, w + 100, h + 100
    };
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();

    if (!textRect.contains(QCursor::pos(currentScreen))) {
        QColor textColor(Qt::white);
        painter->setPen(textColor);
        painter->drawText(textRect, msg);
    }
}

void CaptureWidget::drawInactiveRegion(QPainter& painter, const QRect& dirty)
{
    const bool selected = m_selection->isVisible();
    const QRect area = selected ? m_selection->selectionRect().normalized()
                                : m_selection->preview();
    // Strokes and text edits inside the selection don't touch the shade.
    if (m_opacity && !area.contains(dirty)) {
        painter.save();
        painter.setClipRegion(QRegion(rect()) - area);
        painter.fillRect(rect(), QColor(0, 0, 0, m_opacity));
        painter.restore();
    }
    // Draw inside the edges so the outline remains visible at full screen.
    // This is UI only and never becomes part of the exported image.
    if (!selected && area.isValid()) {
        m_selection->drawBorder(painter, area);
    }
}
