#pragma once

#include <QPixmap>
#include <QWidget>

class MagnifierWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MagnifierWidget(const QPixmap& p,
                             const QColor& c,
                             bool isSquare,
                             QWidget* parent = nullptr);
    // Both arguments use the capture widget's local logical coordinates.
    void updatePosition(const QPointF& pos, const QRect& screenBounds = {});

protected:
    void paintEvent(QPaintEvent*) override;

private:
    bool m_square;
    QColor m_color;
    QColor m_borderColor;
    QPixmap m_screenshot;
    QPoint m_pixel;
};
