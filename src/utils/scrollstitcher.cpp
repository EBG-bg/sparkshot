// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "scrollstitcher.h"

#include <QPainter>
#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <utility>

namespace {
constexpr int columns = 6;
constexpr int radius = 8;
constexpr int tolerance = 42; // Combined difference across the RGB channels.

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
};

struct Motion
{
    QList<Feature> edges;
    QRect changed;
    QRect active;
    int rows = 0;
    int pixels = 0;
};

// Spread samples across each row. Ignore stationary toolbars, input fields
// and side panels. Stagger the grid to catch small digits in repeated labels.
Motion movingEdges(const QImage& before, const QImage& after)
{
    Motion motion;
    const int width = after.width();
    const int margin = qBound(radius, width / 16, 16);
    const int step = qMax(1, width / 240);
    const auto stride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    const int block = (width + columns - 1) / columns;
    for (int y = 2; y < after.height() - 2; ++y) {
        auto old = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        auto row = reinterpret_cast<const QRgb*>(after.constScanLine(y));
        int first = width;
        int last = 0;
        for (int left = margin; left < width - margin; left += block) {
            const int right = qMin(width - margin, left + block);
            int strong = 0;
            int best = 0;
            int column = -1;
            for (int x = left + y % step; x < right; x += step) {
                if (distance(row[x], old[x]) <= tolerance) {
                    continue;
                }
                motion.pixels += step;
                first = qMin(first, x);
                last = x;
                const int edge = qMax(distance(row[x], row[x - stride]),
                                      distance(row[x], row[x + stride]));
                if (edge <= tolerance) {
                    continue;
                }
                const int score = edge + distance(row[x - 2], row[x + 2]);
                if (score > best) {
                    best = score;
                    column = x;
                }
                // In a textured block two strong edges already give a
                // useful sample. Continue scanning sparse text blocks.
                if (score > 400 && ++strong == 2) {
                    break;
                }
            }
            if (column >= 0) {
                motion.edges.append({ column, y, row + column });
            }
        }
        if (first <= last) {
            ++motion.rows;
            const QRect span(first, y, last - first + 1, 1);
            motion.changed |= span;
            // Do not let a blinking caret or a small title-bar animation
            // move the apparent boundaries of the scrolling content.
            if (last - first >= qMax(10, width / 16)) {
                motion.active |= span;
            }
        }
    }
    if (motion.active.height() < motion.changed.height() / 2) {
        motion.active = motion.changed;
    }
    return motion;
}

constexpr int maxPatchError = 15 * 94;

// Allow antialiasing and small colour changes, while requiring that the
// edge and its neighbouring glyphs move together.
template<typename Row>
int patchError(const Feature& feature, qsizetype newStride, Row at)
{
    const auto a = feature.pixel;
    const auto b = at(0);
    const int center = distance(*a, *b);
    if (center > 204) {
        return maxPatchError + 1;
    }
    const int up = distance(a[-newStride], *at(-1));
    const int down = distance(a[newStride], *at(1));
    if (up > 204 || down > 204 || center + up + down > 402 ||
        qMax(distance(*b, *at(-1)), distance(*b, *at(1))) <= tolerance) {
        return maxPatchError + 1;
    }
    int cost = center + up + down + distance(a[-2 * newStride], *at(-2)) +
               distance(a[2 * newStride], *at(2));
    for (int y = -2; y <= 2; ++y) {
        const auto p = a + y * newStride;
        const auto q = at(y);
        cost +=
          distance(p[-radius], q[-radius]) + distance(p[radius], q[radius]);
    }
    return cost;
}

int edgeError(const Feature& feature,
              const QRgb* row,
              qsizetype oldStride,
              qsizetype newStride)
{
    return patchError(feature, newStride, [&](int dy) {
        return row + feature.x + dy * oldStride;
    });
}
struct Overlap
{
    int shift;
    int seam;
    bool partial = false;
};

