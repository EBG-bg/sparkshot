// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QHash>
#include <QList>
#include <QPointer>
#include <QRect>

class QPixmap;
class QScreen;
class QWidget;

// Windows keeps physical monitor origins, but each QScreen reports its size
// in logical units. A single spanning HWND has just one drawing scale.
class CaptureScreens
{
public:
    QScreen* freeze(QWidget* view, int requested, QPixmap& image);
    QList<QRect> windowRegions(bool span);
    QPoint origin() const { return m_desktop.topLeft(); }
    QPoint cursor() const;
    QRect screenAt(const QPoint& point) const;
    QRect screenFor(const QRect& selection, const QPoint& pointer) const;
    QScreen* singleScreen(const QRect& pixels) const;
    QRect toLogical(const QRect& pixels) const;
    QRect toPixels(const QRect& logical) const;
    void prepareExport(QPixmap& image, QRect pixels, bool edited) const;
    bool multiple() const { return m_screens.size() > 1; }

private:
    struct Screen
    {
        QRect pixels;
        QRect local;
        qreal scale;
        QPointer<QScreen> display;
    };
    QRect m_desktop;
    QList<Screen> m_screens;
    QHash<QRect, QRect> m_exactRegions;
    qreal m_scale = 1;
};
