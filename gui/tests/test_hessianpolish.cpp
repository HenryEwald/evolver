// Plan 2026-12-05 step 3 (R2, R5, R8): the opt-in Hessian polish. Generation,
// eligibility, design serialization and the rejected-Newton solve outcome.
// Engine behaviour (05 quadratic reference, 12 rejection, 17 exclusion) is
// the CLI gate in planning/fluid/validation/2026-12-05-step-3.
#include "unit.h"
#include "actions.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include "fluid/templates.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>

namespace {
Fluid::FluidDesign templ(Unit &u,const QString &name)
{
    QString why;auto d=Fluid::loadTemplate(":/fluid/templates/"+name,&why);
    u.check(d.has_value(),name+" loads "+why);
    return d.value_or(Fluid::FluidDesign{});
}
QString text(const Fluid::GeneratedStudy &s){return QString::fromUtf8(Fluid::emitDatafile(s));}
// Author ids and the provenance line (design hash) differ between two
// generations; compare without them.
QString bare(QString t){t=t.mid(t.indexOf('\n'));return t.remove(QRegularExpression(" *// @author [^\\n]*"));}
bool polishWarning(const Fluid::GeneratedStudy &s,const QString &why)
{
    return std::any_of(s.warnings.cbegin(),s.warnings.cend(),[&](const QString &w){return w.startsWith("Hessian polish skipped")&&w.contains(why);});
}
}

UNIT_SUITE(fluidPolishDesign)
{
    using namespace Fluid;
    auto d=templ(u,"05-plate-bridge.fe");
    const auto plain=d.toJson();
    u.check(!plain["study"].toObject().contains("hessian_polish"),"flag absent from the default design JSON");
    QString why;
    auto back=FluidDesign::fromJson(plain,&why);
    u.check(back&&!back->study.hessianPolish,"absent flag reads as off");
    d.study.hessianPolish=true;
    const auto set=d.toJson();
    u.check(set["study"].toObject().value("hessian_polish")==QJsonValue(true),"flag written when set");
    back=FluidDesign::fromJson(set,&why);
    u.check(back&&back->study.hessianPolish,"set flag round trips");
    u.check(back&&back->toJson()==set,"set design JSON is stable");
    auto bad=set;auto study=bad["study"].toObject();study["hessian_polish"]="yes";bad["study"]=study;
    u.check(!FluidDesign::fromJson(bad,&why)&&why.contains("hessian_polish must be a boolean"),"non-boolean flag refused: "+why);
    d.study.hessianPolish=false;
    u.check(bare(text(generate(d)))==bare(text(generate(templ(u,"05-plate-bridge.fe")))),"flag off generates the same program text");
}

