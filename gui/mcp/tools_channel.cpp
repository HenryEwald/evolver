#include "tools_channel.h"
#include "interfaceacquire.h"
#include "schema.h"
#include "sessions.h"
#include "tools_core.h"
#include "tools_criticalfill.h"
#include "existence.h"
#include "regimerun.h"
#include "jobs.h"
#include "../actions.h"
#include "../fluid/designchecks.h"
#include "../fluid/fluidshape.h"
#include "../fluid/results.h"
#include "../fluid/rigidpins.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QUuid>
#include <QSet>
namespace Mcp {
using namespace Fluid;
namespace {
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
QJsonArray checksJson(const FluidDesign &d,int *errors,int *warnings)
{
    static const QStringList severities{"info","warning","error"}; QJsonArray out;
    for(const auto &c:designChecks(d)) {
        if(c.severity==DesignCheck::Error) ++*errors; else if(c.severity==DesignCheck::Warning) ++*warnings;
        out.append(QJsonObject{{"severity",severities.value(int(c.severity))},{"code",c.code},{"message",c.message},{"feature",c.feature},{"fix",c.fix}});
    }
    return out;
}
}
void registerChannelTools(ToolRegistry &tools,SessionManager &sessions)
{
    ToolSpec checks; checks.name="checks_get"; checks.title="Design checks"; checks.toolset="design"; checks.readOnly=true; checks.idempotent=true;
    checks.description="List the design health checks of a session's design or a design document. Errors block generation; each check may name a fix.";
    checks.inputSchema=objectSchema({{"session",prop("string","Session ID")},{"design",prop("object","Design document, instead of a session")}}, {});
    checks.outputSchema=objectSchema({{"checks",prop("array",{})},{"errors",prop("integer",{})},{"warnings",prop("integer",{})}}, {"checks","errors","warnings"});
    const auto checksSchema=checks.inputSchema;
    checks.handler=[&sessions,checksSchema](const QJsonObject &a,ToolContext,ToolReply reply) {
        QString why; if(!validateArgs(checksSchema,a,&why)) { reply(failure(why)); return; }
        if(a.contains("session")==a.contains("design")) { reply(failure("Give exactly one of session or design")); return; }
        std::optional<FluidDesign> d;
        if(a.contains("design")) { d=FluidDesign::fromJson(a.value("design").toObject(),&why); if(!d) { reply(failure(why)); return; } }
        else { const auto *w=sessions.find(a.value("session").toString()); if(!w || !w->design()) { reply(failure("Unknown session or missing design")); return; } d=w->design(); }
        int errors=0,warnings=0; const auto list=checksJson(*d,&errors,&warnings);
        reply({{{"checks",list},{"errors",errors},{"warnings",warnings}},QString("%1 errors, %2 warnings").arg(errors).arg(warnings),{},false});
    };
    tools.add(checks);

    ToolSpec stability; stability.name="stability_check"; stability.title="Check stability"; stability.toolset="jobs";
    stability.description="Probe a converged channel shape's stability with its rigid-mode pins fixed. Returns inertia counts, the six lowest Ritz values and the advisory class.";
    stability.inputSchema=objectSchema({{"session",prop("string","Session ID")},{"body",prop("string","FluidShape feature ID")}}, {"session","body"});
    stability.outputSchema=objectSchema({{"negative",prop("integer",{})},{"neutral",prop("integer",{})},{"lambda_min",prop("number",{})},{"eigenvalues",prop("array",{})},
        {"pins",prop("array",{})},{"class",prop("string",{})},{"signature",prop("string",{})},{"advisory",prop("boolean",{})},
        {"neutral_threshold",prop("number","FIX-059: absolute |lambda| bound for neutral, model units")},{"near_zero",prop("integer","FIX-059: positive values in the bottom cluster, each at most 1e-2 of the next")},
        {"near_zero_gap",prop("number","FIX-059: top near-zero value over the next Ritz value")}}, {"negative","neutral","eigenvalues","pins","class"});
    const auto stabilitySchema=stability.inputSchema; auto active=std::make_shared<QSet<QString>>();
    stability.handler=[&sessions,stabilitySchema,active](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        QString why; if(!validateArgs(stabilitySchema,a,&why)) { reply(failure(why)); return; }
        const QString session=a.value("session").toString(),feature=a.value("body").toString();
        QPointer<Workspace> w=sessions.find(session);
        if(!w || !w->design()) { reply(failure("Unknown session or missing design")); return; }
        w->adoptHostApply();
        const auto study=w->appliedStudy; const auto design=*w->design();
        if(!study || !w->appliedDesign || w->appliedGeneration!=w->generation() || !w->appliedDesign->sameDocument(design)) { reply(failure("Apply and solve this design before checking stability")); return; }
        QString body; for(auto it=study->bodyFeatures.begin();it!=study->bodyFeatures.end();++it) if(it.value()==feature) body=it.key();
        const auto *shape=design.feature(feature);
        if(body.isEmpty() || !shape || shape->kind!=FeatureKind::FluidShape) { reply(failure("body must be an applied FluidShape feature ID")); return; }
        const auto profile=fluidShapeHost(design,*shape,&why); if(!profile) { reply(failure(why)); return; }
        if(active->contains(session)) { reply(failure("busy")); return; } active->insert(session);
        const auto send=reply; reply=[send,active,session](const ToolResult &r) { active->remove(session); send(r); };
        const QString folder=w->transcriptPath().isEmpty()?QDir::tempPath():QFileInfo(w->transcriptPath()).absolutePath();
        const QString stem=QDir(folder).filePath("stability-"+QUuid::createUuid().toString(QUuid::Id128).left(12));
        QPointer<SessionManager> owner(&sessions);
        w->queryNumericalState([w,owner,design,study,feature,body,profile,stem,session,ctx,reply](QJsonObject state,QString why) {
            if(!why.isEmpty()) { reply(failure(why)); return; }
            if(!w || !owner) { reply(failure("Session closed")); return; }
            if(!criticalFillConvergence(state,design,"fluid_solve").value_or(false)) { reply(failure("The current state is not converged: Solve first")); return; }
            acquireInterface(*w,design,*study,feature,ctx.cancelled,stem+"-interface.txt",[w,owner,study,body,profile,stem,session,ctx,reply](InterfaceInput input,QString why) {
                if(!why.isEmpty()) { reply(failure(why)); return; }
                if(!owner) { reply(failure("Session closed")); return; }
                input.profile=std::make_shared<PrismProfile>(*profile); const auto cls=classifyInterface(input);
                QVector<int> patches; for(const auto &loop:cls.loops) for(int p:loop.patches) if(!patches.contains(p)) patches.append(p);
                std::sort(patches.begin(),patches.end());
                // CC-9: the axis pin is generated fixed; fix the info_only candidates rigidPins names.
                QStringList pins; const auto wanted=rigidPins(*profile,patches);
                for(const auto &name:study->pinQuantities.value(body)) for(const auto &suffix:wanted) if(suffix!="axis" && name.endsWith("_"+suffix)) pins<<name;
                const QString path=stem+".txt"; auto lines=stabilityCommand(pins,study->gapConstant).split('\n'); lines.last()+=" >>> "+Actions::quoteString(path);
                const QString signature=interfaceSignature(cls,*profile),kind=cls.cls;
                runWorkspaceCommand(*owner,session,lines.join('\n'),ctx,[path,pins,kind,signature,reply](ToolResult r) {
                    if(r.isError) { reply(r); return; }
                    QFile file(path); if(!file.open(QIODevice::ReadOnly)) { reply(failure("Stability output unavailable")); return; }
                    const auto s=parseStability(QString::fromUtf8(file.readAll()));
                    if(!s.valid || s.values.size()!=6) { reply(failure("Stability failed: incomplete inertia or Ritz output")); return; }
                    QJsonArray values; for(double v:s.values) values.append(v);
                    QJsonObject out{{"negative",s.negative},{"neutral",s.neutral},{"eigenvalues",values},{"pins",QJsonArray::fromStringList(pins)},{"class",kind},{"signature",signature},{"advisory",true},
                        {"neutral_threshold",neutralThreshold},{"near_zero",s.nearZero}};
                    if(std::isfinite(s.lambdaMin)) out["lambda_min"]=s.lambdaMin;
                    if(std::isfinite(s.nearZeroGap)) out["near_zero_gap"]=s.nearZeroGap;
                    reply({out,QString("%1 negative, %2 neutral (|lambda| <= %3), %4 near-zero; class %5 (advisory)").arg(s.negative).arg(s.neutral).arg(neutralThreshold,0,'g',3).arg(s.nearZero).arg(kind),{},false});
                },600);
            });
        });
    };
    tools.add(stability);
}
}
namespace Mcp {
void registerChannelJobTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec existence; existence.name="existence_find"; existence.title="Find existence limits"; existence.toolset="jobs"; existence.destructive=true;
    existence.description="Continue one channel shape in volume from a seed, solving each point cold, until an event or failure ends each branch. Boundaries are brackets with their cause; classes and events are advisory.";
    existence.inputSchema=existenceSchema(); existence.outputSchema=jobSchema();
    existence.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) { findExistence(tools,sessions,pool,jobs,a,ctx,reply); };
    tools.add(existence);
    ToolSpec regime; regime.name="regime_map_run"; regime.title="Run regime map"; regime.toolset="jobs"; regime.destructive=true;
    regime.description="Run the existence stage of a regime map over geometry values, families and contact angles, or its energy stage on a finished existence folder. Writes points, boundaries and winners tables with sidecars.";
    regime.inputSchema=regimeMapSchema();
    // Existence queues a job; the engine-free energy stage replies with its tables.
    const auto summary=objectSchema({{"folder",prop("string",{})},{"points",prop("integer",{})},{"boundaries",prop("integer",{})},
        {"ranges",prop("array",{})},{"artifacts",prop("array",{})},{"winners",prop("integer",{})}}, {"folder","points","boundaries","ranges","artifacts","winners"});
    regime.outputSchema={{"type","object"},{"anyOf",QJsonArray{jobSchema(),summary}}};
    regime.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) { runRegimeMap(tools,sessions,pool,jobs,a,ctx,reply); };
    tools.add(regime);
}
}
