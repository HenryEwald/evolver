#include "engine.h"
#include "install.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPointer>
#include <utility>
#include <QRandomGenerator>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QRegularExpression>
#include <chrono>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
static uint64_t milliseconds()
{ return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count()); }
Engine::Engine(QObject *parent) : QObject(parent)
{
    evg_decoder_init(&decoder);
    startup.setSingleShot(true); closing.setSingleShot(true);
    connect(&startup,&QTimer::timeout,this,[this] { failure("Engine startup timed out"); });
    connect(&closing,&QTimer::timeout,this,[this] {
        failure("Engine did not shut down at a safe boundary within five seconds");
    });
    clock=milliseconds;
    frameTimer.setInterval(100);
    connect(&frameTimer,&QTimer::timeout,this,[this] { frameTick(); });
    connect(&server,&QTcpServer::newConnection,this,[this] {
        if(socket) { server.nextPendingConnection()->deleteLater(); return; }
        socket=server.nextPendingConnection(); server.close();
        // D-151: interactive control frames must not wait for TCP coalescing.
        socket->setSocketOption(QAbstractSocket::LowDelayOption,1);
        connect(socket,&QTcpSocket::bytesWritten,this,[this](qint64) { writeProgressAt=clock(); });
        connect(socket,&QTcpSocket::readyRead,this,[this] {
            const auto bytes=socket->readAll();
            if(!evg_tick(&decoder,milliseconds()) || !evg_feed(&decoder,bytes.constData(),
                static_cast<size_t>(bytes.size()),receive,this)) failure("Invalid engine protocol");
        });
        connect(socket,&QTcpSocket::disconnected,this,[this] {
            const auto remaining=socket->readAll();
            if(!evg_feed(&decoder,remaining.constData(),static_cast<size_t>(remaining.size()),receive,this) ||
                !evg_eof(&decoder)) failure("Engine closed a truncated control frame");
            geometryAtEof();
            if(!ack && boundary!="STOPPED" && !finished && !failed) failure("Engine control connection lost; execution interrupted");
            finalize();
        });
        send("hello",{{"role","client"},{"versions",QJsonArray{1}}}); frameTimer.start();
    });
    connect(&process,&QProcess::readyReadStandardOutput,this,[this] { drain(false); });
    connect(&process,&QProcess::readyReadStandardError,this,[this] { drain(true); });
    connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError) {
        if(!finished) failure(process.errorString());
    });
    connect(&process,&QProcess::started,this,[this] {
        process.closeWriteChannel();
#ifdef Q_OS_WIN
        HANDLE child=OpenProcess(PROCESS_SET_QUOTA|PROCESS_TERMINATE,FALSE,
                                 static_cast<DWORD>(process.processId()));
        if(!child || !AssignProcessToJobObject(static_cast<HANDLE>(job),child)) {
            if(child) CloseHandle(child);
            failure("Cannot attach engine to kill-on-close Windows job"); return;
        }
        CloseHandle(child);
#endif
    });
    connect(&process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
        [this](int code,QProcess::ExitStatus exitStatus) {
            drain(false); drain(true);
            childExited=true; childCode=code; childStatus=exitStatus;
            finalize();
        });
}
Engine::~Engine()
{
    process.disconnect(this);
    // ~QObject deletes the control socket after this body; its disconnected()
    // must not reach failure() on a half-destroyed Engine (and through it a
    // half-destroyed DisposableValidation). Found under valgrind (D-249).
    if(socket) socket->disconnect(this);
    server.disconnect(this);
    status=nullptr; output=nullptr; exited=nullptr;
    if(process.state()!=QProcess::NotRunning) { process.kill(); process.waitForFinished(3000); }
#ifdef Q_OS_WIN
    if(job) CloseHandle(static_cast<HANDLE>(job));
#endif
    evg_decoder_free(&decoder);
}
void Engine::detachObservers()
{
    output=nullptr; printed=nullptr; status=nullptr; exited=nullptr;
    stateChanged=nullptr; executionStarted=nullptr; geometryChanged=nullptr;
    commandFinished=nullptr; diagnostic=nullptr;
    bindingPageReceived=nullptr; pageReceiver=nullptr; numericalStateReceived=nullptr;
    controlSent=nullptr; capture.reset();
}
void Engine::launch(const QString &executable,const QString &model,const QString &directory)
{
    if(!QFileInfo(executable).isAbsolute() || !QFileInfo(executable).isFile() ||
        !QFileInfo(directory).isDir()) { failure("Invalid engine executable or working directory"); return; }
#ifdef Q_OS_WIN
    job=CreateJobObjectW(nullptr,nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!job || !SetInformationJobObject(static_cast<HANDLE>(job),JobObjectExtendedLimitInformation,
                                       &limits,sizeof(limits))) {
        failure("Cannot create engine Windows job"); return;
    }
#endif
    this->directory=QFileInfo(directory).absoluteFilePath();
    launchedExecutable=QFileInfo(executable).absoluteFilePath();
    session=QString("%1%2").arg(QRandomGenerator::system()->generate64(),16,16,QChar('0'))
                          .arg(QRandomGenerator::system()->generate64(),16,16,QChar('0'));
    if(!server.listen(QHostAddress::LocalHost,0)) { failure(server.errorString()); return; }
    auto env=QProcessEnvironment::systemEnvironment();
    // Phase 23: a packaged GUI also gives the engine its installed samples
    // and manual, so nothing depends on the caller's own EVOLVERPATH.
    searchPathValue=Install::evolverPath(directory);
    env.insert("EVOLVERPATH",searchPathValue);
    if(constraintsByDefault) env.insert("EVOLVER_CONSTRAINT_PREVIEW","auto");
    else env.remove("EVOLVER_CONSTRAINT_PREVIEW");
    if(geometryMiB>16) env.insert("EVOLVER_GEOMETRY_MIB",QString::number(geometryMiB));
    else env.remove("EVOLVER_GEOMETRY_MIB");
    process.setProcessEnvironment(env); process.setWorkingDirectory(this->directory);
    QStringList args{"--bridge",QString::number(server.serverPort()),session};
    args<<options;
    args<<extraArguments;
    if(!model.isEmpty()) { launchModel=QFileInfo(model).absoluteFilePath(); args<<launchModel; }
    process.setProgram(executable); process.setArguments(args);
    if(status) status("STARTING: isolated real C engine");
    // A process that ends reports itself, so this limit is only for an engine
    // that stays silent. On a loaded PC the start can take many seconds (FIX-746).
    startup.start(StartupLimit); process.start();
}
bool Engine::send(const QString &type,QJsonObject payload,QJsonObject fields)
{
    if(failed) return false;
    if(!socket || socket->state()!=QAbstractSocket::ConnectedState) {
        failure("Engine control connection unavailable"); return false;
    }
    fields.insert("protocol_version",1); fields.insert("message_type",type);
    fields.insert("session_id",session); fields.insert("sequence",QString::number(++sendSequence));
    fields.insert("payload",payload);
    const auto bytes=QJsonDocument(fields).toJson(QJsonDocument::Compact);
    if(bytes.size()>EVG_CONTROL_MAX) { failure("Control event exceeds frame limit"); return false; }
    unsigned char header[EVG_HEADER]; evg_header(header,1,static_cast<uint32_t>(bytes.size()));
    if(socket->bytesToWrite()+bytes.size()+EVG_HEADER>4*1024*1024) {
        failure("Engine control write queue exceeded"); return false;
    }
    QByteArray frame(reinterpret_cast<const char *>(header),EVG_HEADER);
    frame.append(bytes);
    // T2: the 2 s write-progress deadline counts from the moment bytes start
    // waiting, and every bytesWritten restarts it (Engine::writeOnTime).
    if(socket->bytesToWrite()==0) writeProgressAt=clock();
    if(socket->write(frame)!=frame.size()) {
        failure("Incomplete engine control frame"); return false;
    }
    // D-156: start the small request's write before refreshing GUI controls.
    // flush is nonblocking; any unsent suffix remains in Qt's bounded queue.
    socket->flush();
    if(failed) return false;
    if(controlSent) controlSent(fields);
    return !failed;
}
bool Engine::submit(const QString &text,const std::function<void()> &accepted)
{
    if(failed || finished || stopping || cancelRequested || (!ready && context.isEmpty())) return false;
    const auto bytes=text.toUtf8();
    if(bytes.contains('\0') || bytes.size()>EVG_INPUT_MAX ||
        (!context.isEmpty() && bytes.size()>EVG_TEXT_MAX)) {
        if(output) output("[Input exceeds the engine input limit]\n");
        return false;
    }
    if(!context.isEmpty()) {
        if(!send("prompt_reply",{{"input_context",context},{"text",text}},
            {{"request_id",QString::number(request)},{"execution_id",QString::number(execution)},
             {"model_generation",QString::number(generation)},{"prompt_id",QString::number(prompt)}})) return false;
        context.clear(); promptMessage.clear();
    } else {
        QStringList parts;
        qsizetype position=0,encodedTotal=0;
        do {
            auto n=qMin<qsizetype>(EVG_TEXT_MAX,bytes.size()-position);
            QString part;
            for(;;) {
                while(position+n<bytes.size() && n>0 &&
                      (static_cast<unsigned char>(bytes[position+n])&0xc0)==0x80) --n;
                part=QString::fromUtf8(bytes.mid(position,n));
                const auto size=QJsonDocument(QJsonObject{{"text",part}}).toJson(QJsonDocument::Compact).size();
                if(size+512<=EVG_CONTROL_MAX) { encodedTotal+=size+512; break; }
                n/=2;
            }
            parts.append(part); position+=n;
        } while(position<bytes.size());
        if(parts.size()>EVG_INPUT_CHUNKS || encodedTotal>4*1024*1024) {
            if(output) output("[Input exceeds the chunk or encoded queue limit]\n");
            return false;
        }
        ++request;
        for(qsizetype i=0;i<parts.size();++i)
            if(!send("submit_input",{{"input_context","main"},{"text",parts[i]},
                 {"chunk_index",QString::number(i)},{"final",i==parts.size()-1}},
                 {{"request_id",QString::number(request)},{"model_generation",QString::number(generation)}})) return false;
    }
    ready=false;
    // Status observers run synchronously and must see the accepted row.
    if(accepted) accepted();
    if(status) status("RUNNING: waiting for interpreter completion");
    return true;
}
// Queries use the owner at a ready boundary and never carry Evolver source,
// so state inspection cannot advance the solver. A query consumes its own
// request ID, as protocol v1 requires.
bool Engine::queryState()
{
    if(failed || finished || stopping || active || cancelRequested ||
        !ready || !context.isEmpty() || readPending()) return false;
    ++request; beginRead();
    send("query_state",{},{{"request_id",QString::number(request)},
        {"model_generation",QString::number(generation)}});
    return true;
}
bool Engine::queryDetail(const QVector<std::array<double,4>> &planes)
{
    if(failed || finished || stopping || active || cancelRequested ||
        !ready || !context.isEmpty() || readPending()) return false;
    QJsonArray rows;
    for(const auto &plane:planes) {
        QJsonArray row;
        for(const double value:plane)row.append(QString::number(value,'g',17));
        rows.append(row);
    }
    ++request; beginRead();
    send("query_state",{{"geometry_region",QJsonObject{{"planes",rows}}}},
        {{"request_id",QString::number(request)},
         {"model_generation",QString::number(generation)}});
    return true;
}
bool Engine::queryElements(const QJsonObject &elements,bool retainReply)
{
    if(failed || finished || stopping || active || cancelRequested ||
        !ready || !context.isEmpty() || bindingPagePending() || readPending() ||
        (!retainReply && (!haveState || stateGeneration!=generation))) return false;
    ++request; beginRead();
    if(!retainReply) {
        transientElementRequest=request;
        bindingGeneration=stateGeneration;
        bindingRevision=stateRevision;
        bindingPageDeadline.start();
    }
    send("query_state",QJsonObject{{"elements",elements}},
        {{"request_id",QString::number(request)},
         {"model_generation",QString::number(generation)}});
    return true;
}
bool Engine::queryElementsFor(const QJsonObject &elements,PageReceiver receiver)
{
    if(!queryElements(elements,false)) return false;
    pageReceiver=std::move(receiver);
    return true;
}
void Engine::finishBindingPage(const QJsonObject &page)
{
    if(!bindingPagePending()) return;
    bindingPageDeadline.invalidate();
    if(const auto receiver=std::exchange(pageReceiver,{})) { receiver(page); return; }
    if(bindingPageReceived) bindingPageReceived(page);
}
bool Engine::queryNumericalState()
{
    if(failed || finished || stopping || active || cancelRequested || !ready ||
        !context.isEmpty() || !stateValues.value("capabilities").toObject().value("state_numerical_details").toBool() || readPending()) return false;
    numericalRequest=++request; beginRead(); numericalGeneration=generation; numericalRevision=stateRevision;
    send("query_state",{{"detail_profile","numerical"}},{{"request_id",QString::number(request)},
        {"model_generation",QString::number(generation)}});
    return true;
}
void Engine::expireElementRequest(quint64 id)
{
    if(!id) return;
    rememberExpired(expiredElementRequests,id);
    if(id==readRequest) readRequest=0;
}
void Engine::retireRead(quint64 id)
{
    // Only a read still outstanding: an answered or already expired request
    // needs nothing, and the expired set stays for unanswered IDs.
    if(!id || (id!=readRequest && id!=numericalRequest)) return;
    if(id==numericalRequest) {
        numericalRequest=0;
        if(id==readRequest) readRequest=0;
        return;
    }
    expireElementRequest(id);
}
bool Engine::expireOverdueRead(qint64 elapsed)
{
    if(!readRequest || elapsed<readDeadlineMs) return false;
    const auto id=readRequest;
    readRequest=0; ++overdueReads;
    // The late reply is still consumed: as a stale profile, an ended binding
    // walk, or a boundary that contributes no page.
    if(id==numericalRequest) numericalRequest=0;
    else if(id!=transientElementRequest) rememberExpired(expiredElementRequests,id);
    return true;
}
void Engine::rememberExpired(QSet<quint64> &set,quint64 id)
{
    if(!id) return;
    // Bounded: a reply that outlives 64 newer retirements is only ever a
    // stale boundary, which the revision check already refuses.
    while(set.size()>=64) set.erase(set.begin());
    set.insert(id);
}
bool Engine::staleSnapshot(quint64 g,quint64 revision,quint64 currentGeneration,
                           quint64 currentRevision,bool haveCurrent)
{
    // A snapshot from another generation, or older than the applied revision,
    // is ignored rather than guessed at.
    return g!=currentGeneration || (haveCurrent && revision<currentRevision);
}
// T4 (FIX-091): counts and energy tell a command that changed nothing (a
// print, a typing error) from one that changed the surface without a new
// picture (a failed or stopped command, or display off). Exact strings, so
// no rounding hides a change.
QString Engine::stateFingerprint() const
{
    if(!haveState) return QString();
    const auto counts=stateValues.value("counts").toObject();
    QStringList parts{QString::number(stateGeneration)};
    for(const auto *key:{"vertices","edges","facets","bodies"})
        parts << counts.value(key).toVariant().toString();
    parts << stateValues.value("total_energy").toVariant().toString();
    return parts.join('|');
}
PictureIdentity Engine::publishedPicture() const
{
    PictureIdentity p;
    if(!haveGeometry) return p;
    p.generation=geometryGeneration; p.stateRevision=geometryStateRevision;
    // A provisional frame shows a surface between boundaries, not the state it
    // was captured against, so only a final frame vouches for a fingerprint.
    if(!geometryProvisional && haveState && stateGeneration==p.generation &&
       stateRevision==p.stateRevision)
        p.fingerprint=stateFingerprint();
    return p;
}
QString Engine::pictureStaleReason(const PictureIdentity &picture) const
{
    if(!picture.isSet() || !haveState) return QString();
    if(picture.generation!=stateGeneration)
        return QStringLiteral("this picture shows an earlier model");
    if(!haveGeometry) return QString();
    if(picture.stateRevision==stateRevision) return QString();
    // A boundary moved the state and published no picture: still current only
    // when the model it describes is the one the picture showed.
    if(!picture.fingerprint.isEmpty() && picture.fingerprint==stateFingerprint()) return QString();
    return QStringLiteral("the model changed after this picture was drawn "
                          "(a failed or stopped command, or display off). "
                          "Pick again once a new picture arrives.");
}
bool Engine::cancel()
{
    if(failed || finished || stopping || !active || cancelRequested) return false;
    cancelRequested=true; cancelObserved=false;
    cancelTimer.start();
    send("cancel_request",{},{{"request_id",QString::number(request)},
        {"execution_id",QString::number(execution)},
        {"model_generation",QString::number(generation)}});
    if(status) status("STOPPING: waiting for engine safe point");
    return true;
}
bool Engine::forceTerminate()
{
    if(!cancelRequested || !active || cancelTimer.elapsed()<10000) return false;
    failure("Engine force terminated after Stop did not complete");
    return true;
}
void Engine::terminateOwnedProcess(const QString &reason)
{
    failure(reason);
}
void Engine::stop()
{
    if(finished || stopping) return;
    stopping=true; ready=false; context.clear();
    finishBindingPage();
    if(status) status("SHUTTING_DOWN: awaiting C owner boundary");
    send("shutdown",{}); closing.start(5000);
}
void Engine::failure(const QString &reason)
{
    if(failed) return;
    failed=true; ready=false; context.clear(); startup.stop(); frameTimer.stop();
    finishBindingPage();
    if(status) status("FAILED: "+reason);
    if(output) output("[Session interrupted: "+reason+"]");
    server.close(); if(socket) socket->abort();
    if(process.state()!=QProcess::NotRunning) process.kill();
    else if(exited) exited(3);
}
void Engine::afterCommandDrain(QObject *context, std::function<void()> done)
{
    // D-153 drains 16 KiB per turn. D-267's latency allowance can expire
    // with many turns still queued. Keep the capture open for that backlog,
    // without waiting indefinitely or claiming exact pipe attribution.
    auto timer=new QTimer(context);
    QElapsedTimer elapsed;
    elapsed.start();
    connect(timer,&QTimer::timeout,context,
            [engine=QPointer<Engine>(this),token=capture,timer,elapsed,done=std::move(done)] {
        const auto current=token.lock();
        if(engine && current && current==engine->capture.lock() &&
           (engine->drainScheduled[0] || engine->drainScheduled[1])) {
            if(elapsed.elapsed()<2000) {
                timer->start(10);
                return;
            }
            if(engine->drainScheduled[0]) current->out.truncated=true;
            if(engine->drainScheduled[1]) current->err.truncated=true;
        }
        timer->stop();
        timer->deleteLater();
        done();
    });
    timer->start(100);
}

