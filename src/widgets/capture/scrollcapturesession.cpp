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
#include <functional>
#include <hidusage.h>
#include <qt_windows.h>
#include <utility>

namespace {
using Session = ScrollCaptureSession;

constexpr int fullStepHeight = 280;

enum class Mode
{
    Automatic,
    Manual,
    Recovering
};

QRect windowRect(HWND window)
{
    RECT r{};
    if (!GetWindowRect(window, &r)) {
        return {};
    }
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

// Raw input registrations are process-wide. Never replace another mouse
// receiver (including a whole usage page), or remove a later replacement.
bool mouseReceiverIs(HWND window)
{
    UINT count = 0;
    constexpr UINT bytes = sizeof(RAWINPUTDEVICE);
    if (GetRegisteredRawInputDevices(nullptr, &count, bytes) == UINT(-1)) {
        return false;
    }
    const UINT expected = count;
    QList<RAWINPUTDEVICE> devices(expected);
    if (expected && GetRegisteredRawInputDevices(
                      devices.data(), &count, bytes) != expected) {
        return false;
    }
    for (const auto& device : std::as_const(devices)) {
        if (device.usUsagePage == HID_USAGE_PAGE_GENERIC &&
            (device.usUsage == HID_USAGE_GENERIC_MOUSE ||
             device.usUsage == 0)) {
            return window && device.hwndTarget == window;
        }
    }
    return !window;
}

// The panel doesn't take focus. The user's real wheel continues to go to
// the application under the pointer, including while switching modes.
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
        mode.setObjectName(QStringLiteral("scrollMode"));
        mode.setCursor(Qt::PointingHandCursor);
        mode.setFocusPolicy(Qt::NoFocus);
        mode.setStyleSheet(QStringLiteral(
          "QPushButton { color: #125ea9; border: 1px solid #c2daf2;"
          " background: white; padding: 5px; }"
          "QPushButton:hover { background: #e2effb; }"
          "QPushButton:disabled { color: #72859a; background: #f0f4f8; }"));
        layout->addWidget(&mode);
        setMode(Mode::Automatic, 1);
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

    ~ScrollPanel() override { watchWheel(false); }

    void watchWheel(bool enable)
    {
        if (enable == bool(receiver)) {
            return;
        }
        if (enable && mouseReceiverIs(nullptr)) {
            auto window = reinterpret_cast<HWND>(winId());
            RAWINPUTDEVICE mouse{ HID_USAGE_PAGE_GENERIC,
                                  HID_USAGE_GENERIC_MOUSE,
                                  RIDEV_INPUTSINK,
                                  window };
            if (RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) {
                receiver = window;
            }
        } else if (!enable) {
            if (mouseReceiverIs(receiver)) {
                RAWINPUTDEVICE remove{ HID_USAGE_PAGE_GENERIC,
                                       HID_USAGE_GENERIC_MOUSE,
                                       RIDEV_REMOVE,
                                       nullptr };
                RegisterRawInputDevices(&remove, 1, sizeof(remove));
            }
            receiver = nullptr;
        }
    }

    void setMode(Mode current, int direction, QString message = {})
    {
        const bool automatic = current == Mode::Automatic;
        mode.setEnabled(current != Mode::Recovering);
        if (automatic) {
            mode.setText(ScrollCaptureSession::tr("Scroll manually"));
            if (message.isEmpty()) {
                message = direction < 0
                            ? ScrollCaptureSession::tr("Auto-scrolling up")
                            : ScrollCaptureSession::tr("Auto-scrolling down");
            }
        } else {
            mode.setText(direction < 0
                           ? ScrollCaptureSession::tr("Auto-scroll up")
                           : ScrollCaptureSession::tr("Auto-scroll down"));
            if (message.isEmpty()) {
                message = current == Mode::Recovering
                            ? ScrollCaptureSession::tr(
                                "Scroll back a little to reconnect")
                            : ScrollCaptureSession::tr("Scroll up or down");
            }
        }
        status.setText(message);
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
                     qMin(348, work.height()));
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
            mode.hide();
            status.setText(reason);
            detail.setWordWrap(true);
            detail.setText(
              ScrollCaptureSession::tr("Finish to keep the captured part."));
        }
        layout()->activate();
        const auto ratio = preview.devicePixelRatioF();
        const auto bounds =
          ((preview.size() - QSize(8, 8)) * ratio).expandedTo({ 1, 1 });
        auto image = stitcher.viewportPreview(bounds);
        image.setDevicePixelRatio(ratio);
        preview.setPixmap(QPixmap::fromImage(std::move(image)));
        finish.setEnabled(true);
    }

    QPushButton finish;
    QPushButton cancel;
    QPushButton mode;
    std::function<void()> wheel;

