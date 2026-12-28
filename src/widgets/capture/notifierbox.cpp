// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "notifierbox.h"

NotifierBox::NotifierBox(QWidget* parent)
  : QLabel(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAlignment(Qt::AlignCenter);
    setMinimumSize(46, 32);
    move(16, 16);
    m_timer.setSingleShot(true);
    m_timer.setInterval(600);
    connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
}

void NotifierBox::showMessage(const QString& msg)
{
    if (styleSheet().isEmpty()) {
        setStyleSheet(QStringLiteral(
          "background:rgba(22,31,44,218); color:white; font-weight:600;"
          "border-radius:6px; padding:4px 10px;"));
    }
    setText(msg);
    adjustSize();
    show();
    raise();
    m_timer.start();
}
