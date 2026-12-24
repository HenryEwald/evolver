#include "unit.h"
#include "fluid/fluidshape.h"
#include "fluid/generator.h"
#include "fluid/rigidpins.h"
#include "fluid/results.h"
#include "criticalpoint.h"
#include <QDir>
#include <QFile>
using namespace Fluid;
namespace {
FluidDesign host(const QString &profile,double ar){
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.fluids[1].tension="1";d.mesh.targetLength="0.15";d.study.refinements=1;d.study.iterations=100;Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity item;item.id=int(s.entities.size());item.kind=kind;item.a=a;item.b=b;item.centre=centre;item.radius=radius;s.entities<<item;};
    if(profile=="ellipse"){const double b=M_PI/(2*ar*std::comp_ellint_2(std::sqrt(1-1/(ar*ar))));s.points={{0,0,0},{1,ar*b,0}};entity(EntityKind::Ellipse,1,-1,0,b);}
    else if(profile=="circle"){s.points={{0,0,0}};entity(EntityKind::Circle,-1,-1,0,1);}
    else {const double r=M_PI/(2*(ar-1)+M_PI),half=(ar-1)*r;s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);}
    d.sketches={s};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"},{"gap_constant","1"}};
    Feature shape;shape.id=Authoring::newAuthorId();shape.name="Shape";shape.kind=FeatureKind::FluidShape;shape.fluid=d.fluids[1].id;shape.dims={{"host",wall.id},{"shape","plug"},{"volume","4"}};d.features={wall,shape};
    d.parameters.append({Authoring::newAuthorId(),"th","60",true});d.angles={{shape.fluid,wall.id,"th"}};return d;
}
}
UNIT_SUITE(rigidpins){
    QString why;auto evaluateHost=[&](const FluidDesign &d){return fluidShapeHost(d,d.features[1],&why);};
    const auto ellipse=evaluateHost(host("ellipse",2));const auto slot=evaluateHost(host("slot",3));const auto circle=evaluateHost(host("circle",1));u.check(ellipse&&slot&&circle,"hosts evaluate: "+why);if(!ellipse||!slot||!circle)return;
    for(const auto &patches:QVector<QVector<int>>{{0},{1},{2},{3},{1,3}})u.check(rigidPins(*ellipse,patches)==QStringList{"axis"},"ellipse never gets a flat pin");
    u.check(rigidPins(*slot,{0})==QStringList({"axis","flat"}),"slot drop on one flat gets flat");u.check(rigidPins(*slot,{2})==QStringList({"axis","flat"}),"other flat too");
    u.check(rigidPins(*slot,{0,1})==QStringList{"axis"},"slot drop touching a cap gets none");u.check(rigidPins(*slot,{1})==QStringList{"axis"},"cap alone gets none");
    u.check(rigidPins(*circle,{0})==QStringList({"axis","turn"}),"circle gets turn");
    u.check(hasFlatDirection(*slot)&&!hasFlatDirection(*ellipse)&&!hasFlatDirection(*circle),"flat direction availability");
    u.near(std::fabs(flatDirection(*slot,0).x),1,1e-12,"slot flat runs along x");
    // A closed cylinder slug has first moment V*w along the axis.
    auto plug=host("circle",1);plug.features[1].dims["volume"]="2";plug.features[1].dims["anchor_w"]="0.5";Evaluator e(plug);const auto mesh=fluidShapeMesh(plug,plug.features[1],e,0.1);u.check(mesh.errors.isEmpty(),"plug moment mesh");
    if(mesh.errors.isEmpty()){u.near(shapeMoment(mesh,*circle,circle->a),mesh.seedVolume*0.5,1e-2,"axial moment is volume times axial centre");u.near(shapeMoment(mesh,*circle,circle->eu),0,1e-9,"circle plug has no lateral moment");}
    auto drop=host("slot",3);const double sr=M_PI/(4+M_PI);drop.features[1].dims["shape"]="drop";drop.features[1].dims["volume"]="0.1";drop.features[1].dims["anchor_s"]=QString::number(2*sr/(2*M_PI),'g',17);drop.mesh.targetLength="0.06";
    auto end=host("ellipse",2);end.features[1].dims["shape"]="drop";end.features[1].dims["volume"]="0.05";end.mesh.targetLength="0.05";
    const QVector<QPair<QString,FluidDesign>> cases{{"plug-ellipse15",host("ellipse",1.5)},{"drop-slot3",drop},{"drop-ellipse2",end}};
    const auto output=qEnvironmentVariable("EVOLVER_RIGIDPINS_DIR");
    for(const auto &item:cases){const auto g=generate(item.second);u.check(g.errors.isEmpty(),item.first+" generates: "+g.errors.join(';'));if(!g.errors.isEmpty())continue;
        u.near(g.gapConstant,1,0,item.first+" records gap constant");bool fixedAxis=false;for(const auto &q:g.model.quantities)fixedAxis|=q.name.endsWith("_axis")&&q.role=="fixed";u.check(fixedAxis,item.first+" has fixed axis pin");
        const auto text=emitDatafile(g);u.check(text.contains("target pin_Water_axis.value"),item.first+" resets the axis pin");
        if(!output.isEmpty()){QDir().mkpath(output);QFile file(output+"/"+item.first+".fe");u.check(file.open(QIODevice::WriteOnly)&&file.write(text)==text.size(),"fixture written");QFile pins(output+"/"+item.first+".pins");pins.open(QIODevice::WriteOnly);pins.write(g.pinQuantities.value("1").join(' ').toUtf8());}}
    const auto slotDrop=generate(drop);u.check(slotDrop.pinQuantities.value("1").size()==1&&slotDrop.pinQuantities.value("1").value(0).endsWith("_flat"),"slot lists only the flat candidate");
    const auto ellipseDrop=generate(end);u.check(ellipseDrop.pinQuantities.value("1").isEmpty(),"ellipse lists no candidate");
    auto circleDrop=host("circle",1);circleDrop.features[1].dims["shape"]="drop";circleDrop.features[1].dims["volume"]="0.05";circleDrop.mesh.targetLength="0.04";const auto turn=generate(circleDrop);u.check(turn.pinQuantities.value("1").size()==1&&turn.pinQuantities.value("1").value(0).endsWith("_turn"),"circle lists the turn candidate: "+turn.errors.join(';'));
    const auto command=stabilityCommand({"pin_a"},1);const auto lines=command.split('\n');
    u.check(lines.size()>2&&lines.value(lines.size()-2)=="convert_to_quantities"&&command.startsWith(Critical::definitions()),"gap probe defines the saved-surface attributes, then converts, as their own lines");
    const auto &work=lines.last();
    u.check(work.startsWith("{ local fluid_vertices; local fluid_scale; fluid_vertices := vertex_count; fluid_scale := scale; ")&&work.indexOf("gui_cp_v.gui_cp_c[1] := gui_cp_v.x")<work.indexOf("gap_constant := 0; set gap_quant info_only; 'g' 5;")&&work.contains("pin_a.target := pin_a.value; fix pin_a;")&&work.contains("ritz(-1e-3,6)")&&work.contains("unfix pin_a;"),"gap wrapper saves the surface before the gap-off relax, then probes with pins: "+work.left(200));
    u.check(work.contains("set gap_quant energy; gap_constant := 1; if vertex_count == fluid_vertices then { ")&&work.contains("gui_cp_v.x := gui_cp_v.gui_cp_c[1]")&&work.contains("scale := fluid_scale; printf \"fluid_restored 1\\n\" } else { 'g' 5; printf \"fluid_restored 0\\n\" }; }")&&work.count("'g' 5;")==2,"gap back on, then the saved surface is put back, or relaxed back as before if the mesh changed (D-243)");
    u.check(stabilityCommand({"pin_a"},0)==stabilityCommand(QStringList{"pin_a"}),"zero gap needs no wrapper");
    const auto parsed=parseStability("Eigencounts: 1 <, 0 ==, 9 >\nfluid_ritz 1 -0.25\nfluid_ritz 2 5e-7\nfluid_ritz 3 2\n");u.check(parsed.valid&&parsed.neutral==1,"neutral values counted");u.near(parsed.lambdaMin,-0.25,0,"smallest value is lambda min");
    u.check(parsed.nearZero==0&&!stabilitySummary(parsed).contains("near-zero")&&stabilitySummary(parsed).contains("1 neutral (|lambda| <= 1e-06, model units)"),"summary names the absolute neutral threshold (FIX-059): "+stabilitySummary(parsed));
    // FIX-059: the plate bridge pair 5.36e-6, about 1e-3 of the next value, stays positive and is
    // not counted as neutral; the summary flags the separated bottom cluster instead.
    const auto plates=parseStability("Eigencounts: 0 <, 0 ==, 99 >\nfluid_ritz 1 5.35767e-06\nfluid_ritz 2 5.35767e-06\nfluid_ritz 3 0.0061\nfluid_ritz 4 0.0062\nfluid_ritz 5 0.03\nfluid_ritz 6 0.04\n");
    u.check(plates.valid&&plates.neutral==0&&plates.negative==0&&plates.nearZero==2,"plate sliding pair is a near-zero cluster, not neutral (FIX-059)");
    u.near(plates.nearZeroGap,5.35767e-06/0.0061,1e-15,"near-zero gap is the cluster top over the next value");
    u.check(stabilitySummary(plates).startsWith("Stable: no negative eigenvalues; 0 neutral")&&stabilitySummary(plates).contains("2 near-zero above the threshold"),"summary qualifies, classification unchanged: "+stabilitySummary(plates));
    const auto spread=parseStability("Eigencounts: 0 <, 0 ==, 99 >\nfluid_ritz 1 0.001\nfluid_ritz 2 0.002\nfluid_ritz 3 0.004\nfluid_ritz 4 0.008\nfluid_ritz 5 0.02\n");
    u.check(spread.nearZero==0&&std::isnan(spread.nearZeroGap),"an evenly spread spectrum has no near-zero cluster");
    const auto mixed=parseStability("Eigencounts: 1 <, 0 ==, 99 >\nfluid_ritz 1 -0.5\nfluid_ritz 2 1e-9\nfluid_ritz 3 2e-5\nfluid_ritz 4 0.01\nfluid_ritz 5 0.02\n");
    u.check(mixed.negative==1&&mixed.neutral==1&&mixed.nearZero==1,"negative and neutral values stay out of the near-zero cluster");
}