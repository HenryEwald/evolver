// gui/responsive.cpp
#include "responsive.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPointer>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QWidget>
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QMenu>
#include <QAbstractButton>
#include <QCheckBox>
#include <QPushButton>
#include <QGroupBox>
#include <QStyle>
#include <QTextLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>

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
// A form caption keeps its single-line width (QA-028), but never more than the
// width source leaves it, so a dock narrower than a caption wraps it instead of
// overflowing (QA-030). `width` < 0 means the room is unknown.
void captionMinimums(QFormLayout *form,QWidget *source,int width)
{
    for(int row=0;row<form->rowCount();++row)
        if(auto item=form->itemAt(row,QFormLayout::LabelRole))
            if(auto label=qobject_cast<QLabel *>(item->widget()))
                if(label->property("captionNatural").isValid()) {
                    int wanted=label->property("captionNatural").toInt();
                    if(source&&width>=0) {
                        const int inset=source->isAncestorOf(label)?qMax(9,label->mapTo(source,QPoint(0,0)).x()):9;
                        // 0 would mean "unset" and fall back to the wrapped minimum hint.
                        wanted=qMin(wanted,qMax(1,width-2*inset));
                    }
                    if(label->minimumWidth()!=wanted)label->setMinimumWidth(wanted);
                }
}

int captionWidth(QWidget *widget,QWidget *source)
{
    int available=source?source->width():widget->width();
    for(auto parent=widget->parentWidget();parent&&parent!=source;parent=parent->parentWidget()) {
        const auto contents=parent->contentsMargins();available-=contents.left()+contents.right();
        if(parent->layout()) {
            const auto margins=parent->layout()->contentsMargins();available-=margins.left()+margins.right();
        }
    }
    // A wrapped button's size hint shrinks; do not use that hint as the next
    // wrapping limit or it cannot expand again when the pane gets wider.
    return qMax(48,available);
}
void fitCaption(QWidget *widget,QWidget *source)
{
    auto button=qobject_cast<QAbstractButton *>(widget);
    auto group=qobject_cast<QGroupBox *>(widget);
    const auto current=button?button->text():group->title();
    const bool changed=!widget->property("responsiveCaptionLast").isValid()||current!=widget->property("responsiveCaptionLast").toString();
    if(changed)
        widget->setProperty("responsiveCaptionFull",current);
    const auto full=widget->property("responsiveCaptionFull").toString();
    int available=captionWidth(widget,source);
    const auto fontKey=widget->font().key();
    if(!changed&&widget->property("responsiveCaptionWidth").toInt()==available&&widget->property("responsiveCaptionFont").toString()==fontKey)return;
    widget->setProperty("responsiveCaptionWidth",available);widget->setProperty("responsiveCaptionFont",fontKey);
    QString display;
    if(group) {
        const auto contents=group->contentsMargins();available-=contents.left()+contents.right();
        if(group->layout()) {const auto margins=group->layout()->contentsMargins();available-=margins.left()+margins.right();}
        // QGroupBox includes a trailing space when sizing its title.
        available-=group->fontMetrics().horizontalAdvance(QLatin1Char(' '));
        if(group->isCheckable())available-=group->style()->pixelMetric(QStyle::PM_IndicatorWidth,nullptr,group);
        display=group->fontMetrics().elidedText(full,Qt::ElideRight,qMax(0,available));
        if(!group->property("responsiveCaptionTip").isValid())group->setProperty("responsiveCaptionTip",group->toolTip());
        const auto tip=group->property("responsiveCaptionTip").toString();
        group->setToolTip(full+(tip.isEmpty()?QString():"\n"+tip));
    } else {
        if(!button->property("role").toString().isEmpty()) {
            // D-253 role buttons: the style sheet sets border, padding and the
            // icon's place, so their real overhead is the size hint less the text.
            int widest=0;
            for(const auto &line:current.split('\n'))widest=qMax(widest,button->fontMetrics().horizontalAdvance(line));
            available-=qMax(0,button->sizeHint().width()-widest);
        } else {
            available-=button->style()->pixelMetric(QStyle::PM_ButtonMargin,nullptr,button)*2;
            if(qobject_cast<QCheckBox *>(button))available-=button->style()->pixelMetric(QStyle::PM_IndicatorWidth,nullptr,button)+6;
            if(!button->icon().isNull())available-=button->iconSize().width()+6;
        }
        QTextLayout layout(full,button->font());QTextOption option;option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);layout.beginLayout();QStringList lines;
        while(true) {auto line=layout.createLine();if(!line.isValid())break;line.setLineWidth(qMax(24,available));lines<<full.mid(line.textStart(),line.textLength()).trimmed();}
        layout.endLayout();display=lines.join('\n');
    }
    widget->setProperty("responsiveCaptionLast",display);
    if(current!=display){if(button)button->setText(display);else group->setTitle(display);}
}
class CaptionWidth : public QObject {
public:
    CaptionWidth(QWidget *watched,QWidget *source):QObject(watched),widget(watched),widthSource(source) {
        widget->installEventFilter(this);if(source)source->installEventFilter(this);fitCaption(widget,source);
    }
    bool eventFilter(QObject *,QEvent *event) override {
        if(event->type()==QEvent::Resize||event->type()==QEvent::FontChange||event->type()==QEvent::Paint)fitCaption(widget,widthSource);
        return false;
    }
private:
    QWidget *widget;
    QPointer<QWidget> widthSource;
};
void fitExactLabel(QLabel *label)
{
    QStringList lines;
    const auto shown=label->property("displayText").toString();
    for(const auto &line:(shown.isEmpty()?label->property("exactText").toString():shown).split('\n'))
        lines<<label->fontMetrics().elidedText(line,Qt::ElideMiddle,qMax(0,label->contentsRect().width()));
    const auto display=lines.join('\n');
    if(label->text()!=display)label->setText(display);
}
class ExactLabelWidth : public QObject {
public:
    explicit ExactLabelWidth(QLabel *watched):QObject(watched),label(watched){label->installEventFilter(this);}
    bool eventFilter(QObject *,QEvent *event) override {
        if(event->type()==QEvent::Resize||event->type()==QEvent::FontChange)fitExactLabel(label);
        if(event->type()==QEvent::KeyPress&&static_cast<QKeyEvent *>(event)->matches(QKeySequence::Copy)) {
            QApplication::clipboard()->setText(label->property("exactText").toString());return true;
        }
        return false;
    }
private:
    QLabel *label;
};
// Switches one form between label-beside-field and label-above-field.
class FormWidth : public QObject {
public:
    // Owned by the form, so a rebuilt page does not leave watchers behind.
    FormWidth(QFormLayout *watchedForm, QWidget *source) : QObject(watchedForm), form(watchedForm)
    {
        source->installEventFilter(this);
        watched = source;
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
        const auto policy = !form->property("compactNumericRows").toBool() && width < Responsive::StackWidth ? QFormLayout::WrapAllRows : QFormLayout::WrapLongRows;
        if (form->rowWrapPolicy() != policy)
            form->setRowWrapPolicy(policy);
        captionMinimums(form, watched, width);
    }
    QPointer<QFormLayout> form;
    QPointer<QWidget> watched;
};
}

