#include "stdiotransport.h"
#include <QCoreApplication>
#include <cstdio>
#ifdef Q_OS_WIN
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#else
#include <unistd.h>
#include <poll.h>
#include <cerrno>
#endif
namespace Mcp {
StdioTransport::StdioTransport(QObject *parent):QObject(parent)
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdin),_O_BINARY); _setmode(_fileno(stdout),_O_BINARY);
#endif
}
StdioTransport::~StdioTransport() { stopping=true; if(reader) { reader->wait(); delete reader; } }
void StdioTransport::send(const QByteArray &line)
{
    QMutexLocker lock(&mutex);
    if(std::fwrite(line.constData(),1,static_cast<size_t>(line.size()),stdout)!=static_cast<size_t>(line.size()) || std::fflush(stdout)!=0)
        QCoreApplication::quit();
}
void StdioTransport::consume(const QByteArray &bytes)
{
    lines.append(bytes);
    for(;;) {
        QByteArray line; QString error;
        if(lines.next(&line,&error)) receive(line);
        else if(!error.isEmpty()) send(encodeError(QJsonValue::Null,ErrorCode::Parse,error));
        else break;
    }
}
void StdioTransport::start(std::function<void(const QByteArray &)> handler)
{
    receive=std::move(handler);
    reader=QThread::create([this] {
        char block[8192];
        while(!stopping) {
#ifdef Q_OS_WIN
            const HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
            const DWORD type=GetFileType(input);
            if(type==FILE_TYPE_CHAR) { std::fputs("MCP stdin must be a pipe or file\n",stderr); break; }
            unsigned long available=sizeof(block);
            if(type==FILE_TYPE_PIPE) {
                if(!PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)) break;
                if(!available) { QThread::msleep(20); continue; }
            }
            const int n=_read(_fileno(stdin),block,static_cast<unsigned>(qMin<unsigned long>(available,sizeof(block))));
#else
            pollfd fd{fileno(stdin),POLLIN,0};
            const int ready=::poll(&fd,1,50);
            if(ready<0 && errno==EINTR) continue;
            if(ready<0) break;
            if(!ready) continue;
            const auto n=::read(fd.fd,block,sizeof(block));
            if(n<0 && errno==EINTR) continue;
#endif
            if(n<=0) break;
            const QByteArray bytes(block,n);
            QMetaObject::invokeMethod(this,[this,bytes] { consume(bytes); },Qt::QueuedConnection);
        }
        if(!stopping) QMetaObject::invokeMethod(this,[] { QCoreApplication::quit(); },Qt::QueuedConnection);
    });
    reader->start();
}
}