struct Probe
{
    Feature edge;
    std::array<int, 8> offsets;
    bool exact = false;
    int lastCost = 0;
    int count = 0;
};

struct Support
{
    int score = 0;
    int unique = 0;
};

QList<Support> offsetVotes(const QImage& before,
                           const QImage& after,
                           const QList<Feature>& edges)
{
    const int height = after.height();
    const auto oldStride = before.bytesPerLine() / qsizetype(sizeof(QRgb));
    const auto newStride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    // Probe only a bounded sample, preserving horizontal groups. The
    // full set will be checked for each plausible displacement.
    constexpr int maxSamples = 156;
    QList<Probe> samples;
    const int count = qMin<int>(maxSamples, int(edges.size()));
    samples.reserve(count);
    for (int i = 0; i < count; i += columns) {
        const auto start = i * edges.size() / count;
        for (int j = 0; j < columns && i + j < count; ++j) {
            samples.append({ edges[start + j], {} });
        }
    }
    for (int y = 2; y < height - 2; ++y) {
        auto row = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        for (auto& probe : samples) {
            if (probe.exact && (probe.count > int(probe.offsets.size()) ||
                                row[probe.edge.x] != *probe.edge.pixel)) {
                continue;
            }
            const auto cost = edgeError(probe.edge, row, oldStride, newStride);
            if (cost > maxPatchError || (probe.exact && cost != 0)) {
                continue;
            }
            // A digit can look almost identical to a neighbouring one.
            // Once an exact match exists, drop the approximate matches.
            if (cost == 0 && !probe.exact) {
                probe.count = 0;
                probe.exact = true;
            }
            const int offset = y - probe.edge.y;
            // A resampled edge can straddle adjacent physical rows.
            // Count it once, at the position with the smallest error.
            if (!probe.exact && probe.count > 0 &&
                probe.count <= int(probe.offsets.size()) &&
                offset - probe.offsets[probe.count - 1] <= 2) {
                if (cost < probe.lastCost) {
                    probe.lastCost = cost;
                    probe.offsets[probe.count - 1] = offset;
                }
                continue;
            }
            if (probe.count < int(probe.offsets.size())) {
                probe.offsets[probe.count] = offset;
                probe.lastCost = cost;
            }
            ++probe.count;
        }
    }
    // Repeated avatars and short replies may each occur several times.
    // Their relative spacing can still identify one common displacement.
    QList<Support> votes(2 * height);
    for (const auto& probe : std::as_const(samples)) {
        if (probe.count > int(probe.offsets.size())) {
            continue;
        }
        for (int i = 0; i < probe.count; ++i) {
            auto& vote = votes[height + probe.offsets[i]];
            vote.score += probe.count == 1 ? 4 : probe.count <= 3 ? 2 : 1;
            vote.unique += probe.count == 1;
        }
    }
    return votes;
}