void Responsive::exactText(QLabel *label,const QString &text,const QString &display)
{
    label->setProperty("keepWhole",true);label->setProperty("exactText",text);label->setToolTip(text);
    label->setProperty("displayText",display==text?QString():display);
    label->setTextFormat(Qt::PlainText);label->setWordWrap(false);label->setMinimumWidth(0);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse|Qt::TextSelectableByKeyboard);
    if(!label->property("responsiveExactWatched").toBool()) {
        label->setProperty("responsiveExactWatched",true);new ExactLabelWidth(label);
        label->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(label,&QWidget::customContextMenuRequested,label,[label](const QPoint &at) {
            QMenu menu(label);
            menu.addAction("Copy exact value",label,[label]{QApplication::clipboard()->setText(label->property("exactText").toString());});
            menu.exec(label->mapToGlobal(at));
        });
    }
    fitExactLabel(label);
}

void Responsive::alignNumericInput(QLineEdit *field)
{
    const auto align=[field](const QString &text) {
        bool literal=false;
        text.toDouble(&literal);
        field->setAlignment(literal || text.isEmpty()?Qt::AlignRight:Qt::AlignLeft);
    };
    QObject::connect(field,&QLineEdit::textChanged,field,align);
    align(field->text());
}

void Responsive::makeVerticalScroll(QScrollArea *scroll)
{
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setProperty("responsiveScroll", true);
}

Responsive::ViewState Responsive::saveView(const QScrollArea *scroll)
{
    ViewState state;
    state.x = scroll->horizontalScrollBar()->value();
    state.y = scroll->verticalScrollBar()->value();
    if (auto focused = QApplication::focusWidget(); focused && scroll->isAncestorOf(focused))
        state.focus = focused->objectName();
    return state;
}

Responsive::KeepTypedEdits::KeepTypedEdits(QWidget *page, const QString &key)
    : root(page), scope(key)
{
    if (!page) return;
    before = page->property("typedEditsScope").toString();
    sameScope = before == key;
    if (!sameScope) return;
    for (auto *field : page->findChildren<QLineEdit *>())
        if (!field->objectName().isEmpty() && !field->isReadOnly() && (field->isModified() || field->hasFocus()))
            kept.insert(field->objectName(), {field->text(), field->cursorPosition(), field->hasFocus(), field->isModified()});
}

Responsive::KeepTypedEdits::~KeepTypedEdits()
{
    // A rebuild nested inside this one (a render that cleared the selection
    // and rendered again) has already recorded its own scope.
    if (!root || root->property("typedEditsScope").toString() != before) return;
    root->setProperty("typedEditsScope", scope);
    for (auto *field : root->findChildren<QLineEdit *>()) {
        const auto it = kept.constFind(field->objectName());
        if (it == kept.cend() || field->isReadOnly()) continue;
        if (it->modified && field->text() != it->text) { field->setText(it->text); field->setModified(true); }
        field->setCursorPosition(qMin(it->caret, int(field->text().size())));
        if (it->focused) field->setFocus(Qt::OtherFocusReason);
    }
}

