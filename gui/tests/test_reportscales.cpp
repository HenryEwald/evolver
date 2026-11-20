#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/evaluator.h"
#include "fluid/reportscales.h"
#include "fluid/results.h"
#include "fluid/units.h"
using namespace Fluid;
namespace {
Sketch stadiumSketch(){
    Sketch s;s.id=Authoring::newAuthorId();s.name="Tube";
    s.points={{0,-0.5,0},{1,0.5,0},{2,0.5,0.5},{3,-0.5,0.5},{4,-0.5,-0.5},{5,0.5,-0.5}};
    s.entities={{0,EntityKind::Line,2,3},{1,EntityKind::Arc,3,4,0,0.5},{2,EntityKind::Line,4,5},{3,EntityKind::Arc,5,2,1,0.5}};
    return s;
}
Sketch ellipseSketch(){
    Sketch s;s.id=Authoring::newAuthorId();s.name="Tube";s.points={{0,0,0},{1,2,0}};s.entities={{0,EntityKind::Ellipse,1,-1,0,1}};return s;
}
}
UNIT_SUITE(reportscales){
    auto d=siDesignFixture();Evaluator evaluator(d);QString why;
    for(const auto &entry:QVector<QPair<QString,double>>{{"ellipticE(0.5)",1.3506438810476755},{"ellipticK(0.5)",1.8540746773013719},{"ellipticE(0)",M_PI/2},{"ellipticK(0)",M_PI/2},
        {"ellipticE(-0.5)",1.7517712756948178},{"ellipticK(-0.5)",1.4157372084259561}})
        u.near(evaluator.value(entry.first,&why).value_or(NAN),entry.second,std::fabs(entry.second)*1e-14,entry.first+" through advisory evaluator");
    u.near(evaluator.value("ELLIPTICE(1)",&why).value_or(NAN),1,0,"E endpoint and case convention");
    u.check(!evaluator.value("ellipticK(1)",&why)&&!evaluator.value("ellipticE(1.01)",&why),"singular/out-of-domain integrals refused");
    d.sketches={stadiumSketch()};QStringList errors;const auto original=d.serialize();
    auto measures=sketchMeasures(d,&errors);u.check(errors.isEmpty()&&measures.size()==2,"stadium measures available");
    u.near(measures.value("area_tube",NAN),1+M_PI/4,(1+M_PI/4)*1e-9,"stadium area in design units");
    u.near(measures.value("perimeter_tube",NAN),2+M_PI,(2+M_PI)*1e-9,"stadium perimeter");
    auto report=withMeasureParameters(d,measures);u.near(Evaluator(report).value("sqrt(area_tube/pi)",&why).value_or(NAN),std::sqrt((1+M_PI/4)/M_PI),1e-14,"report-only scale expression");
    u.check(d.serialize()==original,"measure extraction and parameter copy leave original bytes unchanged");
    u.check(!Evaluator(d).value("area_tube",&why)&&why.contains("undefined name area_tube"),"measures stay undefined in ordinary evaluator");
    auto dimension=d;dimension.sketches[0].constraints={{0,ConstraintKind::Radius,{1},"area_tube"}};
    u.check(!Evaluator(dimension).value(dimension.sketches[0].constraints[0].expression,&why)&&why.contains("undefined name area_tube"),"sketch dimension cannot depend on report measure");
    u.check(sketchMeasures(dimension,&errors).isEmpty()&&!errors.isEmpty(),"unresolved sketch dimension refused by measure extraction");
    d.sketches={ellipseSketch()};measures=sketchMeasures(d,&errors);
    u.check(errors.isEmpty(),"ellipse measures available");u.near(measures.value("area_tube",NAN),2*M_PI,2*M_PI*1e-9,"ellipse area");
    u.near(measures.value("perimeter_tube",NAN),9.688448220547675,9.688448220547675e-9,"ellipse perimeter");
    auto holes=d;holes.sketches[0].entities.append({1,EntityKind::Circle,-1,-1,0,0.2});measures=sketchMeasures(holes,&errors);
    u.check(errors.isEmpty(),"ellipse with circular hole measures");u.near(measures.value("area_tube",NAN),2*M_PI-0.04*M_PI,1e-9,"hole subtracted from area");
    u.near(measures.value("perimeter_tube",NAN),9.688448220547675,1e-9,"hole boundary excluded from outer perimeter");
    auto mixed=d;mixed.sketches[0].points.append({2,4,0});mixed.sketches[0].points.append({3,5,0});mixed.sketches[0].entities.append({1,EntityKind::Line,2,3});
    measures=sketchMeasures(mixed,&errors);u.check(errors.isEmpty()&&measures.size()==2,"separate open guide does not hide closed ellipse");
    u.near(measures.value("area_tube",NAN),2*M_PI,1e-9,"open guide adds no material area");
    auto multiple=d;multiple.sketches[0].points.append({2,5,0});multiple.sketches[0].entities.append({1,EntityKind::Circle,-1,-1,2,0.5});
    measures=sketchMeasures(multiple,&errors);u.check(errors.isEmpty(),"multiple closed profiles measured");
    u.near(measures.value("area_tube",NAN),2.25*M_PI,1e-9,"closed profile areas summed");u.near(measures.value("perimeter_tube",NAN),9.688448220547675+M_PI,1e-9,"outer perimeters summed");
    auto named=d;named.sketches[0].name="2 Tube!!";measures=sketchMeasures(named,&errors);
    u.check(errors.isEmpty()&&measures.contains("area_s_2_tube_")&&measures.contains("perimeter_s_2_tube_"),"identifier normalization and leading digit prefix");
    auto collision=d;collision.sketches[0].name="Tube A";auto other=collision.sketches[0];other.id=Authoring::newAuthorId();other.name="Tube-A";collision.sketches.append(other);
    u.check(sketchMeasures(collision,&errors).isEmpty()&&errors.join(';').contains("duplicate sketch measure name"),"normalized name collision refused");
    auto parameter=d;parameter.parameters.append({Authoring::newAuthorId(),"area_tube","9",false});
    u.check(!Evaluator(withMeasureParameters(parameter,sketchMeasures(d,&errors))).value("area_tube",&why)&&why.contains("duplicate parameter"),"report injection does not overwrite design parameter");
    auto scaled=siDesignFixture();scaled.sketches={stadiumSketch()};
    u.check(!scaled.toJson().contains("report_scales"),"default report scales omitted from JSON");
    u.check(!reportScaleLength(scaled,&why)&&why.contains("no report scale"),"unset report scale refused");
    scaled.reportScales={"sqrt(area_tube/pi)","R_eq"};
    auto loaded=FluidDesign::fromJson(scaled.toJson(),&why);
    u.check(loaded&&loaded->reportScales.length==scaled.reportScales.length&&loaded->reportScales.label=="R_eq","report scales JSON round trip");
    auto malformed=scaled.toJson();malformed["report_scales"]=QJsonObject{{"label","x"}};
    u.check(!FluidDesign::fromJson(malformed,&why)&&why.contains("report_scales"),"report scales without length refused");
    u.near(reportScaleLength(scaled,&why).value_or(NAN),toSI(Quantity::Length,effectiveUnits(scaled.units).length,std::sqrt((1+M_PI/4)/M_PI)),1e-12,"slot L_ref is sqrt(A/pi)");
    scaled.reportScales.length="-1";u.check(!reportScaleLength(scaled,&why)&&why.contains("positive"),"negative report scale refused");
}
UNIT_SUITE(reportresults){
    PhysicalResults r;r.sigma0=0.5;r.energy=6;r.reportLength=2;r.reportLabel="R_eq";
    PhysicalResults::Body body;body.name="Water";body.volume=16;body.freeArea=12;r.bodies={body};
    PhysicalResults::Wall wall;wall.name="Tube";wall.wettedArea=8;r.walls={wall};
    Units units;units.system="SI";units.length="m";
    QMap<QString,QString> rows;for(const auto &row:resultRows(r,units))rows[row.quantity]=row.value;
    u.near(rows.value("Water V*").toDouble(),2,1e-14,"V star");u.near(rows.value("Water Free area A*").toDouble(),3,1e-14,"free area star");
    u.near(rows.value("E*").toDouble(),3,1e-14,"E star uses sigma0");u.near(rows.value("Tube Wetted area A*").toDouble(),2,1e-14,"wetted area star");
    u.near(rows.value("Water Free surface area").toDouble(),12,1e-12,"physical free area row");
    u.check(rows.contains("Report length R_eq"),"report length row names its label");
    r.reportLength=NAN;r.bodies[0].freeArea=NAN;rows.clear();for(const auto &row:resultRows(r,units))rows[row.quantity]=row.value;
    u.check(!rows.contains("E*")&&!rows.contains("Water Free surface area"),"no normalized or free-area rows without data");
    const auto parsed=parseReport("fluid_free_area 1 2.5\nfluid_free_area 2 0.5\nnoise\n");
    u.check(parsed.errors.isEmpty()&&parsed.freeAreas.size()==2,"free areas parsed");u.near(parsed.freeAreas.value("1"),2.5,0,"free area value");
    u.check(!parseReport("fluid_free_area 1 2\nfluid_free_area 1 3\n").errors.isEmpty(),"duplicate free area refused");
    u.check(!parseReport("fluid_free_area 1 -2\n").errors.isEmpty(),"negative free area refused");
}
