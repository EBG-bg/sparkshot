// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "pixelatetool.h"
#include "utils/confighandler.h"

#include <QApplication>
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QSemaphore>
#include <QThreadPool>
#include <QVector>
#include <algorithm>
#include <array>
#include <random>

PixelateTool::PixelateTool(QObject* parent)
  : AbstractTwoPointTool(parent)
{}

QIcon PixelateTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) + "pixelate.svg");
}

QString PixelateTool::name() const
{
    return tr("Pixelate");
}

CaptureTool::Type PixelateTool::type() const
{
    return CaptureTool::TYPE_PIXELATE;
}

QString PixelateTool::description() const
{
    return tr("Set Pixelate as the paint tool.");
}

QRect PixelateTool::boundingRect() const
{
    return QRect(points().first, points().second).normalized();
}

CaptureTool* PixelateTool::copy(QObject* parent)
{
    auto* tool = new PixelateTool(parent);
    copyParams(this, tool);
    return tool;
}

/**
 * Since pixelation does not protect the contents of the pixelated area
 * (see e.g. https://github.com/bishopfox/unredacter),
 * _pseudo-pixelation_ is used:
 *
 * Only colors from the fringe of the selected area are used to generate
 * a pixelation-like effect. The interior of the selected area is not used
 * as an input at all and hence can not be recovered.
 *
 */
