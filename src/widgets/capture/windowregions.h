// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QList>
#include <QRect>

namespace WindowRegions {
// Front to back in native desktop pixels, then one fallback per display.
QList<QRect> snapshotDesktop(const QList<QRect>& nativeScreens,
                             bool spanScreens);
}
