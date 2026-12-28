// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QRegion>

// Save the original pixels of each touched tile once per capture. The
// drawing history stores tools, not copies of the desktop.
class CanvasBackup
{
public:
    void save(const QPixmap& canvas, const QRect& pixels);
    void restore(QPixmap& canvas, const QRegion& logicalRegion) const;
    bool empty() const { return m_tiles.isEmpty() && m_original.isNull(); }

private:
    QHash<QPoint, QImage> m_tiles;
    QPixmap m_original;
};
