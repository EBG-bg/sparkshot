// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QList>
#include <QRect>

class QScreen;

namespace WindowRegions {
// Front to back, in coordinates local to the capture overlay.
QList<QRect> snapshot(const QScreen& screen);
}
