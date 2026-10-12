#include "sweepinternal.h"
#include <cmath>
namespace Fluid {
namespace SweepDetail {
QString loadProcedureText(const GeneratedStudy &study,double tolerance,int maxIterations)
{
    if(study.bodyBondLoads.isEmpty()||!(tolerance>0)||!std::isfinite(tolerance)||maxIterations<=0)
        return {};
    // Imported assignments bind these names as Program globals. Initialize
    // them from the already declared header parameters before any procedure
    // reads them; obstacle models must retain their unloaded starting state.
    QString text;
    QSet<QString> controls = study.runtimeParameters;
    controls.unite({"gx", "gy", "gz"});
    QSet<QString> loads;
    for (const auto &load : study.bodyBondLoads) {
        controls.insert(load.parameter);
        loads.insert(load.parameter);
    }
    for (const auto &parameter : study.model.parameters) {
        if (!controls.contains(parameter.name))
            continue;
        const QString initial = !study.obstacles.isEmpty() && loads.contains(parameter.name)
            ? QString("0") : parameter.value;
        text += parameter.name + ":=" + initial + ";\n";
    }
    text+="fluid_bond := "+number(study.obstacles.isEmpty()?study.requestedBaseBond:0)+";\nfluid_relax_iterations := 0;\n";
    if(study.obstacles.isEmpty())
        text+="fluid_obstacle_crossings:=0; fluid_obstacle_deepest:=0;\nprocedure fluid_obstacle_refine() { };\nprocedure fluid_obstacle_check() { fluid_obstacle_crossings:=0; fluid_obstacle_deepest:=0; };\n";
    text+="procedure fluid_relax(integer maxit) {\n local it,olde,batch;\n it:=0; olde:=total_energy; fluid_relax_iterations:=0;\n";
    text+=" while it < maxit and breakflag == 0 do {\n  batch:=minimum(10,maxit-it); { g 1; } batch; it+=batch; fluid_relax_iterations:=it;\n  if breakflag != 0 then return;\n  if it imod 20 == 0 then { fluid_obstacle_refine(); u; };\n";
    text+="  if abs(total_energy-olde) < "+number(tolerance)+"*(1+abs(total_energy)) then break;\n  olde:=total_energy;\n };\n if breakflag != 0 then return;\n fluid_obstacle_refine(); g 10; fluid_relax_iterations+=10;\n};\n";
    QStringList locals{"kk","bstart"};
    for(int k=0;k<study.bodyBondLoads.size();++k)
        locals.append("loadstart"+QString::number(k+1)+",loadtarget"+QString::number(k+1));
    text+="procedure fluid_ramp_bond(real bnew) {\n local "+locals.join(',')+";\n bstart:=fluid_bond;\n";
    int k=0;
    QStringList unchanged;
    for(const auto &load:study.bodyBondLoads) {
        const auto index=QString::number(++k);
        text+=" loadstart"+index+":="+load.parameter+";\n";
        text+=" loadtarget"+index+":=(bnew==("+number(study.requestedBaseBond)+") ? ("+number(load.requested)+") : ("+number(load.ratio)+")*bnew);\n";
        unchanged.append(load.parameter+"==loadtarget"+index);
    }
    text+=" if "+wrapExpression(unchanged.join(" and "))+" then { fluid_bond:=bnew; return; };\n for(kk:=1;kk<=10;kk+=1) {\n  if breakflag != 0 then return;\n  fluid_bond:=(kk==10 ? bnew : bstart+(bnew-bstart)*kk/10);\n";
    k=0;
    for(const auto &load:study.bodyBondLoads) {
        const auto index=QString::number(++k);
        text+="  "+load.parameter+":=(kk==10 ? loadtarget"+index+" : loadstart"+index+"+(loadtarget"+index+"-loadstart"+index+")*kk/10);\n";
    }
    text+="  recalc; g 10; if breakflag != 0 then return;\n  fluid_obstacle_refine(); g 10; if breakflag != 0 then return; u;\n };\n};\n";
    text+="procedure fluid_set_bond(real bnew) {\n fluid_ramp_bond(bnew); if breakflag != 0 then return; fluid_relax("+QString::number(maxIterations)+");\n};\n";
    return text;
}
}
}
