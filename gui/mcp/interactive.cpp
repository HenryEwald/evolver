#include "interactive.h"
#include "sessions.h"
#include "designops.h"
#include <QCoreApplication>
#include <QThread>
#include <QVariant>
#include <QJsonDocument>
#include <QCryptographicHash>
namespace Mcp {
QString editPreparationKey(const Fluid::FluidDesign &d,const QJsonObject &args)
{ return d.sha256Hex()+QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(args).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex()); }
Fluid::GeneratedStudy toolStudy(const Fluid::FluidDesign &d,const ToolContext &ctx)
{ return ctx.preparedStudy && ctx.preparedDesign==d.sha256Hex()?*ctx.preparedStudy:Fluid::generate(d); }
ToolHandler interactiveGeneration(ToolHandler handler,SessionManager &sessions,const QString &tool)
{
    QPointer<SessionManager> owner(&sessions);
    return [owner,handler,tool](const QJsonObject &args,ToolContext ctx,ToolReply reply) {
        if(!owner) return;
        if(!owner->property("mcpInteractiveHost").toBool()) { handler(args,ctx,reply); return; }
        QPointer<Workspace> workspace=owner->find(args.value("session").toString());
        QString why; auto original=workspace?workspace->design():Fluid::FluidDesign::fromJson(args.value("design").toObject(),&why);
        if(!original || (workspace && workspace->busy())) { handler(args,ctx,reply); return; }
        if(tool=="design_edit" && ctx.preparedDocument && ctx.preparedOriginal==editPreparationKey(*original,args)) { handler(args,ctx,reply); return; }
        auto design=*original;
        QStringList changes;
        if(tool=="design_edit") {
            const auto op=applyDesignOps(design,args.value("ops").toArray());
            if(!op.ok) { handler(args,ctx,reply); return; }
            changes=op.changed;
        }
        if(ctx.preparedStudy && ctx.preparedDesign==design.sha256Hex()) { handler(args,ctx,reply); return; }
        auto fail=[reply](const QString &why) { reply({{{"error",why}},why,{},true}); };
        const int active=owner->property("mcpGenerating").toInt();
        if(active>=2) { fail("Design generation busy; retry after the current requests"); return; }
        owner->setProperty("mcpGenerating",active+1);
        const auto revision=workspace?workspace->revision():-1,generation=workspace?workspace->generation():-1;
        const auto id=args.value("session").toString();
        auto study=std::make_shared<Fluid::GeneratedStudy>(); auto error=std::make_shared<QString>();
        auto *thread=QThread::create([design,study,error] {
            try { *study=Fluid::generate(design); }
            catch(...) { *error="Design generation failed"; }
        });
        QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,thread,[thread] { thread->wait(); },Qt::DirectConnection);
        QObject::connect(thread,&QThread::finished,QCoreApplication::instance(),
            [owner,workspace,original,revision,generation,id,design,study,error,thread,handler,args,ctx,reply,fail,tool,changes]() mutable {
                thread->deleteLater(); if(!owner) return;
                owner->setProperty("mcpGenerating",qMax(0,owner->property("mcpGenerating").toInt()-1));
                if(ctx.cancelled() || (ctx.admission->current && !ctx.admission->current())) { fail("Cancelled"); return; }
                if(!error->isEmpty()) { fail(*error); return; }
                if(!id.isEmpty()) {
                    const auto current=workspace?workspace->design():std::optional<Fluid::FluidDesign>{};
                    if(!workspace || owner->find(id)!=workspace || workspace->busy() || workspace->revision()!=revision ||
                       workspace->generation()!=generation || !current || !current->sameDocument(*original)) {
                        fail("Workspace changed during generation; retry"); return;
                    }
                }
                ctx.preparedDesign=design.sha256Hex(); ctx.preparedStudy=study;
                if(tool=="design_edit") {
                    ctx.preparedOriginal=editPreparationKey(*original,args); ctx.preparedDocument=std::make_shared<Fluid::FluidDesign>(design); ctx.preparedChanges=changes;
                }
                handler(args,ctx,reply);
            });
        thread->start();
    };
}
}
