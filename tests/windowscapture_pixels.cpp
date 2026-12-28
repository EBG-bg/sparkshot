// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "utils/windowscapture.h"

#include <QGuiApplication>
#include <QScopeGuard>
#include <qt_windows.h>

// Use a memory DC as the source, including negative monitor positions.
// No desktop pixels or interactive windows are needed.
static QPixmap sample(const QRect& desktop, const QRegion& gaps)
{
    const auto source = CreateCompatibleDC(nullptr);
    if (!source) {
        qFatal("Could not create memory DC");
    }
    const auto release = qScopeGuard([source] { DeleteDC(source); });
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = desktop.width();
    info.bmiHeader.biHeight = -desktop.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* data = nullptr;
    const auto bitmap =
      CreateDIBSection(source, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    if (!bitmap || !data) {
        qFatal("Could not create source pixels");
    }
    const auto freeBitmap = qScopeGuard([bitmap] { DeleteObject(bitmap); });
    const auto old = SelectObject(source, bitmap);
    const auto restore = qScopeGuard([&] { SelectObject(source, old); });
    if (!old || !SetWindowOrgEx(source, desktop.x(), desktop.y(), nullptr)) {
        qFatal("Could not set up memory DC");
    }
    auto* pixels = static_cast<QRgb*>(data);
    for (int i = 0; i < desktop.width() * desktop.height(); ++i) {
        // Include real black, and deliberately vary the unused alpha byte.
        pixels[i] = i % 17 == 0 ? 0u : i * 0x1234567u;
    }
    return WindowsCapture::copyPixels(source, desktop, gaps);
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    const QRect desktop(-181, -29, 417, 196);
    const QRegion corners =
      QRegion(desktop) - QRect(-181, 0, 181, 167) - QRect(0, -29, 236, 150);
    for (const auto& gaps : { QRegion(), corners }) {
        const auto image = sample(desktop, gaps).toImage();
        if (image.size() != desktop.size() ||
            image.hasAlphaChannel() != !gaps.isEmpty()) {
            qFatal("Unexpected frame size or alpha channel");
        }
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const auto point = desktop.topLeft() + QPoint(x, y);
                const int i = y * image.width() + x;
                const QRgb rgb = i % 17 == 0 ? 0u : i * 0x1234567u;
                const QRgb expected =
                  gaps.contains(point) ? 0u : rgb | 0xff000000u;
                if (image.pixel(x, y) != expected) {
                    qFatal("Pixel mismatch at %d, %d", x, y);
                }
            }
        }
    }
    const auto process = GetCurrentProcess();
    const auto handles = GetGuiResources(process, GR_GDIOBJECTS);
    for (int i = 0; i < 100; ++i) {
        if (sample(desktop, corners).isNull()) {
            qFatal("Repeated capture failed");
        }
    }
    if (GetGuiResources(process, GR_GDIOBJECTS) > handles) {
        qFatal("GDI object leak");
    }
}
