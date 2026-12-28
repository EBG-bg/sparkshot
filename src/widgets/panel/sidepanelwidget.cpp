// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "sidepanelwidget.h"
#include "QtColorWidgets/color_2d_slider.hpp"
#include "QtColorWidgets/hue_slider.hpp"
#include "colorgrabwidget.h"
#include "tools/capturetool.h"
#include "tools/text/texttool.h"
#include "utils/colorutils.h"
#include "utils/pathinfo.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
QHBoxLayout* row(QWidget* parent = nullptr)
{
    auto* layout = new QHBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    return layout;
}

QPushButton* action(QWidget* parent, const QString& name)
{
    auto* button = new QPushButton(name, parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setMinimumHeight(30);
    return button;
}

class MosaicPreview final : public QWidget
{
public:
    MosaicPreview(QSpinBox* strength, QWidget* parent)
      : QWidget(parent)
      , m_strength(strength)
    {
        setFixedSize(36, 26);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const int block = qBound(2, 2 + m_strength->value() / 4, 14);
        for (int y = 0; y < height(); y += block) {
            for (int x = 0; x < width(); x += block) {
                const int value = ((x / block) + 2 * (y / block)) % 3;
                painter.fillRect(
                  x,
                  y,
                  block,
                  block,
                  QColor(77 + value * 56, 100 + value * 53, 130 + value * 44));
            }
        }
    }

private:
    const QSpinBox* m_strength;
};
}

// Paint the current colour directly. Creating a new QIcon for every mouse
// movement fills Qt's global pixmap cache with intermediate colours.
class SwatchButton final : public QPushButton
{
public:
    enum Kind
    {
        Current,
        Preset,
        Spectrum
    };

    SwatchButton(QWidget* parent, Kind kind, const QColor& color = {})
      : QPushButton(parent)
      , m_kind(kind)
      , m_color(color)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(kind == Current ? QSize(50, 32) : QSize(30, 30));
    }

    void refresh(const QColor& color, bool expanded = false)
    {
        const bool marked = m_kind == Current ? expanded : m_color == color;
        if (m_marked != marked || (m_kind == Current && m_color != color)) {
            m_marked = marked;
            if (m_kind == Current) {
                m_color = color;
            }
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPushButton::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width() / 2., height() / 2.);
        if (m_kind == Spectrum) {
            QLinearGradient gradient(-10, -10, 10, 10);
            for (int i = 0; i <= 6; ++i) {
                gradient.setColorAt(i / 6.,
                                    QColor::fromHsv(i * 60 % 360, 204, 242));
            }
            p.setPen(Qt::NoPen);
            p.setBrush(gradient);
            p.drawRoundedRect(QRectF(-10, -10, 20, 20), 3.5, 3.5);
            return;
        }
        p.setBrush(m_color);
        p.setPen(QColor(90, 100, 110, 80));
        p.drawRoundedRect(
          QRectF(m_kind == Current ? -17 : -10, -10, 20, 20), 4, 4);
        if (m_kind == Current) {
            p.setPen(QPen(palette().windowText().color(),
                          1.5,
                          Qt::SolidLine,
                          Qt::RoundCap,
                          Qt::RoundJoin));
            const int dir = m_marked ? 1 : -1;
            const QPoint points[] = { { 8, -dir },
                                      { 12, dir * 2 },
                                      { 16, -dir } };
            p.drawPolyline(points, 3);
        } else if (m_marked) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor("#489ad9"), 1.5));
            p.drawRoundedRect(QRectF(-13, -13, 26, 26), 6, 6);
        }
    }

private:
    const Kind m_kind;
    QColor m_color;
    bool m_marked = false;
};

