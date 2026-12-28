// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "selectionwidget.h"
#include "utils/globalvalues.h"

#include <QApplication>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScopedValueRollback>
#include <QTimer>
#include <utility>

namespace {
QRegion changedArea(const QRect& from, const QRect& to, int margin)
{
    const QMargins padding(margin, margin, margin, margin);
    // Both frames and the shade between them change. Their common interior
    // still shows the same pixels of the frozen desktop.
    const QRect common = from.intersected(to).marginsRemoved(padding);
    return (QRegion(from.marginsAdded(padding)) + to.marginsAdded(padding)) -
           common;
}
}

SelectionWidget::SelectionWidget(QColor c, QWidget* parent)
  : QWidget(parent)
  , m_color(std::move(c))
  , m_border(m_color)
  , m_activeSide(NO_SIDE)
  , m_ignoreMouse(false)
  , m_aspectRatio(1)
{
    // prevents this widget from consuming CaptureToolButton mouse events
    setAttribute(Qt::WA_TransparentForMouseEvents);
    parent->installEventFilter(this);

    // Keep this transparent overlay fixed. Moving a full-sized child on
    // every drag forces Qt to invalidate the entire selected area.
    resize(parent->size());

    m_keySettleTimer.setSingleShot(true);
    connect(&m_keySettleTimer,
            &QTimer::timeout,
            this,
            &SelectionWidget::geometrySettled);

    int sideVal = GlobalValues::buttonBaseSize() * 0.6;
    const int handleSide = 9;
    const QRect areaRect(0, 0, sideVal, sideVal);

    const QRect handleRect(0, 0, handleSide, handleSide);
    m_TLHandle = m_TRHandle = m_BLHandle = m_BRHandle = m_LHandle = m_THandle =
      m_RHandle = m_BHandle = handleRect;
    m_TLArea = m_TRArea = m_BLArea = m_BRArea = areaRect;

    m_areaOffset = QPoint(-sideVal / 2, -sideVal / 2);
    m_handleOffset = QPoint(-handleSide / 2, -handleSide / 2);
}

/**
 * @brief Get the side where the mouse cursor is.
 * @param mousePos Mouse cursor position relative to the parent widget.
 */
SelectionWidget::SideType SelectionWidget::getMouseSide(
  const QPoint& mousePos) const
{
    if (!isVisible()) {
        return NO_SIDE;
    }
    if (m_locked) {
        return CENTER;
    }
    const auto& localPos = mousePos;
    if (m_TLArea.contains(localPos)) {
        return TOPLEFT_SIDE;
    } else if (m_TRArea.contains(localPos)) {
        return TOPRIGHT_SIDE;
    } else if (m_BLArea.contains(localPos)) {
        return BOTTOMLEFT_SIDE;
    } else if (m_BRArea.contains(localPos)) {
        return BOTTOMRIGHT_SIDE;
    } else if (m_LArea.contains(localPos)) {
        return LEFT_SIDE;
    } else if (m_TArea.contains(localPos)) {
        return TOP_SIDE;
    } else if (m_RArea.contains(localPos)) {
        return RIGHT_SIDE;
    } else if (m_BArea.contains(localPos)) {
        return BOTTOM_SIDE;
    } else if (m_selectionRect.contains(localPos)) {
        return CENTER;
    } else {
        return NO_SIDE;
    }
}

// helper function
SelectionWidget::SideType getProperSide(SelectionWidget::SideType side,
                                        const QRect& r)
{
    using SideType = SelectionWidget::SideType;
    int intSide = side;
    if (r.right() < r.left()) {
        intSide ^= SideType::LEFT_SIDE;
        intSide ^= SideType::RIGHT_SIDE;
    }
    if (r.bottom() < r.top()) {
        intSide ^= SideType::TOP_SIDE;
        intSide ^= SideType::BOTTOM_SIDE;
    }

    return (SideType)intSide;
}

void SelectionWidget::setIgnoreMouse(bool ignore)
{
    if (m_ignoreMouse != ignore) {
        m_ignoreMouse = ignore;
        m_pressed = false;
        m_activeSide = NO_SIDE;
        updateCursor();
    }
}

/**
 * Set the cursor that will be active when the mouse is inside the selection and
 * the mouse is not clicked.
 */
