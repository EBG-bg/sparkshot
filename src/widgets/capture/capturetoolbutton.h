// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/capturetool.h"
#include <QPushButton>

class CaptureToolButton : public QPushButton
{
    Q_OBJECT

public:
    explicit CaptureToolButton(CaptureTool::Type type,
                               QWidget* parent = nullptr);

    static const QList<CaptureTool::Type>& getIterableButtonTypes();
    static int getPriorityByButton(CaptureTool::Type type);

    CaptureTool* tool() const { return m_tool; }
    const QString& shortcutText() const { return m_shortcut; }
    bool hasOptions() const;
    bool requiresDesktop() const;
    void setColor(const QColor& color);
    void setActive(bool active, const QColor& contrast = {});

signals:
    void pressedButtonLeftClick(CaptureToolButton*);
    void pressedButtonRightClick(CaptureToolButton*);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent*) override;
    void changeEvent(QEvent* event) override;

private:
    void updateToolTip();
    bool isPrimary() const;
    CaptureTool* m_tool;
    QString m_shortcut;
    QColor m_accent;
    QColor m_contrast;
    bool m_active = false;
};