SidePanelWidget::SidePanelWidget(QPixmap* screenshot, QWidget* parent)
  : QWidget(parent)
  , m_screenshot(screenshot)
  , m_canvas(parent)
  , m_layout(new QVBoxLayout(this))
{
    setObjectName(QStringLiteral("sparkshotToolSettings"));
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    m_layout->setContentsMargins(12, 9, 12, 9);
    auto panelFont = font();
    if (panelFont.pointSizeF() > 0 && panelFont.pointSizeF() < 10) {
        panelFont.setPointSize(10);
        setFont(panelFont);
    }
    m_layout->setSpacing(7);
    const bool dark = ColorUtils::colorIsDark(palette().window().color());
    setStyleSheet(
      QStringLiteral(
        "QWidget#sparkshotToolSettings {background:%1; border:1px solid %2;"
        " border-radius:9px;}"
        "QPushButton {border:none; border-radius:5px; padding:0 6px;}"
        "QPushButton:hover,QPushButton:checked "
        "{background:rgba(91,168,232,48);}"
        "QPushButton:pressed {background:rgba(91,168,232,80);}"
        "QSpinBox,QLineEdit,QComboBox {background:%3; border:1px solid %2;"
        " padding:3px; border-radius:5px;}"
        "QLineEdit:focus,QSpinBox:focus {border-color:#599dd8;}"
        "QSlider#toolSize::groove:horizontal {height:5px; border-radius:2px; "
        "background:%2;}"
        "QSlider#toolSize::sub-page:horizontal {background:#65afe8; "
        "border-radius:2px;}"
        "QSlider#toolSize::handle:horizontal {width:15px; margin:-6px 0;"
        " background:white; border:1px solid #80b9e7; border-radius:8px;}"
        "QSlider#toolSize::handle:horizontal:hover {border-color:#2678c4;}"
        "QPushButton#deleteLayer {color:%4;}")
        .arg(dark ? "#252c37" : "#ffffff",
             dark ? "#495463" : "#d9e0e8",
             dark ? "#303a49" : "#f6f8fb",
             dark ? "#ff9696" : "#b93737"));

    auto* tools = row();
    m_label = new QLabel(this);
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setObjectName("toolSize");
    m_slider->setRange(1, maxToolSize);
    m_slider->setMinimumSize(132, 30);
    m_slider->setFocusPolicy(Qt::NoFocus);
    m_number = new QSpinBox(this);
    m_number->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_number->setRange(1, maxToolSize);
    m_number->setAlignment(Qt::AlignCenter);
    m_number->setFixedWidth(
      qMax(38, fontMetrics().horizontalAdvance("50") + 18));
    m_number->setKeyboardTracking(false);
    m_swatch = new SwatchButton(this, SwatchButton::Current);
    m_swatch->setObjectName("colorMenu");
    m_swatch->setToolTip(tr("Choose color"));
    m_swatch->setAccessibleName(m_swatch->toolTip());
    m_mosaic = new MosaicPreview(m_number, this);
    m_mosaic->hide();
    tools->addWidget(m_label);
    tools->addSpacing(4);
    tools->addWidget(m_slider, 1);
    tools->addWidget(m_number);
    tools->addWidget(m_swatch);
    tools->addWidget(m_mosaic);
    m_layout->addLayout(tools);

    connect(m_swatch, &QPushButton::clicked, this, [this] {
        setExpanded(!expanded());
        positionPopup();
    });
    connect(m_slider,
            &QSlider::valueChanged,
            this,
            &SidePanelWidget::toolSizeChanged);
    connect(m_number, &QSpinBox::valueChanged, this, [this](int value) {
        emit toolSizeChanged(value - m_sizeOffset);
    });

    m_layers = new QWidget(this);
    auto* layers = row(m_layers);
    m_forward = action(m_layers, tr("Bring forward"));
    m_backward = action(m_layers, tr("Send backward"));
    auto* remove = action(m_layers, tr("Delete"));
    remove->setObjectName("deleteLayer");
    layers->addWidget(m_forward);
    layers->addWidget(m_backward);
    layers->addWidget(remove);
    connect(
      m_forward, &QPushButton::clicked, this, [this] { emit moveLayer(1); });
    connect(
      m_backward, &QPushButton::clicked, this, [this] { emit moveLayer(-1); });
    connect(remove, &QPushButton::clicked, this, &SidePanelWidget::deleteLayer);
    m_layers->hide();
    m_layout->addWidget(m_layers);
    hide();
}

