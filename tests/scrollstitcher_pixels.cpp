// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "utils/scrollstitcher.h"

#include <QGuiApplication>
#include <QPainter>
#include <QRandomGenerator>

using Result = ScrollStitcher::Result;

static QImage pattern(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    QRandomGenerator random(37);
    for (int y = 0; y < height; ++y) {
        auto row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            row[x] = random.generate() | 0xff000000u;
        }
    }
    return image;
}

static void documents()
{
    ScrollStitcher stitch;
    const auto page = pattern(317, 2107);
    if (!stitch.size().isEmpty() || !stitch.image().isNull() ||
        stitch.append({}) != Result::NoMatch) {
        qFatal("Unexpected initial state");
    }
    constexpr int height = 419;
    const auto view = [&](int y) {
        return page.copy(0, y, page.width(), height);
    };
    for (int y : { 0, 128, 129, 472, 599, 765 }) {
        if (stitch.append(view(y)) != Result::Added ||
            stitch.size() != QSize(page.width(), height + y) ||
            stitch.image() != page.copy(0, 0, page.width(), height + y)) {
            qFatal("Missing or duplicated document pixels at offset %d", y);
        }
        const QSize bounds(144, 199);
        auto preview = stitch.preview(bounds);
        if (preview.size() !=
              stitch.size().scaled(bounds, Qt::KeepAspectRatio) ||
            preview.devicePixelRatio() != 1) {
            qFatal("Preview changed aspect ratio or pixel scale");
        }
    }
    const auto confirmed = stitch.image();
    if (stitch.append(view(655)) != Result::NoMatch ||
        stitch.append(view(1500)) != Result::NoMatch ||
        stitch.append(page) != Result::NoMatch || stitch.image() != confirmed ||
        stitch.append(view(786)) != Result::Added ||
        stitch.image() != page.copy(0, 0, page.width(), height + 786)) {
        qFatal("A rejected viewport damaged the confirmed image");
    }
}

static void listWithFixedBars()
{
    // Repeated separators and controls. Only the small glyphs distinguish
    // one row from the next. No system fonts or desktop access needed.
    constexpr int width = 923;
    constexpr int height = 377;
    constexpr int header = 53;
    constexpr int footer = 42;
    constexpr int left = 149;
    constexpr int right = 14;
    QImage page(width, 1432, QImage::Format_RGB32);
    page.fill(Qt::white);
    QRandomGenerator random(17);
    {
        QPainter draw(&page);
        for (int y = 0; y < page.height(); y += 47) {
            draw.fillRect(0, y, width, 1, Qt::lightGray);
            draw.fillRect(width - 90, y + 16, 34, 16, Qt::blue);
            for (int x = left + 31; x < left + 113; x += 12) {
                for (int i = 0; i < 35; ++i) {
                    if (random.bounded(2)) {
                        draw.fillRect(x + (i % 5) * 2,
                                      y + 16 + (i / 5) * 2,
                                      2,
                                      2,
                                      Qt::black);
                    }
                }
            }
        }
    }
    const auto fixed = pattern(width, height + header + footer);
    const auto view = [&](int offset) {
        auto screen = fixed.copy();
        QPainter draw(&screen);
        draw.drawImage(0, header, page, 0, offset, width, height);
        draw.drawImage(0, header, fixed, 0, header, left, height);
        draw.fillRect(width - right, header, right, height, Qt::lightGray);
        draw.fillRect(width - right, header + offset / 4, right, 43, Qt::gray);
        draw.end();
        return screen;
    };
    ScrollStitcher stitch;
    for (int y : { 0, 94, 211, 413, 503, 621, 624, 625 }) {
        const auto frame = view(y);
        if (stitch.append(frame) != Result::Added) {
            qFatal("Could not follow a list at offset %d", y);
        }
        const auto result = stitch.image();
        const QRect body(left, header, width - left - right, height + y);
        const QRect top(0, 0, width, header);
        if (result.size() != QSize(width, fixed.height() + y) ||
            result.copy(body) != page.copy(body.translated(0, -header)) ||
            result.copy(top) != fixed.copy(top) ||
            result.copy(0, result.height() - footer, width, footer) !=
              fixed.copy(0, header + height, width, footer)) {
            qFatal("Misaligned body or sticky bars at offset %d", y);
        }
        for (int i = 0; i < 4; ++i) {
            if (stitch.append(view(y)) != Result::Unchanged ||
                stitch.size() != result.size()) {
                qFatal("Repeated a stationary viewport");
            }
        }
    }
}