void SelectionWidget::setIdleCentralCursor(const QCursor& cursor)
{
    m_idleCentralCursor = cursor;
}

void SelectionWidget::setSelectionRect(const QRect& r)
{
    if (m_selectionRect == r) {
        return;
    }
    const auto previous = m_selectionRect;
    m_selectionRect = r;
    updateAreas();
    updateCursor();
    if (isVisible()) {
        parentWidget()->update(
          changedArea(previous, r, qMax(m_THandle.width(), m_borderWidth)));
        emit geometryChanged();
    }
}

bool SelectionWidget::eventFilter(QObject* obj, QEvent* event)
{
    if (event->type() == QEvent::Resize) {
        resize(parentWidget()->size());
    }
    if (event->type() == QEvent::MouseButtonPress && isVisible() &&
        m_bounds.isValid()) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton &&
            !m_bounds.contains(mouse->pos())) {
            return true;
        }
    }
    if (m_ignoreMouse) {
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        parentMousePressEvent(static_cast<QMouseEvent*>(event));
    } else if (event->type() == QEvent::MouseButtonRelease ||
               event->type() == QEvent::MouseMove) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        // Geometry signals run before the editor receives this event. Use
        // the endpoint to place controls without advancing the drawing tool.
        QScopedValueRollback position(m_eventPosition,
                                      std::optional{ mouse->pos() });
        if (event->type() == QEvent::MouseButtonRelease) {
            parentMouseReleaseEvent(mouse);
        } else {
            parentMouseMoveEvent(mouse);
        }
    }
    return false;
}

void SelectionWidget::lockToCanvas()
{
    m_locked = true;
    m_selectionRect = parentWidget()->rect();
    m_keySettleTimer.stop();
    parentWidget()->removeEventFilter(this);
    // Leave navigation keys to the scroll area.
    setEnabled(false);
    setCursor(Qt::ArrowCursor);
}

void SelectionWidget::setWindowRegions(const QList<QRect>& regions,
                                       const QPoint& cursor)
{
    m_regions = regions;
    previewAt(cursor);
}

void SelectionWidget::previewAt(const QPoint& pos)
{
    QRect next;
    for (const auto& region : m_regions) {
        if (region.contains(pos)) {
            next = region;
            break;
        }
    }
    if (m_preview != next) {
        parentWidget()->update(changedArea(m_preview, next, m_borderWidth));
        m_preview = next;
    }
}

void SelectionWidget::parentMousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        return;
    }

    m_keySettleTimer.stop();
    m_pressed = true;
    m_dragStartPos = e->pos();
    m_pendingClick = !isVisible() && !m_regions.isEmpty();
    if (m_pendingClick) {
        previewAt(m_dragStartPos);
        m_pendingClick = m_preview.isValid();
    }
    m_activeSide = getMouseSide(e->pos());
    if ((float)m_selectionRect.height() > 0) {
        m_aspectRatio =
          (float)m_selectionRect.width() / (float)m_selectionRect.height();
    }
}

void SelectionWidget::parentMouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !m_pressed) {
        return;
    }
    m_pressed = false;
    // Windows can coalesce all the move events of a quick drag.
    if (e->pos() != m_dragStartPos) {
        dragTo(e->pos());
    }
    if (m_pendingClick) {
        m_pendingClick = false;
        show();
        setSelectionRect(m_preview);
    }
    // Clicking outside clears the selection. Dragging to a screen edge keeps
    // it.
    if (!m_activeSide && !getMouseSide(e->pos())) {
        hide();
    }

    m_activeSide = NO_SIDE;
    updateCursor();
    emit geometrySettled();
}

void SelectionWidget::parentMouseMoveEvent(QMouseEvent* e)
{
    updateCursor();

    if (e->buttons() != Qt::LeftButton) {
        if (!isVisible() && e->buttons() == Qt::NoButton) {
            previewAt(e->pos());
        }
        return;
    }

    if (m_pressed) {
        dragTo(e->pos());
    }
}