UNIT_SUITE(fluidPolishEmission)
{
    using namespace Fluid;
    auto d=templ(u,"05-plate-bridge.fe");
    const auto off=text(generate(d));
    u.check(!off.contains("fluid_hessian")&&!off.contains("gui_polish"),"no polish without the flag");
    d.mesh.order="quadratic";d.study.refinements=0;d.study.convergenceIterations=1;d.study.hessianPolish=true;
    const auto study=generate(d);
    u.check(study.errors.isEmpty(),"quadratic polish generates: "+study.errors.join("; "));
    u.check(std::none_of(study.warnings.cbegin(),study.warnings.cend(),[](const QString &w){return w.contains("Hessian polish");}),"eligible: no skip warning");
    const auto t=text(study);
    u.check(t.contains("\neverything_quantities\n"),"quadratic header emits named quantities");
    u.check(t.contains("gui_polish_state := -1")&&t.contains("gui_polish_active := 0")&&t.contains("gui_polish_guard := 0"),"polish globals declared at load");
    const int proc=t.indexOf("procedure fluid_hessian_polish ( )");
    u.check(proc>0,"polish procedure emitted");
    const auto body=t.mid(proc,t.indexOf("\n}",proc)-proc);
    const int save=body.indexOf("gui_polish_guard := 0 + check_increase"),on=body.indexOf("check_increase on"),
              seek1=body.indexOf("hessian_seek 1"),seek2=body.indexOf("hessian_seek 1",seek1+1),
              newton=body.indexOf("hessian;"),restore=body.lastIndexOf("fluid_hessian_restore");
    u.check(save>0&&on>save&&seek1>on&&seek2>seek1&&newton>seek2&&restore>newton,"saves the guard, guards on, two seeks, then Newton, then restores");
    u.check(body.count("hessian_seek")==2&&body.count(QRegularExpression("\\bhessian;"))==2,"two line-searched steps and at most two Newton steps");
    u.check(body.count("last_error == 1596")==2,"each Newton step checks the engine's rejection warning");
    u.check(body.contains("gui_polish_state := abs(total_energy) < 1e300 ? (gui_polish_rejected > 0 ? 2 : 1) : 4"),"end state recorded");
    const int rproc=t.indexOf("procedure fluid_hessian_restore ( )");
    const auto rbody=t.mid(rproc,t.indexOf("\n}",rproc)-rproc);
    u.check(rbody.contains("if gui_polish_active == 1 then")&&rbody.contains("if gui_polish_guard == 1 then {")&&rbody.contains("check_increase on;")&&rbody.contains("} else {")&&rbody.contains("check_increase off;"),"restore puts back the saved guard only after an unfinished polish");
    const int solve=t.indexOf("fluid_solve := {");
    u.check(proc>0&&rproc>0&&t.indexOf("gui_polish_state := -1")<solve&&proc<solve&&rproc<proc,"declarations and procedures precede fluid_solve");
    const auto solveBody=t.mid(solve);
    const int first=solveBody.indexOf("fluid_hessian_restore"),loop=solveBody.indexOf("gui_converge_iterations :="),call=solveBody.indexOf("fluid_hessian_polish();"),
              reason=solveBody.indexOf("gui_converge_reason := gui_polish_state == 2 ? 5 : (gui_polish_state == 4 ? 4 : gui_converge_reason)"),
              energy=solveBody.indexOf("gui_converge_energy := total_energy");
    u.check(solve>0&&first>0&&first<solveBody.indexOf("gui_converge_scale0"),"fluid_solve first restores an interrupted polish's guard");
    u.check(loop>0&&call>loop&&reason>call&&energy>reason,"polish after the recorded loop; reason 5 and handover energy after it");
    // Lagrange order is eligible too.
    d.mesh.order="lagrange";
    const auto lagrange=generate(d);
    u.check(lagrange.errors.isEmpty()&&text(lagrange).contains("procedure fluid_hessian_polish ( )")&&text(lagrange).contains("\neverything_quantities\n"),"lagrange order polishes");
    // A design parameter cannot shadow the polish record.
    auto clash=d;DesignParameter p;p.id=Authoring::newAuthorId();p.name="gui_polish_state";p.expression="1";clash.parameters.append(p);
    const auto clashed=generate(clash);
    u.check(std::any_of(clashed.errors.cbegin(),clashed.errors.cend(),[](const QString &e){return e.contains("collides with symbol: gui_polish_state");}),"symbol collision refused: "+clashed.errors.join("; ")+" | "+clashed.warnings.join(" | "));
}

UNIT_SUITE(fluidPolishEligibility)
{
    using namespace Fluid;
    auto run=[&](const QString &name,const QString &order){auto d=templ(u,name);d.mesh.order=order;d.study.hessianPolish=true;return generate(d);};
    // Gap energy (09, 16, 17): excluded, the solve unchanged.
    for(const QString name:{"16-flattened-tube.fe","17-elliptic-tube.fe"}) {
        const auto s=run(name,"linear");
        u.check(s.errors.isEmpty(),name+" still generates: "+s.errors.join("; "));
        u.check(polishWarning(s,"gap-energy"),name+" skips the polish for gap energy");
        u.check(!text(s).contains("fluid_hessian"),name+" emits no polish");
        auto off=templ(u,name);
        u.check(bare(text(s))==bare(text(generate(off))),name+" generates the same program as without the flag");
    }
    {
        const auto s=run("15-zero-vane-tank.fe","linear");
        // Its own relax schedule has a fluid_polish(maxit) procedure; the
        // Hessian polish uses other names.
        u.check(polishWarning(s,"Zero (vane)")&&!text(s).contains("fluid_hessian")&&!text(s).contains("gui_polish"),"zero-vane template skips the polish: "+s.warnings.join(" | ")+s.errors.join("; "));
    }
    {
        const auto s=run("14-catenoid-film.fe","linear");
        u.check(polishWarning(s,"film")&&!text(s).contains("fluid_hessian"),"film template skips the polish: "+s.warnings.join(" | ")+s.errors.join("; "));
    }
    // Triple junctions: linear only.
    for(const QString name:{"12-double-bubble.fe","10-two-layer.fe"}) {
        const auto q=run(name,"quadratic");
        u.check(q.errors.isEmpty()&&polishWarning(q,"triple junction at quadratic order"),name+" quadratic skips the polish: "+q.warnings.join(" | "));
        u.check(!text(q).contains("fluid_hessian"),name+" quadratic emits no polish");
        const auto l=run(name,"linear");
        u.check(l.errors.isEmpty()&&!polishWarning(l,"")&&text(l).contains("procedure fluid_hessian_polish ( )"),name+" linear keeps the polish: "+l.warnings.join(" | ")+l.errors.join("; "));
        u.check(text(l).count("  fluid_hessian_polish();")==1,name+" merged multi-body solve calls the polish once");
    }
    // A shared interface without a triple junction stays eligible.
    const auto bubble=run("11-bubble-in-drop.fe","quadratic");
    u.check(bubble.errors.isEmpty()&&!polishWarning(bubble,"")&&text(bubble).contains("procedure fluid_hessian_polish ( )"),"bubble in drop quadratic polishes");
    // 09 (tank ring) has no gap energy in the shipped template: eligible.
    for(const QString name:{"09-tank-ring.fe","01-sessile-drop.fe","02-pendant-drop.fe","07-sphere-bridge.fe","13-spline-tank.fe"}) {
        const auto s=run(name,"quadratic");
        u.check(s.errors.isEmpty()&&text(s).contains("procedure fluid_hessian_polish ( )"),name+" quadratic polishes: "+s.errors.join("; "));
    }
}

