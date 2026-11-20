// Editor workspace Task 18 (D-238): see peekview.h.
#include "ide/peekview.h"
#include "ide/feeditor.h"

#include <QKeyEvent>
#include <QLabel>
#include <QVBoxLayout>

namespace Ide {

PeekView::PeekView(QWidget *viewport,bool script) : QFrame(viewport)
{
    setObjectName("idePeek");
    auto l=new QVBoxLayout(this); l->setContentsMargins(1,1,1,1); l->setSpacing(0);
    header=new QLabel; header->setObjectName("idePeekHeader"); header->setMargin(4); header->setIndent(6);
    view=new FeEditor(script); view->setObjectName("idePeekEditor"); view->setReadOnly(true);
    view->installEventFilter(this); view->viewport()->installEventFilter(this);
    l->addWidget(header); l->addWidget(view,1);
    hide();
}

void PeekView::showAt(const QString &title,const QString &text,int target,int top,bool dark)
{
    line=target;
    setStyleSheet(dark?"#idePeek { background: #1b1f24; border: 1px solid #4c9be8; } #idePeekHeader { color: #c3cad3; background: #252b33; }"
                      :"#idePeek { background: #ffffff; border: 1px solid #1f6fd1; } #idePeekHeader { color: #2b3036; background: #eef1f5; }");
    header->setText(title+QStringLiteral("   ·   Enter: go there   Esc: close"));
    view->applyTheme(dark?Theme::Scheme::Dark:Theme::Scheme::Light);
    view->setReadOnly(false); view->setText(text); view->setSavedText(text); view->setReadOnly(true);
    const int lineHeight=int(view->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const QWidget *vp=parentWidget();
    setGeometry(0,top,vp->width(),header->sizeHint().height()+lineHeight*8+6);
    view->setFirstVisibleLine(qMax(0,target-2));
    view->setCursorPosition(target,0);
    show(); raise(); view->setFocus();
}

bool PeekView::eventFilter(QObject *watched,QEvent *event)
{
    if(event->type()==QEvent::KeyPress) {
        const auto *k=static_cast<QKeyEvent *>(event);
        if(k->key()==Qt::Key_Escape) { hide(); if(parentWidget()) parentWidget()->setFocus(); return true; }
        if(k->key()==Qt::Key_Return || k->key()==Qt::Key_Enter) { hide(); if(goTo) goTo(line); return true; }
    }
    if(event->type()==QEvent::MouseButtonDblClick && watched==view->viewport()) {
        hide(); if(goTo) goTo(line);
        return true;
    }
    return QFrame::eventFilter(watched,event);
}

}
