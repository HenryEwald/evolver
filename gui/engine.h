#pragma once
#include <QObject>
#include <memory>
#include "commandcapture.h"
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QStringDecoder>
#include <QJsonObject>
#include <QVector>
#include <array>
#include <QList>
#include <QSet>
#include <QThread>
#include <algorithm>
#include <functional>
#include "selection.h"
extern "C" {
#include "protocol/protocol.h"
}
// Worker threads of a new engine in the GUI and in interactive MCP sessions,
// never more than the processors (D-296). A sweep shares the processors among
// its cases (sweepThreads); replays and the other job tools keep -p1.
inline constexpr int kDefaultEngineThreads=8;
inline QString engineThreadOption(int threads=kDefaultEngineThreads)
{ return "-p"+QString::number(std::clamp(threads,1,std::max(1,QThread::idealThreadCount()))); }
class Engine : public QObject
{
    friend struct EngineFrameTest;
    static constexpr int StartupLimit=60000;   // ms without a first message
public:
    struct Diagnostic {
        QString severity,code,text,sourceFile,sourceKind;
        int line=0;
        quint64 execution=0,generation=0;
    };
    explicit Engine(QObject *parent);
    ~Engine();
    void launch(const QString &executable,const QString &model,const QString &directory);
    void setExtraArguments(const QStringList &arguments) { extraArguments=arguments; }
    QString executablePath() const { return launchedExecutable; }
    QString workingDirectory() const { return directory; }
    QString version() const { return engineVersion; }
    // The EVOLVERPATH this engine was launched with.
    QString searchPath() const { return searchPathValue; }
    // Phase 19: the engine's own command-line options, exactly as `src/tmain.c`
    // parses them, placed before the datafile argument. A workspace records
    // this list and a restart applies it, so a session that was run with `-x`
    // or a different thread count is reproduced rather than described.
    QStringList options{engineThreadOption()};
    bool submit(const QString &text,const std::function<void()> &accepted={});
    quint64 requestId() const { return request; }
    quint64 executionId() const { return execution; }
    quint64 promptId() const { return prompt; }
    QString launchModel;
    // D-299: ask the engine to show constraint surfaces until the user or the
    // model's file says otherwise. Read at launch; only the shell sets it.
    bool constraintsByDefault=false;
    // D-300: largest geometry snapshot this client accepts, in MiB. 16 is the
    // protocol v1 ceiling; a larger value is asked for at launch.
    unsigned geometryMiB=16;
    bool cancel();
    bool forceTerminate();
    // An owned disposable process has its own five-second lifecycle deadline;
    // this never changes the interactive Stop/force guard above.
    void terminateOwnedProcess(const QString &reason);
    qint64 childProcessId() const { return process.processId(); }
    // 21ad: the child's exit code once it has exited (the error number when
    // -x or -w ended it).
    int exitCode() const { return childCode; }
    // 21ae: called with each piece of the engine's standard output.
    std::function<void(const QString &)> printed;
    bool hasExited() const { return childExited; }
    void stop();
    // Authoritative state (phase 07). The engine owns runtime truth; these
    // hold the last complete snapshot it published at a safe boundary.
    bool queryState();
    // D-301: the same query, then the current surface again with its detail
    // inside `planes` (rows a.x <= b; empty for the whole model). Only for an
    // engine whose last snapshot was simplified.
    bool queryDetail(const QVector<std::array<double,4>> &planes);
    bool queryNumericalState();
    // D-234 replies belong to their explicit query, never the GUI state cache.
    std::function<void(QJsonObject,QString)> numericalStateReceived;
    // Phase 12: the same safe-boundary query, additionally asking for one
    // bounded element page or one bounded list of packed element IDs. The
    // engine answers on the state snapshot as an optional additive v1 field
    // (D-042); an engine that does not know the field simply answers without
    // one, and `elementPage` stays empty.
    bool queryElements(const QJsonObject &request,bool retainReply=true);
    using PageReceiver=std::function<void(const QJsonObject &)>;
    // FIX-480: one page for `receiver` alone. Like the editor binding's pages it is not
    // published, so a walk over the mesh does not refresh the window once per page.
    // An empty page means the surface changed or no answer came.
    bool queryElementsFor(const QJsonObject &request,PageReceiver receiver);
    // Background binding has its own delivery. An empty page ends a read
    // that could not supply entries at the requested boundary.
    bool bindingPagePending() const { return bindingPageDeadline.isValid(); }
    std::function<void(const QJsonObject &)> bindingPageReceived;
    quint64 bindingPages=0;
    QJsonObject elementPage;
    quint64 elementPageGeneration=0,elementPageRevision=0,elementPages=0;
    // Architecture E2: the request whose reply set elementPage. A consumer
    // keeps requestId() after its queryElements and takes only its own page.
    quint64 elementPageRequest=0;
    // The request answered by the last applied snapshot (0 when unsolicited).
    quint64 stateRequest=0;
    // A consumer that stopped waiting retires its request; a late reply still
    // updates the published state but contributes no element page.
    void expireElementRequest(quint64 id);
    // T1 step 3: a consumer that gave up on any read (state, element page or
    // numerical profile) frees the slot at once, so its timeout allows the
    // next read without waiting for the Engine's own deadline. The late reply
    // is still consumed: a stale profile, or a boundary with no page.
    void retireRead(quint64 id);
    // T1 (FIX-084): one read in flight per connection. The owner serves one
    // query at a boundary and refuses an overlapping one, so a second read is
    // refused here instead of drawing an untagged refusal. A read is settled
    // by its own reply, its own tagged refusal, its consumer's retirement or
    // the deadline; an untagged refusal is left to the deadline.
    bool readPending() const { return readRequest!=0; }
    quint64 pendingReadRequest() const { return readRequest; }
    static constexpr qint64 readDeadlineMs=10000;
    // Retires the read when `elapsed` has passed the deadline (the frame
    // timer passes the read's own clock). True when it retired one.
    bool expireOverdueRead(qint64 elapsed);
    quint64 overdueReads=0;
    int expiredElementCount() const { return int(expiredElementRequests.size()); }
    bool haveElementPage=false;
    static bool staleSnapshot(quint64 generation,quint64 revision,
                              quint64 currentGeneration,quint64 currentRevision,
                              bool haveCurrent);
    // T4 (FIX-091). The identity of the published picture (empty when there is none).
    PictureIdentity publishedPicture() const;
    // Counts and total energy of the current state, as exact strings.
    QString stateFingerprint() const;
    // Empty while `picture` is the current model's picture, else why not.
    QString pictureStaleReason(const PictureIdentity &picture) const;
    QJsonObject stateValues,stateFormat;
    QString stateName,lastProtocolError;
    quint64 stateGeneration=0,stateRevision=0,staleStates=0;
    bool haveState=false;
    std::function<void()> stateChanged;
    // D-260: command_started, which publishes no state and no status text;
    // the workflow controls follow it without polling.
    std::function<void()> executionStarted;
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
    // D-204: the engine marked the visible snapshot "provisional", a live
    // frame published while an execution was still running. The final frame
    // of a successful execution arrives at its boundary without the mark.
    bool geometryProvisional=false;
    quint64 provisionalSnapshots=0,geometryStateRevision=0;
    // D-259: the optional `progress` object of the newest provisional frame
    // of the running execution (energy, scale and, inside a counted repeat,
    // loop, done, count, depth and fraction, all decimal strings). Empty when
    // no execution runs or the engine sent none. Provisional, like the frame.
    QJsonObject liveProgress;
    quint64 liveProgressFrames=0;
    std::function<void()> geometryChanged;
    bool ready=false, finished=false, failed=false;
    // Busy and input-needed are the engine's own condition, not a guess made
    // from transcript text: `busy()` is an execution the engine actually
    // started, and `inputContext()` is the context of the prompt it is waiting
    // on ("main", "file_name", "graphics", "continuation", ...).
    bool busy() const { return active; }
    bool stopPending() const { return cancelRequested; }
    QString inputContext() const { return context; }
    // The engine's own prompt text for the pending input, exactly as it was
    // published. A client answering a prompt matches on this rather than
    // assuming which prompt it is looking at.
    QString promptFor() const { return promptMessage; }
    // Reports the outcome and boundary of each completed execution so the
    // history can record what actually happened rather than assume success.
    std::function<void(const QString &outcome,const QString &boundary)> commandFinished;
    QList<Diagnostic> diagnostics;
    std::function<void(const Diagnostic &)> diagnostic;
    QString boundary,session;
    // Recent engine events, bounded to 10000 records and 4 MiB. The oldest
    // records give way to new ones; droppedRecords counts them (FIX-035).
    QStringList records;
    quint64 recordNumber=0,droppedRecords=0;
    qsizetype recordBytes=0,peakRecordBytes=0,peakRecordCount=0;
    qsizetype recordLimit=10000,recordByteLimit=4*1024*1024;
    bool traceComplete() const { return droppedRecords==0; }
    std::weak_ptr<CommandCapture> capture;
    void afterCommandDrain(QObject *context, std::function<void()> done);
    // Optional observation of frames already queued to the transport. Verifiers
    // use this to distinguish background GUI commands from private worker input.
    std::function<void(const QJsonObject &)> controlSent;
    // Headless consumers may release already consumed event evidence between
    // reads. Desktop verification retains its existing bounded history.
    void releaseEventRecords();
    QByteArray stdoutBytes,stderrBytes;
    quint64 stdoutDropped=0,stderrDropped=0;
    std::function<void(const QString &)> output;
    std::function<void(const QString &)> status;
    std::function<void(int)> exited;
    // Architecture E1: a replaced engine keeps running until deleteLater, so
    // every observer it could still call is dropped here in one place.
    void detachObservers();
private:
    QString directory,launchedExecutable,searchPathValue,engineVersion;
    QStringList extraArguments;
    QProcess process;
    QTcpServer server;
    QTcpSocket *socket=nullptr;
    QTimer startup,frameTimer,closing;
    evg_decoder decoder;
    quint64 sendSequence=0,receiveSequence=0,request=0,execution=0,generation=0,prompt=0;
    quint64 numericalRequest=0,numericalGeneration=0,numericalRevision=0;
    void finishBindingPage(const QJsonObject &page={});
    QElapsedTimer bindingPageDeadline;
    quint64 transientElementRequest=0,bindingGeneration=0,bindingRevision=0;
    PageReceiver pageReceiver;
    QSet<quint64> expiredBindingRequests,expiredElementRequests;
    // Retired IDs are kept only until their late reply or a bound.
    static void rememberExpired(QSet<quint64> &set,quint64 id);
    quint64 readRequest=0;
    QElapsedTimer readClock;
    void beginRead() { readRequest=request; readClock.start(); }
    QString context,promptMessage;
    bool negotiated=false,active=false,stopping=false,ack=false;
    bool cancelRequested=false,cancelObserved=false;
    QElapsedTimer cancelTimer;
    QStringDecoder outDecoder{QStringDecoder::Utf8},errDecoder{QStringDecoder::Utf8};
    void *job=nullptr;
    bool send(const QString &type,QJsonObject payload,QJsonObject fields={});
    static int receive(void *,unsigned,const unsigned char *,size_t);
    bool event(const cJSON *);
    bool geometryChunk(const unsigned char *,size_t);
    void discardGeometry();
    // One pending transaction at a time, as protocol v1 requires. T2: the
    // protocol bounds a transaction to 10 s absolute from its begin, for a
    // stale (discarded) transaction as well as one that will publish, so the
    // start is taken from a monotonic clock that tests can replace.
    struct GeometryTransaction {
        QByteArray bytes;
        QJsonObject manifest;
        QString encoding;
        quint64 snapshot=0,chunks=0,size=0,index=0,received=0;
        quint64 generation=0,state=0,revision=0,started=0;
        // E2: a transaction that can no longer be published (stale at begin,
        // or invalidated or overtaken before its end) is still read to its
        // end, so its well-formed chunks are not mistaken for a violation.
        bool open=false,provisional=false,discard=false;
    } tx;
    static constexpr quint64 geometryTransactionMs=10000;
    std::function<quint64()> clock;
    // False, after failing the session, once the open transaction is past
    // its deadline.
    bool geometryOnTime();
    void frameTick();
    void geometryAtEof();
    static constexpr quint64 writeProgressMs=2000;
    quint64 writeProgressAt=0;
    // False, after failing the session, once queued bytes made no progress
    // for writeProgressMs.
    bool writeOnTime(qint64 queued);
    void beginDiscard();
    void failure(const QString &);
    void drain(bool error);
    void finalize();
    QElapsedTimer evictionNotice;
    bool childExited=false;
    bool drainScheduled[2]={false,false};
    int childCode=0;
    QProcess::ExitStatus childStatus=QProcess::NormalExit;
};
