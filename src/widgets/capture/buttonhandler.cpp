// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "buttonhandler.h"
#include "capturetoolbutton.h"
#include "utils/colorutils.h"
#include "utils/globalvalues.h"

#include <QPainter>
#include <utility>

namespace {
constexpr int padding = 6;
constexpr int groupGap = 13;
constexpr int clearance = 9;

int section(CaptureTool::Type type)
{
    using T = CaptureTool;
    switch (type) {
        case T::TYPE_MARKER:
        case T::TYPE_TEXT:
        case T::TYPE_CIRCLECOUNT:
            return 1;
        case T::TYPE_PIXELATE:
        case T::TYPE_INVERT:
        case T::TYPE_MOVESELECTION:
            return 2;
        case T::TYPE_UNDO:
        case T::TYPE_REDO:
            return 3;
        case T::TYPE_SCROLL_CAPTURE:
        case T::TYPE_PIN:
        case T::TYPE_SAVE:
        case T::TYPE_OPEN_APP:
        case T::TYPE_EXIT:
        case T::TYPE_COPY:
        case T::TYPE_ACCEPT:
            return 4;
        default:
            return 0;
    }
}
}

ButtonHandler::ButtonHandler(QWidget* parent)
  : QWidget(parent)
{
    setObjectName(QStringLiteral("sparkshotToolbar"));
    setCursor(Qt::ArrowCursor);
    // Whitespace between controls belongs to the toolbar, not the canvas.
    setAttribute(Qt::WA_NoMousePropagation);
    hide();
}

void ButtonHandler::setButtons(const QVector<CaptureToolButton*>& buttons)
{
    m_buttons = buttons;
    for (auto* button : m_buttons) {
        button->setParent(this);
        button->show();
    }
    m_availableWidth = 0;
}

void ButtonHandler::dockInEditor(QWidget* editor)
{
    setParent(editor);
    m_buttons.removeIf([](CaptureToolButton* button) {
        if (!button->requiresDesktop()) {
            return false;
        }
        button->hide();
        return true;
    });
    m_availableWidth = 0;
    m_buttonsAreInside = false;
    show();
}

void ButtonHandler::layoutButtons(int availableWidth)
{
    if (availableWidth == m_availableWidth) {
        return;
    }
    m_availableWidth = availableWidth;
    m_dividers.clear();
    const int side = GlobalValues::buttonBaseSize();
    int limit = qMax(side, availableWidth - 2 * padding);
    int total = 0;
    QList<int> groupEnds;
    for (int i = 0; i < m_buttons.size(); ++i) {
        if (i && section(m_buttons[i - 1]->tool()->type()) !=
                   section(m_buttons[i]->tool()->type())) {
            groupEnds.append(total);
            total += groupGap;
        }
        total += m_buttons[i]->width();
    }
    if (total > limit && total <= 2 * limit) {
        // Balance on real section boundaries. A half-width cutoff can push
        // the save/copy section onto a third row despite sufficient space.
        for (const int end : std::as_const(groupEnds)) {
            limit = qMin(limit, qMax(end, total - end - groupGap));
        }
    }

    // Keep related controls together when a narrow screen needs two rows.
    struct Row
    {
        int first;
        int width;
    };
    QVector<Row> rows{ { 0, 0 } };
    int widest = 0;
    for (int i = 0; i < m_buttons.size(); ++i) {
        const auto* button = m_buttons.at(i);
        const int group = section(button->tool()->type());
        bool newGroup = i && section(m_buttons[i - 1]->tool()->type()) != group;
        int needed = button->width();
        if (newGroup) {
            for (int j = i + 1; j < m_buttons.size() &&
                                section(m_buttons[j]->tool()->type()) == group;
                 ++j) {
                needed += m_buttons[j]->width();
            }
        }
        if (rows.last().width &&
            rows.last().width + (newGroup ? groupGap : 0) + needed > limit) {
            rows.append({ i, 0 });
            newGroup = false;
        }
        rows.last().width += button->width() + (newGroup ? groupGap : 0);
        widest = qMax(widest, rows.last().width);
    }
    resize(widest + padding * 2, rows.size() * side + padding * 2);
    for (int r = 0; r < rows.size(); ++r) {
        const auto& row = rows.at(r);
        const int end =
          r + 1 < rows.size() ? rows[r + 1].first : m_buttons.size();
        int x = (width() - row.width) / 2;
        const int y = padding + r * side;
        for (int i = row.first; i < end; ++i) {
            auto* button = m_buttons[i];
            if (i != row.first && section(button->tool()->type()) !=
                                    section(m_buttons[i - 1]->tool()->type())) {
                m_dividers.append(QLine(
                  x + groupGap / 2, y + 10, x + groupGap / 2, y + side - 10));
                x += groupGap;
            }
            button->move(x, y);
            x += button->width();
        }
    }
}

void ButtonHandler::updatePosition(const QRect& selection, const QRect& screen)
{
    if (m_buttons.isEmpty()) {
        return;
    }
    const QRect bounds = (screen.isValid() ? screen : parentWidget()->rect())
                           .adjusted(4, 4, -4, -4);
    layoutButtons(bounds.width());
    const QRect target = selection.normalized().intersected(bounds);
    const int left = target.width() >= width()
                       ? target.right() + 1 - width()
                       : target.center().x() - width() / 2;
    int top = target.bottom() + 1 + clearance;
    if (top + height() > bounds.bottom() + 1) {
        top = target.top() - clearance - height();
    }
    if (top < bounds.top()) {
        top = target.bottom() + 1 - height() - clearance;
    }
    move(
      qBound(
        bounds.left(), left, qMax(bounds.left(), bounds.right() + 1 - width())),
      qBound(
        bounds.top(), top, qMax(bounds.top(), bounds.bottom() + 1 - height())));
    m_buttonsAreInside = selection.intersects(geometry());
    raise();
}

void ButtonHandler::paintEvent(QPaintEvent*)
{
    const bool dark = ColorUtils::colorIsDark(palette().window().color());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(dark ? QColor("#252c37") : QColor(Qt::white));
    p.setPen(dark ? QColor("#444e5e") : QColor("#d5dce5"));
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 9, 9);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.drawLines(m_dividers);
}