// Repeat the comparison across the overlap for ambiguous candidates.
// Count edges appearing or disappearing on either side of the join.
// Edges present at the same screen coordinates can belong to overlays.
bool consistentPixels(const QImage& before,
                      const QImage& after,
                      const QRect& active,
                      int shift,
                      const QRect& band,
                      int& error)
{
    const auto oldStride = before.bytesPerLine() / qsizetype(sizeof(QRgb));
    const auto newStride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    int tested = 0;
    int bad = 0;
    const int start = qMax(active.top(), active.top() - shift);
    const int end = qMin(active.bottom(), active.bottom() - shift);
    const int step = qMax(1, after.width() / 360);
    // A short match must stand on its vertical detail alone. In a longer
    // overlap, horizontal edges also distinguish adjacent resampled rows.
    const bool useHorizontal = band.height() > after.height() / 4;
    for (int y = start; y <= end; ++y) {
        const auto p =
          reinterpret_cast<const QRgb*>(before.constScanLine(y + shift));
        const auto q = reinterpret_cast<const QRgb*>(after.constScanLine(y));
        auto p0 = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        auto q0 = reinterpret_cast<const QRgb*>(after.constScanLine(y + shift));
        for (int x = 10 + y % step; x < before.width() - 10; x += step) {
            const auto changedEdge = [&](qsizetype a, qsizetype b) {
                return (distance(p[x], p[x - a]) > 90 &&
                        distance(q0[x], q0[x - b]) <= 60) ||
                       (distance(q[x], q[x - b]) > 90 &&
                        distance(p0[x], p0[x - a]) <= 60);
            };
            const bool vertical = changedEdge(oldStride, newStride);
            const bool horizontal = useHorizontal && changedEdge(1, 1);
            if (!vertical && !horizontal) {
                continue;
            }
            // Count a location once, even if both frames show the edge.
            ++tested;
            if (distance(p[x], q[x]) > 190 ||
                (vertical &&
                 distance(p[x - oldStride], q[x - newStride]) > 190) ||
                (horizontal && distance(p[x - 1], q[x - 1]) > 190)) {
                ++bad;
            }
        }
    }
    error = tested >= 20 ? int(qint64(bad) * 100 / tested) : 0;
    const bool smallOverlap = 3 * qAbs(shift) > 2 * active.height();
    return tested < 20 || qint64(bad) * 100 <= tested * (smallOverlap ? 4 : 14);
}

// Several animated badges can line up by coincidence. If very little
// moved, check whether the nearby lettering actually moved with them.
bool stationaryText(const QImage& before,
                    const QImage& after,
                    const QRect& band,
                    int shift)
{
    int stationary = 0;
    int moving = 0;
    const auto region =
      band.adjusted(-8 * radius, -8 * radius, 8 * radius, 8 * radius)
        .intersected(after.rect().adjusted(0, 1, 0, 0))
        .intersected(after.rect().translated(0, -shift));
    const int step = qMax(1, after.width() / 240);
    const auto stride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    for (int y = region.top(); y <= region.bottom(); ++y) {
        const auto p = reinterpret_cast<const QRgb*>(before.constScanLine(y));
        const auto q = reinterpret_cast<const QRgb*>(after.constScanLine(y));
        const auto shifted =
          reinterpret_cast<const QRgb*>(before.constScanLine(y + shift));
        for (int x = region.left(); x <= region.right(); x += step) {
            if (distance(q[x], q[x - stride]) < 90) {
                continue;
            }
            const int same = distance(p[x], q[x]);
            const int scrolled = distance(shifted[x], q[x]);
            stationary += same <= tolerance && scrolled > 190;
            moving += scrolled <= tolerance && same > 190;
        }
    }
    return stationary >= 12 && stationary > 4 * moving;
}

