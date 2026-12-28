// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "trayicon.h"
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#include "utils/globalvalues.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCursor>
#include <QIcon>
#include <QMenu>
#include <QTimer>

#if defined(Q_OS_MACOS)
#include <QOperatingSystemVersion>
#endif

TrayIcon::TrayIcon(QObject* parent)
  : QSystemTrayIcon(parent)
  , m_menu(nullptr)
{
    initMenu();
    setToolTip(QStringLiteral("SparkShot"));

#if defined(Q_OS_MACOS)
    const auto currentMacOsVersion = QOperatingSystemVersion::current();
    if (currentMacOsVersion >= QOperatingSystemVersion::MacOSBigSur) {
        setContextMenu(m_menu);
    }
#else
    setContextMenu(m_menu);
#endif

    QIcon icon =
      QIcon::fromTheme("flameshot-tray", QIcon(GlobalValues::trayIconPath()));
#if defined(Q_OS_MACOS)
    if (currentMacOsVersion >= QOperatingSystemVersion::MacOSBigSur) {
        icon.setIsMask(true);
    }
#endif
    setIcon(icon);

    connect(
      this, &QSystemTrayIcon::activated, this, [this](ActivationReason r) {
          if (r == Trigger) {
              // Launch capture as soon as the tray icon is clicked.
              startGuiCapture();
              return;
          }

#if defined(Q_OS_MACOS)
          if (QOperatingSystemVersion::current() <
                QOperatingSystemVersion::MacOSBigSur &&
              r == Context) {
              // Older macOS versions need a manually opened context menu.
              m_menu->popup(QCursor::pos());
          }
#endif
      });

#ifdef Q_OS_WIN
    // Ensure proper removal of tray icon when program quits on Windows.
    connect(qApp, &QCoreApplication::aboutToQuit, this, &TrayIcon::hide);
#endif

    show();
}

TrayIcon::~TrayIcon()
{
    delete m_menu;
}

void TrayIcon::initMenu()
{
    m_menu = new QMenu();
    auto* delays = m_menu->addMenu(tr("Delayed capture"));
    auto* cancel = m_menu->addAction(tr("Cancel delayed capture"));
    cancel->setVisible(false);

    // Keep a single pending capture. A new choice restarts the countdown.
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setTimerType(Qt::PreciseTimer);
    for (int seconds : { 1, 3, 5, 10, 30, 60 }) {
        auto* action = delays->addAction(QStringLiteral("%1s").arg(seconds));
        connect(action, &QAction::triggered, this, [timer, cancel, seconds] {
            timer->start(seconds * 1000);
            cancel->setVisible(true);
        });
    }
    const auto clearDelay = [timer, cancel] {
        timer->stop();
        cancel->setVisible(false);
    };
    connect(cancel, &QAction::triggered, this, clearDelay);
    // The hotkey and left-click both enter gui() immediately.
    connect(
      Flameshot::instance(), &Flameshot::guiCaptureRequested, this, clearDelay);
    connect(timer, &QTimer::timeout, this, &TrayIcon::startGuiCapture);

    m_menu->addSeparator();
    QAction* quitAction = m_menu->addAction(tr("Quit"));
    connect(quitAction, &QAction::triggered, qApp, &QCoreApplication::quit);
}

void TrayIcon::startGuiCapture()
{
#if !defined(DISABLE_UPDATE_CHECKER)
    auto* widget = Flameshot::instance()->gui();
    FlameshotDaemon::instance()->showUpdateNotificationIfAvailable(widget);
#else
    Flameshot::instance()->gui();
#endif
}
