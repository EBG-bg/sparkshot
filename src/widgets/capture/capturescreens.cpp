// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "capturescreens.h"
#include "core/qguiappcurrentscreen.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/screengrabber.h"
#include "windowregions.h"

#include <QApplication>
#include <QCursor>
#include <QPainter>
#include <QScreen>
#include <QWidget>
#include <QWindow>
#include <qt_windows.h>
#include <utility>

namespace {
bool positionWindow(QWidget* view, const QRect& desktop)
{
    const auto window = reinterpret_cast<HWND>(view->winId());
    // WM_DPICHANGED can apply a suggested rectangle while SetWindowPos is
    // running. Correct that once on the new DPI, never show partial coverage.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!SetWindowPos(window,
                          nullptr,
                          desktop.x(),
                          desktop.y(),
                          desktop.width(),
                          desktop.height(),
                          SWP_NOACTIVATE | SWP_NOZORDER)) {
            return false;
        }
        // Qt updates QWindow immediately, but a hidden QWidget can retain
        // its original screen's size until show(). Synchronize before
        // checking the physical client area and laying out the controls.
        view->setGeometry(view->windowHandle()->geometry());
        POINT origin{};
        RECT client{};
        if (!GetClientRect(window, &client) ||
            !ClientToScreen(window, &origin)) {
            return false;
        }
        if (QRect(origin.x, origin.y, client.right, client.bottom) == desktop) {
            return true;
        }
    }
    return false;
}
}

QScreen* CaptureScreens::freeze(QWidget* view, int requested, QPixmap& image)
{
    auto screens = QGuiApplication::screens();
    QList<QRect> bounds;
    if (requested < 0 && screens.size() > 1 &&
        ConfigHandler().captureActiveMonitor()) {
        // The first screen determines the origin of a command-line region.
        // Also freeze it first if the driver requires individual grabs.
        const int index =
          screens.indexOf(QGuiAppCurrentScreen().currentScreen());
        if (index > 0) {
            screens.move(index, 0);
        }
        auto desktop = ScreenGrabber::grabDisplays(screens);
        if (desktop.image.isNull()) {
            return nullptr;
        }
        image = std::move(desktop.image);
        bounds = std::move(desktop.monitors);
        m_desktop = desktop.bounds;
    } else {
        ScreenGrabber grabber;
        bool ok = false;
        image = grabber.grabEntireDesktop(ok, requested);
        auto* screen = grabber.getSelectedScreen();
        if (!ok || !screen) {
            return nullptr;
        }
        screens = { screen };
        m_desktop = QRect(screen->geometry().topLeft(), image.size());
        bounds.append(m_desktop);
    }

    // Windows chooses the DPI of the screen with the largest overlap.
    int hostIndex = 0;
    qint64 largest = 0;
    for (int i = 0; i < bounds.size(); ++i) {
        const auto& r = bounds.at(i);
        const auto area = qint64(r.width()) * r.height();
        if (area > largest) {
            largest = area;
            hostIndex = i;
        }
    }
    auto* host = screens.at(hostIndex);
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
    view->setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                         Qt::SubWindow);
#endif
    view->setScreen(host);
    if (screens.size() > 1 && QGuiApplication::platformName() == "windows") {
        // Create on the monitor with the largest physical overlap. The
        // virtual desktop's centre and top-left can both lie in gaps.
        view->setGeometry(host->geometry());
        if (!positionWindow(view, m_desktop)) {
            AbstractLogger::error()
              << ScreenGrabber::tr("Unable to capture screen");
            return nullptr;
        }
    } else {
        const auto anchor = host->geometry().topLeft();
        const auto scale = host->devicePixelRatio();
        view->setGeometry(
          QRect(anchor + (origin() - anchor) / scale, image.size() / scale));
    }
    m_scale = view->devicePixelRatioF();
    image.setDevicePixelRatio(m_scale);
    m_screens.reserve(screens.size());
    for (int i = 0; i < screens.size(); ++i) {
        const auto pixels = bounds.at(i).translated(-origin());
        const auto local = toLogical(pixels);
        m_screens.append(
          { pixels, local, screens.at(i)->devicePixelRatio(), screens.at(i) });
        m_exactRegions.insert(local, pixels);
    }
    // A changed desktop invalidates both the pixels and the hit targets.
    QObject::connect(
      qApp, &QGuiApplication::screenAdded, view, &QWidget::close);
    QObject::connect(
      qApp, &QGuiApplication::screenRemoved, view, &QWidget::close);
    for (auto* screen : screens) {
        QObject::connect(
          screen, &QScreen::geometryChanged, view, &QWidget::close);
    }
    return screens.first();
}