std::optional<Overlap> findOverlap(const QImage& before,
                                   const QImage& after,
                                   bool remote = false)
{
    if (before == after) {
        return Overlap{ 0, 0 };
    }
    const auto motion = movingEdges(before, after);
    const auto& edges = motion.edges;
    const auto& active = motion.active;
    const auto& changed = motion.changed;
    const int height = after.height();
    if (changed.width() <= qMax(12, after.width() / 6) &&
        changed.height() <= qMax(24, height / 8)) {
        return Overlap{ 0, 0 };
    }
    // Separate small animations can span the entire viewport. Try to
    // recognize real motion before treating this as an idle frame.
    const bool sparse =
      !remote && motion.rows < height / 5 &&
      qint64(motion.pixels) * 50 < qint64(height) * after.width();
    if (sparse && edges.size() < 12) {
        return Overlap{ 0, 0 };
    }
    if (edges.size() < 6) {
        return {};
    }
    const auto oldStride = before.bytesPerLine() / qsizetype(sizeof(QRgb));
    const auto newStride = after.bytesPerLine() / qsizetype(sizeof(QRgb));
    auto votes = offsetVotes(before, after, edges);
    auto strongest = [](const Support& a, const Support& b) {
        return a.score < b.score;
    };
    int bestScore = 0;
    int secondScore = 0;
    int bestPrecision = 0;
    Overlap result{};
    int peak = 0;
    // The most common offset can belong to a repeated avatar or a
    // timestamp. Compare the strongest candidates in both directions.
    for (int attempt = 0; attempt < 8; ++attempt) {
        auto best = std::max_element(votes.begin(), votes.end(), strongest);
        const int shift = int(best - votes.begin()) - height;
        const auto support = std::exchange(*best, Support{});
        if (attempt == 0) {
            peak = support.score;
        }
        if (support.score < qMax(8, peak / 6)) {
            break;
        }
        if (height - qAbs(shift) < qMax(16, height / 10)) {
            continue;
        }
        QRect band;
        int aligned = 0;
        int compared = 0;
        // Ignore isolated edge changes in the fixed bars.
        const int first = edges[edges.size() / 60].y;
        const int last = edges[edges.size() - 1 - edges.size() / 60].y;
        for (const auto& edge : edges) {
            const int oldY = edge.y + shift;
            if (oldY < 2 || oldY >= height - 2) {
                continue;
            }
            auto row =
              reinterpret_cast<const QRgb*>(before.constScanLine(oldY));
            if (edgeError(edge, row, oldStride, newStride) <= maxPatchError) {
                band |= QRect(edge.x, edge.y, 1, 1);
                ++aligned;
                ++compared;
            } else if (oldY >= first && oldY <= last &&
                       edgeError(edge,
                                 reinterpret_cast<const QRgb*>(
                                   before.constScanLine(edge.y)),
                                 oldStride,
                                 newStride) > maxPatchError) {
                // An edge still visible at the same screen position may
                // be an animated avatar rather than conflicting motion.
                ++compared;
            }
        }
        const int ratio = aligned * 100 / qMax(compared, 1);
        const int score = support.score * ratio * qMin(200, aligned) / 100;
        if (ratio < 50 || band.height() < qBound(8, height / 18, 28) ||
            (band.width() < after.width() / 3 &&
             band.height() + qAbs(shift) < height / 3)) {
            continue;
        }
        // Relocating at the opposite end needs a wider overlap. One
        // repeated reply must not pull an unrelated page into the result.
        if (remote && (ratio < 76 || band.height() < height / 4)) {
            continue;
        }
        if (4 * qAbs(shift) > 3 * active.height() &&
            (support.unique < 12 || band.width() < after.width() / 3 ||
             band.height() < height / 8)) {
            continue;
        }
        if (sparse && qAbs(shift) > 1 &&
            stationaryText(before, after, band, shift)) {
            continue;
        }
        int error = 0;
        if (shift != 0 && (ratio < 85 || support.unique < 20 || remote ||
                           band.height() < height / 4)) {
            if (!consistentPixels(before, after, active, shift, band, error)) {
                continue;
            }
        }
        // Adjacent rows can describe the same antialiased edge. Prefer
        // distinctive matches with the least error across the overlap.
        const Overlap candidate{ shift,
                                 band.center().y(),
                                 band.height() < height / 4 ||
                                   band.width() < after.width() / 3 };
        const int precision =
          (aligned + support.unique) * 100 * (100 - error) / qMax(compared, 1);
        if (bestScore && qAbs(result.shift) > 1 &&
            qAbs(shift - result.shift) == 1 && qAbs(shift) > 1) {
            if (precision > bestPrecision ||
                (precision == bestPrecision && score > bestScore)) {
                result = candidate;
                bestPrecision = precision;
            }
            bestScore = qMax(bestScore, score);
            continue;
        }
        if (score > bestScore) {
            bestPrecision = precision;
            secondScore = bestScore;
            bestScore = score;
            result = candidate;
        } else {
            secondScore = qMax(score, secondScore);
        }
    }
    if (!bestScore && sparse) {
        return Overlap{ 0, 0 };
    }
    if (bestScore * 4 <= secondScore * 5) {
        return {};
    }
    return result;
}

