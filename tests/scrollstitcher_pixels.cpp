// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "utils/scrollstitcher.h"

#include <QGuiApplication>
#include <QPainter>
#include <QRandomGenerator>

using Result = ScrollStitcher::Result;

static void checkPreview(const ScrollStitcher& stitch,
                         int viewportHeight,
                         QSize bounds)
{
    // Compare with the previous panel behaviour: scale everything first,
    // then clip around the tracked viewport's centre.
    const QSize size = stitch.size();
    const int width = qMin(bounds.width() / 2, size.width());
    const int height =
      qMax(bounds.height(), size.height() * width / size.width());
    auto expected = stitch.preview({ bounds.width(), height });
    if (expected.height() > bounds.height()) {
        const int center = (stitch.position() + viewportHeight / 2) *
                           expected.height() / size.height();
        const int y = qBound(
          0, center - bounds.height() / 2, expected.height() - bounds.height());
        expected = expected.copy(0, y, expected.width(), bounds.height());
    }
    if (stitch.viewportPreview(bounds) != expected) {
        qFatal("Preview drifted or left a seam at %d", stitch.position());
    }
}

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
    if (stitch.append(view(655)) != Result::Reversed ||
        stitch.position() != 655 ||
        stitch.append(view(1500)) != Result::NoMatch ||
        stitch.append(page) != Result::NoMatch || stitch.position() != 655 ||
        stitch.image() != confirmed ||
        stitch.append(view(786)) != Result::Added ||
        stitch.image() != page.copy(0, 0, page.width(), height + 786)) {
        qFatal("A rejected viewport damaged the confirmed image");
    }
}

static void scrollBothWays()
{
    // Start part-way down a page. Grow both ends and cross the same
    // content repeatedly without overwriting it or increasing its height.
    const auto page = pattern(319, 3600);
    constexpr int height = 317;
    const auto view = [&](int y) {
        return page.copy(0, y, page.width(), height);
    };
    ScrollStitcher stitch;
    int first = 1200;
    int last = first;
    auto visit = [&](int y) {
        const auto expected = stitch.size().isEmpty() || y < first || y > last
                                ? Result::Added
                                : Result::Reversed;
        first = qMin(first, y);
        last = qMax(last, y);
        if (stitch.append(view(y)) != expected ||
            stitch.position() != y - first ||
            stitch.image() !=
              page.copy(0, first, page.width(), last - first + height)) {
            qFatal("Wrong position, order or pixels after scrolling to %d", y);
        }
    };
    visit(first);
    for (int i = 0; i < 48; ++i) {
        visit(first - 1 - i % 7);
    }
    for (int y : { 887,
                   728,
                   560,
                   701,
                   739,
                   625,
                   490,
                   610,
                   821,
                   1000,
                   1112,
                   1214,
                   1389,
                   1598,
                   1746,
                   1994,
                   1820,
                   1650,
                   1740 }) {
        visit(y);
    }
    const auto confirmed = stitch.image();
    const int position = stitch.position();
    for (int y : { 3000, 2818, 2440 }) {
        if (stitch.append(view(y)) != Result::NoMatch ||
            stitch.image() != confirmed || stitch.position() != position) {
            qFatal("A jump with no overlap damaged the confirmed page");
        }
    }
    // First land in the middle, far from both ends and the last viewport.
    // Then cross each old boundary from inside the capture.
    for (int y :
         { 1121, 1350, 548, 435, 1907, 2066, 489, 294, 421, 536, 391 }) {
        visit(y);
        checkPreview(stitch, height, { 143, 213 });
    }
}

