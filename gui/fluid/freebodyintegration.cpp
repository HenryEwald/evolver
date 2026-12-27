#include "freebody.h"
#include "generator.h"
#include "paramwall.h"
#include "constraintrole.h"
#include "obstacleunion.h"
#include "../authoring/programsource.h"
#include <algorithm>
#include <array>
#include <type_traits>
namespace Fluid {
// True when segment ab crosses or touches segment cd in a plane frame.
bool segmentsMeet(const PlaneFrame &fr,Vec3 a,Vec3 b,Vec3 c,Vec3 e,double tolerance) {
    auto at=[&](Vec3 p){return std::array<double,2>{dot(p-fr.origin,fr.eu),dot(p-fr.origin,fr.ev)};};
    const auto p=at(a),q=at(b),r=at(c),s=at(e);
    auto side=[](std::array<double,2> o,std::array<double,2> u,std::array<double,2> v){return (u[0]-o[0])*(v[1]-o[1])-(u[1]-o[1])*(v[0]-o[0]);};
    const double d1=side(r,s,p),d2=side(r,s,q),d3=side(p,q,r),d4=side(p,q,s);
    if(((d1>0&&d2<0)||(d1<0&&d2>0))&&((d3>0&&d4<0)||(d3<0&&d4>0)))return true;
    auto near=[&](Vec3 x,Vec3 u,Vec3 v){const Vec3 delta=v-u;const double t=qBound(0.0,dot(x-u,delta)/dot(delta,delta),1.0);return norm(x-(u+delta*t))<=tolerance;};
    return near(a,c,e)||near(b,c,e)||near(c,a,b)||near(e,a,b);
}
// A liquid extruded from a face of another liquid of the same fluid (sketch
// on face, then Extrude) joins it into one body. The smaller face, wholly
// inside the face it sits on, is dropped and becomes a hole in that face.
// A face that reaches the other face's boundary would need a face split, so
// it stays an unjoined overlap and generateBodies refuses it.
void joinLiquids(const FluidDesign &d,QVector<Solid> &solids) {
    for(bool merged=true;merged;) {
        merged=false;
        for(int a=0;a<solids.size()&&!merged;++a)for(int b=0;b<solids.size()&&!merged;++b) {
            if(a==b||solids[a].role!=Role::Liquid||solids[b].role!=Role::Liquid)continue;
            const auto fa=d.feature(solids[a].feature),fb=d.feature(solids[b].feature);
            if(!fa||!fb||fa->kind==FeatureKind::FluidShape||fb->kind==FeatureKind::FluidShape||fa->fluid.isEmpty()||fa->fluid!=fb->fluid)continue;
            auto &x=solids[a],&y=solids[b];const double tolerance=1e-9*std::cbrt(qMax(x.volume,y.volume));
            for(int fi=0;fi<x.faces.size()&&!merged;++fi)for(int gi=0;gi<y.faces.size()&&!merged;++gi) {
                const auto &big=x.faces[fi],&small=y.faces[gi];
                if(big.patch||small.patch||big.surface.type!=SurfaceType::Plane||small.surface.type!=SurfaceType::Plane||small.loops.size()!=1)continue;
                if(dot(big.outward,small.outward)>-1+1e-9||std::fabs(dot(small.surface.point-big.surface.point,big.outward))>tolerance)continue;
                // Equal circular end disks need no face split. Removing both
                // joins a cap and cylinder without a fictitious fluid interface.
                auto disk=[&](const Face &f,Vec3 &centre,double &radius) {
                    if(f.loops.size()!=1||f.loops[0].points.size()<3||f.loops[0].curveKind.size()!=f.loops[0].points.size())return false;
                    const auto &l=f.loops[0];for(int k:l.curveKind)if(k!=1)return false;
                    centre={};for(auto p:l.points)centre=centre+p;centre=centre*(1.0/l.points.size());radius=norm(l.points[0]-centre);return true;
                };
                Vec3 bc,sc;double br=0,sr=0;
                const bool capCylinder=(fa->kind==FeatureKind::SphericalCap&&fb->kind==FeatureKind::Cylinder)||
                    (fb->kind==FeatureKind::SphericalCap&&fa->kind==FeatureKind::Cylinder);
                const bool explicitInterface=std::any_of(d.tensions.cbegin(),d.tensions.cend(),[&](const InterfaceTension &t){return t.a==fa->fluid&&t.b==fa->fluid;});
                if(capCylinder&&!explicitInterface&&disk(big,bc,br)&&disk(small,sc,sr)&&norm(bc-sc)<=tolerance&&std::abs(br-sr)<=tolerance) {
                    x.faces.removeAt(fi);for(int k=0;k<y.faces.size();++k)if(k!=gi)x.faces.append(y.faces[k]);
                    x.volume+=y.volume;x.joined<<y.feature<<y.joined;solids.removeAt(b);merged=true;continue;
                }
                const auto fr=frame(big.surface.point,big.outward);const auto &loop=small.loops[0].points;bool inside=!loop.isEmpty();
                for(auto p:loop)inside&=insideFace(p,big,tolerance);
                for(int i=0;i<loop.size()&&inside;++i)for(const auto &l:big.loops)for(int j=0;j<l.points.size()&&inside;++j)
                    inside&=!segmentsMeet(fr,loop[i],loop[(i+1)%loop.size()],l.points[j],l.points[(j+1)%l.points.size()],tolerance);
                if(!inside)continue;
                x.faces[fi].loops.append(small.loops[0]);
                for(int k=0;k<y.faces.size();++k)if(k!=gi)x.faces.append(y.faces[k]);
                x.volume+=y.volume;x.joined<<y.feature<<y.joined;
                solids.removeAt(b);merged=true;
            }
        }
    }
}
QVector<Solid> bodySolids(const FluidDesign &d, QStringList *errors) {
    auto geometry = d;
    geometry.features.removeIf([](const Feature &feature) { return feature.role == Role::Obstacle; });
    return evaluate(geometry, errors);
}
bool needsFreeBody(const FluidDesign &d, const std::function<double(const QString &)> &value) {
    for (const auto &feature : d.features) {
        if (feature.suppressed)
            continue;
        if (feature.role == Role::Obstacle || (feature.role == Role::Wall
            && (feature.kind == FeatureKind::DomedTank || feature.kind == FeatureKind::Revolve || planarCavityWall(feature))))
            return true;
        if (feature.role == Role::Wall)
            for (const auto &angle : d.angles)
                if (angle.wall == feature.id && value(angle.degrees) == 0)
                    return true;
    }
    return false;
}
void obstacleSolveHooks(GeneratedStudy &study) {
    if (study.obstacles.isEmpty() || !study.errors.isEmpty())
        return;
    const auto imported = Authoring::importProgramText("procedure fluid_obstacle_refine() { }\nprocedure fluid_obstacle_check() { }\n");
    if (!imported.valid) {
        study.errors.append("obstacle procedure stub import failed");
        return;
    }
    study.program.variables += imported.program.variables;
    study.program.statements = imported.program.statements + study.program.statements;
    auto call = [&](const QString &callee) {
        Authoring::Statement statement;
        statement.authorId = Authoring::newAuthorId();
        statement.kind = Authoring::Statement::Kind::Call;
        statement.variable = study.program.variableNamed(callee)->authorId;
        return statement;
    };
    for (auto &statement : study.program.statements) {
        if (statement.kind != Authoring::Statement::Kind::Command)
            continue;
        const auto variable = study.program.variable(statement.variable);
        if (!variable || variable->name != "fluid_solve")
            continue;
        QVector<Authoring::Statement> operations;
        int go = 0, stage = 0;
        const int stages = int(std::count_if(statement.body.cbegin(), statement.body.cend(), [](const Authoring::Statement &s) {
            return s.kind == Authoring::Statement::Kind::If && s.condition.startsWith("solve_status == 5");
        })) - 1;
        for (const auto &operation : statement.body) {
            operations.append(operation);
            if (operation.actionId.startsWith("mesh.refine") || (operation.actionId == "evolve.go" && ++go % 2 == 0))
                operations.append(call("fluid_obstacle_refine"));
            // D-284: a solve stage ends with its fallback test. The final relaxation is left as certified.
            else if (operation.kind == Authoring::Statement::Kind::If && operation.condition.startsWith("solve_status == 5") && ++stage <= stages)
                operations.append(call("fluid_obstacle_refine"));
        }
        operations.append(call("fluid_obstacle_check"));
        statement.body = operations;
    }
    study.model.settings.constraintTolerance = "1e-8";
}
FreeBodyConstraints attachFreeBodyConstraints(GeneratedStudy &out, const FluidDesign &original, const QVector<Solid> &solids,
    const Solid &liquid, const QSet<Id> &wettedWalls, const std::function<double(const QString &)> &value)
{
    FreeBodyConstraints freeFields;
    if (needsFreeBody(original, value)) {
        const auto policy = freeBodyConstraints(original, solids, 1 / out.scales.L0, value);
        out.errors += policy.errors;
        out.warnings += policy.warnings;
        auto wetted = [&](const Id &id) {
            return wettedWalls.contains(id);
        };
        for (auto i = policy.unsupportedContainers.cbegin(); i != policy.unsupportedContainers.cend(); ++i)
            if (!wetted(i.key()))
                out.errors.append(i.value());
        int label = 0;
        for (const auto &constraint : out.model.constraints)
            label = std::max(label, constraint.sourceLabel.toInt());
        QSet<Id> applicable;
        for (int i = 0; i < policy.constraints.size(); ++i) {
            if (!policy.appliesTo[i].contains(liquid.feature))
                continue;
            applicable.insert(policy.features[i]);
            if (wetted(policy.features[i]))
                continue;
            auto constraint = policy.constraints[i];
            const auto duplicate = std::find_if(out.model.constraints.cbegin(), out.model.constraints.cend(), [&](const auto &old) {
                return out.freeConstraintIds.contains(old.authorId) && old.formula == constraint.formula && old.global == constraint.global;
            });
            if (duplicate != out.model.constraints.cend())
                continue;
            constraint.sourceLabel = QString::number(++label);
            out.model.constraints.append(constraint);
            out.freeConstraintIds.insert(constraint.authorId);
            freeFields.constraints.append(constraint);
        }
        for (int i = 0; i < policy.containers.size(); ++i) {
            if (!applicable.contains(policy.containerFeatures[i]))
                continue;
            out.containers.append(policy.containers[i]);
            out.containerFeatures.append(policy.containerFeatures[i]);
            out.containerBodyFeatures[policy.containerFeatures[i]].insert(liquid.feature);
            if(const auto feature=original.feature(policy.containerFeatures[i]))
                out.containerNames[feature->id]=policy.containers[i].planes.isEmpty()?feature->name:QString("Planar cavity");
            // SE-FIT D2: a cavity's wetted walls are contacts; its other planes still contain the body.
            auto container = policy.containers[i];
            const bool planar = !container.planes.isEmpty();
            container.planes.removeIf([&](const ContainPlane &plane) { return wetted(plane.feature); });
            if (planar ? !container.planes.isEmpty() : !wetted(policy.containerFeatures[i])) {
                freeFields.containers.append(container);
                freeFields.containerFeatures.append(policy.containerFeatures[i]);
            }
        }
        freeFields.obstacles = policy.obstacles;
        freeFields.obstacleFeatures = policy.obstacleFeatures;
        out.obstacles = policy.obstacles;
        out.obstacleFeatures = policy.obstacleFeatures;
        freeBodyBudget(out);
    }
    return freeFields;
}
void freeBodyBudget(GeneratedStudy &out)
{
    QSet<Id> globals;
    for (const auto &constraint : out.model.constraints)
        if (constraint.global)
            globals.insert(constraint.authorId);
    if (globals.size() > 20)
        out.errors.append("too many containers and obstacles (" + QString::number(globals.size()) + " > 20)");
    auto inspect = [&](const Authoring::ElementProperties &properties) {
        auto membership = globals;
        for (const auto &id : properties.constraints)
            membership.insert(id);
        if (!properties.boundary.isEmpty() && (!globals.isEmpty() || std::any_of(properties.constraints.cbegin(), properties.constraints.cend(), [&](const Id &id) { return out.freeConstraintIds.contains(id); })))
            out.errors.append("film-separated constraints cannot be combined with parameter boundaries");
        if (membership.size() > 23)
            out.errors.append("too many containers and obstacles (" + QString::number(membership.size()) + " > 23 on an element)");
    };
    for (const auto &vertex : out.model.vertices)
        inspect(vertex.properties);
    for (const auto &edge : out.model.edges)
        inspect(edge.properties);
    for (const auto &facet : out.model.facets)
        inspect(facet.properties);
    out.errors.removeDuplicates();
}
void mergeFreeBodyGeometry(GeneratedStudy &out, const GeneratedStudy &one, const QMap<Id, Id> &declarations)
{
    for (const auto &id : one.freeConstraintIds)
        out.freeConstraintIds.insert(declarations.value(id));
    out.containers += one.containers;
    out.containerFeatures += one.containerFeatures;
    out.obstacles += one.obstacles;
    out.obstacleFeatures += one.obstacleFeatures;
    for(auto i=one.containerBodyFeatures.cbegin();i!=one.containerBodyFeatures.cend();++i)
        out.containerBodyFeatures[i.key()].unite(i.value());
    for(auto i=one.containerNames.cbegin();i!=one.containerNames.cend();++i)
        out.containerNames[i.key()]=i.value();
}
void canonicalFreeBodyGeometry(GeneratedStudy &study, const FluidDesign &design)
{
    QMap<Id, int> featureOrder;
    for (int i = 0; i < design.features.size(); ++i)
        featureOrder[design.features[i].id] = i;
    auto canonical = [&](auto &geometry, QVector<Id> &features, auto formula, bool containers) {
        QVector<int> order;
        for (int i = 0; i < geometry.size(); ++i)
            order.append(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            return featureOrder.value(features.value(a), design.features.size()) < featureOrder.value(features.value(b), design.features.size());
        });
        std::decay_t<decltype(geometry)> unique;
        QVector<Id> owners;
        QMap<QString,Id> seen;
        for (int i : order) {
            const QString text = formula(geometry[i]);
            const Id feature=features.value(i);
            if (seen.contains(text)) {
                if(containers) {
                    const Id owner=seen.value(text);
                    study.containerBodyFeatures[owner].unite(study.containerBodyFeatures.value(feature));
                    study.containerAliases[feature]=owner;
                }
                continue;
            }
            seen[text]=feature;
            if(containers)study.containerAliases[feature]=feature;
            unique.append(geometry[i]);
            owners.append(features.value(i));
        }
        geometry = unique;
        features = owners;
    };
    canonical(study.containers, study.containerFeatures, containmentFormula, true);
    canonical(study.obstacles, study.obstacleFeatures, plateFormula, false);
    for(const auto &container:study.containerFeatures) {
        bool gasOnly=true;
        const auto members=study.containerBodyFeatures.value(container);
        for(auto body=study.bodyFeatures.cbegin();body!=study.bodyFeatures.cend();++body) {
            if(!members.contains(body.value()))continue;
            study.containerBodies[container].insert(body.key());
            const auto feature=design.feature(body.value());
            gasOnly=gasOnly && feature && feature->role==Role::Gas;
        }
        study.containerPhases[container]=gasOnly?"Liquid":design.ambient()?design.ambient()->name:"Ambient";
    }
    // Body composition discovers declarations in body order. Keep existing
    // contact/guard labels (and their program/report selectors), then assign
    // the new free fields in the owning feature's document order.
    QMap<QString, int> owners;
    auto remember = [&](const QString &formula, const Id &feature) {
        const int order = featureOrder.value(feature, design.features.size());
        owners[formula] = std::min(owners.value(formula, design.features.size()), order);
    };
    for (int i = 0; i < study.containers.size(); ++i)
        remember(containmentFormula(study.containers[i]), study.containerFeatures[i]);
    const auto obstacleGroups = obstacleCrossingGroups(study.obstacles, &study.errors);
    for (int i = 0; i < obstacleGroups.size(); ++i)
        remember(plateFormula(obstacleGroups[i]), study.obstacleFeatures[i]);
    QVector<Authoring::Constraint> existing, free;
    int label = 0;
    for (const auto &constraint : study.model.constraints) {
        if (study.freeConstraintIds.contains(constraint.authorId))
            free.append(constraint);
        else {
            existing.append(constraint);
            label = std::max(label, constraint.sourceLabel.toInt());
        }
    }
    std::stable_sort(free.begin(), free.end(), [&](const auto &a, const auto &b) {
        return owners.value(a.formula, design.features.size()) < owners.value(b.formula, design.features.size());
    });
    for (auto &constraint : free)
        constraint.sourceLabel = QString::number(++label);
    study.model.constraints = existing + free;
}
}
