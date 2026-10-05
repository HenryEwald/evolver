#pragma once
#include <QString>

// Console paragraph normalization; engine transcript bytes stay untouched.
inline QString consoleText(const QString &incoming,bool &endedCR)
{
    if(incoming.isEmpty()) return incoming;
    QString text=incoming;
    if(endedCR && text.startsWith('\n')) text.remove(0,1);
    endedCR=incoming.endsWith('\r');
    text.replace("\r\n","\n");
    text.replace('\r','\n');
    return text;
}