// Only recognize a sidebar at an outer edge with a continuous vertical
// divider and a solid, empty lower section. The original strips stay intact
// in case a later frame reveals that this was part of the document.
QRect sidebar(const QImage& frame, bool right)
{
    const int w = frame.width();
    const int h = frame.height();
    const auto bottom =
      reinterpret_cast<const QRgb*>(frame.constScanLine(h - 1));
    const int edge = right ? w - 1 : 0;
    const int step = right ? -1 : 1;
    int width = 1;
    while (width < w / 3 && bottom[edge + width * step] == bottom[edge]) {
        ++width;
    }
    if (width < qMax(48, w / 12) || width >= w / 3) {
        return {};
    }
    const int divider = edge + width * step;
    const auto top = reinterpret_cast<const QRgb*>(frame.constScanLine(0));
    // A full-height grid line can also be the edge of a table column.
    if (top[divider] == bottom[divider]) {
        return {};
    }
    // Leave the divider itself in the source strips so that a horizontal
    // rule meeting it stays in place. An antialiased crossing can affect
    // two pixels of the divider, never the panel contents.
    const int x = right ? divider + 1 : 0;
    int crossings = 0;
    for (int y = h / 4; y < h - 1; ++y) {
        const auto row = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
        if (row[divider] != bottom[divider] && ++crossings > 2) {
            return {};
        }
        if (y >= h * 5 / 6 &&
            std::memcmp(row + x, bottom + x, width * sizeof(QRgb))) {
            return {};
        }
    }
    return { x, 0, width, h };
}

bool unchanged(const QImage& before, const QImage& after, const QRect& side)
{
    const int start = side.x() * sizeof(QRgb);
    const auto bytes = side.width() * sizeof(QRgb);
    for (int y = 0; y < side.height(); ++y) {
        if (std::memcmp(before.constScanLine(y) + start,
                        after.constScanLine(y) + start,
                        bytes)) {
            return false;
        }
    }
    return true;
}
}

// A fast drag can land several screens away from any live viewport.
// Search the existing rows in place, including joins inside a glyph.
int ScrollStitcher::locateInside(const QImage& frame) const
{
    const int height = frame.height();
    const int extent = m_height - height;
    if (extent < height) {
        return -1;
    }
    const auto motion = movingEdges(m_current, frame);
    const auto& edges = motion.edges;
    constexpr int count = 24;
    if (edges.size() < count || motion.active.height() < height / 3) {
        return -1;
    }

    QList<const QRgb*> rows;
    rows.reserve(m_height);
    const auto add = [&](const QImage& strip, int first, int end) {
        for (int y = first; y < end; ++y) {
            rows.append(reinterpret_cast<const QRgb*>(strip.constScanLine(y)));
        }
    };
    add(m_top, 0, m_topRows);
    for (const auto& strip : m_strips) {
        add(strip, 0, strip.height());
    }
    add(m_bottom, m_bottomSkip, height);

    const auto stride = frame.bytesPerLine() / qsizetype(sizeof(QRgb));
    const auto matches = [&](const Feature& edge, int y) {
        return patchError(edge, stride, [&](int dy) {
                   return rows.at(y + dy) + edge.x;
               }) <= maxPatchError;
    };
    // An interior viewport must match over most of its height, not just
    // the short overlap that is sufficient to extend one end.
    QList<int> votes(extent + 1, 0);
    std::array<Feature, count> probes;
    for (int i = 0; i < count; ++i) {
        probes[i] = edges[i * edges.size() / count];
    }
    for (int y = 2; y < m_height - 2; ++y) {
        for (const auto& edge : probes) {
            const int pos = y - edge.y;
            if (pos >= 0 && pos <= extent && matches(edge, y)) {
                ++votes[pos];
            }
        }
    }
    auto best = std::max_element(votes.begin(), votes.end());
    const int position = int(best - votes.begin());
    const int score = std::exchange(*best, 0);
    const int runner = *std::max_element(votes.cbegin(), votes.cend());
    if (score * 2 < count || score * 4 <= 5 * runner) {
        return -1;
    }
    int aligned = 0;
    int first = height;
    int last = 0;
    for (const auto& edge : edges) {
        if (matches(edge, position + edge.y)) {
            ++aligned;
            first = qMin(first, edge.y);
            last = edge.y;
        }
    }
    if (4 * aligned < 3 * edges.size() || last - first < height / 3) {
        return -1;
    }
    return position;
}

