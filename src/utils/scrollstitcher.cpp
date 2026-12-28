// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "scrollstitcher.h"

#include <QPainter>
#include <algorithm>
#include <utility>

namespace {
constexpr int columns = 4;
constexpr int radius = 8;
constexpr int tolerance = 24; // Combined difference across the RGB channels.

// Leave room for editor strokes below the Qt raster engine's coordinate
// limit. The final 32-bit image can coexist with its source strips.
bool tooLarge(int width, int height)
{
    return width > 30000 || height > 30000 ||
           qint64(width) * height > 64'000'000;
}

int distance(QRgb a, QRgb b)
{
    return qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) +
           qAbs(qBlue(a) - qBlue(b));
}

struct Feature
{
    int x;
    int y;
    const QRgb* pixel;
    int source = -1;
};

// Only moving edges carry information about the scroll distance. Spread
// samples across the row so that a sidebar or a narrow text column cannot
// crowd out the rest of the page.
QList<Feature> movingEdges(const QImage& before,
                           const QImage& after,
                           QRect& changed)
{
    QList<Feature> edges;
    const int width = after.width();
    const int margin = qBound(radius, width / 16, 16);
    const int step = qMax(1, width / 320);
    const auto stride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    const int block = (width + columns - 1) / columns;
    for (int y = 2; y < after.height() - 2; ++y) {
        auto old = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        auto row = reinterpret_cast<const QRgb*>(after.constScanLine(y));
        int first = width;
        int last = 0;
        for (int left = margin; left < width - margin; left += block) {
            const int right = qMin(width - margin, left + block);
            int best = 0;
            int column = -1;
            // Stagger the grid to catch small digits in repeated labels.
            for (int x = left + y % step; x < right; x += step) {
                if (distance(row[x], old[x]) <= tolerance) {
                    continue;
                }
                first = qMin(first, x);
                last = x;
                const int edge = qMax(distance(row[x], row[x - stride]),
                                      distance(row[x], row[x + stride]));
                if (edge <= tolerance) {
                    continue;
                }
                // A corner of a glyph distinguishes otherwise identical
                // rows of text better than an unbroken horizontal rule.
                const int score = edge + distance(row[x - 2], row[x + 2]);
                if (score > best) {
                    best = score;
                    column = x;
                }
            }
            if (column >= 0) {
                edges.append({ column, y, row + column });
            }
        }
        if (first <= last) {
            changed |= QRect(first, y, last - first + 1, 1);
        }
    }
    return edges;
}

bool matches(const Feature& feature,
             const QRgb* source,
             qsizetype oldStride,
             qsizetype newStride)
{
    const auto a = feature.pixel;
    const auto b = source + feature.x;
    if (distance(*a, *b) > tolerance ||
        distance(a[-newStride], b[-oldStride]) > tolerance ||
        distance(a[newStride], b[oldStride]) > tolerance ||
        distance(a[-2 * newStride], b[-2 * oldStride]) > tolerance ||
        distance(a[2 * newStride], b[2 * oldStride]) > tolerance) {
        return false;
    }
    // Sample adjacent glyphs too. The same vertical stroke can occur
    // many times in a column of numbers.
    for (int y = -2; y <= 2; ++y) {
        const auto left = a + y * newStride;
        const auto right = b + y * oldStride;
        if (distance(left[-radius], right[-radius]) > tolerance ||
            distance(left[radius], right[radius]) > tolerance) {
            return false;
        }
    }
    return true;
}

struct Overlap
{
    int shift = 0;
    int seam = 0;
};

