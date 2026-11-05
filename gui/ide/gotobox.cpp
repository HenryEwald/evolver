// Editor workspace Task 19 (D-238): see gotobox.h. Rows read "badge  label
// detail" as in card H; the prefix line under the list repeats the card.
#include "ide/gotobox.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

namespace Ide {

GoToBox::GoToBox(QWidget *parent) : QFrame(parent)
{
    setObjectName("ideGoTo");
    auto l=new QVBoxLayout(this); l->setContentsMargins(6,6,6,6); l->setSpacing(4);
    edit=new QLineEdit; edit->setObjectName("ideGoToInput");
    edit->setPlaceholderText("Go to file, @symbol, element (face 7), :line, >command or ?manual topic");
    view=new QListWidget; view->setObjectName("ideGoToList"); view->setFrameShape(QFrame::NoFrame);
    view->setFocusPolicy(Qt::NoFocus); view->setUniformItemSizes(true);
    auto hint=new QLabel(QString::fromUtf8("Prefixes: @ symbol · v / e / f / b element · : line · > command palette · ? manual topic · plain text = file name"));
    hint->setObjectName("ideGoToHint"); hint->setEnabled(false); hint->setWordWrap(true);
    l->addWidget(edit); l->addWidget(view,1); l->addWidget(hint);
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
    setStyleSheet(dark?"#ideGoTo { background: #252b33; border: 1px solid #46505d; border-radius: 6px; }"
                       "#ideGoToList { background: transparent; color: #c3cad3; }"
                       "#ideGoToList::item:selected { background: #2f5e93; color: #ffffff; }"
                      :"#ideGoTo { background: #ffffff; border: 1px solid #b8c0cc; border-radius: 6px; }"
                       "#ideGoToList { background: transparent; color: #2b3036; }"
                       "#ideGoToList::item:selected { background: #cfe3fb; color: #1b1f24; }");
    const QWidget *p=parentWidget();
    const int w=qMin(620,p->width()-40);
    setGeometry((p->width()-w)/2,8,w,qMin(420,p->height()-16));
    edit->setText(prefix);
    refresh();
    show(); raise(); edit->setFocus(); edit->setCursorPosition(int(prefix.size()));
}

void GoToBox::refresh()
{
    shown=goToResults(edit->text(),cache);
    view->clear();
    for(const auto &c:shown) {
        auto item=new QListWidgetItem(QString("%1   %2      %3").arg(c.kind,-9).arg(c.label,c.detail));
        item->setToolTip(c.detail);
        view->addItem(item);
    }
    if(view->count()) view->setCurrentRow(0);
    // As tall as its rows (card H), up to 14 of them.
    const int rowHeight=view->count()?view->sizeHintForRow(0):view->fontMetrics().height()+4;
    view->setFixedHeight(rowHeight*qBound(1,int(view->count()),14)+6);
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