ScrollStitcher::Result ScrollStitcher::append(const QImage& frame)
{
    if (frame.isNull() ||
        (!m_current.isNull() && frame.size() != m_current.size())) {
        return Result::NoMatch;
    }
    if (tooLarge(frame.width(), frame.height())) {
        return Result::Limit;
    }
    const auto format = frame.hasAlphaChannel()
                          ? QImage::Format_ARGB32_Premultiplied
                          : QImage::Format_RGB32;
    auto next =
      frame.convertToFormat(m_current.isNull() ? format : m_current.format());
    if (next.isNull()) {
        return Result::Limit;
    }
    next.setDevicePixelRatio(1);
    if (m_current.isNull()) {
        m_current = m_top = m_bottom = std::move(next);
        m_height = m_current.height();
        return Result::Added;
    }

    const int extent = m_height - next.height();
    int anchor = m_position;
    auto overlap = findOverlap(m_current, next);
    if (!overlap && m_position > 0) {
        overlap = findOverlap(m_top, next, true);
        anchor = 0;
    }
    if (!overlap && m_position < extent) {
        overlap = findOverlap(m_bottom, next, true);
        anchor = extent;
    }
    // A match in the stored middle can only move the viewport. It
    // never supplies a seam or introduces rows into the capture.
    int position = 0;
    if (overlap) {
        position = anchor + overlap->shift;
        // A short repeated reply may resemble an earlier message. For a
        // large move inside the capture, verify the whole viewport instead.
        if (overlap->partial && extent >= next.height() && position > 0 &&
            position < extent && qAbs(overlap->shift) > next.height() / 3) {
            overlap.reset();
        }
    }
    if (!overlap) {
        position = locateInside(next);
        if (position < 0) {
            return Result::NoMatch;
        }
    }
    if (position == m_position) {
        return Result::Unchanged;
    }
    if (position >= 0 && position <= extent) {
        m_position = position;
        m_current = std::move(next);
        return Result::Reversed;
    }
    const bool above = position < 0;
    const int growth = above ? -position : position - extent;
    if (tooLarge(next.width(), m_height + growth)) {
        return Result::Limit;
    }

    // Keep the two end viewports intact. Only freeze the strip between
    // consecutive joins, including when the user switches directions.
    const int seam = overlap->seam;
    if (extent == 0) {
        m_topRows = above ? seam : seam + growth;
        m_bottomSkip = above ? seam - growth : seam;
        for (bool right : { false, true }) {
            const auto side = sidebar(m_top, right);
            if (!side.isEmpty()) {
                m_sidebars.append(side);
            }
        }
    } else if (above) {
        const int from = qMin(m_topRows, seam - growth);
        if (from < m_topRows) {
            auto strip = m_top.copy(0, from, next.width(), m_topRows - from);
            if (strip.isNull()) {
                return Result::Limit;
            }
            m_strips.prepend(std::move(strip));
        }
        m_topRows = from + growth;
    } else {
        const int end = qMax(m_bottomSkip, seam + growth);
        if (end > m_bottomSkip) {
            auto strip =
              m_bottom.copy(0, m_bottomSkip, next.width(), end - m_bottomSkip);
            if (strip.isNull()) {
                return Result::Limit;
            }
            m_strips.append(std::move(strip));
        }
        m_bottomSkip = end - growth;
    }
    m_sidebars.removeIf(
      [&](const QRect& side) { return !unchanged(m_top, next, side); });
    m_current = std::move(next);
    if (above) {
        m_top = m_current;
    } else {
        m_bottom = m_current;
    }
    m_height += growth;
    m_position = above ? 0 : position;
    return Result::Added;
}

