// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "capturedelays.h"

#include <QFile>
#include <QTextStream>
#include <limits>

QList<int> readCaptureDelays(const QString& fileName)
{
    const QList<int> defaults{ 1, 3, 5, 10, 30, 60 };
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return defaults;
    }

    // This section contains ordered numbers without INI keys. Read only
    // those lines, leaving the other sections and comments to QSettings.
    QTextStream stream(&file);
    QList<int> delays;
    bool inDelays = false;
    while (!stream.atEnd()) {
        const auto line = stream.readLine().section(';', 0, 0).trimmed();
        if (line.startsWith('[')) {
            inDelays = line.compare(QStringLiteral("[CaptureDelays]"),
                                    Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inDelays || line.isEmpty()) {
            continue;
        }
        bool ok = false;
        const int seconds = line.toInt(&ok);
        if (ok && seconds > 0 &&
            seconds <= std::numeric_limits<int>::max() / 1000 &&
            !delays.contains(seconds)) {
            delays.append(seconds);
        }
    }
    return delays.isEmpty() ? defaults : delays;
}