void SidePanelWidget::showForButton(const QRect& anchor,
                                    CaptureTool* tool,
                                    bool open,
                                    int layer,
                                    int layerCount,
                                    bool preferBelow,
                                    const QRect& screen)
{
    m_anchor = anchor;
    m_screen = screen;
    m_preferBelow = preferBelow;
    const auto type = tool ? tool->type() : CaptureTool::NONE;
    const bool mosaic = type == CaptureTool::TYPE_PIXELATE;
    const bool invert = type == CaptureTool::TYPE_INVERT;
    m_label->setText(mosaic                                  ? tr("Strength")
                     : type == CaptureTool::TYPE_TEXT        ? tr("Text size")
                     : type == CaptureTool::TYPE_CIRCLECOUNT ? tr("Size")
                                                             : tr("Thickness"));
    m_sizeOffset = type == CaptureTool::TYPE_TEXT ? TextTool::basePointSize : 0;
    {
        const QSignalBlocker blocker(m_number);
        m_number->setRange(1 + m_sizeOffset, maxToolSize + m_sizeOffset);
        m_number->setValue(m_slider->value() + m_sizeOffset);
    }
    m_slider->setAccessibleName(m_label->text());
    m_number->setAccessibleName(m_label->text());
    m_slider->setVisible(!invert);
    m_label->setVisible(!invert);
    m_number->setVisible(!invert);
    m_mosaic->setVisible(mosaic);
    m_swatch->setVisible(!mosaic && !invert);
    m_layers->setVisible(layer >= 0);
    m_forward->setEnabled(layer >= 0 && layer + 1 < layerCount);
    m_backward->setEnabled(layer > 0);

    if (m_tool != tool || !tool) {
        delete m_extra;
        m_tool = tool;
    }
    setExpanded(open);
    positionPopup();
    show();
    raise();
}

bool SidePanelWidget::expanded() const
{
    return m_swatch->isHidden() || (m_palette && !m_palette->isHidden());
}

void SidePanelWidget::setExpanded(bool open)
{
    open = open && !m_swatch->isHidden();
    if (open && !m_palette) {
        createPalette();
    }
    if (m_palette) {
        m_palette->setVisible(open);
    }
    // The font list and arrow presets are only needed in the expanded view.
    if (open && !m_extra && m_tool && m_layers->isHidden() &&
        (m_tool->type() == CaptureTool::TYPE_ARROW ||
         m_tool->type() == CaptureTool::TYPE_TEXT)) {
        m_extra = m_tool->configurationWidget();
        if (m_extra) {
            m_extra->layout()->setContentsMargins(0, 0, 0, 0);
            m_layout->insertWidget(0, m_extra);
        }
    }
    if (m_extra) {
        m_extra->setVisible(open);
    }
    if (open && !m_tool && !m_grid) {
        createGridOptions();
    }
    if (m_grid) {
        m_grid->setVisible(open && !m_tool);
    }
    if (m_custom) {
        m_custom->hide();
    }
    updateSwatches();
    updatePreview();
}

void SidePanelWidget::positionPopup()
{
    const QRect bounds =
      (m_screen.isValid() ? m_screen : parentWidget()->rect())
        .adjusted(4, 4, -4, -4);
    if (m_palette && !m_palette->isHidden()) {
        auto* strip = m_palette->layout();
        const int available = bounds.width() -
                              m_layout->contentsMargins().left() -
                              m_layout->contentsMargins().right();
        const int count = strip->count();
        const int width = qBound(24, available / count, 30);
        strip->setSpacing(
          qBound(0, (available - width * count) / (count - 1), 3));
        for (int i = 0; i < count; ++i) {
            strip->itemAt(i)->widget()->setFixedWidth(width);
        }
    }
    m_layout->invalidate();
    adjustSize();
    if (m_custom && !m_custom->isHidden()) {
        const int room = qMax(m_anchor.top() - bounds.top(),
                              bounds.bottom() - m_anchor.bottom()) -
                         6;
        const int otherControls = height() - m_sv->height();
        const int planeHeight = qBound(48, room - otherControls, 135);
        if (m_sv->height() != planeHeight) {
            m_sv->setFixedHeight(planeHeight);
            m_custom->layout()->activate();
            adjustSize();
        }
    }
    const int x = m_anchor.center().x() - width() / 2;
    const int above = m_anchor.top() - height() - 6;
    const int below = m_anchor.bottom() + 7;
    const bool roomBelow = below + height() <= bounds.bottom() + 1;
    const int y =
      (m_preferBelow && roomBelow) || above < bounds.top() ? below : above;
    move(qBound(
           bounds.left(), x, qMax(bounds.left(), bounds.right() + 1 - width())),
         qBound(bounds.top(),
                y,
                qMax(bounds.top(), bounds.bottom() + 1 - height())));
}