QSize ScrollStitcher::size() const
{
    return { m_current.width(), m_height };
}

QImage ScrollStitcher::image() const
{
    return preview(size());
}

QImage ScrollStitcher::preview(const QSize& bounds) const
{
    return render(bounds, bounds.height());
}

QImage ScrollStitcher::viewportPreview(const QSize& bounds) const
{
    if (m_current.isNull() || bounds.isEmpty()) {
        return {};
    }
    // Keep a long capture legible at half the panel width or more.
    const int width = qMin(bounds.width() / 2, m_current.width());
    const int height = m_height * width / m_current.width();
    return render({ bounds.width(), qMax(bounds.height(), height) },
                  bounds.height());
}

QImage ScrollStitcher::render(const QSize& bounds, int visibleHeight) const
{
    if (m_current.isNull() || bounds.isEmpty()) {
        return {};
    }
    const auto target = size()
                          .scaled(bounds.boundedTo(size()), Qt::KeepAspectRatio)
                          .expandedTo({ 1, 1 });
    const int height = qMin(target.height(), visibleHeight);
    const int center =
      (m_position + m_current.height() / 2) * target.height() / m_height;
    const int first = qBound(0, center - height / 2, target.height() - height);
    if (m_height == m_current.height() && target == size()) {
        return height == m_height
                 ? m_top
                 : m_top.copy(0, first, target.width(), height);
    }
    // Retain the full thumbnail's rounding at each join, but never allocate
    // pixels or issue draw calls for strips outside the visible section.
    QImage output(target.width(), height, m_current.format());
    if (output.isNull()) {
        return {};
    }
    QPainter painter(&output);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, target != size());
    int top = 0;
    int offset = 0;
    const auto draw = [&](const QImage& strip, int skip, int rows) {
        offset += rows;
        const int end = qRound(double(offset) * target.height() / m_height);
        if (end > top && end > first && top < first + height) {
            const QRect dest(0, top - first, target.width(), end - top);
            const QRect source(0, skip, strip.width(), rows);
            // Scale at a strip-local origin. Large translations change
            // Qt raster interpolation as the preview follows the viewport.
            QImage scaled;
            if (target != size()) {
                scaled = QImage(dest.size(), output.format());
            }
            if (scaled.isNull()) {
                painter.drawImage(dest, strip, source);
            } else {
                QPainter scale(&scaled);
                scale.setCompositionMode(QPainter::CompositionMode_Source);
                scale.setRenderHint(QPainter::SmoothPixmapTransform);
                scale.drawImage(scaled.rect(), strip, source);
                scale.end();
                painter.drawImage(dest.topLeft(), scaled);
            }
        }
        top = end;
    };
    draw(m_top, 0, m_topRows);
    for (const auto& strip : m_strips) {
        if (top >= first + height) {
            break;
        }
        draw(strip, 0, strip.height());
    }
    if (top < first + height) {
        draw(m_bottom, m_bottomSkip, m_bottom.height() - m_bottomSkip);
    }
    painter.translate(0, -first);
    painter.scale(double(target.width()) / m_top.width(),
                  double(target.height()) / m_height);
    for (const auto& side : m_sidebars) {
        painter.drawImage(side, m_top, side);
        painter.drawImage(
          QRect(
            side.x(), side.height(), side.width(), m_height - side.height()),
          m_top,
          QRect(side.x(), side.bottom(), side.width(), 1));
    }
    painter.end();
    return output;
}