private:
    bool nativeEvent(const QByteArray&, void* message, qintptr*) override
    {
        const auto* event = static_cast<MSG*>(message);
        if (receiver && event->message == WM_INPUT) {
            RAWINPUT input{};
            UINT bytes = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(event->lParam),
                                RID_INPUT,
                                &input,
                                &bytes,
                                sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                input.header.dwType == RIM_TYPEMOUSE &&
                (input.data.mouse.usButtonFlags & RI_MOUSE_WHEEL)) {
                wheel();
            }
        }
        return false;
    }

    void closeEvent(QCloseEvent*) override { owner->cancel(); }

    Session* owner;
    HWND receiver = nullptr;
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
    bool popup = false;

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

    bool pointerInside(POINT& point) const
    {
        return GetCursorPos(&point) && area.contains(point.x, point.y) &&
               GetAncestor(WindowFromPoint(point), GA_ROOT) == root;
    }

    bool ownedPopup(HWND window) const
    {
        DWORD id = 0;
        return window && GetWindow(window, GW_OWNER) == root &&
               GetWindowThreadProcessId(window, &id) && id == process;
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
        if (target.ownedPopup(window)) {
            target.popup = true;
            return TRUE;
        }
        return FALSE;
    }

    bool check()
    {
        DWORD id = 0;
        const auto active = GetForegroundWindow();
        if (!active || !GetWindowThreadProcessId(root, &id) || id != process ||
            !IsWindowVisible(root) || IsIconic(root) ||
            windowRect(root) != bounds) {
            return false;
        }
        popup = ownedPopup(active);
        if (!popup) {
            if (active != foreground && active != root) {
                return false;
            }
            foreground = active;
        }
        // A chat list may recycle its child windows as messages move. Lock
        // the top-level window and process, not a particular message bubble.
        const HWND current = hit();
        const HWND top = GetAncestor(current, GA_ROOT);
        if (top == root) {
            child = current;
        } else if (ownedPopup(top)) {
            popup = true;
        } else {
            return false;
        }
        visible = false;
        EnumWindows(checkWindow, reinterpret_cast<LPARAM>(this));
        return visible;
    }

    bool scroll(HWND recipient, int delta) const
    {
        // Some applications read physical modifiers instead of the message's
        // key flags, turning a wheel into zoom or horizontal scrolling.
        if (!IsWindowEnabled(recipient) ||
            (QGuiApplication::queryKeyboardModifiers() &
             (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier))) {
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
                                   90,
                                   nullptr) != 0;
    }
};

}

