// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "scrollcapturesession.h"
#include "qhotkey.h"
#include "utils/scrollstitcher.h"
#include "utils/windowscapture.h"

#include <QElapsedTimer>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <dwmapi.h>
#include <qt_windows.h>
#include <utility>

namespace {
using Session = ScrollCaptureSession;

QRect windowRect(HWND window)
{
    RECT r{};
    if (!GetWindowRect(window, &r)) {
        return {};
    }
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

// The panel has no focus. Wheel messages and the foreground application
// both stay independent of the pointer's position while the user aims at it.
class ScrollPanel : public QFrame
{
public:
    explicit ScrollPanel(Session* session)
      : QFrame(nullptr,
               Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                 Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint)
      , owner(session)
    {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_QuitOnClose, false);
        setObjectName(QStringLiteral("scrollPanel"));
        setStyleSheet(QStringLiteral(
          "#scrollPanel { background: #f6faff; border: 1px solid #afcde9; }"
          "QLabel { color: #465f77; background: transparent; }"
          "#status { color: #125ea9; font-weight: 600; }"
          "#preview { background: #e6f1fc; border-radius: 5px; }"
          "QPushButton { border-radius: 5px; color: #29465f;"
          " background: #e2effb; padding: 7px 9px; }"
          "QPushButton:hover { background: #cce4fa; }"
          "QPushButton:pressed { background: #bbd9f4; }"
          "#finish { color: white; background: #146fcd; }"
          "#finish:hover { background: #0d61b6; }"
          "#finish:pressed { background: #095199; }"
          "#finish:disabled { background: #adcae7; }"));
        status.setObjectName(QStringLiteral("status"));
        status.setText(ScrollCaptureSession::tr("Auto-scrolling"));
        status.setWordWrap(true);
        preview.setObjectName(QStringLiteral("preview"));
        preview.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 11, 10, 10);
        layout->setSpacing(8);
        for (auto* label : { &status, &preview, &detail }) {
            label->setAlignment(Qt::AlignCenter);
            layout->addWidget(label, label == &preview ? 1 : 0);
        }
        auto* buttons = new QHBoxLayout;
        finish.setObjectName(QStringLiteral("finish"));
        finish.setText(ScrollCaptureSession::tr("Finish"));
        finish.setEnabled(false);
        cancel.setText(ScrollCaptureSession::tr("Cancel"));
        for (auto* button : { &cancel, &finish }) {
            button->setCursor(Qt::PointingHandCursor);
            button->setFocusPolicy(Qt::NoFocus);
            buttons->addWidget(button, 1);
        }
        layout->addLayout(buttons);
        connect(&cancel, &QPushButton::clicked, owner, &Session::cancel);
    }

