// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "windowregions.h"

#include <QScreen>
#include <dwmapi.h>
#include <qt_windows.h>

namespace {
struct Snapshot
{
    QPoint physicalOrigin;
    QSize logicalSize;
    qreal scale;
    QList<QRect> windows;
};

BOOL CALLBACK collectWindow(HWND window, LPARAM data)
{
    if (!IsWindowVisible(window) || IsIconic(window) ||
        window == GetShellWindow()) {
        return TRUE;
    }
    const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_EX_TRANSPARENT) && (style & WS_EX_LAYERED)) {
        return TRUE;
    }
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(
          window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
        cloaked) {
        return TRUE;
    }
    wchar_t name[128] = {};
    GetClassNameW(window, name, 128);
    if (wcscmp(name, L"Progman") == 0 || wcscmp(name, L"WorkerW") == 0) {
        return TRUE;
    }
    // DWM excludes the invisible resize border. Menus may only have a
    // Win32 rectangle, so keep those even when DWM has no frame for them.
    RECT frame{};
    if (FAILED(DwmGetWindowAttribute(
          window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) &&
        !GetWindowRect(window, &frame)) {
        return TRUE;
    }
    auto& shot = *reinterpret_cast<Snapshot*>(data);
    // HWND and monitor rectangles use physical desktop pixels. QScreen uses
    // logical pixels, particularly on mixed-DPI monitors. Subtract the
    // physical monitor origin first, then convert the local offset.
    const int left =
      qRound((frame.left - shot.physicalOrigin.x()) / shot.scale);
    const int top = qRound((frame.top - shot.physicalOrigin.y()) / shot.scale);
    const int right =
      qRound((frame.right - shot.physicalOrigin.x()) / shot.scale);
    const int bottom =
      qRound((frame.bottom - shot.physicalOrigin.y()) / shot.scale);
    const QRect local = QRect(left, top, right - left, bottom - top)
                          .intersected(QRect(QPoint(), shot.logicalSize));
    if (local.width() >= 4 && local.height() >= 4) {
        shot.windows.append(local);
    }
    return TRUE;
}
}

QList<QRect> WindowRegions::snapshot(const QScreen& screen)
{
    POINT cursor{};
    if (!GetPhysicalCursorPos(&cursor)) {
        return {};
    }
    const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{ sizeof(MONITORINFO) };
    if (!GetMonitorInfoW(monitor, &info)) {
        return {};
    }
    Snapshot shot{ QPoint(info.rcMonitor.left, info.rcMonitor.top),
                   screen.geometry().size(),
                   screen.devicePixelRatio(),
                   {} };
    EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&shot));
    // Clicking the desktop selects the whole display.
    shot.windows.append(QRect(QPoint(), shot.logicalSize));
    return shot.windows;
}
