// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "utils/capturedelays.h"

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) {
        qFatal("Missing temporary directory");
    }
    const auto path = dir.filePath("sparkshot.ini");
    const QList<int> defaults{ 1, 3, 5, 10, 30, 60 };
    QFile example(app.arguments().value(1));
    if (!example.open(QIODevice::ReadOnly | QIODevice::Text) ||
        readCaptureDelays(path) != defaults) {
        qFatal("Missing example or incorrect defaults");
    }

    const auto write = [&](const QByteArray& text) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) ||
            file.write(text) != text.size()) {
            qFatal("Cannot write example settings");
        }
    };
    // Editing the actual example distinguishes a working section from
    // a missing one that would silently return the same six defaults.
    auto text = example.readAll();
    text.replace("[CaptureDelays]\n", "[CaptureDelays]\n8\n");
    write(text);
    if (readCaptureDelays(path) != QList<int>{ 8, 1, 3, 5, 10, 30, 60 }) {
        qFatal("Cannot add a delay to the shipped example");
    }
    write("[Shortcuts]\nTAKE_SCREENSHOT=Ctrl+Alt+A\n"
          "[CaptureDelays]\n 15 \n2\n; 7\n15\n\n5 ; comment\n"
          "[General]\ncontrastOpacity=64\n");
    if (readCaptureDelays(path) != QList<int>{ 15, 2, 5 }) {
        qFatal("Expected unique seconds in file order");
    }
    {
        QSettings ini(path, QSettings::IniFormat);
        if (ini.value("Shortcuts/TAKE_SCREENSHOT") != "Ctrl+Alt+A" ||
            ini.value("contrastOpacity").toInt() != 64 ||
            ini.status() != QSettings::NoError) {
            qFatal("Delay lines interfered with regular settings");
        }
    }
    write("\xEF\xBB\xBF[CaptureDelays]\r\n8\r\n0\r\n-1\r\n"
          "1.5\r\n3s\r\n9,12\r\n2147484\r\n999999999999\r\n"
          "[General]\r\n123\r\n");
    if (readCaptureDelays(path) != QList<int>{ 8 }) {
        qFatal("Invalid or out-of-section seconds reached the timer");
    }
    for (const auto* text : { "[General]\ncontrastOpacity=80\n",
                              "[CaptureDelays]\n; 8\n",
                              "[CaptureDelays]\n0\n-5\nno\n" }) {
        write(text);
        if (readCaptureDelays(path) != defaults) {
            qFatal("Missing or unusable settings should restore the defaults");
        }
    }
}