static void narrowLabels()
{
    // The only distinguishing detail may be a few digits in a wide list.
    for (int width : { 1920, 2560 }) {
        const int height = width * 9 / 16;
        QImage page(width, height + 246, QImage::Format_RGB32);
        page.fill(Qt::white);
        {
            QPainter draw(&page);
            auto font = draw.font();
            font.setPixelSize(13);
            draw.setFont(font);
            for (int y = 7; y < page.height(); y += 18) {
                draw.drawText(
                  56, y + 10, QStringLiteral("Label %1").arg(100 + y / 18));
                draw.fillRect(0, y + 13, width, 1, Qt::lightGray);
            }
        }
        ScrollStitcher stitch;
        for (int y : { 0, 137, 245, 246 }) {
            if (stitch.append(page.copy(0, y, width, height)) !=
                  Result::Added ||
                stitch.size() != QSize(width, height + y)) {
                qFatal(
                  "Missed a narrow label at width %d, offset %d", width, y);
            }
        }
        if (stitch.image() != page) {
            qFatal("Damaged narrow labels at width %d", width);
        }
    }
}

static void ambiguousAndChanging()
{
    const auto tile = pattern(305, 21);
    QImage repeated(305, 420, QImage::Format_RGB32);
    {
        QPainter draw(&repeated);
        for (int y = 0; y < repeated.height(); y += tile.height()) {
            draw.drawImage(0, y, tile);
        }
    }
    ScrollStitcher stitch;
    const auto first = repeated.copy(0, 0, 305, 380);
    if (stitch.append(first) != Result::Added ||
        stitch.append(repeated.copy(0, 7, 305, 380)) != Result::NoMatch ||
        stitch.image() != first) {
        qFatal("Guessed a displacement from a repeated pattern");
    }
    stitch = {};
    const auto page = pattern(655, 739);
    auto second = page.copy(0, 121, 655, 417);
    {
        QPainter draw(&second);
        draw.fillRect(126, 61, 60, 38, Qt::yellow);
    }
    if (stitch.append(page.copy(0, 0, 655, 417)) != Result::Added ||
        stitch.append(second) != Result::Added ||
        stitch.image().copy(200, 0, 455, 538) != page.copy(200, 0, 455, 538)) {
        qFatal("A local animation disrupted the scroll alignment");
    }
}

static void conflictingMotion()
{
    constexpr int width = 960;
    constexpr int height = 1028;
    const auto page = pattern(width, height + 212);
    const auto first = page.copy(0, 0, width, height);
    auto animation = first.copy();
    auto split = page.copy(0, 83, width, height);
    {
        // A moving picture inside an otherwise stationary document.
        QPainter picture(&animation);
        picture.drawImage(370, 320, page, 370, 367, 220, 183);
        // Two adjacent panes have scrolled in different directions.
        QPainter panes(&split);
        panes.drawImage(
          width / 2, 97, page, width / 2, 0, width / 2, height - 97);
    }
    ScrollStitcher stitch;
    if (stitch.append(first) != Result::Added ||
        stitch.append(animation) == Result::Added || stitch.image() != first) {
        qFatal("Appended a moving picture to a stationary page");
    }
    if (stitch.append(split) != Result::NoMatch || stitch.image() != first ||
        stitch.append(page.copy(0, 107, width, height)) != Result::Added ||
        stitch.image() != page.copy(0, 0, width, height + 107)) {
        qFatal("Conflicting scroll directions damaged the confirmed page");
    }
}

