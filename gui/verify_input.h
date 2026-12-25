#pragma once
// Verification input that never moves the user's real cursor.
//
// QTest::mouseMove(QWidget *, pos) with no button held calls
// QCursor::setPos (Qt 6.8 qtestmouse.h, kept for Qt < 6.3 compatibility), so
// a route that hovered a widget pulled the desktop cursor while the user was
// working (planning/gui/validation/ui-sweep/bugs.md). Use this only for a
// move with no button held; during a QTest drag the widget overload sends
// the event directly and never moves the cursor. The QWindow overload
// delivers the same move through QWindowSystemInterface without touching the
// cursor, and Qt routes it to the widget under the point exactly as before.
#include <QPoint>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

namespace VerifyInput {

inline void mouseMove(QWidget *widget,QPoint pos=QPoint(),int delay=-1)
{
    if(!widget) return;
    if(pos.isNull()) pos=widget->rect().center();
    QWidget *top=widget->window();
    if(!top->windowHandle()) top->winId();
    QTest::mouseMove(top->windowHandle(),widget->mapTo(top,pos),delay);
}

// Moves to `pos` in steps, as a hand does. One move is not enough in a menu:
// Qt drops a move to the point of the last one, which a menu that opens twice
// at one place gets, and a QMenu ignores its first six moves (FIX-015).
// A click on a submenu item that was never hovered then closes the menu.
inline void hover(QWidget *widget,QPoint pos)
{
    for(int step=10;step>=0;--step) mouseMove(widget,pos-QPoint(4*step,0));
}

}
