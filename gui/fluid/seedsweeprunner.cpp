#include "seedsweeprunner.h"
#include "seedvariants.h"
#include "evaluator.h"
#include "../engine.h"
#include "../jobstate.h"
#include "../testwritepolicy.h"
#include <QDir>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSaveFile>
#include <QPointer>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUuid>
namespace Fluid {
namespace {
QString pushLabel(Vec3 d)
{
    const Vec3 axes[]={{1,0,0},{0,1,0},{0,0,1}};
    const QStringList names{"x","y","z"};
    for(int i=0;i<3;++i) {
        if(norm(d-axes[i])<1e-12)return "+"+names[i];
        if(norm(d+axes[i])<1e-12)return "-"+names[i];
    }
    return "push";
}
struct Candidate { GeneratedStudy study; QByteArray source; };
}
struct SeedSweepRunner::Impl {
    SeedSweepRunner &owner;
    SeedSweepRequest request;
    SeedSweepState life;
    QVector<SeedSweepRecord> evidence;
    std::unique_ptr<QTemporaryDir> temporary;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<SeamRowCollector> collector;
    QTimer timer;
    QElapsedTimer elapsed,drainClock,stopClock,total,lastProgress;
    double finishedSeconds=0;int finishedSeeds=0;qint64 totalMs=0;
    QPointer<QThread> worker;
    int index=0,emitted=0;
    bool sent=false,forced=false,childTerminal=false;
    Jobs::Ticket run;quint64 runToken=0;   // E4: one terminal report per start
    explicit Impl(SeedSweepRunner &owner):owner(owner) {
        timer.setInterval(20);
        QObject::connect(&timer,&QTimer::timeout,&owner,[this]{tick();});
    }
    ~Impl() {
        timer.stop();
        if(worker)QObject::disconnect(worker.data(),nullptr,&owner,nullptr);
        if(engine) {
            engine->detachObservers();
            engine->cancel();engine->terminateOwnedProcess("Seed sweep owner destroyed");
            engine.reset();
        }
    }
    SeedSweepRecord &record() { return evidence.last(); }
    void fail(const QString &why) {
        if(!life.active())return;
        if(record().outcome.isEmpty())record().outcome=why;
        life.fail(life.token);
    }
    void emitRows(bool final=false) {
        if(!collector)return;
        if(final)collector->finish();
        const auto rows=collector->rows();
        while(emitted<rows.size()) {
            auto row=rows[emitted];
            if(row.state=="pending audit")break;
            row.seed=record().seed;
            if(life.cancelled&&row.state=="missing audit")row.state="stopped/missing audit";
            ++emitted;
            if(owner.rowAdded)owner.rowAdded(row);
        }
    }
    void generate() {
        elapsed.start();lastProgress.start();drainClock.invalidate();stopClock.invalidate();
        sent=forced=childTerminal=false;emitted=0;collector.reset();
        SeedSweepRecord r;r.runId=QUuid::createUuid().toString(QUuid::Id128);
        r.seed=request.seeds[index].name;r.designHash=request.designHash;evidence.append(r);
        auto candidate=withSeedState(request.design,request.design.sweep.body,
                                    request.seeds[index].state,request.seeds[index].state.keep.size());
        record().generatedHash=candidate.sha256Hex();
        const auto token=life.token;
        auto result=std::make_shared<Candidate>();
        // Typed generation is pure document work. Keep its potentially expensive
        // import/emit off the GUI event loop; it never touches either Engine.
        worker=QThread::create([candidate,result] {
            result->study=Fluid::generate(candidate);
            if(result->study.errors.isEmpty())result->source=emitDatafile(result->study);
        });
        QObject::connect(worker.data(),&QThread::finished,&owner,[this,result,token,candidate] {
            worker=nullptr;
            if(token!=life.token || life.phase!=SeedSweepState::Generating)return;
            const auto &s=result->study;
            if(!s.errors.isEmpty() || result->source.isEmpty() || !s.seam.enabled ||
               seedStateText(s.seam.state)!=seedStateText(request.seeds[index].state)) {
                life.generated(false);record().outcome="generation failed: "+s.errors.join("; ");return;
            }
            record().source=result->source;record().provenance=s.provenance;
            temporary=std::make_unique<QTemporaryDir>();
            if(!temporary->isValid()){fail("cannot create private seed directory");return;}
            record().candidatePath=QDir(temporary->path()).filePath("seed.fe");
            QSaveFile file(record().candidatePath);
            if(!file.open(QIODevice::WriteOnly)||file.write(result->source)!=result->source.size()||!file.commit()) {
                fail("cannot write private seed datafile");return;
            }
            SeamRowContext context;context.runId=record().runId;
            context.seed=summarizeSeed(s.seam.state,s.seam.set.count).name;
            context.expectedEuler=s.seam.expectedEuler;context.meshTarget=s.seam.meshTarget;
            context.tankVolume=s.seam.tankVolume;context.tankMoment=s.seam.tankMoment;
            context.bond=s.requestedBaseBond;context.acceleration=s.seam.acceleration;
            Evaluator evaluator(candidate);
            for(const auto &push:candidate.sweep.pushes) {
                const Vec3 v{evaluator.value(push.x,nullptr).value_or(NAN),evaluator.value(push.y,nullptr).value_or(NAN),evaluator.value(push.z,nullptr).value_or(NAN)};
                context.postPushStarts.insert(context.seed+" "+pushLabel(unit(v)));
            }
            collector=std::make_unique<SeamRowCollector>(context);
            life.generated(true);
            engine=std::make_unique<Engine>(&owner);engine->options=TestWritePolicy::engineOptions({"-p1","-x"});
            engine->printed=[this,token](const QString &text) {
                if(token!=life.token||!life.active()||!collector||!sent)return;
                if(owner.childOutput)owner.childOutput(request.seeds[index].name,text);
                lastProgress.start();collector->append(text);emitRows();
                if(collector->hasEndMarker())life.end(token);
            };
            engine->diagnostic=[this,token](const Engine::Diagnostic &d) {
                if(token!=life.token||!life.active())return;
                record().diagnostics.append(d.severity+": "+d.text);
                if(life.phase==SeedSweepState::Loading||d.severity=="error"||d.severity=="fatal")fail("engine diagnostic: "+d.text);
            };
            engine->status=[this,token](const QString &status) {
                if(token!=life.token||!life.active()||(!status.startsWith("FAILED:")&&!status.startsWith("ENDED:")))return;
                record().diagnostics.append(status);fail(status);
            };
            engine->exited=[this,token](int) {
                if(token==life.token&&life.active())childTerminal=true;
            };
            engine->executionStarted=[this,token] {
                if(token==life.token && sent) record().executionId=engine->executionId();
            };
            engine->commandFinished=[this,token](const QString &outcome,const QString &boundary) {
                if(token!=life.token||!sent)return;
                record().boundary=boundary;
                if(life.boundary(token,outcome=="ok"&&boundary=="READY_MAIN")) {
                    drainClock.start();
                    if(life.failed)record().outcome="command "+outcome+" at "+boundary;
                }
            };
            engine->launch(request.executable,record().candidatePath,request.directory);
            if(request.testCheckpoint)request.testCheckpoint(SeedSweepState::Loading);
        });
        QObject::connect(worker.data(),&QThread::finished,worker.data(),&QObject::deleteLater);
        // A destroyed runner invalidates its callback; the finite generation
        // job cleans itself up. At application shutdown, join it while Qt's
        // registries are still alive, with a bounded wait.
        auto thread=worker.data();
        QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,thread,[thread] {
            thread->requestInterruption();
            if(!thread->wait(5000))qWarning("Seed generation did not finish during the five-second application shutdown wait");
        });
        worker->start();
    }
    void dispatch() {
        if(!engine->ready||engine->busy()||!engine->inputContext().isEmpty()||engine->failed||engine->finished) {
            fail("private dispatcher requires ready main boundary");return;
        }
        const QString id=record().runId;
        record().command="{ printf \"SWEEP_BEGIN_"+id+"\\n\"; fluid_sweep(); printf \"SWEEP_END_"+id+"\\n\"; }";
        if(record().command.toUtf8().size()>190){fail("private sweep command exceeds CLI line limit");return;}
        if(!engine->submit(record().command)){fail("private dispatcher submit refused");return;}
        sent=true;
        record().session=engine->session;
        record().generation=engine->stateGeneration;
        record().requestId=engine->requestId();
        if(owner.historyCommand)owner.historyCommand(record().command,"Seed Sweep / "+record().seed+" / "+id);
        if(request.testCheckpoint)request.testCheckpoint(SeedSweepState::Running);
    }
    void closeSeed() {
        emitRows(true);
        if(collector)record().diagnostics+=collector->diagnostics();
        if(engine){record().stdoutBytes=engine->stdoutBytes;record().stderrBytes=engine->stderrBytes;}
        if(engine)engine->detachObservers();
        if(record().outcome.isEmpty())record().outcome=life.cancelled?"stopped":life.failed?"failed":"ok";
        lastProgress.start();finishedSeconds=total.elapsed()/1000.0;finishedSeeds=index+1;
        const bool more=index+1<request.seeds.size();
        life.childExited(life.token,more);
        engine.reset();temporary.reset();collector.reset();
        if(life.phase==SeedSweepState::Next){
            if(request.testCheckpoint)request.testCheckpoint(SeedSweepState::Next);
            if(life.phase!=SeedSweepState::Next){complete();return;}
            ++index;life.next();generate();
        }
        else complete();
    }
    void complete() {
        timer.stop();totalMs=total.elapsed();life.phase=SeedSweepState::Finished;
        QStringList failures;bool partial=evidence.size()<request.seeds.size()&&!life.cancelled;
        for(const auto &r:evidence)if(r.outcome!="ok") {
            failures.append(r.seed+": "+r.outcome);
            // E4: a seed the user stopped is a cancellation, not a failed part.
            if(!r.outcome.startsWith("stopped"))partial=true;
        }
        const auto terminal=Jobs::classify(life.cancelled,false,partial);
        // One terminal report per start, even if a late child callback
        // reaches this path again.
        if(!run.settle(runToken,terminal))return;
        const auto word=terminal==Jobs::Terminal::Done?QStringLiteral("finished"):
            terminal==Jobs::Terminal::Cancelled?QStringLiteral("stopped"):
            QStringLiteral("partial (finished with failed seeds)");
        const auto summary=QString("Seed sweep %1; %2/%3 seeds attempted%4")
            .arg(word).arg(evidence.size()).arg(request.seeds.size())
            .arg(failures.isEmpty()?QString():"; "+failures.join("; "));
        if(owner.finished)owner.finished(summary);
    }
    void tick() {
        if(!life.active())return;
        if(elapsed.isValid()&&elapsed.elapsed()>=request.timeoutMs&&life.phase!=SeedSweepState::StoppingChild)fail("per-seed timeout");
        if(engine) {
            if(!record().pid)record().pid=engine->childProcessId();
            if(engine->failed&&life.phase!=SeedSweepState::StoppingChild)fail("engine failed: "+engine->lastProtocolError);
            // Process exit may precede protocol EOF/final stdout drain. The
            // client's terminal callback also covers failure before OS startup.
            if(engine->finished||childTerminal) {
                if(life.phase!=SeedSweepState::StoppingChild)fail("unexpected child exit (code "+QString::number(engine->exitCode())+")");
                closeSeed();return;
            }
        }
        if(life.phase==SeedSweepState::Loading&&engine&&engine->ready&&engine->haveState) {
            const bool loaded=engine->stateValues.value("model_present").toBool()&&record().diagnostics.isEmpty();
            life.loaded(loaded);
            if(loaded)dispatch();else record().outcome="load did not yield a diagnostic-free model";
        }
        if(life.phase==SeedSweepState::Draining&&drainClock.isValid()&&drainClock.elapsed()>=5000)fail("missing END after successful boundary (5s drain)");
        if(life.phase!=SeedSweepState::StoppingChild)return;
        if(!stopClock.isValid()){stopClock.start();emitRows(true);}
        if(worker)return; // no live Engine while immutable generation finishes
        if(!engine){closeSeed();return;}
        if(engine->busy()) { if(!engine->stopPending())engine->cancel(); }
        else engine->stop();
        if(stopClock.elapsed()>=5000&&!forced) {
            forced=true;record().outcome+=(record().outcome.isEmpty()?QString():"; ")+"force terminated after 5s";
            engine->terminateOwnedProcess("Owned seed child exceeded five-second Stop deadline");
        }
    }
};
SeedSweepRunner::SeedSweepRunner(QObject *parent):QObject(parent),impl(std::make_unique<Impl>(*this)) {}
SeedSweepRunner::~SeedSweepRunner()=default;
bool SeedSweepRunner::active() const { return impl->life.active(); }
SeedSweepState::Phase SeedSweepRunner::phase() const { return impl->life.phase; }
SeedSweepTiming SeedSweepRunner::timing() const
{
    const auto &r=*impl;SeedSweepTiming t;
    if(!r.total.isValid())return t;
    t.elapsed=(active()?r.total.elapsed():r.totalMs)/1000.0;
    if(!active())return t;
    switch(r.life.phase) {
    case SeedSweepState::Generating:t.stage="generating";break;
    case SeedSweepState::Loading:t.stage="loading";break;
    case SeedSweepState::Running:t.stage="solving";break;
    case SeedSweepState::Draining:t.stage="reading results";break;
    default:t.stage="stopping the private engine";break;
    }
    t.idle=r.lastProgress.isValid()?r.lastProgress.elapsed()/1000.0:0;
    if(r.finishedSeeds>0&&!r.life.cancelled) {
        const double unit=r.finishedSeconds/r.finishedSeeds;const int left=r.request.seeds.size()-r.finishedSeeds;
        const double seconds=qMax(unit*(left-1),unit*left-(t.elapsed-r.finishedSeconds));
        if(left>0&&seconds>0)t.remaining=seconds;
    }
    return t;
}
QVector<SeedSweepRecord> SeedSweepRunner::records() const { return impl->evidence; }
void SeedSweepRunner::start(const SeedSweepRequest &request)
{
    if(active())return;
    impl->request=request;impl->request.seeds.clear();impl->evidence.clear();impl->index=0;
    for(const auto &seed:request.seeds)if(seed.sweep)impl->request.seeds.append(seed);
    if(impl->request.designHash.isEmpty())impl->request.designHash=request.design.sha256Hex();
    const auto invalid=seedSweepProblem(impl->request.seeds,impl->request.seeds.isEmpty()?0:impl->request.seeds[0].state.keep.size());
    if(!invalid.isEmpty()||request.timeoutMs<=0||impl->request.designHash!=request.design.sha256Hex()||
       !QFileInfo(request.executable).isAbsolute()||!QFileInfo(request.executable).isFile()||!QFileInfo(request.directory).isDir()) {
        impl->life.phase=SeedSweepState::Finished;
        if(finished)finished("Seed sweep refused: invalid request, paths, snapshot hash or shapes. "+invalid);
        return;
    }
    impl->request.directory=QFileInfo(request.directory).absoluteFilePath();
    impl->runToken=impl->run.begin();
    impl->total.start();impl->finishedSeconds=0;impl->finishedSeeds=0;
    impl->life.start();impl->generate();impl->timer.start();
}
void SeedSweepRunner::cancel()
{
    if(impl->life.cancelled)return;
    if(!impl->life.cancel())return;
    if(!impl->evidence.isEmpty()&&impl->record().outcome.isEmpty())impl->record().outcome="stopped";
    if(impl->collector)impl->collector->finish();
    if(!impl->stopClock.isValid())impl->stopClock.start();
    // May be called from rowAdded inside Engine::drain. Defer teardown until
    // that Engine callback has unwound instead of deleting its sender in place.
    QTimer::singleShot(0,this,[this]{impl->tick();});
}
}
