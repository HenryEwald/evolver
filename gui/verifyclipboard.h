#pragma once
#include <QClipboard>
#include <QGuiApplication>
#include <QtTest/QTest>

namespace Verify {
// The clipboard belongs to the whole desktop: another route window, or the
// user, can copy between a route's Copy click and its look at the result
// (FIX-152). Copy again only while another program owns the clipboard. The
// text of a copy that is still this window's own is returned as it is.
template<class Copy,class Read>
auto copied(Copy copy,Read read,int tries=20)
{
    for(int i=1;;++i) {
        copy();
        auto result=read();
        if(i>=tries || QGuiApplication::clipboard()->ownsClipboard()) return result;
        QTest::qWait(50);
    }
}

template<class Copy>
QString copiedText(Copy copy,int tries=20)
{
    return copied(copy,[] { return QGuiApplication::clipboard()->text(); },tries);
}
}