UNIT_SUITE(fluidPolishOutcome)
{
    using namespace Fluid;
    PhysicalResults::Solve v;v.recorded=true;v.reason=1;v.iterations=1;v.limit=1;v.tolerance=1e-7;v.change=3e-3;v.start=5.73;v.scale0=0.1;v.scale=0.1;v.energy=5.7272;v.current=5.7272;
    v.polishState=2;v.reason=5;v.polishNewton=0;v.polishRejected=1;v.polishStart=5.73;v.polishSeek=5.7272;v.polishEnergy=5.7272;
    auto o=solveOutcome(v);
    u.check(o.kind=="rejected","reason 5 is a rejected Newton step");
    u.check(o.text.contains("would have raised the energy")&&o.text.contains("0 accepted Newton steps")&&o.text.contains("Final loop: iteration limit"),"text names the rejection and the loop's own end: "+o.text);
    u.check(o.warnings.value(0).contains("rejected")&&o.warnings.join(" ").contains("limit"),"rejection and loop warnings");
    auto ok=v;ok.reason=1;ok.change=5e-8;ok.iterations=40;ok.start=5.7272001;ok.limit=2000;ok.polishState=1;ok.polishNewton=2;ok.polishRejected=0;
    o=solveOutcome(ok);
    u.check(o.kind=="tolerance"&&o.text.contains("2 accepted Newton steps"),"accepted polish keeps the loop kind and adds the Newton steps: "+o.text);
    auto cut=ok;cut.polishState=0;cut.guardPending=true;
    o=solveOutcome(cut);
    u.check(o.kind=="incomplete"&&o.warnings.join(" ").contains("check_increase"),"interrupted polish: incomplete, guard restore pending");
    auto nan=ok;nan.reason=4;nan.polishState=4;
    u.check(solveOutcome(nan).kind=="nonfinite"&&solveOutcome(nan).text.contains("during the Hessian polish"),"nonfinite during the polish");
    auto stopped=ok;stopped.reason=3;stopped.guardPending=true;
    u.check(solveOutcome(stopped).kind=="stopped"&&solveOutcome(stopped).warnings.join(" ").contains("check_increase"),"guard pending warned on any outcome");
    auto older=ok;older.polishState=-2;older.reason=1;
    u.check(!solveOutcome(older).text.contains("Newton"),"no polish record, no polish text");
    // Published gui_polish_* parameters reach Results and the rows.
    GeneratedStudy s;s.scales={0.07,0.002,0,false};
    QJsonArray params;auto put=[&](QString n,double x){params.append(QJsonObject{{"name",n},{"value",QString::number(x,'g',17)}});};
    put("gui_converge_reason",5);put("gui_converge_iterations",1);put("gui_converge_limit",1);put("gui_converge_tolerance",1e-7);put("gui_converge_change",2e-3);
    put("gui_converge_start",5.8);put("gui_converge_scale0",0.1);put("gui_converge_scale",0.1);put("gui_converge_energy",5.72);put("gui_converge_window",0);
    put("gui_polish_state",2);put("gui_polish_newton",0);put("gui_polish_rejected",1);put("gui_polish_start",5.73);put("gui_polish_seek",5.72);put("gui_polish_energy",5.72);put("gui_polish_active",0);put("gui_polish_guard",0);
    const auto r=toPhysical(s,QJsonObject{{"parameters",params},{"total_energy","5.72"}},{});
    u.check(r.solve.reason==5&&r.solve.polishState==2&&r.solve.polishRejected==1&&!r.solve.guardPending,"published polish record parsed");
    const auto rows=resultRows(r,{});
    auto row=[&](const QString &q){for(const auto &x:rows)if(x.quantity==q)return x.value;return QString();};
    u.check(row("Solve outcome").startsWith("Newton step rejected"),"Solve outcome row: "+row("Solve outcome"));
    u.check(row("Hessian polish").contains("rejected")&&row("Hessian polish Newton steps rejected")=="1","polish rows");
    u.check(std::any_of(r.warnings.cbegin(),r.warnings.cend(),[](const QString &w){return w.contains("guarded Newton step was rejected");}),"rejection warning merged");
}
// Plan 2026-12-05 step 3: Restore check_increase reads the published
// gui_polish_active without a report, and runs the generated procedure.
UNIT_SUITE(fluidPolishGuardRestore)
{
    using namespace Fluid;
    auto state=[](const QString &active){QJsonArray p;p.append(QJsonObject{{"name","gui_converge_reason"},{"value","2"}});
        if(!active.isNull())p.append(QJsonObject{{"name","gui_polish_active"},{"value",active}});return QJsonObject{{"parameters",p}};};
    u.check(polishGuardPending(state("1")),"active 1 is pending");
    u.check(!polishGuardPending(state("0")),"active 0 is not pending");
    u.check(!polishGuardPending(state(QString())),"no polish variables, not pending");
    u.check(!polishGuardPending(state("nan"))&&!polishGuardPending(QJsonObject{}),"malformed or empty state is not pending");
    const auto *spec=Actions::find("fluid.hessian_restore");
    u.check(spec&&spec->commandTemplate=="fluid_hessian_restore()"&&spec->capability=="model_loaded"&&spec->coverageRow=="fluid.study_solve","restore action registered");
    // The procedure it names is emitted with the polish.
    auto d=templ(u,"05-plate-bridge.fe");d.mesh.order="quadratic";d.study.refinements=0;d.study.hessianPolish=true;
    u.check(text(generate(d)).contains("procedure fluid_hessian_restore ( )"),"generated restore procedure");
    PhysicalResults::Solve v;v.recorded=true;v.reason=3;v.polishState=0;v.guardPending=true;
    u.check(solveOutcome(v).warnings.contains(QString(polishGuardWarning)),"Results names Restore check_increase");
}
// Plan 2026-12-05 step 3: a Lagrange fluid_solve converts to quadratic for its
// mesh operations and back before the final relaxation.
UNIT_SUITE(fluidLagrangeMeshPolicy)
{
    using namespace Fluid;
    auto solveBody=[](const QString &t){const int at=t.indexOf("fluid_solve := {");return at<0?QString():t.mid(at,t.indexOf("\n}",at)-at);};
    auto lines=[](const QString &body){QStringList out;for(auto l:body.split('\n'))out.append(l.remove(QRegularExpression(" *// @author.*$")).trimmed());return out;};
    for(const int refinements:{0,1}) for(const bool polish:{false,true}) {
        auto d=templ(u,"05-plate-bridge.fe");d.mesh.order="lagrange";d.study.refinements=refinements;d.study.convergenceIterations=1;d.study.hessianPolish=polish;
        const auto study=generate(d);const QString tag=QString("refinements %1, polish %2").arg(refinements).arg(polish);
        u.check(study.errors.isEmpty(),tag+": generates "+study.errors.join("; "));
        const auto l=lines(solveBody(text(study)));
        const int quadratic=l.indexOf("quadratic;"),lagrange=l.indexOf("lagrange 2;"),go40=l.indexOf("go 40;");
        int firstMesh=-1,lastMesh=-1;
        for(int i=0;i<l.size();++i)if(QRegularExpression("^(refine|'u'|'V'|'r'|weed|areaweed)").match(l[i]).hasMatch()){if(firstMesh<0)firstMesh=i;lastMesh=i;}
        u.check(quadratic>0&&l.count("quadratic;")==1&&l.count("lagrange 2;")==1,tag+": one conversion each way");
        u.check(firstMesh>0&&quadratic<firstMesh&&lastMesh<lagrange&&lagrange<go40,tag+": quadratic before the first mesh operation, lagrange 2 after the last and before go 40");
        const int restore=l.indexOf("fluid_hessian_restore();"),call=l.indexOf("fluid_hessian_polish();");
        if(polish)u.check(restore>=0&&restore<quadratic&&call>go40,tag+": polish restore first and polish after the loop, at Lagrange order");
        else u.check(restore<0&&call<0,tag+": no polish");
        u.check(text(study).contains("\neverything_quantities\n")&&text(study).contains("\nlagrange_order 2\n"),tag+": Lagrange header unchanged");
    }
    // Linear and quadratic solves are unchanged by the policy.
    for(const QString order:{"linear","quadratic"}) {
        auto d=templ(u,"05-plate-bridge.fe");d.mesh.order=order;d.study.refinements=1;
        const auto l=lines(solveBody(text(generate(d))));
        u.check(!l.contains("quadratic;")&&!l.contains("lagrange 2;"),order+": no conversion");
    }
}
