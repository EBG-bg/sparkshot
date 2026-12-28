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
        Limit
    };

    // Only Added changes the confirmed image.
    Result append(const QImage& frame);
    QSize size() const;
    QImage image() const;
    QImage preview(const QSize& bounds) const;

private:
    QList<QImage> m_strips;
    QImage m_last;
    int m_skip = 0;
    int m_height = 0;
};