void SelectionWidget::dragTo(const QPoint& point)
{
    const auto bounds = captureBounds();
    const QPoint pos(qBound(bounds.left(), point.x(), bounds.right()),
                     qBound(bounds.top(), point.y(), bounds.bottom()));
    if (m_pendingClick) {
        if ((pos - m_dragStartPos).manhattanLength() < 4) {
            return;
        }
        m_pendingClick = false;
    }

    auto geom = m_selectionRect;
    if (!isVisible() || !m_activeSide) {
        // Start at the press, even if the first move is already at the end.
        geom = QRect(m_dragStartPos, m_dragStartPos);
        m_activeSide = BOTTOMRIGHT_SIDE;
        show();
    }
    const SideType mouseSide = m_activeSide;
    bool symmetryMod = qApp->keyboardModifiers() & Qt::ShiftModifier;
    bool preserveAspect = qApp->keyboardModifiers() & Qt::ControlModifier;

    QPoint newTopLeft = geom.topLeft(), newBottomRight = geom.bottomRight();
    int oldLeft = newTopLeft.rx(), oldRight = newBottomRight.rx(),
        oldTop = newTopLeft.ry(), oldBottom = newBottomRight.ry();
    int &newLeft = newTopLeft.rx(), &newRight = newBottomRight.rx(),
        &newTop = newTopLeft.ry(), &newBottom = newBottomRight.ry();
    switch (mouseSide) {
        case TOPLEFT_SIDE:
            if (m_activeSide) {
                if (preserveAspect) {
                    if ((float)(oldRight - pos.x()) /
                          (float)(oldBottom - pos.y()) >
                        m_aspectRatio) {
                        /* width longer than expected width, hence increase
                         * height to compensate for the aspect ratio */
                        newLeft = pos.x();
                        newTop =
                          oldBottom -
                          (int)(((float)(oldRight - pos.x())) / m_aspectRatio);
                    } else {
                        /* height longer than expected height, hence increase
                         * width to compensate for the aspect ratio */
                        newTop = pos.y();
                        newLeft =
                          oldRight -
                          (int)(((float)(oldBottom - pos.y())) * m_aspectRatio);
                    }
                } else {
                    newTopLeft = pos;
                }
            }
            break;
        case BOTTOMRIGHT_SIDE:
            if (m_activeSide) {
                if (preserveAspect) {
                    if ((float)(pos.x() - oldLeft) / (float)(pos.y() - oldTop) >
                        m_aspectRatio) {
                        newRight = pos.x();
                        newBottom =
                          oldTop +
                          (int)(((float)(pos.x() - oldLeft)) / m_aspectRatio);
                    } else {
                        newBottom = pos.y();
                        newRight = oldLeft + (int)(((float)(pos.y() - oldTop)) *
                                                   m_aspectRatio);
                    }
                } else {
                    newBottomRight = pos;
                }
            }
            break;
        case TOPRIGHT_SIDE:
            if (m_activeSide) {
                if (preserveAspect) {
                    if ((float)(pos.x() - oldLeft) /
                          (float)(oldBottom - pos.y()) >
                        m_aspectRatio) {
                        newRight = pos.x();
                        newTop =
                          oldBottom -
                          (int)(((float)(pos.x() - oldLeft)) / m_aspectRatio);
                    } else {
                        newTop = pos.y();
                        newRight =
                          oldLeft +
                          (int)(((float)(oldBottom - pos.y())) * m_aspectRatio);
                    }
                } else {
                    newTop = pos.y();
                    newRight = pos.x();
                }
            }
            break;
        case BOTTOMLEFT_SIDE:
            if (m_activeSide) {
                if (preserveAspect) {
                    if ((float)(oldRight - pos.x()) /
                          (float)(pos.y() - oldTop) >
                        m_aspectRatio) {
                        newLeft = pos.x();
                        newBottom =
                          oldTop +
                          (int)(((float)(oldRight - pos.x())) / m_aspectRatio);
                    } else {
                        newBottom = pos.y();
                        newLeft = oldRight - (int)(((float)(pos.y() - oldTop)) *
                                                   m_aspectRatio);
                    }
                } else {
                    newBottom = pos.y();
                    newLeft = pos.x();
                }
            }
            break;
        case LEFT_SIDE:
            if (m_activeSide) {
                newLeft = pos.x();
                if (preserveAspect) {
                    /* By default bottom edge moves when dragging sides, this
                     * behavior feels natural */
                    newBottom = oldTop + (int)(((float)(oldRight - pos.x())) /
                                               m_aspectRatio);
                }
            }
            break;
        case RIGHT_SIDE:
            if (m_activeSide) {
                newRight = pos.x();
                if (preserveAspect) {
                    newBottom = oldTop + (int)(((float)(pos.x() - oldLeft)) /
                                               m_aspectRatio);
                }
            }
            break;
        case TOP_SIDE:
            if (m_activeSide) {
                newTop = pos.y();
                if (preserveAspect) {
                    /* By default right edge moves when dragging sides, this
                     * behavior feels natural */
                    newRight =
                      oldLeft +
                      (int)(((float)(oldBottom - pos.y()) * m_aspectRatio));
                }
            }
            break;
        case BOTTOM_SIDE:
            if (m_activeSide) {
                newBottom = pos.y();
                if (preserveAspect) {
                    newRight =
                      oldLeft +
                      (int)(((float)(pos.y() - oldTop) * m_aspectRatio));
                }
            }
            break;
        default:
            if (m_activeSide) {
                const auto moved =
                  boundedMove(geom.translated(pos - m_dragStartPos));
                m_dragStartPos += moved.topLeft() - geom.topLeft();
                setSelectionRect(moved);
            }
            return;
    }
    // finalize geometry change
    if (m_activeSide) {
        if (symmetryMod) {
            QPoint deltaTopLeft = newTopLeft - geom.topLeft();
            QPoint deltaBottomRight = newBottomRight - geom.bottomRight();
            newTopLeft = geom.topLeft() + deltaTopLeft - deltaBottomRight;
            newBottomRight =
              geom.bottomRight() + deltaBottomRight - deltaTopLeft;
        }
        geom = { newTopLeft, newBottomRight };
        // Both endpoints belong to the capture, including reverse drags.
        const auto selection = QRect(newTopLeft, newTopLeft)
                                 .united(QRect(newBottomRight, newBottomRight));
        setSelectionRect(selection.intersected(bounds));
        m_activeSide = getProperSide(m_activeSide, geom);
    }
    m_dragStartPos = pos;
}