struct ScrollCaptureSession::State
{
    explicit State(Session* session)
      : owner(session)
    {
        timer.setSingleShot(true);
        timer.setTimerType(Qt::PreciseTimer);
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
        baseDelta = area.height() < fullStepHeight * screen->devicePixelRatio()
                      ? WHEEL_DELTA / 2
                      : WHEEL_DELTA;
        delta = baseDelta;
        panel = std::make_unique<ScrollPanel>(owner);
        connect(&panel->finish, &QPushButton::clicked, owner, [this] {
            finish(true);
        });
        connect(&panel->mode, &QPushButton::clicked, owner, [this] {
            if (mode == Mode::Automatic) {
                manual();
            } else if (mode == Mode::Manual) {
                mode = Mode::Automatic;
                autoStart = elapsed.elapsed();
                sent = -1;
                lastInput = 0;
                restoredUntil = touchUntil = 0;
                moved = useRoot = false;
                travel = lastNotch = stationary = response = 0;
                stableSingles = 0;
                delta = baseDelta;
                panel->setMode(mode, direction);
            }
            idleUntil = 0;
            if (!stitcher.size().isEmpty()) {
                timer.start(0);
            }
        });
        panel->wheel = [this] {
            POINT position{};
            if (target.pointerInside(position)) {
                if (mode == Mode::Automatic) {
                    manual();
                }
                touchUntil = elapsed.elapsed() + 250;
                idleUntil = 0;
                if (timer.remainingTime() > 8) {
                    timer.start(8);
                }
            }
        };
        if (escape.setShortcut(QKeySequence(Qt::Key_Escape), true)) {
            panel->cancel.setText(panel->cancel.text() +
                                  QStringLiteral("  Esc"));
        }
        if (!panel->present(screen, area)) {
            return abort(
              tr("Leave room beside the selection for the preview."));
        }
        target.panel = reinterpret_cast<HWND>(panel->winId());
        panel->watchWheel(true);
        // Allow the compositor to remove the selection and editor once.
        timer.start(45);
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
            panel->watchWheel(false);
            panel->hide();
        }
        return true;
    }

    void abort(const QString& reason)
    {
        if (stop()) {
            rejected = {};
            emit owner->canceled(reason);
        }
    }

    void finish(bool requested = false)
    {
        if (!stop()) {
            return;
        }
        // Either kind of scroll may have moved the view since the last
        // timer tick. Only a matched final frame changes the result.
        if (requested && !interrupted && target.check() && !target.popup) {
            const auto frame = WindowsCapture::grab(target.area, {}).toImage();
            if (frame.size() == target.area.size() && target.check() &&
                !target.popup && frame != rejected) {
                stitcher.append(frame);
            }
        }
        rejected = {};
        const auto image = stitcher.image();
        if (image.isNull()) {
            emit owner->canceled(tr("Could not create the long screenshot."));
        } else {
            emit owner->finished(image);
        }
    }

    void interrupt(const QString& reason)
    {
        if (stitcher.size().height() <= target.area.height()) {
            return abort(reason);
        }
        interrupted = true;
        timer.stop();
        rejected = {};
        panel->watchWheel(false);
        panel->refresh(stitcher, reason);
    }

    bool ready()
    {
        if (!target.check()) {
            interrupt(tr("The window changed or was covered."));
            return false;
        }
        // Do not sample an owned tooltip or a transient chat menu. Unlike a
        // foreign window, it can clear without invalidating our target.
        if (target.popup != waiting) {
            waiting = target.popup;
            panel->setMode(mode,
                           direction,
                           waiting ? tr("Move away from the popup to continue")
                                   : QString());
        }
        if (waiting) {
            timer.start(100);
        }
        return !waiting;
    }

    void manual(const QString& message = {})
    {
        mode = Mode::Manual;
        panel->setMode(mode, direction, message);
    }

    // Precision touchpads need not produce raw mouse wheels. A stationary
    // pointer inside the target and a new input timestamp are only a hint:
    // require matching movement before switching. Never poll key presses.
    void checkGesture(qint64 now)
    {
        POINT point{};
        LASTINPUTINFO info{ sizeof(LASTINPUTINFO) };
        if (!target.pointerInside(point) || !GetLastInputInfo(&info)) {
            lastInput = 0;
            return;
        }
        const QPoint cursor(point.x, point.y);
        if (info.dwTime != lastInput &&
            (mode != Mode::Automatic ||
             (lastInput && (cursor - lastPointer).manhattanLength() <= 2))) {
            touchUntil = now + 150;
        }
        lastInput = info.dwTime;
        lastPointer = cursor;
    }

    void slowDown()
    {
        // Only retry two notches if this window handled them predictably
        // before the gap. A second failure leaves the session at one.
        maxNotches = maxNotches == 3 && pairMatched ? 2 : 1;
        stableSingles = 0;
    }

    void adjustWheel()
    {
        // Estimate displacement per notch over the whole animation, not
        // individual samples. Keep two recent estimates and leave overlap.
        if (baseDelta < WHEEL_DELTA) {
            // Scaling can make a tall physical selection look short. Trust
            // full notches only after three timely, separate half responses.
            const int h = target.area.height();
            if (delta == WHEEL_DELTA) {
                if (travel > 3 * lastNotch || 3 * travel >= h) {
                    halfOnly = true;
                    delta = baseDelta;
                }
            } else if (!halfOnly) {
                if (h < fullStepHeight || response > 80 ||
                    travel != lastShift || travel * 12 > h ||
                    (lastNotch &&
                     qAbs(travel - lastNotch) > qMax(2, lastNotch / 6))) {
                    halfOnly = true;
                } else if (++stableSingles == 3) {
                    delta = WHEEL_DELTA;
                }
                lastNotch = travel;
            }
            return;
        }
        if (delta > WHEEL_DELTA && travel >= target.area.height() / 2) {
            slowDown();
        }
        const int perNotch = (travel * WHEEL_DELTA + delta - 1) / delta;
        const auto consistent = [&](int reference) {
            return reference &&
                   7 * qMax(perNotch, reference) <= target.area.height() &&
                   qAbs(perNotch - reference) <= qMax(2, reference / 6);
        };
        if (maxNotches == 3) {
            if (delta == WHEEL_DELTA) {
                singleStep = perNotch;
                pairMatched = false;
            } else if (delta == 2 * WHEEL_DELTA) {
                pairMatched = consistent(singleStep);
            }
        } else if (maxNotches == 2) {
            if (!consistent(singleStep) ||
                (stableSingles && !consistent(lastNotch))) {
                stableSingles = 0;
            } else if (delta == WHEEL_DELTA) {
                ++stableSingles;
            }
        }
        if (lastNotch > 0) {
            const int count =
              target.area.height() / (3 * qMax(perNotch, lastNotch));
            const int limit =
              maxNotches == 2 && stableSingles < 4 ? 1 : maxNotches;
            delta =
              qMin(delta + WHEEL_DELTA, qBound(1, count, limit) * WHEEL_DELTA);
        }
        lastNotch = perNotch;
    }

    int responseWindow() const
    {
        // A half-notch may need its other half before anything happens.
        if (delta < WHEEL_DELTA) {
            return !stationary ? 140 : (moved ? 610 : 365);
        }
        if (!moved) {
            return !useRoot && target.child == target.root ? 460 : 365;
        }
        // Loading older messages can extend the page without repainting the
        // viewport. On responsive pages, save the final probe for that case.
        // Slow renderers need a full response window after both attempts.
        if (response <= 120) {
            return !stationary ? 710 : qMax(80, response + 50);
        }
        return qBound(365, response + 20, 520);
    }

    void drive(qint64 now)
    {
        if (now - autoStart >= 90000) {
            return manual(tr("Try scrolling manually"));
        }
        if (now < touchUntil || (sent < 0 && lastMove && now - lastMove < 60)) {
            return later(now, 26);
        }
        if (sent >= 0 && travel) {
            // Keep sampling while a smooth scroll is in flight. Throttle
            // new wheel messages independently from the capture cadence.
            if (now - sent < 48 ||
                (now - lastMove < 21 &&
                 (now - sent < 165 ||
                  lastShift > qMax(3, target.area.height() / 100)))) {
                return later(now, 26);
            }
            adjustWheel();
        } else if (sent >= 0) {
            const int remaining = responseWindow() - int(now - sent);
            if (remaining > 0) {
                return later(now, qMin(remaining, now - sent < 60 ? 26 : 74));
            }
            delta = qMin(delta, WHEEL_DELTA);
            ++stationary;
            if (moved && stationary >= 2) {
                return finish();
            }
            if (!moved && stationary * delta >= WHEEL_DELTA) {
                if (useRoot || target.child == target.root) {
                    // Chat may open at its newest message. Offer the other
                    // direction, but only the button can start it.
                    if (direction > 0 &&
                        stitcher.size().height() == target.area.height()) {
                        direction = -1;
                        return manual(
                          tr("Scroll manually or try scrolling up"));
                    }
                    return manual(tr("Try scrolling manually"));
                }
                useRoot = true;
                stationary = 0;
            }
        }
        if (!ready()) {
            return;
        }
        // Input can arrive during an expensive join. Give it priority over
        // issuing a new wheel before Qt delivers the raw input message.
        checkGesture(elapsed.elapsed());
        if (mode != Mode::Automatic || elapsed.elapsed() < touchUntil) {
            return later(now, 26);
        }
        if (!target.scroll(useRoot ? target.root : target.child,
                           direction * delta)) {
            return manual(tr("Try scrolling manually"));
        }
        sent = elapsed.elapsed();
        travel = 0;
        timer.start(26);
    }

    void later(qint64 started, int period)
    {
        // Processing time counts towards the next sample. There is never
        // a backlog of frames or wheel events on a slower machine.
        if (period > 75) {
            idleUntil = started + period;
            period = 30;
        }
        timer.start(qMax(6, period - int(elapsed.elapsed() - started)));
    }

    void followUser(qint64 now, qint64 since)
    {
        const qint64 idle = now - since;
        later(now, idle > 1700 ? 320 : idle > 650 ? 100 : 28);
    }

    void sample()
    {
        const qint64 now = elapsed.elapsed();
        if (ended || interrupted) {
            return;
        }
        checkGesture(now);
        // During a reading pause check for new gestures more often than
        // taking screenshots. The first wheel wakes the sampler directly.
        if (now < idleUntil && now >= touchUntil) {
            timer.start(qMin(30, int(idleUntil - now)));
            return;
        }
        idleUntil = 0;
        if (!ready()) {
            return;
        }
        const auto frame = WindowsCapture::grab(target.area, {}).toImage();
        if (frame.size() != target.area.size()) {
            return interrupt(tr("Could not capture the selection."));
        }
        if (!ready()) {
            return;
        }

        using Result = ScrollStitcher::Result;
        const int before = stitcher.size().height();
        const int top = stitcher.position();
        // NoMatch leaves the tracked viewport untouched. Only skip a search
        // while both it and the rejected pixels are exactly the same.
        const bool repeated = lost >= 0 && frame == rejected;
        const auto result = repeated ? Result::NoMatch : stitcher.append(frame);
        if (result == Result::Limit) {
            return interrupt(tr("Capture limit reached."));
        }
        if (result == Result::NoMatch) {
            if (!repeated) {
                rejected = frame;
            }
            // Never advance on a broken join. Ignore momentary redraws,
            // then keep comparing against the last confirmed viewport.
            if (lost < 0) {
                lost = now;
                stableSingles = 0;
            }
            if (now - lost >= 160 && mode != Mode::Recovering) {
                if (mode == Mode::Automatic &&
                    (delta > WHEEL_DELTA || maxNotches == 2)) {
                    slowDown();
                }
                if (baseDelta < WHEEL_DELTA) {
                    halfOnly = true;
                }
                mode = Mode::Recovering;
                panel->setMode(mode, direction);
                if (dirty) {
                    panel->refresh(stitcher);
                    dirty = false;
                }
            }
            return followUser(now, lost);
        }
        if (lost >= 0) {
            rejected = {};
            lost = -1;
        }
        const bool recovered = mode == Mode::Recovering;
        if (recovered) {
            manual(tr("Reconnected. Keep scrolling."));
            restoredUntil = now + 950;
        }

        if (before && (result == Result::Added || result == Result::Reversed)) {
            const int growth = stitcher.size().height() - before;
            const int displacement = stitcher.position() - top -
                                     (stitcher.position() == 0 ? growth : 0);
            const int sign = displacement < 0 ? -1 : 1;
            if (mode == Mode::Automatic &&
                (sign != direction || now < touchUntil)) {
                manual();
            }
            direction = sign;
            lastMove = now;
            moved = true;
            lastShift = qAbs(displacement);
            if (mode == Mode::Automatic) {
                if (stationary && baseDelta < WHEEL_DELTA) {
                    halfOnly = true;
                }
                if (!travel && sent >= 0) {
                    // An occasional slow page load should not set the pace
                    // for the rest of the document.
                    response = qMax(response / 2, int(now - sent));
                }
                travel += lastShift;
            }
            stationary = 0;
            if (mode == Mode::Manual) {
                panel->setMode(mode,
                               direction,
                               now < restoredUntil
                                 ? tr("Reconnected. Keep scrolling.")
                                 : QString());
            }
        }
        if (restoredUntil && now >= restoredUntil) {
            restoredUntil = 0;
            panel->setMode(mode, direction);
        }

        dirty |= result != Result::Unchanged;
        if (dirty && now >= nextPreview) {
            panel->refresh(stitcher);
            nextPreview = now + 85;
            dirty = false;
        }

        if (mode == Mode::Automatic) {
            drive(now);
        }
        if (mode == Mode::Manual && !interrupted && !ended) {
            followUser(now, lastMove);
        }
    }

    Session* owner;
    std::unique_ptr<ScrollPanel> panel;
    QHotkey escape;
    QTimer timer;
    QElapsedTimer elapsed;
    Target target;
    ScrollStitcher stitcher;
    QImage rejected;
    Mode mode = Mode::Automatic;
    int direction = 1;
    int baseDelta = WHEEL_DELTA;
    int delta = WHEEL_DELTA;
    int lastNotch = 0;
    int maxNotches = 3;
    int singleStep = 0;
    int stableSingles = 0;
    bool pairMatched = false;
    bool halfOnly = false;
    int lastShift = 0;
    int stationary = 0;
    int response = 0;
    int travel = 0;
    qint64 autoStart = 0;
    qint64 sent = -1;
    qint64 lastMove = 0;
    qint64 lost = -1;
    qint64 restoredUntil = 0;
    qint64 touchUntil = 0;
    qint64 idleUntil = 0;
    qint64 nextPreview = 0;
    DWORD lastInput = 0;
    QPoint lastPointer;
    bool dirty = false;
    bool useRoot = false;
    bool moved = false;
    bool waiting = false;
    bool interrupted = false;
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
