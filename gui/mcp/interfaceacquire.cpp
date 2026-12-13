#include "interfaceacquire.h"
#include "../actions.h"
#include "../fluid/fluidshape.h"
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QPointer>
#include <cmath>
namespace Mcp {
using namespace Fluid;
QString interfaceCommand(const QString &body,const QString &path)
{
    return interfaceListing(body)+" >>> "+Actions::quoteString(path)+"\n";
}
QString interfaceListing(const QString &body)
{
    return "{ foreach facet fluid_iface_f where fluid_iface_f.frontbody == "+body+" or fluid_iface_f.backbody == "+body+" do "
        "printf \"f %d %d %d %d\\n\", fluid_iface_f.vertex[1].id, fluid_iface_f.vertex[2].id, fluid_iface_f.vertex[3].id, fluid_iface_f.frontbody == "+body+"; "
        "foreach vertex fluid_iface_v do printf \"v %d %.17g %.17g %.17g\\n\", fluid_iface_v.id, fluid_iface_v.x, fluid_iface_v.y, fluid_iface_v.z; "
        "printf \"end\\n\"; }";
}
bool parseInterfaceFile(const QByteArray &text,InterfaceInput &input,QString *why)
{
    const auto fail=[why](const QString &w) { *why=w; return false; };
    QHash<qint64,int> index; QVector<std::array<qint64,3>> raw; QVector<bool> front; QHash<qint64,Vec3> coords; bool ended=false;
    for(const auto &line:text.split('\n')) {
        const auto t=line.trimmed(); if(t.isEmpty()) continue;
        if(ended) return fail("Interface file has text after its end marker");
        const auto parts=t.split(' ');
        if(parts[0]=="end" && parts.size()==1) { ended=true; continue; }
        if(parts[0]=="f" && parts.size()==5) {
            std::array<qint64,3> f; bool ok=true;
            for(int i=0;i<3 && ok;++i) f[i]=parts[i+1].toLongLong(&ok);
            const int side=parts[4].toInt(&ok); if(!ok || (side!=0 && side!=1)) return fail("Invalid interface facet line");
            raw.append(f); front.append(side==1); continue;
        }
        if(parts[0]=="v" && parts.size()==5) {
            bool ok=false; const qint64 id=parts[1].toLongLong(&ok); double xyz[3];
            for(int i=0;i<3 && ok;++i) { xyz[i]=parts[i+2].toDouble(&ok); ok=ok && std::isfinite(xyz[i]); }
            if(!ok) return fail("Invalid engine vertex coordinate");
            coords.insert(id,{xyz[0],xyz[1],xyz[2]}); continue;
        }
        return fail("Unrecognized interface file line");
    }
    if(!ended) return fail("Interface file is incomplete");
    if(raw.isEmpty()) return fail("No free facets in the applied body");
    input.vertices.clear(); input.facets.clear();
    for(int k=0;k<raw.size();++k) {
        std::array<int,3> face;
        for(int i=0;i<3;++i) {
            auto it=index.find(raw[k][i]);
            if(it==index.end()) {
                const auto c=coords.constFind(raw[k][i]); if(c==coords.cend()) return fail("Missing interface vertices");
                it=index.insert(raw[k][i],int(input.vertices.size())); input.vertices.append(c.value());
            }
            face[i]=it.value();
        }
        // A back-side facet points into the body; keep boundary directions consistent.
        if(!front[k]) std::swap(face[1],face[2]);
        input.facets.append(face);
    }
    return true;
}
void acquireInterface(Workspace &w,const FluidDesign &d,const GeneratedStudy &study,const Id &feature,std::function<bool()> cancelled,const QString &path,InterfaceReply reply)
{
    const auto fail=[&](const QString &why) { reply({},why); };
    if(cancelled && cancelled()) { fail("Cancelled"); return; }
    if(w.busy()) { fail("busy"); return; }
    w.adoptHostApply();
    if(!w.appliedDesign || w.appliedGeneration<0 || w.appliedGeneration!=w.generation() || !w.appliedDesign->sameDocument(d) || !w.design() || !w.design()->sameDocument(d)) { fail("Apply this design before interface acquisition"); return; }
    QStringList bodies; for(auto it=study.bodyFeatures.begin();it!=study.bodyFeatures.end();++it) if(it.value()==feature) bodies<<it.key();
    if(bodies.size()!=1) { fail("No single applied body for this feature"); return; }
    bool numeric=false; bodies.first().toInt(&numeric); if(!numeric) { fail("Applied body ordinal is not numeric"); return; }
    const auto *f=d.feature(feature); if(!f || !(study.scales.L0>0)) { fail("Interface feature or length scale missing"); return; }
    QString why; const auto host=fluidShapeHost(d,*f,&why); if(!host) { fail(why); return; }
    auto profile=std::make_shared<PrismProfile>(scaledPrism(*host,1/study.scales.L0));
    QFile::remove(path);
    QPointer<Workspace> guard(&w); const auto generation=w.generation(); auto clock=std::make_shared<QElapsedTimer>(); clock->start();
    w.submit(interfaceCommand(bodies.first(),path),"Agent (interface)",[guard,d,generation,cancelled,path,profile,clock,reply](CommandOutcome r) {
        const auto progress=[&] { return QString(" (%1 ms)").arg(clock->elapsed()); };
        if(cancelled && cancelled()) { reply({},"Cancelled"); return; }
        if(!guard) { reply({},"Worker closed"); return; }
        if(!r.ok) { reply({},"Interface command failed: "+(r.error.isEmpty()?r.outcome:r.error)+progress()); return; }
        if(guard->generation()!=generation || !guard->design() || !guard->design()->sameDocument(d)) { reply({},"Model changed during interface acquisition"+progress()); return; }
        QFile file(path); if(!file.open(QIODevice::ReadOnly)) { reply({},"Interface output unavailable"+progress()); return; }
        InterfaceInput input; QString why;
        if(!parseInterfaceFile(file.readAll(),input,&why)) { reply({},why+progress()); return; }
        input.profile=profile; reply(std::move(input),{});
    });
}
}
