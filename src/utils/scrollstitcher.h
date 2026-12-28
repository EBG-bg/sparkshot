// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QImage>
#include <QList>

// A sequence of equal-sized viewports, captured in physical pixels.
class ScrollStitcher
{
public:
    enum class Result
    {
        Added,
        Unchanged,
        NoMatch,
        Limit,
        Reversed
    };

    // Added extends either end. Reversed moves within the captured range.
    // A failed match changes neither the image nor the tracked position.
    Result append(const QImage& frame);
    int position() const { return m_position; }
    QSize size() const;
    QImage image() const;
    QImage preview(const QSize& bounds) const;
    QImage viewportPreview(const QSize& bounds) const;

private:
    int locateInside(const QImage& frame) const;
    QImage render(const QSize& bounds, int visibleHeight) const;

    QImage m_top;
    QImage m_bottom;
    QImage m_current;
    QList<QImage> m_strips;
    QList<QRect> m_sidebars;
    int m_topRows = 0;
    int m_bottomSkip = 0;
    int m_position = 0;
    int m_height = 0;
};
