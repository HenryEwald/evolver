#pragma once
#include <QClipboard>
#include <QGuiApplication>
#include <QtTest/QTest>

namespace Verify {
// The clipboard belongs to the whole desktop: another route window, or the
// user, can copy between a route's Copy click and its look at the result
// (FIX-152). Copy again only while another program owns the clipboard. The
// text of a copy that is still this window's own is returned as it is.
template<class Copy>
QString copiedText(Copy copy,int tries=20)
{
    QString text;
    for(int i=0;i<tries;++i) {
        if(i) QTest::qWait(50);
        copy();
        text=QGuiApplication::clipboard()->text();
        if(QGuiApplication::clipboard()->ownsClipboard()) break;
    }
    return text;
}
}