static void ambiguousMiddle()
{
    constexpr int height = 319;
    auto page = pattern(353, 3600);
    const auto view = [&](int y) {
        return page.copy(0, y, page.width(), height);
    };
    // Two identical screens at separate positions. Either candidate would
    // be plausible, so preserve the last known position until a unique view.
    const auto duplicate = view(720);
    {
        QPainter draw(&page);
        draw.drawImage(0, 1850, duplicate);
    }
    ScrollStitcher stitch;
    for (int y = 0; y <= 3150; y += 105) {
        if (stitch.append(view(y)) != Result::Added) {
            qFatal("Could not build the repeated-section fixture at %d", y);
        }
    }
    const auto confirmed = stitch.image();
    auto blank = duplicate.copy();
    blank.fill(Qt::white);
    if (stitch.append(duplicate) != Result::NoMatch ||
        stitch.append(blank) != Result::NoMatch || stitch.position() != 3150 ||
        stitch.image() != confirmed ||
        stitch.append(view(1321)) != Result::Reversed ||
        stitch.position() != 1321 || stitch.image() != confirmed) {
        qFatal("Ambiguous or blank content moved the captured range");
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

static void sidebars()
{
    constexpr int width = 620;
    constexpr int height = 420;
    constexpr int side = 114;
    const auto page = pattern(width, 900);
    for (bool right : { false, true }) {
        const int x = right ? width - side : 0;
        const int divider = right ? x : side - 1;
        const auto drawPanel = [&](QImage& frame) {
            QPainter draw(&frame);
            draw.fillRect(x, 0, side, frame.height(), Qt::white);
            draw.fillRect(divider, 31, 1, frame.height() - 31, Qt::gray);
            // Two antialiased pixels where the input box meets the divider.
            draw.fillRect(divider, frame.height() - 81, 1, 2, Qt::black);
            for (int y : { 68, 133, 198, 263 }) {
                draw.fillRect(x + 14, y, 25, 25, Qt::blue);
                draw.fillRect(x + 52, y + 9, 45, 7, Qt::darkGray);
            }
        };
        ScrollStitcher stitch;
        for (int y : { 204, 104, 0, 189, 352 }) {
            auto frame = page.copy(0, y, width, height);
            drawPanel(frame);
            stitch.append(frame);
        }
        auto expected = page.copy(0, 0, width, height + 352);
        drawPanel(expected);
        if (stitch.image() != expected) {
            qFatal("Duplicated a static panel or cropped the document");
        }
        checkPreview(stitch, height, { 307, 73 });
        auto moving = page.copy(0, 424, width, height);
        drawPanel(moving);
        moving.setPixel(x + 34, height - 20, qRgb(192, 28, 57));
        if (stitch.append(moving) != Result::Added ||
            stitch.image().pixel(x + 34, height + 424 - 20) !=
              moving.pixel(x + 34, height - 20)) {
            qFatal("An animated sidebar was treated as fixed");
        }
    }
    // A full-height rule and repeated table cells can look stationary for
    // two captures. Preserve the column even before its contents change.
    auto table = page.copy(0, 0, width, height + 380);
    {
        QPainter draw(&table);
        draw.fillRect(width - side, 0, side, table.height(), Qt::white);
        draw.fillRect(width - side, 0, 1, table.height(), Qt::gray);
        for (int y : { 65, 255, 445, 654 }) {
            draw.fillRect(width - 87, y, 49, 25, Qt::blue);
        }
    }
    ScrollStitcher stitch;
    for (int y : { 0, 190, 380 }) {
        if (stitch.append(table.copy(0, y, width, height)) != Result::Added ||
            stitch.image() != table.copy(0, 0, width, height + y)) {
            qFatal("Removed a changing table column at %d", y);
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

static void animatedBadges()
{
    // The status indicators light up one row higher each time. Everything
    // around them stays still, including the lettering beside the avatars.
    constexpr int height = 535;
    const auto frame = [](int tick, bool repeated = false) {
        const QStringList replies{ "我到东门了。", "嗯",           "等我一下。",
                                   "好的",         "先去湖边吧。", "哈哈" };
        QImage page(651, height + 1, QImage::Format_RGB32);
        page.fill(QColor("#f4f5f7"));
        QPainter draw(&page);
        draw.setRenderHint(QPainter::Antialiasing);
        for (int row = 0; row < 6; ++row) {
            const int y = 26 + row * 84;
            draw.setPen(Qt::NoPen);
            draw.setBrush(QColor("#778fc0"));
            draw.drawEllipse(18, y, 35, 35);
            if (!repeated) {
                draw.setBrush(Qt::white);
                draw.drawEllipse(24 + row * 3, y + 8, 10, 10);
            }
            draw.setPen(Qt::black);
            draw.drawText(61,
                          y + 19,
                          repeated ? QStringLiteral("群消息 %1").arg(971 + row)
                                   : replies.at(row));
            draw.fillRect(67 + row * 3, y + 28, 96 - row * 4, 4, Qt::darkGray);
            if ((row + tick) % 3 == 0) {
                draw.setPen(Qt::NoPen);
                draw.setBrush(QColor("#18b888"));
                draw.drawEllipse(42, y + 24, 11, 11);
            }
        }
        draw.end();
        return page;
    };
    ScrollStitcher stitch;
    const auto base = frame(0);
    const auto first = base.copy(0, 0, base.width(), height);
    if (stitch.append(first) != Result::Added) {
        qFatal("Missing first badge frame");
    }
    for (int tick = 1; tick <= 18; ++tick) {
        if (stitch.append(frame(tick).copy(0, 0, base.width(), height)) !=
              Result::Unchanged ||
            stitch.position() || stitch.image() != first) {
            qFatal("Moving badges scrolled the conversation at tick %d", tick);
        }
    }
    if (stitch.append(base.copy(0, 1, base.width(), height)) != Result::Added ||
        stitch.position() != 1 || stitch.image() != base) {
        qFatal("Ignored a one-pixel scroll after an idle animation");
    }
    // With nearly identical rows there may not be enough evidence to
    // distinguish a blink from an ambiguous match. Never move the image.
    ScrollStitcher repeated;
    const auto initial = frame(0, true);
    repeated.append(initial);
    for (int i = 1; i <= 3; ++i) {
        repeated.append(frame(i, true));
        if (repeated.position() || repeated.image() != initial) {
            qFatal("Repeated badges changed a stationary list");
        }
    }
}

static void groupChat()
{
    constexpr int width = 643;
    constexpr int top = 49;
    constexpr int body = 489;
    constexpr int footer = 111;
    QImage page(width, 3000, QImage::Format_RGB32);
    page.fill(QColor("#1b1d21"));
    {
        QPainter draw(&page);
        draw.setRenderHint(QPainter::Antialiasing);
        auto font = draw.font();
        font.setPixelSize(14);
        draw.setFont(font);
        int y = 19;
        for (int i = 0; y < page.height(); ++i) {
            if (i % 7 == 0) {
                draw.setPen(QColor("#9a9da3"));
                draw.drawText(QRect(0, y, width, 24),
                              Qt::AlignCenter,
                              QStringLiteral("周六  10:%1").arg(10 + i));
                y += 33;
            }
            const bool right = i % 5 == 1 || i % 5 == 2;
            const QRect avatar(right ? width - 55 : 17, y, 38, 38);
            const QRect bubble(right ? width - 127 : 66, y, 62, 38);
            draw.setPen(Qt::NoPen);
            draw.setBrush(right ? QColor("#2b826e") : QColor("#5074ae"));
            draw.drawEllipse(avatar);
            draw.setBrush(right ? QColor(30, 135, 231, 220)
                                : QColor(89, 95, 112, 170));
            draw.drawRoundedRect(bubble, 9, 9);
            draw.setPen(Qt::white);
            draw.drawText(avatar, Qt::AlignCenter, right ? "云" : "林");
            draw.drawText(bubble, Qt::AlignCenter, i % 3 ? "哈哈" : "嗯");
            y += 59 + (i * 13) % 21;
            if (i % 11 == 5) {
                y += 133;
            }
        }
    }
    // Include the title and the input box. During animation, also vary
    // text rasterisation, the scrollbar, a small avatar and the caret.
    const auto view = [&](int offset, int tick) {
        QImage frame(width, top + body + footer, QImage::Format_RGB32);
        frame.fill(QColor("#282b30"));
        QPainter draw(&frame);
        draw.setPen(Qt::white);
        draw.drawText(17, 30, "周末小组（6）");
        draw.drawText(width - 72, frame.height() - 24, "发送");
        draw.drawImage(0, top, page, 0, offset, width, body);
        if (tick) {
            draw.fillRect(width - 7, top + offset / 8, 4, 38, Qt::gray);
            draw.fillRect(6, 114, 49, 49, tick % 2 ? Qt::blue : Qt::green);
            draw.fillRect(
              width - 45, 15, 28, 8, tick % 2 ? Qt::white : Qt::gray);
            if (tick % 2) {
                draw.fillRect(15, frame.height() - 30, 2, 16, Qt::white);
            }
        }
        draw.end();
        if (tick % 2) {
            for (int y = top; y < top + body - 1; ++y) {
                auto row = reinterpret_cast<QRgb*>(frame.scanLine(y));
                auto next =
                  reinterpret_cast<const QRgb*>(frame.constScanLine(y + 1));
                for (int x = 60; x < width; ++x) {
                    const auto blend = [](int a, int b) {
                        return qMin(255, (a * 4 + b) / 5 + 9);
                    };
                    const auto a = row[x];
                    const auto b = next[x];
                    row[x] = qRgb(blend(qRed(a), qRed(b)),
                                  blend(qGreen(a), qGreen(b)),
                                  blend(qBlue(a), qBlue(b)));
                }
            }
        }
        return frame;
    };
    // An animated avatar stays put while the messages move a little
    // over half the body height. Repeated replies on a distant page must
    // not be sufficient evidence for a second move.
    for (int tick : { 0, 1, 2 }) {
        ScrollStitcher stitch;
        if (stitch.append(view(1083, tick)) != Result::Added ||
            stitch.append(view(1353, tick ? tick + 1 : 0)) != Result::Added ||
            stitch.position() != 270) {
            qFatal("Lost the overlap behind an animated avatar");
        }
        const auto confirmed = stitch.image();
        for (int y : { 137, 2201, 2428 }) {
            if (stitch.append(view(y, tick)) != Result::NoMatch ||
                stitch.position() != 270 || stitch.image() != confirmed) {
                qFatal("An unrelated short reply changed the capture");
            }
        }
    }
    // There is already a searchable middle in a capture just over two
    // viewports long. Neither fixed bar should count towards the overlap.
    {
        ScrollStitcher stitch;
        for (int y = 0; y <= 1070; y += 107) {
            if (stitch.append(view(y, 0)) != Result::Added) {
                qFatal("Could not prepare the short chat at %d", y);
            }
        }
        const auto confirmed = stitch.image();
        if (stitch.append(view(535, 0)) != Result::Reversed ||
            stitch.position() != 535 || stitch.image() != confirmed) {
            qFatal("Could not locate the middle of a short conversation");
        }
    }
    // Rasterise the whole conversation first so the expected offsets and
    // final pixels are exact even at fractional display scales.
    for (qreal scale : { 1.25, 1.5, 1.75, 2.0 }) {
        const auto scaled = page.scaled(
          page.size() * scale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const int height = qRound(body * scale);
        ScrollStitcher stitch;
        for (int y : { 0, 65, 192, 383, 573, 811, 998, 1214 }) {
            const int offset = qRound(y * scale);
            const auto screen = scaled.copy(0, offset, scaled.width(), height);
            if (stitch.append(screen) != Result::Added ||
                stitch.position() != offset) {
                qFatal("Lost a chat line at %.2f scale and row %d", scale, y);
            }
        }
        if (stitch.image() !=
            scaled.copy(0, 0, scaled.width(), height + qRound(1214 * scale))) {
            qFatal("Scaled chat pixels drifted at %.2f", scale);
        }
    }
    for (bool animate : { false, true }) {
        ScrollStitcher stitch;
        int low = 1550;
        int high = low;
        int tick = 0;
        for (int y :
             { 1550, 1549, 1546, 1528, 1433, 1304, 1129, 998,  845,  761, 885,
               970,  839,  692,  539,  374,  215,  85,   0,    130,  275, 443,
               615,  777,  940,  1104, 1248, 1421, 1535, 1610, 1613, 1614 }) {
            const auto expected =
              !tick || y < low || y > high ? Result::Added : Result::Reversed;
            low = qMin(low, y);
            high = qMax(high, y);
            ++tick;
            if (stitch.append(view(y, animate ? tick : 0)) != expected ||
                stitch.position() != y - low ||
                stitch.size().height() != top + body + footer + high - low) {
                qFatal(
                  "Lost a short reply at %d, animated %d", y, int(animate));
            }
        }
        const auto result = stitch.image();
        if (!animate && (result.copy(0, top, width, body + high) !=
                           page.copy(0, 0, width, body + high) ||
                         result.copy(0, 0, width, top) !=
                           view(0, 0).copy(0, 0, width, top) ||
                         result.copy(0, top + body + high, width, footer) !=
                           view(high, 0).copy(0, top + body, width, footer))) {
            qFatal("Duplicated a fixed bar, cut a bubble or lost a blank gap");
        }
        if (stitch.append(view(2400, 0)) != Result::NoMatch ||
            stitch.image() != result || stitch.position() != high) {
            qFatal("A distant reply was mistaken for a nearby bubble");
        }
        for (int y : { 807, 887, 0, 741, high }) {
            if (stitch.append(view(y, animate ? ++tick : 0)) !=
                  Result::Reversed ||
                stitch.image() != result || stitch.position() != y) {
                qFatal("Could not return to chat position %d", y);
            }
            checkPreview(stitch, top + body + footer, { 173, 206 });
        }
        for (int i = 0; i < 10; ++i) {
            if (stitch.append(view(high, ++tick)) != Result::Unchanged ||
                stitch.image() != result || stitch.position() != high) {
                qFatal("Idle animations changed the tracked viewport");
            }
        }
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
    for (int y : { 29400, 14514, 0 }) {
        if (y != 29400 &&
            (stitch.append(page.copy(0, y, 80, 600)) != Result::Reversed ||
             stitch.position() != y)) {
            qFatal("Could not return to row %d of a long image", y);
        }
        checkPreview(stitch, 600, { 156, 198 });
    }
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    documents();
    scrollBothWays();
    ambiguousMiddle();
    listWithFixedBars();
    sidebars();
    narrowLabels();
    ambiguousAndChanging();
    conflictingMotion();
    chat();
    animatedBadges();
    groupChat();
    limits();
}
