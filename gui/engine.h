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
    // Authoritative state (phase 07). The engine owns runtime truth; these
    // hold the last complete snapshot it published at a safe boundary.
    bool queryState();
    static bool staleSnapshot(quint64 generation,quint64 revision,
                              quint64 currentGeneration,quint64 currentRevision,
                              bool haveCurrent);
    QJsonObject stateValues,stateFormat;
    QString stateName,lastProtocolError;
    quint64 stateGeneration=0,stateRevision=0,staleStates=0;
    bool haveState=false;
    std::function<void()> stateChanged;
    // Geometry snapshots (phase 08). Receipt and transaction validation only:
    // the engine owns the capture, and this holds the last complete snapshot
    // it committed. Nothing here renders or edits geometry; the viewport and
    // selection are later phases.
    QByteArray geometryBytes;
    QJsonObject geometryManifest;
    QString geometryEncoding;
    quint64 geometryGeneration=0,geometryRevision=0,geometrySnapshot=0;
    quint64 geometrySnapshots=0,staleGeometry=0;
    bool haveGeometry=false;
    std::function<void()> geometryChanged;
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
    bool geometryChunk(const unsigned char *,size_t);
    void discardGeometry();
    // One pending transaction at a time, as protocol v1 requires.
    QByteArray pendingGeometry;
    QJsonObject pendingManifest;
    QString pendingEncoding;
    quint64 pendingSnapshot=0,pendingChunks=0,pendingBytes=0,pendingIndex=0;
    quint64 pendingGeneration=0,pendingState=0,pendingRevision=0;
    bool pending=false;
    void failure(const QString &);
    void drain(bool error);
    void finalize();
    qsizetype recordBytes=0;
    bool childExited=false;
    int childCode=0;
    QProcess::ExitStatus childStatus=QProcess::NormalExit;
};