void Engine::drain(bool error)
{
    // D-153: cap each GUI-turn's pipe/console work. QProcess retains unread
    // bytes; decoder and raw-retention order remain identical for each stream.
    process.setReadChannel(error?QProcess::StandardError:QProcess::StandardOutput);
    const auto bytes=process.read(16*1024);
    if(process.bytesAvailable()>0 && !drainScheduled[error?1:0]) {
        drainScheduled[error?1:0]=true;
        QTimer::singleShot(1,this,[this,error] {
            drainScheduled[error?1:0]=false;drain(error);
        });
    }
    auto &retained=error?stderrBytes:stdoutBytes;
    const auto keep=qMin(bytes.size(),2*1024*1024-retained.size());
    retained.append(bytes.left(keep));
    auto &dropped=error?stderrDropped:stdoutDropped;
    if(bytes.size()>keep) {
        dropped+=static_cast<quint64>(bytes.size()-keep);
        if(output) output("[Raw transcript retention truncated; discarded bytes: "+QString::number(dropped)+"]\n");
    }
    if(bytes.isEmpty()) {finalize();return;}
    const QString text=error?errDecoder(bytes):outDecoder(bytes);
    if(auto c=capture.lock()) (error?c->err:c->out).append(text,bytes.size());
    if(output) output(text);
    // 21ae: the engine's own standard output alone, without the notes the
    // client adds to the console.
    if(!error && printed) printed(text);
    finalize();
}
void Engine::releaseEventRecords()
{ records.clear(); recordBytes=0; }
int Engine::receive(void *ctx,unsigned kind,const unsigned char *bytes,size_t n)
{
    auto self=static_cast<Engine *>(ctx);
    if(kind==2) return self->geometryChunk(bytes,n);
    cJSON *j=kind==1?evg_parse(bytes,n):nullptr;
    const bool ok=j && self->event(j); cJSON_Delete(j); return ok;
}
bool Engine::event(const cJSON *j)
{
    // T2: a late end or an interleaved frame finds the transaction already
    // past its deadline and ends the session with that reason.
    if(!geometryOnTime()) return false;
    auto str=[](const cJSON *o,const char *key) { const char *v=evg_string(o,key);
        return v?QString::fromUtf8(v):QString(); };
    auto id=[](const cJSON *o,const char *key) { uint64_t v=0;
        evg_uint(cJSON_GetObjectItemCaseSensitive(o,key),&v); return static_cast<quint64>(v); };
    if(str(j,"session_id")!=session || id(j,"sequence")!=++receiveSequence) return false;
    const auto type=str(j,"message_type");
    const cJSON *p=cJSON_GetObjectItemCaseSensitive(j,"payload");
    const auto replyRequest=id(j,"request_id");
    // T1: the read in flight is settled only by its own reply or refusal.
    if(readRequest && replyRequest==readRequest &&
       (type=="state_snapshot" || type=="protocol_error")) readRequest=0;
    if(type=="state_snapshot" && expiredBindingRequests.remove(replyRequest)) {
        ++staleStates;
        return true;
    }
    const bool expiredElementReply=type=="state_snapshot" && expiredElementRequests.remove(replyRequest);
    // D-234: private query replies are delivered below, not accumulated in
    // the desktop's ordinary event evidence on every read-only MCP call.
    const bool numericalReply=type=="state_snapshot" &&
        ((numericalRequest && replyRequest==numericalRequest) ||
         cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(p,"values"),"detail_profile"));
    // Editor binding can walk the whole mesh. Its budgeted pages do not
    // replace the ordinary publication or consume session evidence.
    const bool transientElementReply=type=="state_snapshot" && transientElementRequest &&
        replyRequest==transientElementRequest;
    const bool retain=!numericalReply && !transientElementReply;
    char *raw=cJSON_PrintUnformatted(j);
    const auto record=QString::fromUtf8(raw); cJSON_free(raw);
    if(retain) {
        ++recordNumber;
        const auto previous=droppedRecords;
        // A long solve prints far more than the evidence bound; it keeps the
        // newest events instead of interrupting a healthy session (FIX-035).
        recordBytes+=record.toUtf8().size();
        records.append(record);
        while(!records.isEmpty() && (records.size()>recordLimit || recordBytes>recordByteLimit)) {
            recordBytes-=records.constFirst().toUtf8().size();
            records.removeFirst();
            ++droppedRecords;
        }
        peakRecordBytes=qMax(peakRecordBytes,recordBytes);
        peakRecordCount=qMax(peakRecordCount,records.size());
        if(previous!=droppedRecords && (!evictionNotice.isValid() || evictionNotice.elapsed()>=60000)) {
            evictionNotice.start();
            qWarning()<<"Engine diagnostic trace incomplete, evicted events:"<<droppedRecords;
        }
    }
    if(!negotiated) {
        if(type!="capabilities" || str(p,"role")!="engine" ||
            cJSON_GetObjectItemCaseSensitive(p,"selected_version")->valuedouble!=1) return false;
        // The real bridge identifies itself here before it loads a model.
        // Keep only a version token for About and its clipboard summary.
        static const QRegularExpression build(R"(\ASurface Evolver ([0-9]+\.[0-9]+[a-z]?) real bridge\z)");
        engineVersion=build.match(str(p,"build")).captured(1);
        negotiated=true; startup.stop(); return true;
    }
    if(type=="state_invalidated") {
        const auto g=id(j,"model_generation"); if(g<generation) return false;
        if(g>generation) {
            expiredBindingRequests.clear();
            stateRevision=0; haveState=false; stateValues={};
            // A replaced model invalidates its geometry and its revisions too.
            // A transaction in flight is read to its end and dropped.
            if(tx.open) beginDiscard(); else discardGeometry();
            haveGeometry=false; geometryBytes.clear();
            geometryBytes.squeeze(); geometryManifest={}; geometryRevision=0;
            geometryGeneration=g;
            if(geometryChanged) geometryChanged();
        }
        generation=g;
        if(bindingPagePending() &&
           (g!=bindingGeneration || id(j,"state_revision")!=bindingRevision))
            finishBindingPage();
        return true;
    }
    if(type=="state_snapshot") {
        const auto g=id(j,"model_generation"),revision=id(j,"state_revision");
        const auto payload=QJsonDocument::fromJson(record.toUtf8())
            .object().value("payload").toObject();
        const auto values=payload.value("values").toObject();
        if(numericalRequest && id(j,"request_id")==numericalRequest) {
            numericalRequest=0;
            const QString error=g!=generation || g!=numericalGeneration ||
                revision!=stateRevision || revision!=numericalRevision?"Numerical state source changed":QString();
            if(numericalStateReceived) numericalStateReceived(values,error);
            return true;
        }
        // A late or unsolicited profile response cannot replace normal state.
        if(values.contains("detail_profile")) { ++staleStates; return true; }
        const auto page=values.value("element_page").toObject();
        if(staleSnapshot(g,revision,generation,stateRevision,haveState)) {
            ++staleStates;
            if(transientElementReply) finishBindingPage();
            return true;
        }
        if(transientElementReply) {
            if(haveState && g==stateGeneration && revision==stateRevision &&
               values.value("model_present")==stateValues.value("model_present")) {
                if(bindingPagePending() && g==bindingGeneration && revision==bindingRevision) {
                    // The owner answers reads in order. A completed newer
                    // read retires any older reads the owner never answered.
                    expiredBindingRequests.clear();
                    if(!page.isEmpty()) ++bindingPages;
                    finishBindingPage(page);
                } else finishBindingPage();
                return true;
            }
            // A newer boundary still needs to reconcile the model. Its page
            // cannot contribute to the walk that requested an older revision.
            auto boundaryValues=values;
            boundaryValues.remove("element_page");
            stateValues=boundaryValues;
        } else if(expiredElementReply) {
            // Nobody waits for this page any more; the boundary still counts.
            auto boundaryValues=values;
            boundaryValues.remove("element_page");
            stateValues=boundaryValues;
            ++staleStates;
        } else {
            stateValues=values;
        }
        stateName=payload.value("state").toString();
        stateFormat=payload.value("real_format").toObject();
        stateGeneration=g; stateRevision=revision; haveState=true;
        stateRequest=expiredElementReply?0:replyRequest;
        // An element page is only ever the answer to the query that asked for
        // one, so an ordinary boundary snapshot leaves the last page in place
        // rather than clearing it; a new generation invalidates it outright.
        if(haveElementPage && elementPageGeneration!=g) {
            elementPage=QJsonObject(); haveElementPage=false;
        }
        if(!transientElementReply && !expiredElementReply && values.contains("element_page")) {
            elementPage=page; elementPageRequest=replyRequest;
            elementPageGeneration=g; elementPageRevision=revision;
            haveElementPage=true; ++elementPages;
        }
        if(stateChanged) stateChanged();
        if(transientElementReply) finishBindingPage();
        return true;
    }
    if(type=="protocol_error") {
        lastProtocolError=str(p,"code");
        const bool fatal=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p,"fatal"));
        if(fatal) {
            failure("Engine reported a fatal protocol error: "+lastProtocolError);
            return true;
        }
        if(output) output("[Engine refused a request: "+lastProtocolError+"]\n");
        if(status) status("Request refused: "+lastProtocolError);
        if(transientElementRequest && replyRequest==transientElementRequest)
            finishBindingPage();
        return true;
    }
    if(type=="command_started") {
        if(active || id(j,"request_id")!=request || id(j,"model_generation")!=generation ||
            id(j,"execution_id")<=execution) return false;
        execution=id(j,"execution_id"); active=true; ready=false; liveProgress=QJsonObject();
        finishBindingPage();
        if(auto c=capture.lock(); c && !c->execution) c->execution=execution;
        if(executionStarted) executionStarted();
        return true;
    }
    if(type=="command_finished") {
        if(!active || id(j,"request_id")!=request || id(j,"execution_id")!=execution ||
            id(j,"model_generation")!=generation) return false;
        if(cancelObserved && str(p,"outcome")!="cancelled") return false;
        active=false; cancelRequested=cancelObserved=false; liveProgress=QJsonObject();
        context.clear(); boundary=str(p,"boundary"); ready=boundary=="READY_MAIN" && !stopping;
        if(auto c=capture.lock(); c && c->execution==execution) c->completed=true;
        const auto result="[execution "+QString::number(execution)+" completed: "+
            str(p,"outcome")+" at "+boundary+"]";
        if(output) output(result+"\n");
        // Settle the execution before status listeners pump work queued for
        // the newly ready boundary.
        if(commandFinished) commandFinished(str(p,"outcome"),boundary);
        if(status) status(result);
        return true;
    }
    if(type=="input_needed") {
        if(id(j,"request_id")!=request || id(j,"execution_id")!=execution ||
            id(j,"model_generation")!=generation || id(j,"prompt_id")<=prompt) return false;
        prompt=id(j,"prompt_id"); context=str(p,"input_context"); ready=false;
        promptMessage=str(p,"text");
        if(output) output(str(p,"text")+"\n");
        if(status) status("Input needed: "+context);
        return true;
    }
    if(type=="diagnostic") {
        if(id(j,"execution_id")!=execution || id(j,"request_id")!=request) return false;
        Diagnostic item;
        item.severity=str(p,"severity"); item.code=str(p,"code"); item.text=str(p,"text");
        item.sourceFile=str(p,"source_file"); item.sourceKind=str(p,"source_kind");
        item.line=str(p,"line").toInt(); item.execution=execution;
        item.generation=id(j,"model_generation");
        if(diagnostics.size()>=512) diagnostics.removeFirst();
        diagnostics.append(item);
        if(auto c=capture.lock(); c && c->execution && c->execution==execution &&
           !c->completed && item.severity=="error") c->diagnostic=item.text.left(4096);
        if(diagnostic) diagnostic(item);
        return true;
    }
    if(type=="cancel_ack") {
        if(!active || !cancelRequested || cancelObserved ||
            id(j,"request_id")!=request || id(j,"execution_id")!=execution ||
            id(j,"model_generation")!=generation || str(p,"status")!="observed") return false;
        cancelObserved=true;
        if(status) status("STOPPING: engine reached a safe point");
        return true;
    }
    if(type=="shutdown_ack") { if(!stopping || active) return false; ack=true; return true; }
    if(type=="geometry_begin") {
        // A snapshot belongs to one generation and to a state revision that is
        // not behind the applied one; anything else is discarded rather than
        // guessed at, and only geometry_end publishes it.
        const auto g=id(j,"model_generation"),revision=id(j,"state_revision");
        const auto view=id(j,"geometry_revision"),snapshot=id(j,"snapshot_id");
        const auto chunks=str(p,"chunk_count").toULongLong();
        const auto size=str(p,"byte_count").toULongLong();
        if(tx.open) return false; // overlapping transactions are terminal
        // D-259: a running execution's progress, read before the stale-frame
        // checks because it describes the execution, not the picture.
        if(active && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p,"provisional"))) {
            const auto progress=QJsonDocument::fromJson(record.toUtf8())
                .object().value("payload").toObject().value("progress");
            if(progress.isObject()) { liveProgress=progress.toObject(); ++liveProgressFrames; }
        }
        const quint64 chunkLimit=quint64(geometryMiB)*EVG_CHUNKS_PER_MIB;
        if(!chunks || chunks>chunkLimit || size<chunks ||
            size>chunkLimit*EVG_CHUNK_MAX || size>chunks*EVG_CHUNK_MAX) return false;
        tx.open=true; tx.snapshot=snapshot; tx.chunks=chunks;
        tx.size=size; tx.index=0; tx.received=0; tx.generation=g;
        tx.state=revision; tx.revision=view; tx.started=clock();
        // E2: a stale snapshot is still a well-formed transaction. Its chunks
        // and end are validated as usual and then dropped, never published.
        if(g!=generation || (haveGeometry && g==geometryGeneration &&
                view<=geometryRevision) ||
           (haveState && (g!=stateGeneration || revision<stateRevision))) {
            beginDiscard(); return true;
        }
        tx.encoding=str(p,"encoding");
        tx.provisional=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p,"provisional"));
        tx.manifest=QJsonDocument::fromJson(record.toUtf8())
            .object().value("payload").toObject().value("manifest").toObject();
        tx.bytes.clear(); tx.bytes.reserve(static_cast<qsizetype>(size));
        return true;
    }
    if(type=="geometry_end") {
        if(!tx.open || id(j,"snapshot_id")!=tx.snapshot ||
            id(j,"model_generation")!=tx.generation ||
            id(j,"state_revision")!=tx.state ||
            id(j,"geometry_revision")!=tx.revision ||
            tx.index!=tx.chunks || tx.received!=tx.size) {
            discardGeometry(); return false;
        }
        // A newer model or boundary published meanwhile overtakes the frame.
        if(!tx.discard && (tx.generation!=generation ||
           (haveState && (tx.generation!=stateGeneration || tx.state<stateRevision))))
            beginDiscard();
        if(tx.discard) { discardGeometry(); return true; }
        geometryBytes=tx.bytes; geometryManifest=tx.manifest;
        geometryEncoding=tx.encoding; geometryGeneration=tx.generation;
        geometryRevision=tx.revision; geometrySnapshot=tx.snapshot;
        haveGeometry=true; ++geometrySnapshots;
        geometryProvisional=tx.provisional; geometryStateRevision=tx.state;
        if(geometryProvisional) ++provisionalSnapshots;
        discardGeometry();
        if(geometryChanged) geometryChanged();
        return true;
    }
    return false;
}
void Engine::frameTick()
{
    if(!evg_tick(&decoder,milliseconds())) failure("Control frame deadline exceeded");
    // The transaction deadline holds with no incoming bytes as well.
    if(!geometryOnTime()) return;
    if(socket && !writeOnTime(socket->bytesToWrite())) return;
    // Legacy protocol errors need not carry a request ID. Bound the wait
    // without guessing which outstanding read an untagged error refused.
    if(bindingPagePending() && bindingPageDeadline.hasExpired(5000)) {
        rememberExpired(expiredBindingRequests,transientElementRequest);
        if(readRequest==transientElementRequest) readRequest=0;
        finishBindingPage();
    }
    if(readPending()) expireOverdueRead(readClock.elapsed());
}
bool Engine::writeOnTime(qint64 queued)
{
    // Protocol: writes that cannot progress for 2 seconds end the session. A
    // running command or a human prompt never does; only unread bytes count.
    if(queued<=0 || failed || clock()-writeProgressAt<writeProgressMs) return true;
    failure("Engine stopped reading control frames: "+QString::number(queued)+
            " bytes unsent for 2 seconds");
    return false;
}
void Engine::geometryAtEof()
{
    // T2: EOF after a complete chunk but before geometry_end leaves no
    // partial frame for evg_eof to see; the transaction is still cut.
    if(!tx.open) return;
    discardGeometry();
    if(!ack) failure("Engine closed the connection inside a geometry transaction");
}
void Engine::discardGeometry()
{ tx=GeometryTransaction{}; }
bool Engine::geometryOnTime()
{
    // Protocol: 10 s absolute from geometry_begin, checked on every received
    // frame and on the frame timer, so a sender that pauses between complete
    // chunks, or never sends geometry_end, cannot hold the transaction open.
    if(!tx.open || clock()-tx.started<geometryTransactionMs) return true;
    const bool stale=tx.discard;
    discardGeometry();
    failure(stale?"Stale geometry transaction did not end within 10 seconds"
                 :"Geometry transaction did not end within 10 seconds");
    return false;
}
void Engine::beginDiscard()
{
    if(!tx.discard) ++staleGeometry;
    tx.discard=true;
    tx.bytes.clear(); tx.bytes.squeeze(); tx.manifest={};
}
bool Engine::geometryChunk(const unsigned char *bytes,size_t n)
{
    if(!geometryOnTime()) return false;
    // 32-byte prefix: sequence, generation, snapshot id, chunk index, count.
    if(n<=32) return false;
    auto be64=[bytes](int at) { quint64 v=0;
        for(int i=0;i<8;i++) v=(v<<8)|bytes[at+i]; return v; };
    auto be32=[bytes](int at) { quint32 v=0;
        for(int i=0;i<4;i++) v=(v<<8)|bytes[at+i]; return v; };
    const quint64 sequence=be64(0),g=be64(8),snapshot=be64(16);
    const quint32 index=be32(24),count=be32(28);
    // Chunks share the control sequence space, so a gap is still terminal.
    if(sequence!=++receiveSequence) return false;
    if(!tx.open || g!=tx.generation || snapshot!=tx.snapshot ||
        count!=tx.chunks || index!=tx.index) { discardGeometry(); return false; }
    if(tx.received+(n-32)>tx.size) {
        discardGeometry(); return false;
    }
    if(!tx.discard)
        tx.bytes.append(reinterpret_cast<const char *>(bytes+32),
            static_cast<qsizetype>(n-32));
    tx.received+=n-32;
    ++tx.index;
    return true;
}

