// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "capturehotkey.h"
#include "qhotkey.h"
#include "utils/confighandler.h"
#include "utils/valuehandler.h"

#include <QFileInfo>

CaptureHotkey::CaptureHotkey(QObject* parent)
  : QObject(parent)
{
    // Only file saves are debounced. A key press goes straight to capture.
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(150);
    connect(&m_saveTimer, &QTimer::timeout, this, &CaptureHotkey::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        m_saveTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        // Editors may replace a file via rename, removing its file watch.
        m_saveTimer.start();
    });
}

void CaptureHotkey::start()
{
    const QFileInfo file(ConfigHandler::preferences().fileName());
    m_watcher.addPath(file.absolutePath());
    reload();
}

void CaptureHotkey::reload()
{
    auto& ini = ConfigHandler::preferences();
    if (!QFileInfo::exists(ini.fileName()) && (m_key || m_disabled)) {
        return;
    }
    if (m_watcher.files().isEmpty()) {
        m_watcher.addPath(ini.fileName());
    }
    ini.sync();
    const auto raw =
      ini.value("Shortcuts/TAKE_SCREENSHOT", QStringLiteral("Ctrl+Alt+A"));
    if (KeySequence::isDisabled(raw)) {
        if (!m_disabled) {
            delete m_key;
            m_key = nullptr;
            m_disabled = true;
            emit changed(QString());
        }
        return;
    }
    const QString text = raw.toString().trimmed();
    const auto sequence =
      QKeySequence::fromString(text, QKeySequence::PortableText);
    if (raw.typeId() != QMetaType::QString || sequence.count() != 1 ||
        sequence == QKeySequence(Qt::Key_Escape) ||
        sequence[0].key() == Qt::Key_unknown || sequence.toString().isEmpty()) {
        reportError(tr("Invalid shortcut in sparkshot.ini. Try Ctrl+Alt+A."));
        return;
    }
    if (m_key && m_key->shortcut() == sequence) {
        return;
    }
    // Keep the working key until Windows confirms the replacement is free.
    auto* candidate = new QHotkey(sequence, true, this);
    if (!candidate->isRegistered()) {
        delete candidate;
        reportError(tr("Cannot register %1. It may be in use.").arg(text));
        return;
    }
    connect(candidate, &QHotkey::activated, this, &CaptureHotkey::activated);
    delete m_key;
    m_key = candidate;
    m_disabled = false;
    emit changed(sequence.toString());
}

void CaptureHotkey::reportError(const QString& message)
{
    const QString action =
      m_key ? tr("Still using %1.").arg(m_key->shortcut().toString())
            : tr("Click the tray icon to capture.");
    emit warning(message + " " + action);
}