QList<QRect> CaptureScreens::windowRegions(bool span)
{
    QList<QRect> bounds;
    for (const auto& screen : m_screens) {
        bounds.append(screen.pixels.translated(origin()));
    }
    const auto windows = WindowRegions::snapshotDesktop(bounds, span);
    QList<QRect> regions;
    regions.reserve(windows.size());
    for (const auto& window : windows) {
        const auto pixels = window.translated(-origin());
        const auto local = toLogical(pixels);
        regions.append(local);
        if (m_scale != 1 && !m_exactRegions.contains(local)) {
            m_exactRegions.insert(local, pixels);
        }
    }
    return regions;
}

QPoint CaptureScreens::cursor() const
{
    const auto global = QCursor::pos();
    if (auto* monitor = QGuiApplication::screenAt(global)) {
        const auto base = monitor->geometry().topLeft();
        const auto native =
          base + (global - base) * monitor->devicePixelRatio();
        return (native - origin()) / m_scale;
    }
    return {};
}

QRect CaptureScreens::screenAt(const QPoint& point) const
{
    for (const auto& screen : m_screens) {
        if (screen.local.contains(point)) {
            return screen.local;
        }
    }
    return m_screens.isEmpty() ? QRect() : m_screens.first().local;
}

QRect CaptureScreens::screenFor(const QRect& selection,
                                const QPoint& pointer) const
{
    // Prefer the screen where the drag ended. If the pointer moved away,
    // choose the largest visible part rather than the desktop's empty gaps.
    auto best = screenAt(pointer);
    if (selection.isEmpty() || selection.intersects(best)) {
        return best;
    }
    qint64 largest = 0;
    for (const auto& screen : m_screens) {
        const auto part = selection.intersected(screen.local);
        const auto area = qint64(part.width()) * part.height();
        if (area > largest) {
            largest = area;
            best = screen.local;
        }
    }
    return best;
}

QScreen* CaptureScreens::singleScreen(const QRect& pixels) const
{
    // Test the actual export rectangle. At fractional display scales a
    // logical edge can represent pixels on both sides of a monitor seam.
    for (const auto& screen : m_screens) {
        if (screen.pixels.contains(pixels)) {
            return screen.display;
        }
    }
    return nullptr;
}

QRect CaptureScreens::toLogical(const QRect& pixels) const
{
    const auto end = (pixels.bottomRight() + QPoint(1, 1)) / m_scale;
    return QRect(pixels.topLeft() / m_scale, end - QPoint(1, 1));
}

QRect CaptureScreens::toPixels(const QRect& logical) const
{
    // Snapped windows and screens must round-trip exactly at fractional DPI.
    const auto exact = m_exactRegions.constFind(logical);
    if (exact != m_exactRegions.cend()) {
        return exact.value();
    }
    auto start = logical.topLeft() * m_scale;
    auto end = (logical.bottomRight() + QPoint(1, 1)) * m_scale;
    for (const auto& screen : m_screens) {
        if (!logical.intersects(screen.local)) {
            continue;
        }
        if (logical.left() == screen.local.left()) {
            start.setX(screen.pixels.left());
        }
        if (logical.top() == screen.local.top()) {
            start.setY(screen.pixels.top());
        }
        if (logical.right() == screen.local.right()) {
            end.setX(screen.pixels.right() + 1);
        }
        if (logical.bottom() == screen.local.bottom()) {
            end.setY(screen.pixels.bottom() + 1);
        }
    }
    return QRect(start, end - QPoint(1, 1))
      .intersected(QRect(QPoint(), m_desktop.size()));
}

void CaptureScreens::prepareExport(QPixmap& image,
                                   QRect pixels,
                                   bool edited) const
{
    if (pixels.isNull()) {
        pixels = image.rect();
    }
    qreal scale = m_scale;
    qint64 largest = 0;
    // The frozen image already has transparent gaps. Starting a painter on
    // an untouched full desktop would detach and copy the entire pixmap.
    QRegion gaps =
      edited && image.hasAlphaChannel() ? QRegion(pixels) : QRegion();
    for (const auto& screen : m_screens) {
        if (screen.pixels.contains(pixels)) {
            image.setDevicePixelRatio(screen.scale);
            return;
        }
        if (!gaps.isEmpty()) {
            gaps -= screen.pixels;
        }
        const auto part = screen.pixels.intersected(pixels);
        const auto area = qint64(part.width()) * part.height();
        if (area > largest) {
            largest = area;
            scale = screen.scale;
        }
    }
    if (!gaps.isEmpty()) {
        // An annotation or mosaic may have crossed a gap. Clear only the
        // missing desktop pixels, preserving real black pixels on screens.
        image.setDevicePixelRatio(1);
        QPainter painter(&image);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.setClipRegion(gaps.translated(-pixels.topLeft()));
        painter.fillRect(image.rect(), Qt::transparent);
    }
    image.setDevicePixelRatio(scale);
}
