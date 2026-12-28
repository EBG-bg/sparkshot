// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QVector>
#include <QWidget>

class CaptureToolButton;

class ButtonHandler : public QWidget
{
    Q_OBJECT

public:
    explicit ButtonHandler(QWidget* parent);

    void setButtons(const QVector<CaptureToolButton*>& buttons);
    void updatePosition(const QRect& selection, const QRect& screen = {});
    void dockInEditor(QWidget* editor);
    void layoutButtons(int availableWidth);
    bool buttonsAreInside() const { return m_buttonsAreInside; }
    bool contains(const QPoint& p) const { return geometry().contains(p); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QVector<CaptureToolButton*> m_buttons;
    QVector<QLine> m_dividers;
    bool m_buttonsAreInside = false;
    int m_availableWidth = 0;
};
