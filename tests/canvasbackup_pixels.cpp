// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "widgets/capture/canvasbackup.h"

#include <QGuiApplication>
#include <QPainter>
#include <QScreen>

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    const auto scale = app.primaryScreen()->devicePixelRatio();
    const QRect surface(0, 0, 641, 397);
    QImage original(surface.size() * scale,
                    QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < original.height(); ++y) {
        for (int x = 0; x < original.width(); ++x) {
            original.setPixel(x, y, x < 36 && y < 10 ? 0 : qRgb(x, y, x + y));
        }
    }
    original.setDevicePixelRatio(scale);
    for (bool shared : { false, true }) {
        auto canvas =
          QPixmap::fromImage(original.copy(), Qt::NoFormatConversion);
        const auto magnifier = shared ? canvas : QPixmap();
        CanvasBackup backup;
        const auto paint = [&](const QRect& area) {
            const auto start = area.topLeft() * scale;
            const auto end = (area.bottomRight() + QPoint(1, 1)) * scale;
            backup.save(canvas, QRect(start, end - QPoint(1, 1)));
            if (!shared && !canvas.isDetached()) {
                qFatal("Kept a full-canvas reference for a local edit");
            }
            QPainter painter(&canvas);
            painter.fillRect(area, Qt::red);
        };
        const QRect first(0, 0, 208, 154);
        const QRect overlap(121, 86, 206, 116);
        const QRect corner(603, 354, 38, 43);
        paint(first);
        paint(overlap);
        paint(corner);
        if (shared && magnifier.toImage() != original) {
            qFatal("Modified the magnifier's frozen image");
        }
        backup.restore(canvas, first.united(overlap));
        auto expected = original.copy();
        {
            QPainter painter(&expected);
            painter.fillRect(corner, Qt::red);
        }
        if (canvas.toImage() != expected) {
            qFatal("Local restore changed unrelated pixels");
        }
        backup.restore(canvas, corner);
        if (canvas.toImage() != original) {
            qFatal("Restore missed an edge or a tile boundary");
        }
        // A stroke across the desktop must not replace earlier backups.
        paint(first);
        paint(surface);
        backup.restore(canvas, surface);
        if (canvas.toImage() != original) {
            qFatal("Full-canvas edit replaced an earlier original tile");
        }
    }
    {
        auto canvas =
          QPixmap::fromImage(original.copy(), Qt::NoFormatConversion);
        CanvasBackup backup;
        backup.save(canvas, QRect(-20, -20, 4, 4));
        if (!backup.empty()) {
            qFatal("Off-canvas stroke allocated an undo buffer");
        }
        backup.save(canvas, canvas.rect());
        {
            // Draw as the annotation tools do. QPixmap::fill on a shared
            // pixmap may replace it with an opaque RGB buffer.
            QPainter painter(&canvas);
            painter.fillRect(surface, Qt::black);
        }
        const QRegion edges = QRegion(surface) - QRect(8, 15, 605, 365);
        backup.restore(canvas, edges);
        QImage expected = original.copy();
        {
            QPainter painter(&expected);
            painter.fillRect(QRect(8, 15, 605, 365), Qt::black);
        }
        if (canvas.toImage() != expected) {
            qFatal("Partial restore from a full frame changed its interior");
        }
    }
}