    bool present(QScreen* screen, const QRect& pixels)
    {
        setScreen(screen);
        const auto origin = screen->geometry().topLeft();
        const auto scale = screen->devicePixelRatio();
        const QRect area(origin + (pixels.topLeft() - origin) / scale,
                         pixels.size() / scale);
        const auto work = screen->availableGeometry().adjusted(8, 8, -8, -8);
        setFixedSize(qMax(186, minimumSizeHint().width()),
                     qMin(312, work.height()));
        if (width() > work.width() || height() < 160) {
            return false;
        }
        const int x = qBound(
          work.left(), area.right() + 1 - width(), work.right() + 1 - width());
        const int y =
          qBound(work.top(), area.top(), work.bottom() + 1 - height());
        move(work.right() + 1 - width(), work.top());
        for (auto position : { QPoint(area.right() + 11, y),
                               QPoint(area.left() - width() - 10, y),
                               QPoint(x, area.bottom() + 11),
                               QPoint(x, area.top() - height() - 10) }) {
            if (work.contains(QRect(position, size()))) {
                move(position);
                break;
            }
        }
        show();
        const auto window = reinterpret_cast<HWND>(winId());
        const auto bounds = windowRect(window);
        if (bounds.isEmpty() || bounds.contains(pixels.center())) {
            return false;
        }
        // Before Windows 10 2004 this affinity produces a black rectangle.
        // An opaque, frameless tool window also avoids layered-window errors.
        const QOperatingSystemVersion supported(
          QOperatingSystemVersion::Windows, 10, 0, 19041);
        if (!pixels.intersects(bounds) ||
            (QOperatingSystemVersion::current() >= supported &&
             SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE))) {
            return true;
        }
        // Full-screen capture on systems without capture exclusion.
        const auto screens = QGuiApplication::screens();
        for (auto* other : screens) {
            if (other == screen) {
                continue;
            }
            auto available = other->availableGeometry().adjusted(8, 8, -8, -8);
            if (available.size().boundedTo(size()) != size()) {
                continue;
            }
            setScreen(other);
            move(available.topLeft());
            const auto moved = windowRect(reinterpret_cast<HWND>(winId()));
            if (WindowsCapture::nativeBounds(other).contains(moved) &&
                !moved.intersects(pixels)) {
                return true;
            }
        }
        return false;
    }

    void refresh(const ScrollStitcher& stitcher, const QString& reason = {})
    {
        const auto dimensions = stitcher.size();
        if (reason.isEmpty()) {
            detail.setText(QStringLiteral("%1 × %2 px")
                             .arg(dimensions.width())
                             .arg(dimensions.height()));
        } else {
            status.setText(reason);
            detail.setWordWrap(true);
            detail.setText(
              ScrollCaptureSession::tr("Finish to keep the captured part."));
        }
        layout()->activate();
        const auto ratio = preview.devicePixelRatioF();
        const auto bounds =
          ((preview.size() - QSize(8, 8)) * ratio).expandedTo({ 1, 1 });
        // Keep the newest joins legible when fitting the entire page would
        // shrink it to a sliver. Only crop the thumbnail, never the capture.
        const int minWidth = qMin(bounds.width() / 2, dimensions.width());
        const int thumbHeight =
          dimensions.height() * minWidth / dimensions.width();
        auto image = stitcher.preview(
          { bounds.width(), qMax(bounds.height(), thumbHeight) });
        if (image.height() > bounds.height()) {
            image = image.copy(0,
                               image.height() - bounds.height(),
                               image.width(),
                               bounds.height());
        }
        image.setDevicePixelRatio(ratio);
        preview.setPixmap(QPixmap::fromImage(std::move(image)));
        finish.setEnabled(true);
    }

    QPushButton finish;
    QPushButton cancel;

private:
    void closeEvent(QCloseEvent*) override { owner->cancel(); }

    Session* owner;
    QLabel status;
    QLabel preview;
    QLabel detail;
};

struct Target
{
    QRect area;
    HWND child = nullptr;
    HWND root = nullptr;
    HWND foreground = nullptr;
    HWND panel = nullptr;
    DWORD process = 0;
    QRect bounds;
    bool visible = false;

    HWND hit() const
    {
        const auto point = area.center();
        return WindowFromPoint({ point.x(), point.y() });
    }

    bool lock()
    {
        child = hit();
        root = GetAncestor(child, GA_ROOT);
        foreground = GetForegroundWindow();
        bounds = windowRect(root);
        wchar_t name[128]{};
        GetClassNameW(root, name, 128);
        if (wcscmp(name, L"WorkerW") == 0 || wcscmp(name, L"Progman") == 0 ||
            wcscmp(name, L"Shell_TrayWnd") == 0 ||
            wcscmp(name, L"Shell_SecondaryTrayWnd") == 0) {
            return false;
        }
        const auto center = area.center();
        return child && root && root != GetDesktopWindow() &&
               root != GetShellWindow() && bounds.contains(area) &&
               GetWindowThreadProcessId(root, &process) &&
               process != GetCurrentProcessId() &&
               center.x() == short(center.x()) &&
               center.y() == short(center.y());
    }

    // A notification can cover only a corner and leave the hit point intact.
    static BOOL CALLBACK checkWindow(HWND window, LPARAM data)
    {
        auto& target = *reinterpret_cast<Target*>(data);
        if (window == target.root) {
            target.visible = true;
            return FALSE;
        }
        if (window == target.panel || !IsWindowVisible(window) ||
            IsIconic(window) || !windowRect(window).intersects(target.area)) {
            return TRUE;
        }
        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(
              window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
            cloaked) {
            return TRUE;
        }
        return FALSE;
    }

