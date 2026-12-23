#pragma once
#include <QEvent>
#include <QFrame>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

// A design dock's scroll area with an optional pinned footer (reference 01:
// the dock's primary actions stay in view below the scrolling form). The
// footer sits under the viewport through the viewport margins, so the dock
// widget is still this QScrollArea for every caller that casts it.
class DesignDockScroll : public QScrollArea {
public:
    explicit DesignDockScroll(QWidget *parent=nullptr) : QScrollArea(parent) {
        foot=new QWidget(this);
        foot->setObjectName("designDockFooter");
        foot->setAutoFillBackground(true);
        auto stack=new QVBoxLayout(foot);
        stack->setContentsMargins(0,0,0,0);
        stack->setSpacing(0);
        auto rule=new QFrame;
        rule->setFrameShape(QFrame::HLine);
        rule->setFrameShadow(QFrame::Plain);
        stack->addWidget(rule);
        rows=new QWidget;
        auto list=new QVBoxLayout(rows);
        list->setContentsMargins(8,6,8,6);
        list->setSpacing(4);
        stack->addWidget(rows);
        foot->hide();
        viewport()->installEventFilter(this);
    }
    // A panel's footer row. It shows while its owner is shown in the current
    // form, and goes with the owner when a rebuild replaces the form.
    void addFooter(QWidget *row,QWidget *owner) {
        // The row survives until deleteLater runs. A second form rebuild can
        // call sync() after the first owner has already been destroyed.
        row->setProperty("designDockFooterOwner",QVariant::fromValue(QPointer<QWidget>(owner)));
        rows->layout()->addWidget(row);
        owner->installEventFilter(this);
        QObject::connect(owner,&QObject::destroyed,row,[row]{row->hide();row->deleteLater();});
        sync();
    }
    void sync() {
        bool any=false;
        for(auto row:rows->findChildren<QWidget *>(QString(),Qt::FindDirectChildrenOnly)) {
            auto owner=row->property("designDockFooterOwner").value<QPointer<QWidget>>();
            const bool shown=owner&&widget()&&widget()->isAncestorOf(owner)&&!owner->isHidden();
            row->setVisible(shown);
            any=any||shown;
        }
        foot->setVisible(any);
        const int height=any?foot->sizeHint().height():0;
        if(viewportMargins().bottom()!=height)setViewportMargins(0,0,0,height);
        place();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QScrollArea::resizeEvent(event);
        place();
    }
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object==viewport()&&(event->type()==QEvent::Resize||event->type()==QEvent::Move))place();
        else if(object!=viewport()&&(event->type()==QEvent::ShowToParent||event->type()==QEvent::HideToParent))sync();
        return QScrollArea::eventFilter(object,event);
    }
private:
    // Under the viewport and beside the vertical scroll bar, so the bar's
    // range still matches the visible form.
    void place() {
        if(!foot->isVisible())return;
        const auto v=viewport()->geometry();
        const int height=viewportMargins().bottom();
        foot->setGeometry(v.left(),v.bottom()+1,v.width(),height);
        foot->raise();
    }
    QWidget *foot=nullptr, *rows=nullptr;
};
