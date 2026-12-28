// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "config/generalconf.h"
#include "widgets/capture/sizeindicator.h"

#include <QApplication>
#include <QBackingStore>
#include <QPaintEvent>
#include <QPainter>

class Canvas : public QWidget
{
public:
    SizeIndicator indicator{ *this, GeneralConf::xywh_bottom_right, 0 };

    QImage frame() const
    {
        QApplication::processEvents();
        // grab() would repaint the widget, erasing the very trails we want
        // to detect. Read the previously presented pixels instead.
        auto* device = backingStore()->paintDevice();
        if (device->devType() != QInternal::Image) {
            qFatal("Expected an offscreen raster backing store");
        }
        return static_cast<QImage*>(device)->copy();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::white);
        indicator.paint(painter, event->region());
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (app.platformName() != "offscreen") {
        qFatal("Run this check with the Qt offscreen platform");
    }
    Canvas canvas;
    canvas.resize(700, 480);
    canvas.show();
    const auto blank = canvas.frame();
    const auto scale = canvas.devicePixelRatioF();
    for (bool small : { false, true }) {
        for (int i = 0; i < 160; ++i) {
            // The label is inside large selections and outside small ones.
            const QRect selection = small ? QRect(44 + i, 254 - i, 38, 25)
                                          : QRect(40, 60, 274 + i, 140 + i);
            const QRect pixels(selection.topLeft() * scale,
                               selection.size() * scale);
            canvas.indicator.update(selection, pixels, canvas.rect());
            app.processEvents();
        }
        const auto live = canvas.frame();
        canvas.repaint();
        if (live == blank || live != canvas.frame()) {
            qCritical() << "Stale label pixels at scale" << scale
                        << "small selection" << small;
            return 1;
        }
        canvas.indicator.hide();
        if (canvas.frame() != blank) {
            qCritical() << "Hiding the label left pixels at scale" << scale;
            return 1;
        }
    }
}
