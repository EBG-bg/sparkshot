// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "windowregions.h"

#include <dwmapi.h>
#include <qt_windows.h>

namespace {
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
    auto& frames = *reinterpret_cast<QList<QRect>*>(data);
    frames.append(QRect(frame.left,
                        frame.top,
                        frame.right - frame.left,
                        frame.bottom - frame.top));
    return TRUE;
}

void appendRegion(QList<QRect>& regions, const QRect& area)
{
    if (area.width() >= 4 && area.height() >= 4) {
        regions.append(area);
    }
}
}

QList<QRect> WindowRegions::snapshotDesktop(const QList<QRect>& nativeScreens,
                                            bool spanScreens)
{
    QList<QRect> frames;
    EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&frames));
    QList<QRect> regions;
    for (const QRect& window : frames) {
        QRect span;
        for (const QRect& screen : nativeScreens) {
            const QRect visible = window.intersected(screen);
            if (spanScreens) {
                span = span.united(visible);
            } else {
                appendRegion(regions, visible);
            }
        }
        if (spanScreens) {
            appendRegion(regions, span);
        }
    }
    regions.append(nativeScreens);
    return regions;
}
