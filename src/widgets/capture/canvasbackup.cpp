// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "canvasbackup.h"
#include <QPainter>
#include <utility>

namespace {
constexpr int tileSize = 128;
}

void CanvasBackup::save(const QPixmap& canvas, const QRect& pixels)
{
    const QRect bounds = pixels.intersected(canvas.rect());
    if (!m_original.isNull() || bounds.isEmpty()) {
        return;
    }
    if (m_tiles.isEmpty() &&
        (!canvas.isDetached() || bounds == canvas.rect())) {
        // Reuse Qt's own copy on first write for full-canvas edits or
        // when the magnifier already holds the unmodified image.
        m_original = canvas;
        return;
    }

    const int left = bounds.x() / tileSize * tileSize;
    const int top = bounds.y() / tileSize * tileSize;
    QImage source;
    for (int y = top; y <= bounds.bottom(); y += tileSize) {
        for (int x = left; x <= bounds.right(); x += tileSize) {
            const QPoint origin(x, y);
            if (m_tiles.contains(origin)) {
                continue;
            }
            if (source.isNull()) {
                source = canvas.toImage();
            }
            const QRect tile(x, y, tileSize, tileSize);
            auto copy = source.copy(tile.intersected(source.rect()));
            copy.setDevicePixelRatio(1);
            m_tiles.insert(origin, std::move(copy));
        }
    }
}

void CanvasBackup::restore(QPixmap& canvas, const QRegion& logicalRegion) const
{
    if (empty() || logicalRegion.isEmpty()) {
        return;
    }
    QPainter painter(&canvas);
    painter.setClipRegion(logicalRegion);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    if (!m_original.isNull()) {
        painter.drawPixmap(0, 0, m_original);
        return;
    }
    // Set the clip in widget coordinates, then restore on the native grid
    // so the joins between tiles stay exact at fractional display scales.
    const auto scale = 1 / canvas.devicePixelRatio();
    painter.scale(scale, scale);
    const auto affected = painter.clipBoundingRect().toAlignedRect();
    for (auto it = m_tiles.cbegin(); it != m_tiles.cend(); ++it) {
        if (affected.intersects(QRect(it.key(), it.value().size()))) {
            painter.drawImage(it.key(), it.value());
        }
    }
}
