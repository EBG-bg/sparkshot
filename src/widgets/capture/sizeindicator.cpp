// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "sizeindicator.h"
#include "config/generalconf.h"

#include <QPainter>

SizeIndicator::SizeIndicator(QWidget& canvas, int position, int timeout)
  : m_canvas(canvas)
  , m_position(position)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(timeout);
    QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this] { hide(); });
}

QRect SizeIndicator::paintBounds() const
{
    // At fractional DPI the antialiased edge can extend beyond the rounded
    // update rectangle. Include the fringe on both the old and new frame.
    return m_label.isEmpty() ? QRect() : m_label.adjusted(-1, -1, 1, 1);
}

void SizeIndicator::hide()
{
    if (!m_label.isEmpty()) {
        m_timer.stop();
        m_canvas.update(paintBounds());
        m_label = {};
    }
}

void SizeIndicator::update(const QRect& selection,
                           const QRect& pixels,
                           const QRect& screen)
{
    if (m_position == GeneralConf::xywh_none) {
        return;
    }
    const auto previous = paintBounds();
    const auto bounds = screen.adjusted(4, 4, -4, -4);
    const auto area = selection.intersected(bounds);
    m_text = QStringLiteral("%1 × %2   (%3, %4)")
               .arg(pixels.width())
               .arg(pixels.height())
               .arg(pixels.left())
               .arg(pixels.top());
    const auto fm = m_canvas.fontMetrics();
    m_label.setSize({ fm.horizontalAdvance(m_text) + 18, fm.height() + 10 });

    if (m_position == GeneralConf::xywh_center) {
        m_label.moveCenter(area.center());
    } else {
        const bool right = m_position == GeneralConf::xywh_top_right ||
                           m_position == GeneralConf::xywh_bottom_right;
        const bool lower = m_position == GeneralConf::xywh_bottom_left ||
                           m_position == GeneralConf::xywh_bottom_right;
        const int x =
          right ? area.right() - m_label.width() - 8 : area.left() + 9;
        int y = lower ? area.bottom() - m_label.height() - 8 : area.top() + 9;
        if (area.width() < m_label.width() + 20 ||
            area.height() < m_label.height() + 20) {
            y = area.top() - m_label.height() - 8;
            if (y < bounds.top()) {
                y = area.bottom() + 8;
            }
        }
        m_label.moveTo(x, y);
    }
    m_label.moveTo(
      qBound(bounds.left(),
             m_label.left(),
             qMax(bounds.left(), bounds.right() + 1 - m_label.width())),
      qBound(bounds.top(),
             m_label.top(),
             qMax(bounds.top(), bounds.bottom() + 1 - m_label.height())));

    const auto current = paintBounds();
    if (!previous.isEmpty() && previous != current) {
        m_canvas.update(previous);
    }
    m_canvas.update(current);
    if (m_timer.interval() > 0) {
        m_timer.start();
    }
}

void SizeIndicator::paint(QPainter& painter, const QRegion& dirty) const
{
    if (!dirty.intersects(paintBounds())) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(22, 31, 44, 218));
    painter.drawRoundedRect(m_label, 5, 5);
    painter.setPen(Qt::white);
    painter.drawText(m_label, Qt::AlignCenter, m_text);
    painter.restore();
}
