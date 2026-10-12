#include "sweepinternal.h"
#include "tankvolume.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>
namespace Fluid {
namespace SweepDetail {
QString sweepText(const GeneratedStudy &study,const SweepSettings &settings,double volume,
                  const QString &bodyLabel,const QVector<Vec3> &pushes,QStringList *errors)
{
    auto refuse=[&](const QString &why) {
        if(errors)
            errors->append("sweep: "+why);
        return QString();
    };
    if(!study.gravityConstants.isEmpty())
        return refuse("runtime fixed-face gravity correction is unavailable for load ramps and pushes");
    if(!study.bodyFeatures.contains(bodyLabel)||study.bodyBondLoads.size()!=study.model.bodies.size())
        return refuse("body or signed load metadata is unavailable");
    const auto body=std::find_if(study.model.bodies.cbegin(),study.model.bodies.cend(),[&](const auto &b){return b.sourceLabel==bodyLabel;});
    if(body==study.model.bodies.cend()||!body->targetVolume)
        return refuse("selected body requires a fixed target volume");
    QVector<int> containers;
    for(int k=0;k<study.containers.size();++k)
        if(study.containerBodies.value(study.containerFeatures.value(k)).contains(bodyLabel))
            containers.append(k);
    if(containers.size()!=1)
        return refuse("selected body requires one unambiguous closed container");
    const auto containerId=study.containerFeatures[containers[0]];
    const auto moments=containmentMoments(study.containers[containers[0]]);
    if(!moments||!(volume>0)||!std::isfinite(volume)||std::fabs(volume-moments->volume)>1e-12*moments->volume)
        return refuse("exact container volume and moments are unavailable or inconsistent");
    const auto members=study.containerBodies.value(containerId);
    if(members.isEmpty())
        return refuse("container body membership is unavailable");
    for(const auto &member:members)
        if(study.bodyMomentQuantities.value(member).size()!=3||study.bodyMomentUnavailable.contains(member))
            return refuse("centroid unavailable for container member "+member);
    bool valid=true;
    auto real=[&](const QString &source) {
        bool ok=false;
        const double value=source.toDouble(&ok);
        valid&=ok&&std::isfinite(value);
        return value;
    };
    const double from=real(settings.from),to=real(settings.to),step=real(settings.step),tol=real(settings.tolerance),pushBond=real(settings.pushBond);
    if(!valid||!(step>0)||!(tol>0)||settings.maxIterations<=0)
        return refuse("finite endpoints, positive step, tolerance and iteration limit are required");
    if(settings.variable=="fill") {
        if(!(from>0&&from<1&&to>0&&to<1))
            return refuse("fill endpoints must leave positive gas and complement volumes");
    } else {
        if(!study.runtimeParameters.contains(settings.variable))
            return refuse("variable must be an explicitly declared runtime parameter");
        const QSet<QString> locals{"index", "sweepvalue", "vstart", "vend", "kk", "vgas", "vliquid",
            "xgas", "ygas", "zgas", "xliquid", "yliquid", "zliquid", "oldparameter"};
        if (locals.contains(settings.variable.toLower()))
            return refuse("runtime parameter is shadowed by a generated sweep local; rename it");
        const QRegularExpression identifier("^[A-Za-z_][A-Za-z_0-9]*$");
        if(!identifier.match(settings.variable).hasMatch())
            return refuse("runtime parameter name is invalid");
    }
    const double intervals=std::fabs(to-from)/step,rounded=std::round(intervals);
    if(!std::isfinite(intervals)||rounded>1000000||std::fabs(intervals-rounded)>1e-10*std::max(1.0,intervals))
        return refuse("range must have a finite integral number of steps (at most 1000000)");
    QVector<Vec3> directions;
    for(auto push:pushes) {
        const double length=std::hypot(push.x,push.y,push.z);
        if(!(length>0)||!std::isfinite(length))
            return refuse("push direction must be finite and nonzero");
        directions.append({push.x/length,push.y/length,push.z/length});
    }
    QString text="procedure fluid_kick(real dx,real dy,real dz) {\n local savedgx,savedgy,savedgz,savedbase,kk,dn";
    for(int k=1;k<=study.bodyBondLoads.size();++k)
        text+=",savedload"+QString::number(k)+",restoreload"+QString::number(k);
    text+=";\n savedgx:=gx; savedgy:=gy; savedgz:=gz; savedbase:=fluid_bond;\n";
    int k=0;
    for(const auto &load:study.bodyBondLoads)
        text+=" savedload"+QString::number(++k)+":="+load.parameter+";\n";
    QString stopped=" if breakflag != 0 then { gx:=savedgx; gy:=savedgy; gz:=savedgz; fluid_bond:=savedbase;\n";
    k=0;
    for(const auto &load:study.bodyBondLoads)
        stopped+="  "+load.parameter+":=savedload"+QString::number(++k)+";\n";
    stopped+="  recalc; return; };\n";
    // On cancellation restore control values without evolving. Ordinary changes
    // always follow the ten-step paths in both directions.
    text+=" dn:=sqrt(dx^2+dy^2+dz^2); if dn <= 0 then return;\n fluid_ramp_bond(0);\n"+stopped;
    // Pushes name the acceleration direction. Gravity names the opposite
    // settling direction (D-186), so a negative-density-contrast bubble moves
    // toward the labelled push, including the +z vent-dome gate.
    text+=" gx:=-dx/dn; gy:=-dy/dn; gz:=-dz/dn;\n fluid_ramp_bond("+number(pushBond)+");\n"+stopped;
    text+=" fluid_relax("+QString::number(settings.maxIterations)+");\n"+stopped+" fluid_ramp_bond(0);\n"+stopped;
    text+=" gx:=savedgx; gy:=savedgy; gz:=savedgz;\n";
    k=0;
    for(const auto &load:study.bodyBondLoads)
        text+=" restoreload"+QString::number(++k)+":="+load.parameter+";\n";
    text+=" for(kk:=1;kk<=10;kk+=1) {\n  fluid_bond:=(kk==10 ? savedbase : savedbase*kk/10);\n";
    k=0;
    for(const auto &load:study.bodyBondLoads) {
        const auto index=QString::number(++k);
        text+="  "+load.parameter+":=(kk==10 ? savedload"+index+" : restoreload"+index+"+(savedload"+index+"-restoreload"+index+")*kk/10);\n";
    }
    text+="  recalc; g 10;\n"+stopped+"  fluid_obstacle_refine(); g 10;\n"+stopped+"  u;\n };\n fluid_relax("+QString::number(settings.maxIterations)+");\n"+stopped+"};\n";
    QStringList volumeTerms,momentTerms[3];
    for(const auto &member:members) {
        volumeTerms.append("body["+member+"].volume");
        const auto names=study.bodyMomentQuantities.value(member);
        for(int axis=0;axis<3;++axis)
            momentTerms[axis].append(names[axis]+".value");
    }
    text+="procedure fluid_sweep() {\n local index,sweepvalue,vstart,vend,kk,vgas,vliquid,xgas,ygas,zgas,xliquid,yliquid,zliquid,oldparameter;\n";
    text+=" for(index:=0;index<="+number(rounded)+";index+=1) {\n  if breakflag != 0 then return;\n  sweepvalue:=(index=="+number(rounded)+" ? ("+number(to)+") : ("+number(from)+")+("+number(to<from?-step:step)+")*index);\n";
    if(settings.variable=="fill")text+="  vstart:=body["+bodyLabel+"].target; vend:=(1-sweepvalue)*("+number(volume)+");\n";
    else text+="  oldparameter:="+settings.variable+";\n";
    text+="  for(kk:=1;kk<=10;kk+=1) {\n";
    if(settings.variable=="fill")text+="   body["+bodyLabel+"].target:=(kk==10 ? vend : vstart+(vend-vstart)*kk/10);\n";
    else text+="   "+settings.variable+":=(kk==10 ? sweepvalue : oldparameter+(sweepvalue-oldparameter)*kk/10); recalc;\n";
    text+="   g 5; if breakflag != 0 then return;\n   fluid_obstacle_refine(); g 5; if breakflag != 0 then return; u;\n  };\n";
    auto row=[&](const QString &label) {
        const auto names=study.bodyMomentQuantities.value(bodyLabel);
        QString code="  if breakflag != 0 then return;\n  fluid_obstacle_check();\n  vgas:=body["+bodyLabel+"].volume;\n  vliquid:=("+number(volume)+")-("+volumeTerms.join('+')+");\n";
        code+="  if vgas <= 0 or vliquid <= 0 then { printf \"ERROR: sweep centroid requires positive phase volumes\\n\"; abort; };\n";
        const QStringList gas{"xgas","ygas","zgas"},liquid{"xliquid","yliquid","zliquid"};
        const double moment[3]={moments->moment.x,moments->moment.y,moments->moment.z};
        for(int axis=0;axis<3;++axis)code+="  "+gas[axis]+":="+names[axis]+".value/vgas;\n  "+liquid[axis]+":=(("+number(moment[axis])+")-("+momentTerms[axis].join('+')+"))/vliquid;\n";
        code+="  printf \"FLUID_SWEEP,%.10g,%.10g,%s,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%d,%d\\n\",\n   sweepvalue,fluid_bond,\""+label+"\",vgas,xgas,ygas,zgas,xliquid,yliquid,zliquid,total_energy,fluid_obstacle_crossings,fluid_relax_iterations;\n";
        return code;
    };
    text+="  fluid_relax("+QString::number(settings.maxIterations)+");\n"+row("none");
    for(int p=0;p<directions.size();++p) {
        const auto direction=directions[p];
        QString label="push_"+QString::number(p+1);
        for(const auto &axis:QVector<QPair<Vec3,QString>>{{{1,0,0},"+x"},{{-1,0,0},"-x"},{{0,1,0},"+y"},{{0,-1,0},"-y"},{{0,0,1},"+z"},{{0,0,-1},"-z"}})
            if(norm(direction-axis.first)<1e-12)
                label=axis.second;
        text+="  fluid_kick("+number(direction.x)+","+number(direction.y)+","+number(direction.z)+");\n"+row(label);
    }
    return text+" };\n};\n";
}
}
QString sweepProcedureText(const GeneratedStudy &study,const SweepSettings &settings,double volume,
                          const QString &bodyLabel,const QVector<Vec3> &pushes)
{
    QStringList errors;
    const auto sweep=SweepDetail::sweepText(study,settings,volume,bodyLabel,pushes,&errors);
    if(sweep.isEmpty())
        return {};
    bool ok=false;
    const double tol=settings.tolerance.toDouble(&ok);
    if(!ok)
        return {};
    const auto obstacles=obstacleProcedureText(study,0);
    if(!study.obstacles.isEmpty()&&obstacles.isEmpty())
        return {};
    const auto loads=SweepDetail::loadProcedureText(study,tol,settings.maxIterations);
    if(loads.isEmpty())
        return {};
    return obstacles+loads+sweep;
}
}
