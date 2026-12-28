// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QTimer>
#include <QWidget>
#include <optional>

class SelectionWidget : public QWidget
{
    Q_OBJECT
public:
    enum SideType
    {
        NO_SIDE = 0,
        TOP_SIDE = 0b0001,
        BOTTOM_SIDE = 0b0010,
        RIGHT_SIDE = 0b0100,
        LEFT_SIDE = 0b1000,
        TOPLEFT_SIDE = TOP_SIDE | LEFT_SIDE,
        BOTTOMLEFT_SIDE = BOTTOM_SIDE | LEFT_SIDE,
        TOPRIGHT_SIDE = TOP_SIDE | RIGHT_SIDE,
        BOTTOMRIGHT_SIDE = BOTTOM_SIDE | RIGHT_SIDE,
        CENTER = 0b10000,
    };

    explicit SelectionWidget(QColor c, QWidget* parent = nullptr);

    SideType getMouseSide(const QPoint& mousePos) const;
    void setWindowRegions(const QList<QRect>& regions, const QPoint& cursor);
    QRect preview() const { return m_preview; }
    void previewAt(const QPoint& pos);
    void setBorder(const QColor& color, int width);
    void drawBorder(QPainter& painter, const QRect& area) const;
    void setCaptureBounds(const QRect& bounds) { m_bounds = bounds; }
    QRect captureBounds() const;
    QPoint cursorPosition(const QPoint& fallback) const
    {
        return m_eventPosition.value_or(fallback);
    }

    void setIgnoreMouse(bool ignore);
    void setIdleCentralCursor(const QCursor& cursor);

    void setSelectionRect(const QRect& r);
    void lockToCanvas();
    QRect selectionRect() const { return m_selectionRect; }

protected:
    bool eventFilter(QObject*, QEvent*) override;
    void parentMousePressEvent(QMouseEvent* e);
    void parentMouseReleaseEvent(QMouseEvent* e);
    void parentMouseMoveEvent(QMouseEvent* e);

    void paintEvent(QPaintEvent*) override;

    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

signals:
    void geometryChanged();
    void geometrySettled();
    void visibilityChanged();

public slots:
    void updateColor(const QColor& c);

    void moveLeft();
    void moveRight();
    void moveUp();
    void moveDown();

    void resizeLeft();
    void resizeRight();
    void resizeUp();
    void resizeDown();

    void symResizeLeft();
    void symResizeRight();
    void symResizeUp();
    void symResizeDown();

private:
    void dragTo(const QPoint& pos);
    QList<QRect> m_regions;
    QRect m_preview;
    bool m_pendingClick = false;

    void updateAreas();
    void updateCursor();
    QRect boundedMove(QRect target) const;
    void setGeometryByKeyboard(const QRect& r);

    QTimer m_keySettleTimer;
    QRect m_selectionRect;
    QRect m_bounds;
    std::optional<QPoint> m_eventPosition;

    QColor m_color;
    QColor m_border;
    int m_borderWidth = 2;
    QPoint m_areaOffset;
    QPoint m_handleOffset;

    QPoint m_dragStartPos;
    SideType m_activeSide;
    QCursor m_idleCentralCursor;
    bool m_ignoreMouse;
    bool m_locked = false;
    bool m_pressed = false;
    float m_aspectRatio;

    // naming convention for handles
    // T top, B bottom, R Right, L left
    // 2 letters: a corner
    // 1 letter: the handle on the middle of the corresponding side
    QRect m_TLHandle, m_TRHandle, m_BLHandle, m_BRHandle;
    QRect m_LHandle, m_THandle, m_RHandle, m_BHandle;

    QRect m_TLArea, m_TRArea, m_BLArea, m_BRArea;
    QRect m_LArea, m_TArea, m_RArea, m_BArea;
};
