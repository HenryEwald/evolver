#include "interfaceacquire.h"
#include "../fluid/fluidshape.h"
#include <QElapsedTimer>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>
#include <cmath>
namespace Mcp {
namespace {
using namespace Fluid;
struct InterfaceAcquisition:std::enable_shared_from_this<InterfaceAcquisition> {
    QPointer<Workspace> w; FluidDesign design; InterfaceInput input; std::function<bool()> cancelled; InterfaceReply reply;
    qint64 generation=-1,revision=-1; QString body; int offset=0,scanned=0,timeoutMs=8000; bool facets=true;
    QMap<QString,int> vertices; QStringList wanted; QElapsedTimer clock;
    bool stopped() const { return cancelled && cancelled(); }
    bool current() const { return w && w->generation()==generation && w->revision()==revision && w->design() && w->design()->sameDocument(design); }
    void fail(const QString &why) { auto cb=std::move(reply); if(cb) cb({},why); }
    void next() {
        if(!reply) return;
        if(stopped() || !current() || clock.elapsed()>timeoutMs) { fail(stopped()?"Cancelled":"Interface acquisition stale or timed out"); return; }
        auto self=shared_from_this(); QJsonObject request{{"type",facets?"facet":"vertex"}};
        if(facets) { request["offset"]=QString::number(offset); request["limit"]="200"; }
        else { QJsonArray ids; for(const auto &id:wanted.mid(offset,64)) ids.append(id); request["ids"]=ids; }
        w->queryElements(request,[self](QJsonObject page,QString why) { self->accept(page,why); });
    }
    bool facet(const QJsonObject &e) {
        const bool front=e.value("front_body").toObject().value("ordinal").toString()==body,back=e.value("back_body").toObject().value("ordinal").toString()==body;
        if(!front && !back) return true;
        const auto corners=e.value("corners").toArray(); if(corners.size()!=3) { fail("Interface requires linear triangular facets"); return false; }
        std::array<int,3> face;
        for(int i=0;i<3;++i) {
            const auto ref=corners[i].toObject().value("vertex").toObject(); const auto id=ref.value("id").toString();
            if(ref.value("null").toBool() || ref.value("type").toString()!="vertex" || id.isEmpty()) { fail("Invalid facet corner reference"); return false; }
            auto it=vertices.find(id);
            if(it==vertices.end()) { it=vertices.insert(id,int(input.vertices.size())); input.vertices.append(Vec3{}); wanted<<id; }
            face[i]=it.value();
        }
        // A back-side facet points into the body; keep boundary directions consistent.
        if(!front) std::swap(face[1],face[2]);
        input.facets.append(face); return true;
    }
    bool vertex(const QJsonObject &e) {
        const auto it=vertices.constFind(e.value("id").toString()); if(it==vertices.cend()) { fail("Unrequested interface vertex"); return false; }
        const auto coords=e.value("coordinates").toArray(); if(coords.size()!=3) { fail("Interface requires three-dimensional vertices"); return false; }
        double xyz[3];
        for(int i=0;i<3;++i) { bool ok=false; xyz[i]=coords[i].toString().toDouble(&ok); if(!ok || !std::isfinite(xyz[i])) { fail("Invalid engine vertex coordinate"); return false; } }
        input.vertices[it.value()]={xyz[0],xyz[1],xyz[2]}; return true;
    }
    void accept(const QJsonObject &page,const QString &why) {
        if(!reply) return;
        if(!why.isEmpty()) { fail(why); return; }
        if(stopped() || !current()) { fail(stopped()?"Cancelled":"Model changed during interface acquisition"); return; }
        const auto elements=page.value("elements").toArray(); scanned+=elements.size();
        if(page.value("type").toString()!=(facets?"facet":"vertex") || scanned>400000 || !page.value("elements").isArray()) { fail("Invalid or oversized interface page"); return; }
        for(const auto &v:elements) {
            const auto e=v.toObject(); if(!e.value("valid").toBool()) { fail("Invalid interface element"); return; }
            if(!(facets?facet(e):vertex(e))) return;
        }
        if(!facets) {
            if(elements.size()!=wanted.mid(offset,64).size()) { fail("Missing interface vertices"); return; }
            offset+=int(elements.size());
            if(offset>=wanted.size()) { auto cb=std::move(reply); cb(std::move(input),{}); return; }
        } else if(page.value("more").toBool()) {
            bool ok=false; const int following=page.value("next_offset").toString().toInt(&ok);
            if(!ok || following<=offset || elements.isEmpty()) { fail("Nonadvancing interface page"); return; }
            offset=following;
        } else {
            if(input.facets.isEmpty()) { fail("No free facets in the applied body"); return; }
            facets=false; offset=0;
        }
        auto self=shared_from_this(); QTimer::singleShot(0,w.data(),[self] { self->next(); });
    }
};
}
void acquireInterface(Workspace &w,const FluidDesign &d,const GeneratedStudy &study,const Id &feature,std::function<bool()> cancelled,InterfaceReply reply,int timeoutMs)
{
    const auto fail=[&](const QString &why) { reply({},why); };
    if(timeoutMs<1 || timeoutMs>60000) { fail("Interface acquisition timeout must be 1..60000 ms"); return; }
    if(cancelled && cancelled()) { fail("Cancelled"); return; }
    if(w.busy()) { fail("busy"); return; }
    if(!w.appliedDesign || w.appliedGeneration<0 || w.appliedGeneration!=w.generation() || !w.appliedDesign->sameDocument(d) || !w.design() || !w.design()->sameDocument(d)) { fail("Apply this design before interface acquisition"); return; }
    QStringList bodies; for(auto it=study.bodyFeatures.begin();it!=study.bodyFeatures.end();++it) if(it.value()==feature) bodies<<it.key();
    if(bodies.size()!=1) { fail("No single applied body for this feature"); return; }
    const auto *f=d.feature(feature); if(!f || !(study.scales.L0>0)) { fail("Interface feature or length scale missing"); return; }
    QString why; const auto host=fluidShapeHost(d,*f,&why); if(!host) { fail(why); return; }
    auto run=std::make_shared<InterfaceAcquisition>();
    run->w=&w; run->design=d; run->cancelled=std::move(cancelled); run->reply=std::move(reply); run->body=bodies.first(); run->timeoutMs=timeoutMs;
    run->generation=w.generation(); run->revision=w.revision(); run->input.profile=std::make_shared<PrismProfile>(scaledPrism(*host,1/study.scales.L0)); run->clock.start();
    run->next();
}
}