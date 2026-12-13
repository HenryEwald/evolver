#pragma once
#include <QString>

// Pipes have no execution IDs. Only protocol diagnostics can establish cause.
struct CommandCapture {
    struct Stream {
        QString tail;
        quint64 bytes=0;
        bool truncated=false;
        void append(const QString &text,qsizetype count) {
            bytes+=count;
            tail+=text;
            if(tail.size()>65536) {
                tail=tail.right(65536);
                if(tail.front().isLowSurrogate()) tail.removeFirst();
                truncated=true;
            }
        }
    };
    Stream out,err;
    quint64 execution=0;
    QString diagnostic;
    bool completed=false;
};
