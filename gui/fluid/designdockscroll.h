#pragma once
#include <QEvent>
#include <QFrame>
#include <QPointer>
#include <QScopedValueRollback>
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
        foot->installEventFilter(this);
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
        fit();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QScrollArea::resizeEvent(event);
        fit();
    }
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object==viewport()&&(event->type()==QEvent::Resize||event->type()==QEvent::Move))fit();
        // Wrapped text in a row (a blocking reason) changes the footer's height.
        else if(object==foot&&event->type()==QEvent::LayoutRequest)fit();
        else if(object!=viewport()&&object!=foot&&(event->type()==QEvent::ShowToParent||event->type()==QEvent::HideToParent))sync();
        return QScrollArea::eventFilter(object,event);
    }
private:
    // The footer is as tall as its rows need at the viewport's width.
    void fit() {
        if(fitting)return;
        const QScopedValueRollback<bool> guard(fitting,true);
        // A new margin can add or remove the scroll bar, which changes the width.
        for(int pass=0;pass<3;++pass) {
            const int width=viewport()->width();
            const int height=foot->isHidden()?0:foot->hasHeightForWidth()?foot->heightForWidth(width):foot->sizeHint().height();
            if(viewportMargins().bottom()==height)break;
            setViewportMargins(0,0,0,height);
        }
        place();
    }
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
    bool fitting=false;
};
