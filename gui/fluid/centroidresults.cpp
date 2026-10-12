#include "bodymoments.h"
#include "results.h"
#include "tankvolume.h"
#include <QJsonArray>
namespace Fluid {
namespace {
double number(const QJsonValue &value)
{
    bool ok=false;
    const double result=value.toString().toDouble(&ok);
    return ok && std::isfinite(result)?result:NAN;
}
bool finite(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
}
void addPhysicalCentroids(PhysicalResults &out, const GeneratedStudy &study, const QJsonObject &state, const ReportResult &report)
{
    QMap<QString,double> quantities, volumes;
    QMap<QString,Vec3> moments;
    const double L=study.scales.L0;
    const bool volumesCurrent=!state.contains("volumes_current") || state["volumes_current"].toBool();
    for(const auto &value:state["quantities"].toArray()) {
        const auto item=value.toObject();
        quantities[item["name"].toString().toCaseFolded()]=(item["stale"].toBool() || state["values_stale"].toBool())?NAN:number(item["value"]);
    }
    for(auto i=report.quantities.cbegin();i!=report.quantities.cend();++i)
        quantities[i.key().toCaseFolded()]=std::isfinite(i.value())?i.value():NAN;
    for(const auto &value:state["bodies"].toArray()) {
        const auto item=value.toObject();
        volumes[item["ordinal"].toString()]=volumesCurrent?number(item["volume"]):NAN;
    }
    for(auto i=report.bodyVolumes.cbegin();i!=report.bodyVolumes.cend();++i)
        volumes[i.key()]=std::isfinite(i.value())?i.value():NAN;
    auto warn=[&](const QString &message) {
        if(!out.warnings.contains(message))
            out.warnings.append(message);
    };
    int index=0;
    for(auto body=study.bodyNames.cbegin();body!=study.bodyNames.cend();++body,++index) {
        const auto names=study.bodyMomentQuantities.value(body.key());
        Vec3 moment{NAN,NAN,NAN};
        if(names.size()==3)
            moment={quantities.value(names[0].toCaseFolded(),NAN),quantities.value(names[1].toCaseFolded(),NAN),quantities.value(names[2].toCaseFolded(),NAN)};
        moments[body.key()]=moment;
        const double volume=volumes.value(body.key(),NAN);
        if(finite(moment) && volume>0 && std::isfinite(volume) && L>0 && std::isfinite(L)) {
            const Vec3 centroid=moment*(L/volume);
            if(index<out.bodies.size() && finite(centroid))
                out.bodies[index].centroid=centroid;
        } else {
            const auto reason=study.bodyMomentUnavailable.value(body.key(),"missing published moments or volume");
            warn("centroid not available for "+body.value()+" ("+reason+")");
        }
    }
    for(int i=0;i<study.containers.size();++i) {
        const Id container=study.containerFeatures.value(i);
        PhysicalResults::Complement complement;
        complement.container=study.containerNames.value(container,container);
        complement.containerId=container;
        complement.phase=study.containerPhases.value(container,"Liquid");
        const auto exact=containmentMoments(study.containers[i]);
        if(!exact) {
            warn("container complement not available for "+complement.container+" (invalid container moments)");
            out.complements.append(complement);
            continue;
        }
        double volume=exact->volume;
        Vec3 moment=exact->moment;
        bool volumeKnown=true, momentKnown=true;
        const auto membership=study.containerBodies.value(container);
        for(const auto &body:membership) {
            const double bodyVolume=volumes.value(body,NAN);
            const Vec3 bodyMoment=moments.value(body,{NAN,NAN,NAN});
            volumeKnown=volumeKnown && bodyVolume>=0 && std::isfinite(bodyVolume);
            momentKnown=momentKnown && finite(bodyMoment);
            volume-=bodyVolume;
            moment=moment-bodyMoment;
        }
        // Every retained descriptor must carry explicit final membership;
        // absent provenance cannot silently stand for an empty tank.
        volumeKnown=volumeKnown && study.containerBodies.contains(container) && L>0 && std::isfinite(L);
        if(volumeKnown && volume>=0 && std::isfinite(volume)) {
            const double physicalVolume=volume*L*L*L;
            if(std::isfinite(physicalVolume))
                complement.volume=physicalVolume;
        }
        if(volumeKnown && momentKnown && volume>0 && std::isfinite(volume) && finite(moment)) {
            const Vec3 centroid=moment*(L/volume);
            if(finite(centroid))
                complement.centroid=centroid;
        }
        if(!finite(complement.centroid))
            warn("container complement centroid not available for "+complement.container+" (missing body moments or positive complement volume)");
        out.complements.append(complement);
    }
    QMap<double,double> estimates;
    for(const auto &obstacle:study.obstacles) {
        double area=0;
        for(const auto &piece:obstacle.pieces) {
            double twice=0;
            // Local coordinates avoid translated shoelace cancellation.
            for(int i=1;i+1<piece.size();++i) {
                const auto a=piece[i]-piece[0],b=piece[i+1]-piece[0];
                twice+=a.x()*b.y()-a.y()*b.x();
            }
            area+=std::fabs(twice)/2;
        }
        const double h=obstacle.halfThickness*L;
        const double volume=2*obstacle.halfThickness*area*L*L*L;
        if(std::isfinite(h) && h>0 && std::isfinite(volume) && volume>=0)
            estimates[h]+=volume;
    }
    for(auto i=estimates.cbegin();i!=estimates.cend();++i)
        out.obstacleEstimates.append({i.key(),i.value()});
}
}
