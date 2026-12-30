#pragma once
// D-297 Task 67: Tab goes down a page as it is laid out. Qt puts a control made
// later at the end of the window instead.
#include <QLayout>
#include <QWidget>

namespace Learn {

// The controls of `layout`, in its order, come after `last` (none: from the
// first of them on). Returns the last one.
inline QWidget *orderTabs(QLayout *layout, QWidget *last)
{
    for (int i = 0; i < layout->count(); ++i) {
        auto item = layout->itemAt(i);
        if (item->layout()) last = orderTabs(item->layout(), last);
        auto w = item->widget();
        if (!w) continue;
        if (w->focusPolicy() & Qt::TabFocus && !w->focusProxy()) {
            if (last) QWidget::setTabOrder(last, w);
            last = w;
        } else if (w->layout()) {
            last = orderTabs(w->layout(), last);
        }
    }
    return last;
}

} // namespace Learn