void SidePanelWidget::createPalette()
{
    m_palette = new QWidget(this);
    auto* paletteRow = row(m_palette);
    paletteRow->setSpacing(3);
    for (const auto* hex : { "#ff0000",
                             "#ffae25",
                             "#83c936",
                             "#0399ff",
                             "#8861ce",
                             "#ffffff",
                             "#89919c",
                             "#000000" }) {
        const QColor color(hex);
        auto* chip = new SwatchButton(m_palette, SwatchButton::Preset, color);
        chip->setToolTip(color.name());
        chip->setAccessibleName(color.name());
        connect(chip, &QPushButton::clicked, this, [this, color] {
            emit colorChanged(color);
        });
        m_chips.append(chip);
        paletteRow->addWidget(chip);
    }
    auto* custom = new SwatchButton(m_palette, SwatchButton::Spectrum);
    custom->setObjectName("customColor");
    custom->setToolTip(tr("Custom color"));
    custom->setAccessibleName(custom->toolTip());
    paletteRow->addWidget(custom);
    connect(
      custom, &QPushButton::clicked, this, &SidePanelWidget::toggleCustomColor);

    const bool dark = ColorUtils::colorIsDark(palette().window().color());
    auto* grab = action(m_palette, {});
    grab->setFixedSize(30, 30);
    grab->setIcon(
      QIcon((dark ? PathInfo::whiteIconPath() : PathInfo::blackIconPath()) +
            QStringLiteral("colorize.svg")));
    grab->setIconSize(QSize(18, 18));
    grab->setToolTip(tr("Grab Color"));
    grab->setAccessibleName(grab->toolTip());
    connect(
      grab, &QPushButton::clicked, this, &SidePanelWidget::startColorGrab);
    paletteRow->addWidget(grab);
    m_layout->insertWidget(0, m_palette);
}

void SidePanelWidget::createCustomColor()
{
    m_custom = new QWidget(this);
    auto* layout = new QVBoxLayout(m_custom);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    m_sv = new color_widgets::Color2DSlider(m_custom);
    m_sv->setFixedHeight(135);
    m_sv->setMinimumWidth(1);
    m_sv->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_hue = new color_widgets::HueSlider(Qt::Horizontal, m_custom);
    m_hue->setFixedHeight(24);
    m_hue->setFocusPolicy(Qt::NoFocus);
    connect(m_hue,
            &color_widgets::HueSlider::colorHueChanged,
            m_sv,
            &color_widgets::Color2DSlider::setHue);
    connect(m_sv,
            &color_widgets::Color2DSlider::colorChanged,
            this,
            [this](const QColor& color) {
                if (color.rgb() != m_color.rgb()) {
                    emit colorChanged(color.toRgb());
                }
            });
    layout->addWidget(m_sv);
    layout->addWidget(m_hue);
    auto* detail = row();
    m_hex = new QLineEdit(m_custom);
    m_hex->setAlignment(Qt::AlignCenter);
    m_hex->setPlaceholderText(QStringLiteral("#RRGGBB"));
    m_hex->setMaxLength(7);
    m_hex->setAccessibleName(tr("Custom color"));
    connect(m_hex, &QLineEdit::editingFinished, this, [this] {
        const QColor color(m_hex->text());
        if (color.isValid() && color != m_color) {
            emit colorChanged(color);
        }
        m_hex->setText(m_color.name());
    });
    m_hex->setMinimumWidth(fontMetrics().horizontalAdvance("#FFFFFF") + 16);
    m_hex->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    detail->addWidget(m_hex, 1);
    for (int i = 0; i < 3; ++i) {
        auto* channel = m_channels[i] = new QSpinBox(m_custom);
        channel->setRange(0, 255);
        channel->setButtonSymbols(QAbstractSpinBox::NoButtons);
        channel->setAlignment(Qt::AlignCenter);
        channel->setKeyboardTracking(false);
        channel->setFixedWidth(fontMetrics().horizontalAdvance("255") + 15);
        const QString label = QStringLiteral("RGB").mid(i, 1);
        channel->setAccessibleName(label);
        detail->addWidget(new QLabel(label, m_custom));
        detail->addWidget(channel);
        connect(channel, &QSpinBox::valueChanged, this, [this] {
            emit colorChanged(QColor(m_channels[0]->value(),
                                     m_channels[1]->value(),
                                     m_channels[2]->value()));
        });
    }
    layout->addLayout(detail);
    m_layout->insertWidget(0, m_custom);
    m_custom->hide();
}

