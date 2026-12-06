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

}
