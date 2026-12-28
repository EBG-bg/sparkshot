// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QLabel>
#include <QTimer>

class NotifierBox : public QLabel
{
    Q_OBJECT
public:
    explicit NotifierBox(QWidget* parent = nullptr);

public slots:
    void showMessage(const QString& msg, const QRect& screen = {});

private:
    QTimer m_timer;
};
