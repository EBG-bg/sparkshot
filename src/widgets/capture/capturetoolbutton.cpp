// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturetoolbutton.h"
#include "tools/toolfactory.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPixmapCache>
#include <QToolTip>

CaptureToolButton::CaptureToolButton(CaptureTool::Type type, QWidget* parent)
  : QPushButton(parent)
  , m_tool(ToolFactory().CreateTool(type, this))
  , m_shortcut(ConfigHandler::getInstance()->shortcut(
      QVariant::fromValue(type).toString()))
{
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_NoMousePropagation);
    const int side = GlobalValues::buttonBaseSize();
    const auto name = m_tool->name();
    const int label =
      isPrimary() ? fontMetrics().horizontalAdvance(name) + 14 : 0;
    setFixedSize(side + label, side);
    setAccessibleName(name);
    updateToolTip();
    connect(this, &QPushButton::clicked, this, [this] {
        emit pressedButtonLeftClick(this);
    });
}

void CaptureToolButton::changeEvent(QEvent* event)
{
    QPushButton::changeEvent(event);
    if (event->type() == QEvent::EnabledChange &&
        m_tool->type() == CaptureTool::TYPE_SCROLL_CAPTURE) {
        updateToolTip();
    }
}

void CaptureToolButton::updateToolTip()
{
    auto description = m_tool->description();
    QString tooltip =
      QStringLiteral("<b>%1</b>").arg(accessibleName().toHtmlEscaped());
    if (isEnabled() && !m_shortcut.isEmpty()) {
        tooltip +=
          QStringLiteral("&nbsp;&nbsp;%1").arg(m_shortcut.toHtmlEscaped());
    }
    if (hasOptions()) {
        tooltip += QStringLiteral("<br>%1").arg(tr("Right-click for options"));
    } else if (m_tool->type() == CaptureTool::TYPE_SCROLL_CAPTURE) {
        if (!isEnabled()) {
            description =
              tr("Scrolling capture is limited to a single screen.");
        }
        tooltip += QStringLiteral("<br>%1").arg(description.toHtmlEscaped());
    }
    setToolTip(tooltip);
    setAccessibleDescription(description);
}

bool CaptureToolButton::isPrimary() const
{
    return m_tool->type() == CaptureTool::TYPE_ACCEPT ||
           m_tool->type() == CaptureTool::TYPE_COPY;
}

bool CaptureToolButton::hasOptions() const
{
    return m_tool->isSelectable() &&
           m_tool->type() != CaptureTool::TYPE_MOVESELECTION &&
           m_tool->type() != CaptureTool::TYPE_INVERT;
}

bool CaptureToolButton::requiresDesktop() const
{
    const auto type = m_tool->type();
    return type == CaptureTool::TYPE_MOVESELECTION ||
           type == CaptureTool::TYPE_SCROLL_CAPTURE ||
           type == CaptureTool::TYPE_PIN;
}

void CaptureToolButton::setActive(bool active, const QColor& contrast)
{
    m_contrast = contrast;
    m_active = active;
    update();
}

void CaptureToolButton::setColor(const QColor& color)
{
    m_accent = color;
    update();
}