    bool unchanged()
    {
        DWORD id = 0;
        const auto active = GetForegroundWindow();
        if (!active || (active != foreground && active != root) ||
            hit() != child || GetAncestor(child, GA_ROOT) != root ||
            !GetWindowThreadProcessId(root, &id) || id != process ||
            !IsWindowVisible(root) || IsIconic(root) ||
            !IsWindowEnabled(child) || windowRect(root) != bounds) {
            return false;
        }
        foreground = active;
        visible = false;
        EnumWindows(checkWindow, reinterpret_cast<LPARAM>(this));
        return visible;
    }

    bool scroll(HWND recipient, int delta) const
    {
        // Some applications read physical modifiers instead of the message's
        // key flags, turning a wheel into zoom or horizontal scrolling.
        if (QGuiApplication::queryKeyboardModifiers() &
            (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier)) {
            return false;
        }
        const auto p = area.center();
        // Bound both the recipient and time spent in an unresponsive process.
        // DefWindowProc already bubbles an unhandled wheel up its parent chain.
        return SendMessageTimeoutW(recipient,
                                   WM_MOUSEWHEEL,
                                   MAKEWPARAM(0, -delta),
                                   MAKELPARAM(p.x(), p.y()),
                                   SMTO_ABORTIFHUNG | SMTO_BLOCK |
                                     SMTO_ERRORONEXIT,
                                   150,
                                   nullptr) != 0;
    }
};

// Sample a small grid twice. Ignore blinking carets and isolated hover
// effects, but wait out inertia, redraws and page transitions.
bool settled(const QImage& a, const QImage& b)
{
    if (a.isNull() || b.isNull()) {
        return false;
    }
    int changed = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* first = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* second = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            if (first[x] != second[x] && ++changed > 40) {
                return false;
            }
        }
    }
    return true;
}
}

