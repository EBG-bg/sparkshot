// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include <QPixmap>
#include <QRegion>
#include <QtGui/qwindowdefs_win.h>

class QScreen;

namespace WindowsCapture {
QRect nativeBounds(QScreen* screen);
QPixmap grab(const QRect& desktop, const QRegion& gaps);
// The rectangle and gaps are in the source device's pixel coordinates.
QPixmap copyPixels(HDC source, const QRect& rect, const QRegion& gaps);
}