void SelectionWidget::setBorder(const QColor& color, int width)
{
    m_border = color;
    m_borderWidth = width;
}

void SelectionWidget::drawBorder(QPainter& painter, const QRect& area) const
{
    if (area.isEmpty() || !m_border.alpha()) {
        return;
    }
    // A single inside fill keeps translucent corners uniform, even when the
    // chosen thickness is larger than half of a tiny selection.
    const int w = m_borderWidth;
    const auto inner = area.adjusted(w, w, -w, -w);
    painter.save();
    if (!inner.isEmpty()) {
        painter.setClipRegion(QRegion(area) - inner, Qt::IntersectClip);
    }
    painter.fillRect(area, m_border);
    painter.restore();
}

QRect SelectionWidget::captureBounds() const
{
    return m_bounds.isValid() ? m_bounds : parentWidget()->rect();
}

void SelectionWidget::paintEvent(QPaintEvent*)
{
    if (m_locked) {
        return;
    }
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    drawBorder(p, m_selectionRect);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(m_color.darker(122), 1.5));
    p.setBrush(Qt::white);
    for (const auto& rectangle : { m_TLHandle,
                                   m_TRHandle,
                                   m_BLHandle,
                                   m_BRHandle,
                                   m_LHandle,
                                   m_THandle,
                                   m_RHandle,
                                   m_BHandle }) {
        p.drawEllipse(rectangle);
    }
}

void SelectionWidget::showEvent(QShowEvent*)
{
    if (m_preview.isValid()) {
        parentWidget()->update(m_preview);
    }
    emit visibilityChanged();
}

void SelectionWidget::hideEvent(QHideEvent*)
{
    // Temporarily hiding the entire overlay during scrolling must preserve
    // the selection. Only an explicit selection reset clears its bounds.
    if (!isHidden()) {
        return;
    }
    m_selectionRect = {};
    m_bounds = {};
    m_pressed = false;
    m_keySettleTimer.stop();
    if (!m_regions.isEmpty()) {
        previewAt(parentWidget()->mapFromGlobal(QCursor::pos()));
        parentWidget()->update();
    }
    emit visibilityChanged();
}

void SelectionWidget::updateColor(const QColor& c)
{
    m_color = c;
    m_border = c;
}

void SelectionWidget::moveLeft()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(-1, 0, -1, 0));
}

void SelectionWidget::moveRight()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(1, 0, 1, 0));
}