static void chat()
{
    constexpr int width = 432;
    constexpr int height = 489;
    const QStringList messages{
        "明天去公园看花吗？",
        "Yes! What time should we meet?",
        "上午九点，地铁站东出口见。",
        "I'll bring the camera.",
        "听说湖边的樱花已经开了。",
        "The light is great there in the morning.",
        "记得带水，路上没有便利店。",
        "I've packed two bottles.",
        "我们沿湖走一圈，再去吃午饭吧。",
        "There's a little cafe by the south gate.",
        "好呀，上次那家的面包很好吃。",
        "I'll check when it opens.",
        "十一点半开始营业，正好。",
        "Perfect. See you tomorrow!",
        "明天见！",
    };
    QImage page(width, 1251, QImage::Format_RGB32);
    page.fill(QColor(236, 237, 239));
    {
        QPainter draw(&page);
        draw.setRenderHint(QPainter::Antialiasing);
        auto font = draw.font();
        font.setPixelSize(13);
        draw.setFont(font);
        int y = 45;
        bool right = false;
        for (const auto& message : messages) {
            const int w = draw.fontMetrics().horizontalAdvance(message) + 24;
            const QRect avatar(right ? width - 50 : 16, y, 34, 34);
            const QRect bubble(right ? width - 60 - w : 60, y, w, 34);
            draw.setPen(Qt::NoPen);
            draw.setBrush(right ? QColor(30, 129, 105) : QColor(75, 103, 167));
            draw.drawEllipse(avatar);
            draw.setBrush(right ? QColor(168, 235, 176) : Qt::white);
            draw.drawRoundedRect(bubble, 8, 8);
            draw.setPen(Qt::white);
            draw.drawText(avatar, Qt::AlignCenter, right ? "J" : "林");
            draw.setPen(Qt::black);
            draw.drawText(bubble, Qt::AlignCenter, message);
            y += 79;
            right = !right;
        }
    }
    ScrollStitcher stitch;
    for (int y : { 0, 127, 285, 397, 553, 674, 759, 761, 762 }) {
        if (stitch.append(page.copy(0, y, width, height)) != Result::Added ||
            stitch.image() != page.copy(0, 0, width, height + y)) {
            qFatal("A chat bubble or gap was lost at offset %d", y);
        }
    }
    auto idle = page.copy(0, page.height() - height, width, height);
    {
        QPainter draw(&idle);
        draw.fillRect(55, height - 28, 1, 17, Qt::black);
        draw.fillRect(width - 10, 200, 10, 93, Qt::gray);
    }
    if (stitch.append(idle) != Result::Unchanged || stitch.image() != page) {
        qFatal("A blinking caret or fading scrollbar looked like a scroll");
    }
}

static void limits()
{
    ScrollStitcher stitch;
    if (stitch.append(QImage(12, 30001, QImage::Format_RGB32)) !=
          Result::Limit ||
        stitch.append(QImage(8001, 8000, QImage::Format_Mono)) !=
          Result::Limit ||
        !stitch.size().isEmpty()) {
        qFatal("Accepted an oversized first viewport");
    }
    const auto page = pattern(80, 30001);
    for (int y = 0; y <= 29400; y += 490) {
        if (stitch.append(page.copy(0, y, 80, 600)) != Result::Added) {
            qFatal("Failed to append a valid viewport at %d", y);
        }
    }
    if (stitch.append(page.copy(0, 29401, 80, 600)) != Result::Limit ||
        stitch.image() != page.copy(0, 0, 80, 30000) ||
        stitch.preview({ 70, 90 }).size() != QSize(1, 90)) {
        qFatal("The size limit damaged the last valid image");
    }
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    documents();
    listWithFixedBars();
    narrowLabels();
    ambiguousAndChanging();
    conflictingMotion();
    chat();
    limits();
}
