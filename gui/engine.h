#pragma once
#include <QObject>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QStringDecoder>
#include <QJsonObject>
#include <functional>
extern "C" {
#include "protocol/protocol.h"
}
class Engine : public QObject
{
public:
    explicit Engine(QObject *parent);
    ~Engine();
    void launch(const QString &executable,const QString &model,const QString &directory);
    bool submit(const QString &text);
    bool cancel();
    bool forceTerminate();
    qint64 childProcessId() const { return process.processId(); }
    void stop();
    bool ready=false, finished=false, failed=false;
    QString boundary,session;
    QStringList records;
    QByteArray stdoutBytes,stderrBytes;
    quint64 stdoutDropped=0,stderrDropped=0;
    std::function<void(const QString &)> output;
    std::function<void(const QString &)> status;
    std::function<void(int)> exited;
private:
    QProcess process;
    QTcpServer server;
    QTcpSocket *socket=nullptr;
    QTimer startup,frameTimer,closing;
    evg_decoder decoder;
    quint64 sendSequence=0,receiveSequence=0,request=0,execution=0,generation=0,prompt=0;
    QString context;
    bool negotiated=false,active=false,stopping=false,ack=false;
    bool cancelRequested=false,cancelObserved=false;
    QElapsedTimer cancelTimer;
    QStringDecoder outDecoder{QStringDecoder::Utf8},errDecoder{QStringDecoder::Utf8};
    void *job=nullptr;
    void send(const QString &type,QJsonObject payload,QJsonObject fields={});
    static int receive(void *,unsigned,const unsigned char *,size_t);
    bool event(const cJSON *);
    void failure(const QString &);
    void drain(bool error);
    void finalize();
    qsizetype recordBytes=0;
    bool childExited=false;
    int childCode=0;
    QProcess::ExitStatus childStatus=QProcess::NormalExit;
};