void SidePanelWidget::syncCustomColor()
{
    const QSignalBlocker blockSV(m_sv);
    const QSignalBlocker blockHue(m_hue);
    if (m_sv->color().rgb() != m_color.rgb()) {
        const auto hue =
          m_color.hsvHueF() < 0 ? m_hue->colorHue() : m_color.hsvHueF();
        m_sv->setColor(
          QColor::fromHsvF(hue, m_color.saturationF(), m_color.valueF()));
        m_hue->setColorHue(hue);
    }
    m_hex->setText(m_color.name());
    const int values[] = { m_color.red(), m_color.green(), m_color.blue() };
    for (int i = 0; i < 3; ++i) {
        const QSignalBlocker blocker(m_channels[i]);
        m_channels[i]->setValue(values[i]);
    }
}

void SidePanelWidget::createGridOptions()
{
    m_grid = new QWidget(this);
    auto* detail = row(m_grid);
    auto* grid = new QCheckBox(tr("Display grid"), m_grid);
    auto* gridSize = new QSpinBox(m_grid);
    gridSize->setRange(5, 50);
    gridSize->setSingleStep(5);
    gridSize->setValue(10);
    gridSize->setSuffix(" px");
    gridSize->setEnabled(false);
    connect(grid, &QCheckBox::toggled, gridSize, &QWidget::setEnabled);
    connect(
      grid, &QCheckBox::toggled, this, &SidePanelWidget::displayGridChanged);
    connect(gridSize,
            &QSpinBox::valueChanged,
            this,
            &SidePanelWidget::gridSizeChanged);
    detail->addWidget(grid);
    detail->addStretch();
    detail->addWidget(gridSize);
    m_layout->addWidget(m_grid);
}

void SidePanelWidget::toggleCustomColor()
{
    if (!m_custom) {
        createCustomColor();
    }
    const bool open = m_custom->isHidden();
    if (m_extra) {
        m_extra->setVisible(!open);
    }
    if (m_grid) {
        m_grid->setVisible(!open && !m_tool);
    }
    m_custom->setVisible(open);
    if (open) {
        syncCustomColor();
    }
    positionPopup();
}

void SidePanelWidget::onColorChanged(const QColor& color)
{
    if (m_color == color) {
        return;
    }
    m_color = color;
    if (isVisible()) {
        updatePreview();
        updateSwatches();
    }
    if (m_custom && m_custom->isVisible()) {
        syncCustomColor();
    }
}

void SidePanelWidget::onToolSizeChanged(int size)
{
    const QSignalBlocker sliderBlocker(m_slider);
    const QSignalBlocker spinBlocker(m_number);
    m_slider->setValue(size);
    m_number->setValue(size + m_sizeOffset);
    if (!m_mosaic->isHidden()) {
        updatePreview();
    }
}

void SidePanelWidget::updatePreview()
{
    if (!m_mosaic->isHidden()) {
        m_mosaic->update();
    } else if (!m_swatch->isHidden()) {
        m_swatch->refresh(m_color, expanded());
    }
}

void SidePanelWidget::updateSwatches()
{
    if (!m_palette || m_palette->isHidden()) {
        return;
    }
    for (auto* button : m_chips) {
        button->refresh(m_color);
    }
}

void SidePanelWidget::startColorGrab()
{
    const bool reopen = isVisible();
    hide();
    auto* grabber = new ColorGrabWidget(m_screenshot, m_canvas);
    const auto restore = [this, reopen] {
        if (reopen) {
            show();
            raise();
            updateSwatches();
            updatePreview();
        }
    };
    connect(grabber,
            &ColorGrabWidget::colorGrabbed,
            this,
            [this, restore](const QColor& color) {
                restore();
                if (color.isValid()) {
                    emit colorChanged(color);
                }
            });
    connect(grabber, &ColorGrabWidget::grabAborted, this, restore);
    grabber->startGrabbing();
}

void SidePanelWidget::hideEvent(QHideEvent* event)
{
    m_number->clearFocus();
    if (m_hex) {
        m_hex->clearFocus();
    }
    QWidget::hideEvent(event);
}
