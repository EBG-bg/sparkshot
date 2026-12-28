// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "windowscapture.h"

#include <QGuiApplication>
#include <QPainter>
#include <QScopeGuard>
#include <QScreen>
#include <qt_windows.h>
#include <utility>

QRect WindowsCapture::nativeBounds(QScreen* screen)
{
    // Scaling a rounded logical size back to pixels can be off by one.
    if (!screen || QGuiApplication::platformName() != "windows") {
        return {};
    }
    const QPoint origin = screen->geometry().topLeft();
    const auto monitor =
      MonitorFromPoint({ origin.x(), origin.y() }, MONITOR_DEFAULTTONULL);
    MONITORINFO info{ sizeof(MONITORINFO) };
    if (!monitor || !GetMonitorInfoW(monitor, &info)) {
        return {};
    }
    const auto& r = info.rcMonitor;
    if (r.left != origin.x() || r.top != origin.y()) {
        return {};
    }
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

QPixmap WindowsCapture::grab(const QRect& desktop, const QRegion& gaps)
{
    const auto dc = GetDC(nullptr);
    if (!dc) {
        return {};
    }
    const auto release = qScopeGuard([dc] { ReleaseDC(nullptr, dc); });
    return copyPixels(dc, desktop, gaps);
}

QPixmap WindowsCapture::copyPixels(HDC source,
                                   const QRect& rect,
                                   const QRegion& gaps)
{
    if (!source || rect.isEmpty()) {
        return {};
    }
    // Give Qt the top-down bitmap used by BitBlt. The image owns its
    // storage until the last pixmap or clipboard reference is gone.
    BITMAPINFO info{};
    auto& header = info.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = rect.width();
    header.biHeight = -rect.height();
    header.biPlanes = 1;
    header.biBitCount = 32;
    void* pixels = nullptr;
    const auto bitmap =
      CreateDIBSection(source, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap) {
        return {};
    }
    auto releaseBitmap = qScopeGuard([bitmap] { DeleteObject(bitmap); });
    QImage image(
      static_cast<uchar*>(pixels),
      rect.width(),
      rect.height(),
      gaps.isEmpty() ? QImage::Format_RGB32
                     : QImage::Format_ARGB32_Premultiplied,
      [](void* handle) { DeleteObject(static_cast<HBITMAP>(handle)); },
      bitmap);
    if (image.isNull()) {
        return {};
    }
    releaseBitmap.dismiss();

    {
        const auto target = CreateCompatibleDC(source);
        if (!target) {
            return {};
        }
        const auto releaseDC = qScopeGuard([target] { DeleteDC(target); });
        const auto old = SelectObject(target, bitmap);
        if (!old) {
            return {};
        }
        const auto restore =
          qScopeGuard([target, old] { SelectObject(target, old); });
        if (!BitBlt(target,
                    0,
                    0,
                    rect.width(),
                    rect.height(),
                    source,
                    rect.x(),
                    rect.y(),
                    SRCCOPY | CAPTUREBLT) ||
            !GdiFlush()) {
            return {};
        }
    }
    // GDI leaves the high byte unspecified, even on real black pixels.
    auto* rgb = static_cast<QRgb*>(pixels);
    const qsizetype count = qsizetype(rect.width()) * rect.height();
    for (qsizetype i = 0; i < count; ++i) {
        rgb[i] |= 0xff000000u;
    }
    if (!gaps.isEmpty()) {
        QPainter painter(&image);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        for (const auto& gap : gaps) {
            painter.fillRect(gap.translated(-rect.topLeft()), Qt::transparent);
        }
    }
    return QPixmap::fromImage(std::move(image), Qt::NoFormatConversion);
}
