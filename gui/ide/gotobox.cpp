// Editor workspace Task 19 (D-238): see gotobox.h. Card H: the box is the
// mockup's .pop with a .field input; each row is an .it with a coloured .tag
// (element families as .tg-e/-f/-v/-b), the label, and the detail right-aligned
// and faint; the footer lists the prefixes with code spans.
#include "ide/gotobox.h"
#include "ide/popupstyle.h"

#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace Ide {
namespace {
constexpr int TagRole=Qt::UserRole+1, DetailRole=Qt::UserRole+2;

class RowDelegate : public QStyledItemDelegate {
public:
    RowDelegate(QObject *parent,const bool *dark) : QStyledItemDelegate(parent), dark(dark) {}
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override
    {
        const PopupPalette pal=popupPalette(*dark);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if(option.state & QStyle::State_Selected) p->fillRect(option.rect,pal.selected);
        const QRect r=option.rect.adjusted(10,0,-10,0);
        // .tag: 600 10px, radius 3, padding 1px 4px.
        const QString tag=index.data(TagRole).toString();
        QFont tagFont=option.font; tagFont.setPixelSize(10); tagFont.setWeight(QFont::DemiBold);
        const QFontMetrics tm(tagFont);
        const QRect chip(r.left(),r.center().y()-tm.height()/2-1,tm.horizontalAdvance(tag)+8,tm.height()+2);
        const auto colours=tagColoursFor(tag,*dark);
        QPainterPath path; path.addRoundedRect(chip,3,3);
        p->fillPath(path,colours.first);
        p->setFont(tagFont); p->setPen(colours.second); p->drawText(chip,Qt::AlignCenter,tag);
        // The label, 8 px after the tag (.it gap).
        QFont labelFont=option.font; labelFont.setPixelSize(13);
        p->setFont(labelFont); p->setPen(option.state & QStyle::State_Selected?pal.white:pal.text);
        const QString label=index.data(Qt::DisplayRole).toString();
        const int labelWidth=QFontMetrics(labelFont).horizontalAdvance(label);
        const QRect labelRect(chip.right()+9,r.top(),labelWidth+2,r.height());
        p->drawText(labelRect,Qt::AlignLeft|Qt::AlignVCenter,label);
        // .d: margin-left auto, faint, 11.5 px, 16 px from the label.
        QFont detailFont=option.font; detailFont.setPixelSize(12);
        p->setFont(detailFont); p->setPen(pal.faint);
        const QRect detail(labelRect.right()+16,r.top(),r.right()-labelRect.right()-16,r.height());
        p->drawText(detail,Qt::AlignRight|Qt::AlignVCenter,
                    QFontMetrics(detailFont).elidedText(index.data(DetailRole).toString(),Qt::ElideRight,detail.width()));
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &) const override
    {
        QFont f=option.font; f.setPixelSize(13);
        return QSize(400,QFontMetrics(f).height()+8);       // .it padding 3px 10px, line-height 1.4
    }
private:
    const bool *dark;
};
}

GoToBox::GoToBox(QWidget *parent) : QFrame(parent)
{
    setObjectName("ideGoTo");
    setAttribute(Qt::WA_StyledBackground,true);
    auto l=new QVBoxLayout(this); l->setContentsMargins(1,1,1,1); l->setSpacing(0);
    auto field=new QWidget; field->setObjectName("ideGoToField");
    auto fl=new QVBoxLayout(field); fl->setContentsMargins(10,6,10,6);
    edit=new QLineEdit; edit->setObjectName("ideGoToInput");
    edit->setPlaceholderText("file, @symbol, face 7, :line, >command, ?topic");
    fl->addWidget(edit);
    view=new QListWidget; view->setObjectName("ideGoToList"); view->setFrameShape(QFrame::NoFrame);
    view->setFocusPolicy(Qt::NoFocus); view->setUniformItemSizes(true);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setItemDelegate(new RowDelegate(view,&dark));
    hint=new QLabel; hint->setObjectName("ideGoToHint"); hint->setWordWrap(true); hint->setTextFormat(Qt::RichText);
    l->addWidget(field); l->addWidget(view,1); l->addWidget(hint);
    auto shadow=new QGraphicsDropShadowEffect(this);        // .pop box-shadow 0 10px 24px
    shadow->setBlurRadius(24); shadow->setOffset(0,10); shadow->setColor(QColor(0,0,0,128));
    setGraphicsEffect(shadow);
    edit->installEventFilter(this);
    connect(edit,&QLineEdit::textChanged,this,[this] { refresh(); });
    connect(view,&QListWidget::itemActivated,this,[this] { accept(); });
    connect(view,&QListWidget::itemClicked,this,[this] { accept(); });
    hide();
}