void Engine::finalize()
{
    // Socket and process notifications are independent. Consume the protocol
    // through EOF before deciding whether the child's normal exit was clean.
    if(finished || !childExited || (socket && socket->state()!=QTcpSocket::UnconnectedState && !failed)) return;
    // A child exit must not abandon the final buffered stdout/stderr chunks.
    const auto channel=process.readChannel();
    process.setReadChannel(QProcess::StandardOutput);const bool outputPending=process.bytesAvailable()>0;
    process.setReadChannel(QProcess::StandardError);const bool errorPending=process.bytesAvailable()>0;
    process.setReadChannel(channel);
    if(outputPending || errorPending) return;
    finished=true; ready=false;
    startup.stop(); closing.stop(); frameTimer.stop();
    finishBindingPage();
    if((!ack && boundary!="STOPPED") || childCode || childStatus!=QProcess::NormalExit) {
        failed=true;
        // 21ad: with -x or -w the engine ends itself at the first error or
        // warning and exits with its number; that is the profile working.
        const bool exitOption=options.contains("-x") || options.contains("-w");
        if(status) status(exitOption && childCode>0 && childStatus==QProcess::NormalExit?
            "ENDED: the startup option "+QString(options.contains("-w")?"-w":"-x")+
            " stopped the engine at error or warning "+QString::number(childCode)+
            "; Restart engine starts it again with the same options":
            "FAILED: engine exit "+QString::number(childCode)+"; unfinished requests abandoned");
    } else if(status) status("STOPPED: engine shutdown acknowledged");
    if(exited) exited(failed?3:childCode);
}
