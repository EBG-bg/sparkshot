// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QPointer>
#include <QWidget>

class CaptureTool;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QVBoxLayout;
class SwatchButton;
namespace color_widgets {
class Color2DSlider;
class HueSlider;
}

constexpr int maxToolSize = 50;

// A non-modal child of the capture surface. Only the controls needed by
// the current tool are visible, and opening it does not grab the mouse.
class SidePanelWidget : public QWidget
{
    Q_OBJECT
public:
    explicit SidePanelWidget(QPixmap* screenshot, QWidget* parent);
    void showForButton(const QRect& anchor,
                       CaptureTool* tool,
                       bool expanded,
                       int layer,
                       int layerCount,
                       bool preferBelow,
                       const QRect& screen = {});
    bool expanded() const;

signals:
    void colorChanged(const QColor& color);
    void toolSizeChanged(int size);
    void displayGridChanged(bool display);
    void gridSizeChanged(int size);
    void moveLayer(int offset);
    void deleteLayer();

public slots:
    void onToolSizeChanged(int size);
    void onColorChanged(const QColor& color);
    void startColorGrab();

private:
    void positionPopup();
    void setExpanded(bool expanded);
    void toggleCustomColor();
    void createPalette();
    void createCustomColor();
    void syncCustomColor();
    void createGridOptions();
    void updateSwatches();
    void updatePreview();
    void hideEvent(QHideEvent* event) override;

    QPixmap* m_screenshot;
    QWidget* m_canvas;
    QVBoxLayout* m_layout;
    QRect m_anchor;
    QRect m_screen;
    bool m_preferBelow = false;
    int m_sizeOffset = 0;
    QColor m_color;
    QLabel* m_label;
    QSlider* m_slider;
    QSpinBox* m_number;
    SwatchButton* m_swatch;
    QWidget* m_mosaic;
    QWidget* m_palette = nullptr;
    QWidget* m_custom = nullptr;
    QLineEdit* m_hex = nullptr;
    color_widgets::Color2DSlider* m_sv = nullptr;
    color_widgets::HueSlider* m_hue = nullptr;
    QSpinBox* m_channels[3]{};
    QWidget* m_grid = nullptr;
    QList<SwatchButton*> m_chips;
    QPointer<CaptureTool> m_tool;
    QPointer<QWidget> m_extra;
    QWidget* m_layers;
    QPushButton* m_forward;
    QPushButton* m_backward;
};