void SelectionWidget::moveUp()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, -1, 0, -1));
}

void SelectionWidget::moveDown()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 1, 0, 1));
}

void SelectionWidget::resizeLeft()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 0, -1, 0));
}

void SelectionWidget::resizeRight()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 0, 1, 0));
}

void SelectionWidget::resizeUp()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 0, 0, -1));
}

void SelectionWidget::resizeDown()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 0, 0, 1));
}

void SelectionWidget::symResizeLeft()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(1, 0, -1, 0));
}

void SelectionWidget::symResizeRight()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(-1, 0, 1, 0));
}

void SelectionWidget::symResizeUp()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, -1, 0, 1));
}

void SelectionWidget::symResizeDown()
{
    setGeometryByKeyboard(m_selectionRect.adjusted(0, 1, 0, -1));
}

void SelectionWidget::updateAreas()
{
    const QRect r = m_selectionRect;
    m_TLArea.moveTo(r.topLeft() + m_areaOffset);
    m_TRArea.moveTo(r.topRight() + m_areaOffset);
    m_BLArea.moveTo(r.bottomLeft() + m_areaOffset);
    m_BRArea.moveTo(r.bottomRight() + m_areaOffset);

    m_LArea = QRect(m_TLArea.bottomLeft(), m_BLArea.topRight());
    m_TArea = QRect(m_TLArea.topRight(), m_TRArea.bottomLeft());
    m_RArea = QRect(m_TRArea.bottomLeft(), m_BRArea.topRight());
    m_BArea = QRect(m_BLArea.topRight(), m_BRArea.bottomLeft());

    m_TLHandle.moveTo(m_TLArea.center() + m_handleOffset);
    m_BLHandle.moveTo(m_BLArea.center() + m_handleOffset);
    m_TRHandle.moveTo(m_TRArea.center() + m_handleOffset);
    m_BRHandle.moveTo(m_BRArea.center() + m_handleOffset);
    m_LHandle.moveTo(m_LArea.center() + m_handleOffset);
    m_THandle.moveTo(m_TArea.center() + m_handleOffset);
    m_RHandle.moveTo(m_RArea.center() + m_handleOffset);
    m_BHandle.moveTo(m_BArea.center() + m_handleOffset);
}

void SelectionWidget::updateCursor()
{
    SideType mouseSide = m_activeSide;
    if (!m_activeSide) {
        mouseSide = getMouseSide(parentWidget()->mapFromGlobal(QCursor::pos()));
    }

    switch (mouseSide) {
        case TOPLEFT_SIDE:
            setCursor(Qt::SizeFDiagCursor);
            break;
        case BOTTOMRIGHT_SIDE:
            setCursor(Qt::SizeFDiagCursor);
            break;
        case TOPRIGHT_SIDE:
            setCursor(Qt::SizeBDiagCursor);
            break;
        case BOTTOMLEFT_SIDE:
            setCursor(Qt::SizeBDiagCursor);
            break;
        case LEFT_SIDE:
            setCursor(Qt::SizeHorCursor);
            break;
        case RIGHT_SIDE:
            setCursor(Qt::SizeHorCursor);
            break;
        case TOP_SIDE:
            setCursor(Qt::SizeVerCursor);
            break;
        case BOTTOM_SIDE:
            setCursor(Qt::SizeVerCursor);
            break;
        default:
            if (m_activeSide) {
                setCursor(Qt::ClosedHandCursor);
            } else {
                setCursor(m_idleCentralCursor);
                return;
            }
            break;
    }
}

QRect SelectionWidget::boundedMove(QRect target) const
{
    const auto bounds = captureBounds();
    target.setSize(target.size().boundedTo(bounds.size()));
    target.moveLeft(qBound(
      bounds.left(), target.left(), bounds.right() + 1 - target.width()));
    target.moveTop(qBound(
      bounds.top(), target.top(), bounds.bottom() + 1 - target.height()));
    return target;
}

void SelectionWidget::setGeometryByKeyboard(const QRect& r)
{
    const auto rectangle = r.size() == m_selectionRect.size()
                             ? boundedMove(r)
                             : r.intersected(captureBounds());
    if (rectangle.isEmpty() || rectangle == m_selectionRect) {
        return;
    }
    setSelectionRect(rectangle);
    m_keySettleTimer.start(160);
}
