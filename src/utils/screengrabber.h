// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "utils/desktopinfo.h"

#include <QEvent>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QScreen>
#include <functional>

class QEventLoop;
class QWidget;
class MonitorPreview;

class ScreenGrabber : public QObject
{
    Q_OBJECT
public:
    explicit ScreenGrabber(QObject* parent = nullptr);
#if defined(Q_OS_WIN)
    struct DesktopFrame
    {
        QRect bounds;
        QList<QRect> monitors;
        QPixmap image;
    };
    static DesktopFrame grabDisplays(const QList<QScreen*>& screens);
#endif
    struct ScreenFrame
    {
        QPoint origin;
        QPixmap image;
        QRect bounds() const { return { origin, image.size() }; }
    };
    // All positions and extents are in native desktop pixels.
    static QPixmap compose(const QList<ScreenFrame>& frames,
                           const QRect& nativeSelection);
    QPixmap grabEntireDesktop(bool& ok, int preSelectedMonitor = -1);
    QPixmap grabFullDesktop(bool& ok);
    QPixmap grabScreen(QScreen* screen, bool& ok);
    QScreen* getSelectedScreen() const;

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    using MonitorImage = std::function<QPixmap(int)>;
    bool chooseMonitor(const MonitorImage& imageAt);
    QWidget* createMonitorPreviews(const MonitorImage& imageAt);
    void cancelMonitorSelection();
    void moveHighlightedMonitorPreview(int offset);
    int previewIndexForMonitor(int monitorIndex) const;
    void selectHighlightedMonitorPreview();
    void selectMonitor(int monitorIndex);
    void setHighlightedMonitorPreview(int previewIndex);
#if defined(Q_OS_WIN)
    static QList<ScreenFrame> windowsScreenshots(
      const QList<QScreen*>& screens);
#elif !defined(Q_OS_MACOS)
    enum class PortalStatus
    {
        Success,
        Unavailable,
        Failed
    };
    PortalStatus freeDesktopPortal(QPixmap& res, QString& errorDetail);
    QPixmap selectMonitorAndCrop(const QPixmap& fullScreenshot, bool& ok);
    QPixmap cropToMonitor(const QPixmap& fullScreenshot, int monitorIndex);
    QPixmap x11LegacyScreenshot();
    QPixmap unixScreenshot(bool& ok);
    DesktopInfo m_info;
#endif
    int m_selectedMonitor;
    int m_highlightedMonitorPreview;
    QList<MonitorPreview*> m_monitorPreviews;
    QEventLoop* m_monitorSelectionLoop;
    bool m_userCancelled;
    static bool m_monitorSelectionActive;
};
