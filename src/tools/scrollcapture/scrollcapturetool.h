// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 SparkShot contributors

#pragma once

#include "tools/abstractactiontool.h"

class ScrollCaptureTool : public AbstractActionTool
{
    Q_OBJECT

public:
    using AbstractActionTool::AbstractActionTool;

    Type type() const override { return TYPE_SCROLL_CAPTURE; }
    bool closeOnButtonPressed() const override { return false; }
    QIcon icon(const QColor& background, bool inEditor) const override;
    QString name() const override;
    QString description() const override;
    CaptureTool* copy(QObject* parent = nullptr) override;
    void pressed(CaptureContext& context) override;
};
