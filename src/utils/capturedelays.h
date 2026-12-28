// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QList>
#include <QString>

// Seconds in tray menu order. Every value fits QTimer's millisecond interval.
QList<int> readCaptureDelays(const QString& fileName);