struct ScrollCaptureSession::State
{
    explicit State(Session* session)
      : owner(session)
    {
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, owner, [this] { sample(); });
        connect(&escape, &QHotkey::activated, owner, &Session::cancel);
    }

    void start(const QRect& area)
    {
        if (ended || elapsed.isValid()) {
            return;
        }
        elapsed.start();
        if (area.width() < 80 || area.height() < 100) {
            return abort(
              tr("Select an area at least 80 × 100 pixels in size."));
        }
        QScreen* screen = nullptr;
        const auto screens = QGuiApplication::screens();
        for (auto* candidate : screens) {
            if (WindowsCapture::nativeBounds(candidate).contains(area)) {
                screen = candidate;
                break;
            }
        }
        target.area = area;
        if (!screen || !target.lock()) {
            return abort(tr("Select a scrollable window on one screen."));
        }
        connect(screen, &QScreen::geometryChanged, owner, &Session::cancel);
        connect(
          qGuiApp, &QGuiApplication::screenRemoved, owner, &Session::cancel);
        recipient = target.child;
        delta = area.height() < 280 * screen->devicePixelRatio()
                  ? WHEEL_DELTA / 2
                  : WHEEL_DELTA;
        panel = std::make_unique<ScrollPanel>(owner);
        connect(
          &panel->finish, &QPushButton::clicked, owner, [this] { finish(); });
        if (escape.setShortcut(QKeySequence(Qt::Key_Escape), true)) {
            panel->cancel.setText(panel->cancel.text() +
                                  QStringLiteral("  Esc"));
        }
        if (!panel->present(screen, area)) {
            return abort(
              tr("Leave room beside the selection for the preview."));
        }
        target.panel = reinterpret_cast<HWND>(panel->winId());
        // Let the compositor remove the original selection and toolbar.
        step.start();
        timer.start(150);
    }

    bool stop()
    {
        if (ended) {
            return false;
        }
        ended = true;
        timer.stop();
        escape.setRegistered(false);
        if (panel) {
            panel->hide();
        }
        return true;
    }

    void abort(const QString& reason)
    {
        if (stop()) {
            emit owner->canceled(reason);
        }
    }

    void finish()
    {
        if (!stop()) {
            return;
        }
        const auto image = stitcher.image();
        if (image.isNull()) {
            emit owner->canceled(tr("Could not create the long screenshot."));
        } else {
            emit owner->finished(image);
        }
    }

    bool advanced() const
    {
        return stitcher.size().height() > target.area.height();
    }

    void interrupt(const QString& reason)
    {
        if (!advanced()) {
            return abort(reason);
        }
        timer.stop();
        panel->refresh(stitcher, reason);
    }

    void adjustWheel(int added)
    {
        // Learn the application's line height from confirmed joins.
        // Send a single message for at most 1/3 of the viewport and
        // keep the initial half-notch on small selections.
        if (delta < WHEEL_DELTA) {
            return;
        }
        const int perNotch = (added * WHEEL_DELTA + delta - 1) / delta;
        if (lastNotch > 0) {
            const int count =
              target.area.height() / (3 * qMax(perNotch, lastNotch));
            delta =
              qMin(delta + WHEEL_DELTA, qBound(1, count, 3) * WHEEL_DELTA);
        }
        lastNotch = perNotch;
    }

    void sample()
    {
        if (elapsed.hasExpired(90000)) {
            return interrupt(tr("Capture limit reached."));
        }
        if (!target.unchanged()) {
            return interrupt(tr("The window changed or was covered."));
        }
        const auto frame = WindowsCapture::grab(target.area, {}).toImage();
        if (frame.size() != target.area.size()) {
            return interrupt(tr("Could not capture the selection."));
        }
        auto grid =
          frame.scaled(80, 100, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        const bool ready = settled(previous, grid);
        previous = std::move(grid);
        if (!ready) {
            if (step.hasExpired(2000)) {
                return interrupt(
                  tr("The page kept changing. Try a smaller area."));
            }
            return timer.start(80);
        }
        if (!target.unchanged()) {
            return interrupt(tr("The window changed or was covered."));
        }
        using Result = ScrollStitcher::Result;
        const int before = stitcher.size().height();
        switch (stitcher.append(frame)) {
            case Result::Added:
                if (before) {
                    adjustWheel(stitcher.size().height() - before);
                }
                stationary = 0;
                panel->refresh(stitcher);
                break;
            case Result::Unchanged:
                // Give a delayed scroll or lazy-loaded content a chance first.
                if (!step.hasExpired(450)) {
                    return timer.start(130);
                }
                delta = qMin(delta, WHEEL_DELTA);
                stationary += delta;
                if (stationary >= 2 * WHEEL_DELTA) {
                    if (advanced()) {
                        return finish();
                    }
                    if (recipient == target.root) {
                        return abort(tr(
                          "No scrolling detected. Select scrollable content."));
                    }
                    // Some embedded views consume the message silently. Try
                    // their own root only before any scrolling has succeeded.
                    recipient = target.root;
                    stationary = 0;
                }
                break;
            case Result::NoMatch:
                if (!step.hasExpired(900)) {
                    return timer.start(150);
                }
                return interrupt(tr("Could not align the next image."));
            case Result::Limit:
                return interrupt(tr("Capture limit reached."));
        }
        if (!target.unchanged()) {
            return interrupt(tr("The window changed or was covered."));
        }
        if (!target.scroll(recipient, delta)) {
            return interrupt(tr("Could not scroll this window."));
        }
        previous = {};
        step.restart();
        timer.start(140);
    }

    Session* owner;
    std::unique_ptr<ScrollPanel> panel;
    QHotkey escape;
    QTimer timer;
    QElapsedTimer elapsed;
    QElapsedTimer step;
    Target target;
    ScrollStitcher stitcher;
    QImage previous;
    HWND recipient = nullptr;
    int delta = WHEEL_DELTA;
    int lastNotch = 0;
    int stationary = 0;
    bool ended = false;
};

ScrollCaptureSession::ScrollCaptureSession(QObject* parent)
  : QObject(parent)
  , m_state(std::make_unique<State>(this))
{}

ScrollCaptureSession::~ScrollCaptureSession() = default;

void ScrollCaptureSession::start(const QRect& nativeRect)
{
    m_state->start(nativeRect);
}

void ScrollCaptureSession::cancel()
{
    m_state->abort({});
}
