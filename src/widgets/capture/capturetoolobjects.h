// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2021 Yurii Puchkov & Contributors

#pragma once

#include "tools/capturetool.h"

#include <QList>
#include <QSharedPointer>

// History shares unmodified annotations. Start a change with edit() so that
// an earlier snapshot never receives the user's next stroke or style change.
class CaptureToolObjects
{
public:
    void append(CaptureTool* tool);
    void removeAt(int index) { m_items.removeAt(index); }
    void move(int from, int to) { m_items.move(from, to); }
    void clear() { m_items.clear(); }
    int size() const { return m_items.size(); }
    int find(const QPoint& pos, QSize captureSize) const;
    struct Difference
    {
        QRect bounds;
        int sharedPrefix;
    };
    Difference differenceFrom(const CaptureToolObjects& previous) const;
    CaptureTool* at(int index) const;
    CaptureTool* edit(int index);
    bool operator==(const CaptureToolObjects& other) const = default;

private:
    QList<QSharedPointer<CaptureTool>> m_items;
};
