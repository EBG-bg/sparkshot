// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "magnifierwidget.h"

#include <QPainter>
#include <QPainterPath>

namespace {
constexpr int radius = 8;
constexpr int pixels = 2 * radius + 1;
constexpr int zoom = 10;
constexpr int border = 2;
constexpr int extent = pixels * zoom + 2 * border;
constexpr int offset = 16;

int lensPosition(int cursor, int start, int length)
{
    const int last = start + length - extent;
    const int pos =
      cursor + offset <= last ? cursor + offset : cursor - offset - extent;
    return qBound(start, pos, qMax(start, last));
}
}

MagnifierWidget::MagnifierWidget(const QPixmap& p,
                                 const QColor& c,
                                 bool isSquare,
                                 QWidget* parent)
  : QWidget(parent)
  , m_square(isSquare)
  , m_color(c)
  , m_borderColor(c)
  , m_screenshot(p)
{
    setFixedSize(extent, extent);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_color.setAlpha(130);
}

void MagnifierWidget::updatePosition(const QPointF& pos,
                                     const QRect& screenBounds)
{
    // The overlay can span displays. Keep the lens on the pointer's display
    // but let it sample across any seam in the frozen image.
    const QRect bounds =
      screenBounds.isEmpty()
        ? QRect(QPoint(), m_screenshot.deviceIndependentSize().toSize())
        : screenBounds;
    const QPoint cursor = pos.toPoint();
    move(lensPosition(cursor.x(), bounds.x(), bounds.width()),
         lensPosition(cursor.y(), bounds.y(), bounds.height()));
    m_pixel = (pos * m_screenshot.devicePixelRatio()).toPoint();
    update();
}

void MagnifierWidget::paintEvent(QPaintEvent*)
{
    if (m_screenshot.isNull()) {
        return;
    }
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }

    const QPoint pixel(qBound(0, m_pixel.x(), m_screenshot.width() - 1),
                       qBound(0, m_pixel.y(), m_screenshot.height() - 1));
    QRect source(0, 0, pixels, pixels);
    source.moveCenter(pixel);
    if (m_square) {
        // At an edge the square lens slides over the image and the
        // crosshair follows the sampled pixel.
        const int lastX = qMax(0, m_screenshot.width() - pixels);
        const int lastY = qMax(0, m_screenshot.height() - pixels);
        source.moveLeft(qBound(0, source.left(), lastX));
        source.moveTop(qBound(0, source.top(), lastY));
    }
    const QRect lens(border, border, pixels * zoom, pixels * zoom);
    if (!m_square) {
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addEllipse(QRectF(lens));
        painter.setClipPath(path);
    }

    // Draw only the available part of this 17x17 native pixel sample.
    const QRect visible = source.intersected(m_screenshot.rect());
    if (visible != source) {
        painter.fillRect(lens, Qt::black);
    }
    const QPoint origin = lens.topLeft() - source.topLeft() * zoom;
    const QRect target(origin + visible.topLeft() * zoom,
                       visible.size() * zoom);
    painter.drawPixmap(target, m_screenshot, visible);

    // Leave the central pixel unobscured.
    const QRect focus(origin + pixel * zoom, QSize(zoom, zoom));
    const QRect horizontal(lens.left(), focus.top(), lens.width(), zoom);
    const QRect vertical(focus.left(), lens.top(), zoom, lens.height());
    const auto cross = (QRegion(horizontal) + vertical) - focus;
    for (const auto& arm : cross) {
        painter.fillRect(arm, m_color);
    }

    if (!m_square) {
        painter.setClipping(false);
        painter.setPen(QPen(m_borderColor, border * 2));
        painter.drawEllipse(QRectF(lens));
    }
}
