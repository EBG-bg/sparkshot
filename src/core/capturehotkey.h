// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QFileSystemWatcher>
#include <QTimer>

class QHotkey;

class CaptureHotkey : public QObject
{
    Q_OBJECT
public:
    explicit CaptureHotkey(QObject* parent);
    void start();

signals:
    void activated();
    void changed(const QString& key);
    void warning(const QString& message);

private:
    void reload();
    void reportError(const QString& message);

    QFileSystemWatcher m_watcher;
    QTimer m_saveTimer;
    QHotkey* m_key = nullptr;
    bool m_disabled = false;
};
