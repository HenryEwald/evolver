#include "bodymoments.h"
#include <QCryptographicHash>
#include <QRegularExpression>
#include <algorithm>
namespace Fluid {
namespace {
class Names {
public:
    QSet<QString> used;
    void reserve(const QString &name) {
        used.insert(name.toCaseFolded());
    }
    QString allocate(QString desired, const QString &seed, int limit) {
        desired.replace(QRegularExpression("[^A-Za-z_0-9]"), "_");
        if(desired.isEmpty() || desired[0].isDigit())
            desired.prepend("f_");
        if(desired.size()<=limit && !used.contains(desired.toCaseFolded())) {
            reserve(desired);
            return desired;
        }
        for(int attempt=0;;++attempt) {
            const auto hash=QString::fromLatin1(QCryptographicHash::hash((seed+":"+QString::number(attempt)).toUtf8(),QCryptographicHash::Sha256).toHex().left(10));
            const QString candidate=desired.left(limit-11)+"_"+hash;
            if(!used.contains(candidate.toCaseFolded())) {
                reserve(candidate);
                return candidate;
            }
        }
    }
};
}
void addBodyMoments(GeneratedStudy &study)
{
    if(!study.errors.isEmpty())
        return;
    Names names;
    for(const auto &p:study.model.parameters)
        names.reserve(p.name);
    for(const auto &q:study.model.quantities)
        names.reserve(q.name);
    for(const auto &m:study.model.methodInstances)
        names.reserve(m.name);
    for(const auto &v:study.program.variables)
        names.reserve(v.name);
    QMap<Id,int> facets;
    QMap<Id,QSet<Id>> owners;
    for(int i=0;i<study.model.facets.size();++i)
        facets[study.model.facets[i].authorId]=i;
    for(const auto &body:study.model.bodies)
        for(const auto &ref:body.boundary)
            owners[ref.target].insert(body.authorId);
    auto bodies=study.model.bodies;
    std::stable_sort(bodies.begin(),bodies.end(),[&](const auto &a,const auto &b) {
        return study.bodyFeatures.value(a.sourceLabel,a.sourceLabel)<study.bodyFeatures.value(b.sourceLabel,b.sourceLabel);
    });
    const QStringList axes{"x","y","z"};
    for(const auto &body:bodies) {
        QMap<Id,int> boundary;
        QString unavailable;
        for(const auto &ref:body.boundary) {
            if(owners.value(ref.target).size()>1)
                unavailable="shared interface";
            if(!facets.contains(ref.target)) {
                unavailable="incomplete boundary";
                continue;
            }
            for(const auto &edge:study.model.facets[facets[ref.target]].boundary)
                boundary[edge.target]+=(edge.reversed!=ref.reversed)?-1:1;
        }
        if(unavailable.isEmpty() && (body.boundary.isEmpty() || std::any_of(boundary.cbegin(),boundary.cend(),[](int n){return n!=0;})))
            unavailable="open boundary";
        if(!unavailable.isEmpty()) {
            study.bodyMomentUnavailable[body.sourceLabel]=unavailable;
            // FIX-049: an open wetted or pinned body and a shared interface are documented
            // limits (user guide, Results). Results still names the reason when a centroid is
            // read (centroidresults.cpp); only a broken boundary warns at generation.
            if(unavailable=="incomplete boundary")
                study.warnings.append("centroid not available for "+study.bodyNames.value(body.sourceLabel,body.sourceLabel)+" ("+unavailable+")");
            continue;
        }
        const QString identity=study.bodyFeatures.value(body.sourceLabel,body.sourceLabel);
        for(int axis=0;axis<3;++axis) {
            Authoring::Quantity quantity;
            quantity.authorId=Authoring::newAuthorId();
            quantity.name=names.allocate("moment_"+study.bodyNames.value(body.sourceLabel,body.sourceLabel)+"_"+axes[axis],identity+"/"+axes[axis],31);
            quantity.role="info_only";
            study.bodyMomentQuantities[body.sourceLabel].append(quantity.name);
            QMap<bool,Id> instances;
            for(const auto &ref:body.boundary) {
                if(!instances.contains(ref.reversed)) {
                    Authoring::MethodInstance method;
                    method.authorId=Authoring::newAuthorId();
                    const QString desired=quantity.name+(ref.reversed?"_negative":"_instance");
                    method.name=names.allocate(desired,identity+"/"+axes[axis]+(ref.reversed?"/negative":"/positive"),39);
                    method.method="facet_vector_integral";
                    method.modulus="1";
                    method.vectorIntegrand={"0","0","0"};
                    method.vectorIntegrand[axis]=(ref.reversed?"-":"")+axes[axis]+"^2/2";
                    study.model.methodInstances.append(method);
                    Authoring::QuantityMethod application;
                    application.inlineInstance=false;
                    application.reference=method.authorId;
                    quantity.methods.append(application);
                    instances[ref.reversed]=method.authorId;
                }
                study.model.facets[facets[ref.target]].properties.quantities.append(instances[ref.reversed]);
            }
            study.model.quantities.append(quantity);
        }
    }
}
}
