// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#include "scrollcapturetool.h"

QIcon ScrollCaptureTool::icon(const QColor& background, bool) const
{
    return QIcon(iconPath(background) + "scroll-capture.svg");
}

QString ScrollCaptureTool::name() const
{
    return tr("Scrolling capture");
}

QString ScrollCaptureTool::description() const
{
    return tr("Scroll down automatically and capture the selected area");
}

CaptureTool* ScrollCaptureTool::copy(QObject* parent)
{
    return new ScrollCaptureTool(parent);
}

void ScrollCaptureTool::pressed(CaptureContext&)
{
    emit requestAction(REQ_SCROLL_CAPTURE);
}