Overlap findOverlap(const QImage& before,
                    const QImage& after,
                    const QList<Feature>& edges)
{
    const int height = after.height();
    const auto oldStride = before.bytesPerLine() / qsizetype(sizeof(QRgb));
    const auto newStride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    // Keep samples in groups so that subsampling cannot select only one
    // column on a full-width image with four edges in every row.
    constexpr int maxSamples = 1024;
    QList<Feature> samples;
    if (edges.size() > maxSamples) {
        samples.reserve(maxSamples);
        for (int i = 0; i < maxSamples; i += columns) {
            const auto start = i * edges.size() / maxSamples;
            for (int j = 0; j < columns; ++j) {
                samples.append(edges[start + j]);
            }
        }
    } else {
        samples = edges;
    }
    // Search the entire previous column, including positions above the
    // new one. Repeated decorations with several matches get no vote.
    for (int y = 2; y < height - 2; ++y) {
        auto row = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        for (auto& edge : samples) {
            if (edge.source != -2 && matches(edge, row, oldStride, newStride)) {
                edge.source = edge.source == -1 ? y : -2;
            }
        }
    }

    QList<int> votes(2 * height, 0);
    for (const auto& edge : std::as_const(samples)) {
        if (edge.source >= 0) {
            ++votes[height + edge.source - edge.y];
        }
    }
    const auto winner = std::max_element(votes.begin(), votes.end());
    const int shift = int(winner - votes.begin()) - height;
    const int support = std::exchange(*winner, 0);
    const int runnerUp = *std::max_element(votes.cbegin(), votes.cend());
    if (shift <= 0 || height - shift < qMax(16, height / 8) || support < 6 ||
        support <= 2 * runnerUp) {
        return {};
    }

    // Check the proposed alignment against *all* moving details, including
    // repeated ones. Cut inside the matching band, away from sticky bars
    // at either edge and newly revealed content at the bottom.
    QRect band;
    int aligned = 0;
    int compared = 0;
    for (const auto& edge : edges) {
        const int oldY = edge.y + shift;
        if (oldY >= height - 2) {
            break;
        }
        auto row = reinterpret_cast<const QRgb*>(before.constScanLine(oldY));
        if (matches(edge, row, oldStride, newStride)) {
            band |= QRect(edge.x, edge.y, 1, 1);
            ++aligned;
            ++compared;
        } else if (oldY <= edges.constLast().y) {
            // Below the final moving edge there may be a fixed footer.
            ++compared;
        }
    }
    // Do not extend the whole image on the strength of a small animation.
    if (band.height() < qBound(8, height / 16, 32) ||
        (band.width() < after.width() / 3 &&
         band.height() + shift < height / 3) ||
        3 * aligned < 2 * compared) {
        return {};
    }
    return { shift, band.center().y() };
}
}

ScrollStitcher::Result ScrollStitcher::append(const QImage& frame)
{
    if (frame.isNull() || (!m_last.isNull() && frame.size() != m_last.size())) {
        return Result::NoMatch;
    }
    if (tooLarge(frame.width(), frame.height())) {
        return Result::Limit;
    }
    const auto format = frame.hasAlphaChannel()
                          ? QImage::Format_ARGB32_Premultiplied
                          : QImage::Format_RGB32;
    auto next =
      frame.convertToFormat(m_last.isNull() ? format : m_last.format());
    if (next.isNull()) {
        return Result::Limit;
    }
    next.setDevicePixelRatio(1);
    if (m_last.isNull()) {
        m_height = next.height();
    } else {
        if (m_last == next) {
            return Result::Unchanged;
        }
        QRect changed;
        auto edges = movingEdges(m_last, next, changed);
        // An idle page can still blink a caret or fade a scrollbar.
        if (changed.width() <= qMax(12, next.width() / 6) &&
            changed.height() <= qMax(24, next.height() / 8)) {
            return Result::Unchanged;
        }
        auto [shift, seam] = findOverlap(m_last, next, edges);
        if (!shift) {
            return Result::NoMatch;
        }
        if (tooLarge(next.width(), m_height + shift)) {
            return Result::Limit;
        }
        // Freeze just the rows above this join. Keep one full viewport
        // for the next comparison and use its tail once in the result.
        seam = qMax(seam, m_skip - shift);
        const int rows = seam + shift - m_skip;
        if (rows > 0) {
            auto strip = m_last.copy(0, m_skip, m_last.width(), rows);
            if (strip.isNull()) {
                return Result::Limit;
            }
            m_strips.append(std::move(strip));
        }
        m_skip = seam;
        m_height += shift;
    }
    m_last = std::move(next);
    return Result::Added;
}

QSize ScrollStitcher::size() const
{
    return { m_last.width(), m_height };
}

QImage ScrollStitcher::image() const
{
    return preview(size());
}

QImage ScrollStitcher::preview(const QSize& bounds) const
{
    if (m_last.isNull() || bounds.isEmpty()) {
        return {};
    }
    const auto target = size()
                          .scaled(bounds.boundedTo(size()), Qt::KeepAspectRatio)
                          .expandedTo({ 1, 1 });
    if (m_strips.isEmpty() && target == size()) {
        return m_last;
    }
    QImage output(target, m_last.format());
    if (output.isNull()) {
        return {};
    }
    QPainter painter(&output);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, target != size());
    int top = 0;
    int offset = 0;
    const auto draw = [&](const QImage& strip, int skip) {
        offset += strip.height() - skip;
        const int end = qRound(double(offset) * target.height() / m_height);
        if (end > top) {
            painter.drawImage(
              QRect(0, top, target.width(), end - top),
              strip,
              QRect(0, skip, strip.width(), strip.height() - skip));
        }
        top = end;
    };
    for (const auto& strip : m_strips) {
        draw(strip, 0);
    }
    draw(m_last, m_skip);
    painter.end();
    return output;
}
