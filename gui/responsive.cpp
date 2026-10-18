// gui/responsive.cpp
#include "responsive.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPointer>
#include <QScrollArea>
#include <QWidget>

QVector<int> Responsive::flowRows(const QVector<int> &widths, int available, int spacing)
{
    QVector<int> rows;
    int row = 0, used = 0;
    for (int w : widths) {
        if (used > 0 && used + spacing + w > available) {
            ++row;
            used = 0;
        }
        used += (used > 0 ? spacing : 0) + w;
        rows.append(row);
    }
    return rows;
}

namespace {
// Switches one form between label-beside-field and label-above-field.
class FormWidth : public QObject {
public:
    // Owned by the form, so a rebuilt page does not leave watchers behind.
    FormWidth(QFormLayout *watchedForm, QWidget *source) : QObject(watchedForm), form(watchedForm)
    {
        source->installEventFilter(this);
        apply(source->width());
    }
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            apply(static_cast<QWidget *>(object)->width());
        return false;
    }
private:
    void apply(int width)
    {
        if (!form)
            return;
        const auto policy = width < Responsive::StackWidth ? QFormLayout::WrapAllRows : QFormLayout::WrapLongRows;
        if (form->rowWrapPolicy() != policy)
            form->setRowWrapPolicy(policy);
    }
    QPointer<QFormLayout> form;
};
}

void Responsive::makeVerticalScroll(QScrollArea *scroll)
{
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setProperty("responsiveScroll", true);
}

void Responsive::tame(QWidget *page, QWidget *widthSource)
{
    if (!page)
        return;
    for (QLabel *label : page->findChildren<QLabel *>()) {
        if (label->property("keepWhole").toBool() || !label->pixmap().isNull())
            continue;
        label->setWordWrap(true);
        label->setMinimumWidth(0);
    }
    for (QComboBox *combo : page->findChildren<QComboBox *>()) {
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(8);
    }
    for (QAbstractItemView *view : page->findChildren<QAbstractItemView *>()) {
        // A combo box popup lives in its own window; leave it alone.
        if (view->window() != page->window())
            continue;
        view->setSizePolicy(QSizePolicy::Ignored, view->sizePolicy().verticalPolicy());
        view->setMinimumWidth(FieldMin);
    }
    for (QFormLayout *form : page->findChildren<QFormLayout *>()) {
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (int row = 0; row < form->rowCount(); ++row)
            if (auto item = form->itemAt(row, QFormLayout::LabelRole))
                if (auto label = qobject_cast<QLabel *>(item->widget())) {
                    label->setWordWrap(true);
                    label->setMaximumWidth(LabelMax);
                }
        if (widthSource && !form->property("responsiveWatched").toBool()) {
            form->setProperty("responsiveWatched", true);
            new FormWidth(form, widthSource);
        }
    }
}

int Responsive::overflow(const QScrollArea *scroll)
{
    const QWidget *page = scroll ? scroll->widget() : nullptr;
    if (!page)
        return 0;
    return qMax(0, page->width() - scroll->viewport()->width());
}

FlowLayout::FlowLayout(QWidget *parent, int spacing) : QLayout(parent), gap(spacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout()
{
    while (QLayoutItem *item = takeAt(0))
        delete item;
}

void FlowLayout::addItem(QLayoutItem *item) { items.append(item); }
int FlowLayout::count() const { return int(items.size()); }
QLayoutItem *FlowLayout::itemAt(int index) const { return items.value(index); }
QLayoutItem *FlowLayout::takeAt(int index) { return index >= 0 && index < items.size() ? items.takeAt(index) : nullptr; }
Qt::Orientations FlowLayout::expandingDirections() const { return {}; }
bool FlowLayout::hasHeightForWidth() const { return true; }
int FlowLayout::heightForWidth(int width) const { return arrange(QRect(0, 0, width, 0), false); }
QSize FlowLayout::sizeHint() const { return minimumSize(); }

void FlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    arrange(rect, true);
}

QSize FlowLayout::minimumSize() const
{
    QSize size;
    for (const QLayoutItem *item : items)
        if (!item->isEmpty())
            size = size.expandedTo(item->minimumSize());
    const QMargins m = contentsMargins();
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::arrange(const QRect &rect, bool apply) const
{
    const QMargins m = contentsMargins();
    const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    QList<QLayoutItem *> shown;
    QVector<int> widths;
    for (QLayoutItem *item : items)
        if (!item->isEmpty()) {
            shown.append(item);
            widths.append(qMin(item->sizeHint().width(), qMax(1, area.width())));
        }
    const QVector<int> rows = Responsive::flowRows(widths, area.width(), gap);
    int x = area.x(), y = area.y(), row = 0, rowHeight = 0;
    for (int i = 0; i < shown.size(); ++i) {
        if (rows[i] != row) {
            y += rowHeight + gap;
            x = area.x();
            rowHeight = 0;
            row = rows[i];
        }
        const int height = shown[i]->sizeHint().height();
        if (apply)
            shown[i]->setGeometry(QRect(x, y, widths[i], height));
        x += widths[i] + gap;
        rowHeight = qMax(rowHeight, height);
    }
    return y + rowHeight - rect.y() + m.bottom();
}