void Responsive::restoreView(QScrollArea *scroll, const ViewState &state)
{
    QPointer<QScrollArea> area(scroll);
    auto apply = [area, state] {
        if (!area || !area->widget())
            return;
        // The new page has no layout yet when this is first called; setting
        // the value early would clamp to zero, so apply again after layout.
        area->widget()->adjustSize();
        area->horizontalScrollBar()->setValue(state.x);
        area->verticalScrollBar()->setValue(state.y);
        if (!state.focus.isEmpty())
            if (auto target = area->widget()->findChild<QWidget *>(state.focus); target && target->focusPolicy() != Qt::NoFocus) {
                target->setFocus(Qt::OtherFocusReason);
                area->verticalScrollBar()->setValue(state.y);
            }
    };
    apply();
    QTimer::singleShot(0, scroll, apply);
}

void Responsive::tame(QWidget *page, QWidget *widthSource)
{
    if (!page)
        return;
    // Preserve the controls and their connections; only a fixed nested button
    // row changes into a layout that can wrap at the visible pane width.
    for(auto row:page->findChildren<QHBoxLayout *>()) {
        auto owner=qobject_cast<QBoxLayout *>(row->parent());
        if(!owner||row->count()<2)continue;
        bool controls=true;
        for(int i=0;i<row->count();++i) {
            auto widget=row->itemAt(i)->widget();
            controls&=widget&&(qobject_cast<QAbstractButton *>(widget)||qobject_cast<QLineEdit *>(widget)||qobject_cast<QComboBox *>(widget));
        }
        if(!controls)continue;
        int index=0;while(index<owner->count()&&owner->itemAt(index)->layout()!=row)++index;
        auto flow=new FlowLayout(nullptr,qMax(0,row->spacing()));flow->setContentsMargins(row->contentsMargins());
        while(row->count())flow->addItem(row->takeAt(0));
        owner->removeItem(row);owner->insertLayout(index,flow);delete row;
    }
    auto captions=page->findChildren<QWidget *>();
    for(auto widget:captions)if(qobject_cast<QPushButton *>(widget)||qobject_cast<QCheckBox *>(widget)||qobject_cast<QGroupBox *>(widget)) {
        if(!widget->property("responsiveCaptionWatched").toBool()) {
            widget->setProperty("responsiveCaptionWatched",true);new CaptionWidth(widget,widthSource);
        } else fitCaption(widget,widthSource);
    }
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
    for(auto editor:page->findChildren<QWidget *>())
        if(qobject_cast<QPlainTextEdit *>(editor)||qobject_cast<QTextEdit *>(editor)) {
            editor->setSizePolicy(QSizePolicy::Ignored,editor->sizePolicy().verticalPolicy());
            editor->setMinimumWidth(FieldMin);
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
                    // A word-wrapped QLabel's size hint tries half and a quarter of its
                    // maximum width, so short captions such as "Design name" wrapped
                    // word by word (QA-028). Keep a caption that fits LabelMax on one line.
                    int natural=0;
                    for(const auto &line:label->text().split('\n'))
                        natural=qMax(natural,label->fontMetrics().horizontalAdvance(line));
                    label->setProperty("captionNatural",qMin(int(LabelMax),natural+label->contentsMargins().left()+label->contentsMargins().right()+1));
                }
        captionMinimums(form, widthSource, widthSource ? widthSource->width() : -1);
        if (widthSource && !form->property("responsiveWatched").toBool()) {
            form->setProperty("responsiveWatched", true);
            new FormWidth(form, widthSource);
        }
    }
}

bool Responsive::shortWindow(const QWidget *window, int height)
{
    if (height < CompactHeight)
        return true;
    const QScreen *screen = window ? window->screen() : nullptr;
    return screen && screen->availableGeometry().height() < CompactHeight;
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
    int firstEnd = -1;
    for (int i = 0; i < items.size(); ++i)
        if (!items[i]->isEmpty()) {
            if (end >= 0 && i >= end && firstEnd < 0) firstEnd = int(shown.size());
            shown.append(items[i]);
            widths.append(qMin(items[i]->sizeHint().width(), qMax(1, area.width())));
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
        if (firstEnd >= 0 && i >= firstEnd && (i == firstEnd || x == area.x())) {
            // The rest of this row belongs at its right end.
            int rest = -gap;
            for (int k = i; k < shown.size() && rows[k] == row; ++k) rest += widths[k] + gap;
            x = qMax(x, area.x() + area.width() - rest);
        }
        if (apply) {
            int drop = 0;
            if (end >= 0) {   // buttons of different heights share a centre line
                for (int k = 0; k < shown.size(); ++k)
                    if (rows[k] == row) drop = qMax(drop, shown[k]->sizeHint().height());
                drop = (drop - height) / 2;
            }
            shown[i]->setGeometry(QRect(x, y + drop, widths[i], height));
        }
        x += widths[i] + gap;
        rowHeight = qMax(rowHeight, height);
    }
    return y + rowHeight - rect.y() + m.bottom();
}
