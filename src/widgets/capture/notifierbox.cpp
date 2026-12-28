// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "notifierbox.h"

NotifierBox::NotifierBox(QWidget* parent)
  : QLabel(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAlignment(Qt::AlignCenter);
    setMinimumSize(46, 32);
    setTextFormat(Qt::PlainText);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
}

void NotifierBox::showMessage(const QString& msg, const QRect& screen)
{
    if (styleSheet().isEmpty()) {
        setStyleSheet(QStringLiteral(
          "background:rgba(22,31,44,218); color:white; font-weight:600;"
          "border-radius:6px; padding:4px 10px;"));
    }
    setMaximumWidth(screen.isValid() ? screen.width() - 32 : QWIDGETSIZE_MAX);
    setWordWrap(screen.isValid() &&
                fontMetrics().horizontalAdvance(msg) + 24 > maximumWidth());
    setText(msg);
    adjustSize();
    move(screen.isValid()
           ? QPoint(screen.center().x() - width() / 2, screen.top() + 16)
           : QPoint(16, 16));
    show();
    raise();
    m_timer.start(screen.isValid() ? 4000 : 600);
}
