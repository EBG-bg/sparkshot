// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QRect>
#include <QString>
#include <QTimer>

class QPainter;
class QRegion;
class QWidget;

// The label is painted on the capture surface, never into the saved image.
class SizeIndicator
{
public:
    SizeIndicator(QWidget& canvas, int position, int timeout);
    void update(const QRect& selection,
                const QRect& pixels,
                const QRect& screen);
    void hide();
    void paint(QPainter& painter, const QRegion& dirty) const;

private:
    QRect paintBounds() const;

    QWidget& m_canvas;
    int m_position;
    QTimer m_timer;
    QRect m_label;
    QString m_text;
};
