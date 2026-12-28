// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2021 Yurii Puchkov & Contributors

#include "capturetoolobjects.h"

namespace {
constexpr int nearRadius = 3;
constexpr int farRadius = 5;
constexpr int textRadius = 8;
}

void CaptureToolObjects::append(CaptureTool* tool)
{
    m_items.append(QSharedPointer<CaptureTool>(tool->copy(nullptr)));
}

CaptureTool* CaptureToolObjects::at(int index) const
{
    return index >= 0 && index < size() ? m_items.at(index).data() : nullptr;
}

CaptureTool* CaptureToolObjects::edit(int index)
{
    auto& item = m_items[index];
    item.reset(item->copy(nullptr));
    return item.data();
}

CaptureToolObjects::Difference CaptureToolObjects::differenceFrom(
  const CaptureToolObjects& previous) const
{
    // Undo states share unchanged objects. Skip the common prefix and suffix
    // so insertion and deletion do not invalidate every later annotation.
    int first = 0;
    int end = size();
    int oldEnd = previous.size();
    while (first < end && first < oldEnd && at(first) == previous.at(first)) {
        ++first;
    }
    while (end > first && oldEnd > first &&
           at(end - 1) == previous.at(oldEnd - 1)) {
        --end;
        --oldEnd;
    }
    QRect bounds;
    for (int i = first; i < end; ++i) {
        bounds |= at(i)->boundingRect();
    }
    for (int i = first; i < oldEnd; ++i) {
        bounds |= previous.at(i)->boundingRect();
    }
    return { bounds, first };
}

int CaptureToolObjects::find(const QPoint& pos, QSize captureSize) const
{
    // Render just the pointer neighbourhood. Never allocate or retain a
    // monitor-sized bitmap per annotation, even on a miss.
    const QRect canvas(QPoint(), captureSize);
    if (m_items.isEmpty() || !canvas.contains(pos)) {
        return -1;
    }

    int fallback = -1;
    QPixmap mask;
    for (int index = size() - 1; index >= 0; --index) {
        auto* tool = at(index);
        const bool text = tool->type() == CaptureTool::TYPE_TEXT;
        const int radius = text ? textRadius : farRadius;
        const QRect probe = QRect(pos, pos)
                              .adjusted(-radius, -radius, radius, radius)
                              .intersected(canvas);
        if (!tool->boundingRect().adjusted(-1, -1, 1, 1).intersects(probe)) {
            continue;
        }
        if (mask.isNull()) {
            mask = QPixmap(2 * textRadius + 1, 2 * textRadius + 1);
        }
        mask.fill(Qt::transparent);
        {
            QPainter painter(&mask);
            painter.translate(-probe.topLeft());
            tool->drawSearchArea(painter, mask);
        }
        const QImage image = mask.toImage();
        const QPoint center = pos - probe.topLeft();
        for (int y = 0; y < probe.height(); ++y) {
            for (int x = 0; x < probe.width(); ++x) {
                if (!qAlpha(image.pixel(x, y))) {
                    continue;
                }
                // A near hit on a lower layer beats a far hit on top.
                if (text || (qAbs(x - center.x()) <= nearRadius &&
                             qAbs(y - center.y()) <= nearRadius)) {
                    return index;
                }
                if (fallback < 0) {
                    fallback = index;
                }
            }
        }
    }
    return fallback;
}
