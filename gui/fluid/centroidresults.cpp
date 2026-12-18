#include "bodymoments.h"
#include "results.h"
#include "tankvolume.h"
#include <QJsonArray>
namespace Fluid {
namespace {
bool finite(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
}
void addPhysicalCentroids(PhysicalResults &out, const GeneratedStudy &study, const QJsonObject &state, const ReportResult &report)
{
    // N1 step 3 (D-278): the same field-level reading as toPhysical and MCP moments.
    const StateFields fields=stateFields(state,report);
    const QMap<QString,double> &volumes=fields.volumes;
    QMap<QString,Vec3> moments;
    const double L=study.scales.L0;
    auto warn=[&](const QString &message) {
        if(!out.warnings.contains(message))
            out.warnings.append(message);
    };
    int index=0;
    for(auto body=study.bodyNames.cbegin();body!=study.bodyNames.cend();++body,++index) {
        const auto names=study.bodyMomentQuantities.value(body.key());
        Vec3 moment{NAN,NAN,NAN};
        if(names.size()==3)
            moment={fields.quantity(names[0]),fields.quantity(names[1]),fields.quantity(names[2])};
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