void GoToBox::open(const QString &prefix,bool projectScope,bool darkScheme)
{
    project=projectScope; dark=darkScheme;
    cache=sources?sources(projectScope):GoToSources();
    const PopupPalette p=popupPalette(dark);
    setStyleSheet(fieldStyleSheet("ideGoToField",dark)+
                  QString("#ideGoTo { background: %1; border: 1px solid %2; border-radius: 5px; }"
                          "#ideGoToField { background: %1; border-top-left-radius: 5px; border-top-right-radius: 5px; }"
                          "#ideGoToList { background: %1; border: none; }"
                          "#ideGoToHint { color: %3; font-size: 12px; padding: 6px 12px; border-top: 1px solid %4; background: %1;"
                          " border-bottom-left-radius: 5px; border-bottom-right-radius: 5px; }")
                      .arg(p.popup.name(),popupFrame(dark).name(),p.dim.name(),p.line.name()));
    const QString code=QString("<span style=\"font-family:'Cascadia Code','Cascadia Mono',Consolas,monospace;color:%1\">%2</span>")
                           .arg(p.text.name());
    hint->setText("Prefixes: "+code.arg("@")+" symbol &middot; "+code.arg("v")+"/"+code.arg("e")+"/"+code.arg("f")+"/"+code.arg("b")+
                  " element &middot; "+code.arg(":")+" line &middot; "+code.arg("&gt;")+" command palette &middot; "+
                  code.arg("?")+" manual topic &middot; plain text = file name");
    const QWidget *parent=parentWidget();
    const int w=qMin(620,parent->width()-40);
    setGeometry((parent->width()-w)/2,8,w,qMin(420,parent->height()-16));
    edit->setText(prefix);
    refresh();
    show(); raise(); edit->setFocus(); edit->setCursorPosition(int(prefix.size()));
}

void GoToBox::refresh()
{
    shown=goToResults(edit->text(),cache);
    view->clear();
    for(const auto &c:shown) {
        auto item=new QListWidgetItem(c.label);
        item->setData(TagRole,c.kind); item->setData(DetailRole,c.detail); item->setToolTip(c.detail);
        view->addItem(item);
    }
    if(view->count()) view->setCurrentRow(0);
    // As tall as its rows (card H), up to 14 of them; no list when nothing matches.
    view->setVisible(view->count()>0);
    if(view->count()) view->setFixedHeight(view->sizeHintForRow(0)*qMin(int(view->count()),14)+2);
    resize(width(),sizeHint().height());
}

void GoToBox::accept()
{
    const int row=view->currentRow();
    if(row<0 || row>=shown.size()) return;
    const GoToCandidate c=shown[row];
    hide();
    if(chosen) chosen(c);
}

bool GoToBox::eventFilter(QObject *watched,QEvent *event)
{
    if(watched==edit && event->type()==QEvent::KeyPress) {
        const auto *k=static_cast<QKeyEvent *>(event);
        const int row=view->currentRow();
        switch(k->key()) {
        case Qt::Key_Escape: hide(); if(parentWidget()) parentWidget()->setFocus(); return true;
        case Qt::Key_Return: case Qt::Key_Enter: accept(); return true;
        case Qt::Key_Down: if(row+1<view->count()) view->setCurrentRow(row+1); return true;
        case Qt::Key_Up: if(row>0) view->setCurrentRow(row-1); return true;
        case Qt::Key_PageDown: view->setCurrentRow(qMin(view->count()-1,row+10)); return true;
        case Qt::Key_PageUp: view->setCurrentRow(qMax(0,row-10)); return true;
        default: break;
        }
    }
    if(watched==edit && event->type()==QEvent::FocusOut && static_cast<QFocusEvent *>(event)->reason()==Qt::MouseFocusReason && !view->underMouse()) hide();
    return QFrame::eventFilter(watched,event);
}

}