void CaptureToolButton::paintEvent(QPaintEvent*)
{
    const auto type = m_tool->type();
    const bool dark = ColorUtils::colorIsDark(palette().window().color());
    const bool hover = underMouse() && isEnabled();
    const bool primary = isPrimary();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled()) {
        p.setOpacity(.32);
    }
    if (primary || m_active || hover || isDown()) {
        QColor fill = m_accent;
        if (primary) {
            fill.setAlpha(hover ? 255 : 185);
        } else if (m_active) {
            fill.setAlpha(dark ? 65 : 92);
        } else {
            fill.setAlpha(dark ? 40 : 48);
        }
        if (type == CaptureTool::TYPE_EXIT) {
            fill = QColor(240, 80, 80, 34);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 7, 7);
    }
    const QColor ink = primary    ? QColor("#123c61")
                       : m_active ? (dark ? m_accent : m_contrast.darker(135))
                       : type == CaptureTool::TYPE_EXIT && hover
                         ? QColor("#da4545")
                       : dark ? QColor("#eef2fa")
                              : QColor("#253245");
    if (primary) {
        const int cy = height() / 2;
        p.setPen(QPen(ink, 2.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPoint check[] = { { 13, cy }, { 19, cy + 6 }, { 30, cy - 6 } };
        p.drawPolyline(check, 3);
        auto font = p.font();
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.drawText(
          rect().adjusted(34, 0, -8, 0), Qt::AlignCenter, accessibleName());
        return;
    }

    // Rasterise and tint the SVG only on a state or device-scale change.
    const int side = qRound(height() * .60);
    const auto ratio = devicePixelRatioF();
    const QString key = QStringLiteral("sparkshot-tool-%1-%2-%3-%4")
                          .arg(int(type))
                          .arg(side)
                          .arg(ratio)
                          .arg(ink.rgba());
    QPixmap glyph;
    if (!QPixmapCache::find(key, &glyph)) {
        glyph = m_tool->icon(Qt::white, true).pixmap(QSize(side, side), ratio);
        if (!glyph.isNull()) {
            QPainter tint(&glyph);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(glyph.rect(), ink);
            tint.end();
            QPixmapCache::insert(key, glyph);
        }
    }
    const int offset = (height() - side) / 2;
    p.drawPixmap(QRect(offset, offset, side, side), glyph);
    if (m_active) {
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRoundedRect(QRectF(width() / 2 - 7, height() - 6, 14, 2), 1, 1);
    }
}

void CaptureToolButton::mousePressEvent(QMouseEvent* event)
{
    QToolTip::hideText();
    if (event->button() == Qt::RightButton) {
        emit pressedButtonRightClick(this);
        event->accept();
        return;
    }
    QPushButton::mousePressEvent(event);
}

void CaptureToolButton::enterEvent(QEnterEvent* event)
{
    QPushButton::enterEvent(event);
    QToolTip::showText(
      mapToGlobal(QPoint(width() / 2, height() - 4)), toolTip(), this, rect());
}

void CaptureToolButton::leaveEvent(QEvent* event)
{
    QToolTip::hideText();
    QPushButton::leaveEvent(event);
}

const QList<CaptureTool::Type>& CaptureToolButton::getIterableButtonTypes()
{
    using T = CaptureTool;
    static const QList<T::Type> types{ T::TYPE_PENCIL,
                                       T::TYPE_DRAWER,
                                       T::TYPE_ARROW,
                                       T::TYPE_SELECTION,
                                       T::TYPE_RECTANGLE,
                                       T::TYPE_CIRCLE,
                                       T::TYPE_MARKER,
                                       T::TYPE_TEXT,
                                       T::TYPE_CIRCLECOUNT,
                                       T::TYPE_PIXELATE,
                                       T::TYPE_INVERT,
                                       T::TYPE_MOVESELECTION,
                                       T::TYPE_UNDO,
                                       T::TYPE_REDO,
                                       T::TYPE_SIZEINCREASE,
                                       T::TYPE_SIZEDECREASE,
#ifdef ENABLE_IMGUR
                                       T::TYPE_IMAGEUPLOADER,
#endif
#if !defined(Q_OS_MACOS)
                                       T::TYPE_OPEN_APP,
#endif
#ifdef Q_OS_WIN
                                       T::TYPE_SCROLL_CAPTURE,
#endif
                                       T::TYPE_PIN,
                                       T::TYPE_SAVE,
                                       T::TYPE_EXIT,
                                       T::TYPE_COPY,
                                       T::TYPE_ACCEPT };
    return types;
}

int CaptureToolButton::getPriorityByButton(CaptureTool::Type type)
{
    const auto& types = getIterableButtonTypes();
    const int index = types.indexOf(type);
    return index < 0 ? types.size() : index;
}
