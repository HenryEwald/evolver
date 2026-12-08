#include "tools_design.h"
#include "designops.h"
#include "interactive.h"
#include "sessions.h"
#include "schema.h"
#include "../fluid/templates.h"
#include "../fluid/datafiledoc.h"
#include "../fluid/generator.h"
#include "../fluid/fluidshape.h"
#include <QFile>
#include <QFileInfo>
#include <QDirIterator>
#include <QSaveFile>
#include <QUrl>
namespace Mcp {
static ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
static QJsonObject diagnostics(const Fluid::GeneratedStudy &g)
{ return {{"errors",QJsonArray::fromStringList(g.errors)},{"warnings",QJsonArray::fromStringList(g.warnings)}}; }
void registerDesignTools(ToolRegistry &tools,SessionManager &sessions)
{
    const auto session=prop("string","Session id");
    const QMap<QString,QJsonObject> schemas{
        {"design_new",objectSchema({{"session",session},{"template",prop("string","Template file stem")},{"name",prop("string","Document name")}}, {"session"})},
        {"design_open",objectSchema({{"session",session},{"path",prop("string","Design .fe path")}}, {"session","path"})},
        {"design_save",objectSchema({{"session",session},{"path",prop("string","Design .fe path")},{"overwrite",prop("boolean","Explicitly replace an existing file")}}, {"session","path"})},
        {"design_get",objectSchema({{"session",session}}, {"session"})},
        {"design_edit",objectSchema({{"session",session},{"ops",prop("array","Atomic authoring operations")},{"what",prop("string","Edit description")}}, {"session","ops","what"})}};
    const QMap<QString,QString> descriptions{
        {"design_new","Create a design from a template or an empty document."},
        {"design_open","Open an embedded design from an allowed .fe file."},
        {"design_save","Save a generated .fe file with its embedded design inside the project."},
        {"design_get","Read the design outline and generator diagnostics without geometry."},
        {"design_edit","Apply an atomic list of design operations through the workspace."}};
    for(auto it=schemas.begin();it!=schemas.end();++it) {
        ToolSpec s; s.name=it.key(); s.title=it.key(); s.description=descriptions.value(it.key()); s.toolset="design";
        const auto diag=objectSchema({{"errors",prop("array",{})},{"warnings",prop("array",{})}}, {"errors","warnings"});
        s.inputSchema=it.value(); s.readOnly=s.name=="design_get";
        if(s.name=="design_get") {
            QJsonObject fields{{"id",prop("string",{})},{"name",prop("string",{})},{"diagnostics",diag}};
            for(const auto &key:{"units","gravity","acceleration","study","mesh","report_scales","regime"}) fields[key]=prop("object",{});
            for(const auto &key:{"parameters","fluids","tensions","features","angles","sketches","tube_walls","fluid_shapes","references"}) fields[key]=prop("array",{});
            s.outputSchema=objectSchema(fields,{"id","name","diagnostics"});
        } else if(s.name=="design_save") s.outputSchema=objectSchema({{"path",prop("string",{})},{"id",prop("string",{})},{"diagnostics",diag}}, {"path","id","diagnostics"});
        else if(s.name=="design_edit") s.outputSchema=objectSchema({{"id",prop("string",{})},{"changed",prop("array",{})},{"diagnostics",diag}}, {"id","changed","diagnostics"});
        else s.outputSchema=objectSchema({{"id",prop("string",{})},{"changed",prop("boolean",{})}}, {"id","changed"});
        s.destructive=!s.readOnly; const QString name=s.name;
        s.handler=[&sessions,name](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
            auto *w=sessions.find(a.value("session").toString());
            if(!w) { reply(failure("Unknown session")); return; }
            if(w->busy()) { reply(failure("busy")); return; }
            if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
            QString why;
            auto replace=[&](const Fluid::FluidDesign &d,const QString &what,QJsonObject result) {
                if(!w->replaceDesign(d,what,&why)) { reply(failure(why)); return; }
                result["id"]=d.id; reply({result,what,{},false});
            };
            if(name=="design_new") {
                auto d=Fluid::FluidDesign::empty();
                if(a.contains("template")) {
                    bool found=false;
                    for(const auto &t:Fluid::templateLibrary()) if(QFileInfo(t.resource).completeBaseName()==a.value("template").toString()) {
                        auto loaded=Fluid::loadTemplate(t.resource,&why);
                        if(!loaded) { reply(failure(why)); return; }
                        d=*loaded; found=true; break;
                    }
                    if(!found) { reply(failure("Unknown template")); return; }
                }
                if(a.contains("name")) d.name=a.value("name").toString();
                replace(d,"New design",{{"changed",true}}); return;
            }
            if(name=="design_open") {
                const QString path=sessions.policy.resolve(a.value("path").toString(),sessions.project);
                if(!sessions.policy.canRead(path,&why)) { reply(failure(why)); return; }
                QFile f(path);
                if(!path.endsWith(".fe",Qt::CaseInsensitive) || !f.open(QIODevice::ReadOnly)) { reply(failure("Cannot read design .fe file")); return; }
                if(f.size()>16*1024*1024) { reply(failure("Design file exceeds 16 MiB")); return; }
                const auto d=readDesignDocument(path,f.readAll(),&why);
                if(!d) { reply(failure(why)); return; }
                replace(*d,"Open design",{{"changed",true}}); return;
            }
            auto d=w->design();
            if(!d) { reply(failure("Session has no design")); return; }
            if(name=="design_edit") {
                QStringList changed;
                if(ctx.preparedDocument && ctx.preparedOriginal==editPreparationKey(*d,a)) { *d=*ctx.preparedDocument; changed=ctx.preparedChanges; }
                else {
                    const auto op=applyDesignOps(*d,a.value("ops").toArray());
                    if(!op.ok) { auto r=failure(op.error); r.structured["failed_index"]=op.failedIndex; reply(r); return; }
                    changed=op.changed;
                }
                const auto g=toolStudy(*d,ctx);
                replace(*d,a.value("what").toString(),{{"changed",QJsonArray::fromStringList(changed)},{"diagnostics",diagnostics(g)}}); return;
            }
            const auto g=toolStudy(*d,ctx);
            if(name=="design_get") {
                const auto json=d->toJson(); QJsonObject outline;
                for(const auto &key:{"id","name","units","parameters","fluids","tensions","features","angles","gravity","acceleration","report_scales","regime","study","mesh"})
                    if(json.contains(key)) outline[key]=json.value(key);
                // Feature dimensions are authoring expressions, never engine results.
                QJsonArray features;
                for(const auto &value:json.value("features").toArray()) {
                    QJsonObject feature;
                    for(const auto &key:{"id","name","kind","role","fluid","dims","suppressed","sketch","operation","targets","rim","link"})
                        if(value.toObject().contains(key)) feature[key]=value.toObject().value(key);
                    features.append(feature);
                }
                outline["features"]=features;
                QJsonArray sketches;
                for(const auto &sketch:d->sketches) {
                    const auto object=sketch.toJson();
                    sketches.append(QJsonObject{{"id",sketch.id},{"name",sketch.name},{"plane",object["plane"]},
                        {"points",int(sketch.points.size())},{"entities",int(sketch.entities.size())}});
                }
                outline["sketches"]=sketches;
                // CC-16: channel walls and starting shapes, read from the same host resolver the generator uses.
                QJsonArray tubes,shapes; static const QStringList profileNames{"circle","slot","ellipse","rounded_rect","sectors"};
                for(const auto &f:d->features) {
                    if(f.kind==Fluid::FeatureKind::Extrude && f.role==Fluid::Role::Wall && f.dims.value("tube")=="inside") {
                        Fluid::Feature probe; probe.dims["host"]=f.id; QString error; const auto host=Fluid::fluidShapeHost(*d,probe,&error);
                        QJsonObject tube{{"id",f.id},{"name",f.name},{"extent",f.dims.value("extent")=="infinite"?QString("infinite"):f.distance},{"suppressed",f.suppressed}};
                        if(host) { tube["profile"]=profileNames.value(int(host->shape)); tube["patches"]=QJsonArray::fromStringList(host->patchNames); } else tube["error"]=error;
                        tubes.append(tube);
                    } else if(f.kind==Fluid::FeatureKind::FluidShape)
                        shapes.append(QJsonObject{{"id",f.id},{"name",f.name},{"shape",f.dims.value("shape","plug")},{"host",f.dims.value("host")},{"volume",f.dims.value("volume")},{"volume_mode",f.dims.value("volume_mode","physical")},{"suppressed",f.suppressed}});
                }
                outline["tube_walls"]=tubes; outline["fluid_shapes"]=shapes;
                // D-259: CAD reference bodies (display only; never generated).
                QJsonArray references;
                for(const auto &r:d->references)
                    references.append(QJsonObject{{"id",r.id},{"name",r.name},{"source",r.source.path},{"units",r.source.units},{"hidden",r.hidden}});
                outline["references"]=references;
                outline["diagnostics"]=diagnostics(g); reply({outline,"Design outline",{},false}); return;
            }
            const QString path=sessions.policy.resolve(a.value("path").toString(),sessions.project);
            if(!path.endsWith(".fe",Qt::CaseInsensitive) || !sessions.policy.canWrite(path,&why)) { reply(failure(why.isEmpty()?"Expected a .fe path":why)); return; }
            const bool overwrite=a.value("overwrite").toBool();
            if(QFileInfo::exists(path) && !overwrite) { reply({{{"needs_confirmation",true},{"kind","overwrite"}},"Existing design requires overwrite approval",{},true}); return; }
            if(!g.errors.isEmpty()) { reply(failure("Cannot save invalid design: "+g.errors.join("; "))); return; }
            QStringList problems;
            const auto bytes=Fluid::writeDesignFile(d->userText,Fluid::emitDatafile(g),&*d,&problems);
            if(!problems.isEmpty()) { reply(failure(problems.join("; "))); return; }
            qint64 used=0;
            QDirIterator files(sessions.project,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
            while(files.hasNext()) { files.next(); used+=files.fileInfo().size(); }
            if(double(used)+bytes.size()-(QFileInfo::exists(path)?QFileInfo(path).size():0)>sessions.policy.budget.diskGb*1024*1024*1024) {
                reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Design save exceeds project disk budget",{},true}); return;
            }
            // NewOnly closes the create race. QSaveFile preserves existing bytes on failure.
            if(!overwrite) {
                QFile f(path);
                if(!f.open(QIODevice::WriteOnly|QIODevice::NewOnly)) { reply(failure("Cannot create new design file")); return; }
                if(f.write(bytes)!=bytes.size() || !f.flush()) { f.close(); f.remove(); reply(failure("Design write failed")); return; }
            } else {
                QSaveFile f(path);
                if(!f.open(QIODevice::WriteOnly) || f.write(bytes)!=bytes.size() || !f.commit()) { reply(failure("Design write failed")); return; }
            }
            reply({{{"path",path},{"id",d->id},{"diagnostics",diagnostics(g)}},"Design saved",{},false});
        };
        if(name=="design_edit" || name=="design_get" || name=="design_save") s.handler=interactiveGeneration(s.handler,sessions,name);
        tools.add(s);
    }
}
}