void PixelateTool::process(QPainter& painter, const QPixmap& pixmap)
{
    const qreal pixelRatio = pixmap.devicePixelRatio();
    const auto area = boundingRect();
    const QRect selectionScaled = QRectF(area.x() * pixelRatio,
                                         area.y() * pixelRatio,
                                         area.width() * pixelRatio,
                                         area.height() * pixelRatio)
                                    .toAlignedRect()
                                    .intersected(pixmap.rect());
    if (selectionScaled.isEmpty()) {
        return;
    }
    const QRectF selection(selectionScaled.x() / pixelRatio,
                           selectionScaled.y() / pixelRatio,
                           selectionScaled.width() / pixelRatio,
                           selectionScaled.height() / pixelRatio);
    const int block = qMax(1, qRound(qMax(2, size() * 2) * pixelRatio));
    const int width = (selectionScaled.width() + block - 1) / block;
    const int height = (selectionScaled.height() + block - 1) / block;
    const QSize effectSize(width, height);

    if (ConfigHandler::getInstance()->insecurePixelate()) {
        if (size() <= 1) {
            auto* blur = new QGraphicsBlurEffect(this);
            blur->setBlurRadius(10);
            auto* item = new QGraphicsPixmapItem(pixmap.copy(selectionScaled));
            item->setGraphicsEffect(blur);

            QGraphicsScene scene;
            scene.addItem(item);

            scene.render(&painter, selection, QRectF());
            blur->setBlurRadius(12);
            // multiple repeat for make blur effect stronger
            scene.render(&painter, selection, QRectF());

        } else {
            auto pixmapPixelated = pixmap.copy(selectionScaled);
            pixmapPixelated = pixmapPixelated.scaled(
              effectSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            painter.drawImage(selection, pixmapPixelated.toImage());
        }
        return;
    }

    // A side flush with the screen has no outside neighbour. Never use a
    // row or column from inside the redaction to stand in for that side.
    const auto& r = selectionScaled;
    const std::array<QRect, 4> edges = {
        QRect(r.left(), r.top() - 1, r.width(), 1),
        QRect(r.left(), r.bottom() + 1, r.width(), 1),
        QRect(r.left() - 1, r.top(), 1, r.height()),
        QRect(r.right() + 1, r.top(), 1, r.height())
    };
    // Flatten the four strips once. Vertical and horizontal samples then use
    // the same contiguous lookup, even for millions of very small blocks.
    std::array<QVector<QRgb>, 4> fringe;
    for (int i = 0; i < 4; ++i) {
        if (pixmap.rect().contains(edges[i])) {
            const auto edge = pixmap.copy(edges[i]).toImage();
            const int length = i < 2 ? edge.width() : edge.height();
            fringe[i].reserve(length);
            for (int k = 0; k < length; ++k) {
                fringe[i].append(i < 2 ? edge.pixel(k, 0) : edge.pixel(0, k));
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (fringe[i].isEmpty()) {
            fringe[i] = fringe[i ^ 1];
        }
    }

    // The noise is purely visual. On dense mosaics reuse a bounded palette
    // of random offsets and shades, never any colours from inside the mask.
    struct Variation
    {
        float offset[4];
        float shade;
    };
    std::mt19937 rng(42);
    std::normal_distribution<float> jitter(0, 5 * size() + 1);
    std::normal_distribution<float> noise(0, 25.5f);
    constexpr int maxVariations = 8192;
    const auto tileCount = qint64(width) * height;
    QVector<Variation> variations(qMin<qint64>(tileCount, maxVariations));
    for (auto& variation : variations) {
        for (int side = 0; side < 4; ++side) {
            if (!fringe[side].isEmpty()) {
                variation.offset[side] = jitter(rng);
            }
        }
        variation.shade = noise(rng);
    }
    const auto* pattern = variations.constData();
    const auto sample = [&](int side, float t, const Variation& variation) {
        const auto& edge = fringe[side];
        if (edge.isEmpty()) {
            return qRgb(90, 100, 115);
        }
        const int length = int(edge.size());
        const int pos = int(t * length + variation.offset[side]);
        return edge.at(std::clamp(pos, 0, length - 1));
    };

    QImage tiles(effectSize, QImage::Format_RGB32);
    auto* pixels = reinterpret_cast<QRgb*>(tiles.bits());
    const auto stride = tiles.bytesPerLine() / sizeof(QRgb);
    const auto renderRows = [&](int start, int end) {
        for (int y = start; y < end; ++y) {
            auto* line = pixels + y * stride;
            const float v = (y + .5f) / height;
            // Row-local sampling is independent of worker availability.
            std::minstd_rand pick(42 + y);
            for (int x = 0; x < width; ++x) {
                const float u = (x + .5f) / width;
                const auto i = qint64(y) * width + x;
                const auto& variation =
                  pattern[i < maxVariations ? i : pick() % maxVariations];
                const QRgb top = sample(0, u, variation);
                const QRgb bottom = sample(1, u, variation);
                const QRgb left = sample(2, v, variation);
                const QRgb right = sample(3, v, variation);
                const float shade = variation.shade;
                const float horizontal =
                  .5f + std::abs(u - .5f) - std::abs(v - .5f);
                const auto channel = [&](int shift) {
                    auto value = [shift](QRgb c) {
                        return int((c >> shift) & 255);
                    };
                    const float alongX =
                      (1 - u) * value(left) + u * value(right);
                    const float alongY =
                      (1 - v) * value(top) + v * value(bottom);
                    return std::clamp(int(horizontal * alongX +
                                          (1 - horizontal) * alongY + shade),
                                      0,
                                      255);
                };
                line[x] = qRgb(channel(16), channel(8), channel(0));
            }
        }
    };

    if (tileCount < 128 * 1024 || height < 4) {
        renderRows(0, height);
    } else {
        // Borrow at most three free workers for very fine, large masks.
        // Only the owner thread accesses Qt GUI objects. Each worker writes
        // disjoint rows and must finish before the image is drawn.
        QSemaphore finished;
        auto* pool = QThreadPool::globalInstance();
        int start = 0;
        int jobs = 0;
        for (int part = 1; part < 4; ++part) {
            const int end = height * part / 4;
            if (!pool->tryStart([&, start, end] {
                    renderRows(start, end);
                    finished.release();
                })) {
                break;
            }
            start = end;
            ++jobs;
        }
        renderRows(start, height);
        finished.acquire(jobs);
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    // Use the physical pixel grid when drawing the tiles. The clip used by
    // a partial widget repaint must not change the sampling of a block.
    painter.scale(1 / pixelRatio, 1 / pixelRatio);
    painter.drawImage(selectionScaled, tiles);
    painter.restore();
}

void PixelateTool::drawSearchArea(QPainter& painter, const QPixmap& pixmap)
{
    Q_UNUSED(pixmap)
    painter.fillRect(boundingRect(), QBrush(Qt::black));
}

void PixelateTool::paintMousePreview(QPainter& painter,
                                     const CaptureContext& context)
{
    Q_UNUSED(context)
    Q_UNUSED(painter)
}

void PixelateTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
}
