#include "unit.h"
#include "fluid/sketch.h"
#include "fluid/fluiddesign.h"
#include "fluid/sketchsolver.h"
#include <QJsonDocument>
#include <QJsonArray>
using namespace Fluid;
UNIT_SUITE(sketchJson)
{
    Sketch s; s.id=Authoring::newAuthorId(); s.name="Profile";
    s.points={{0,0,0},{1,3,0},{2,0,2}};
    s.entities={{0,EntityKind::Line,0,1},{1,EntityKind::Circle,-1,-1,2,1}};
    s.constraints={{0,ConstraintKind::Horizontal,{0}},{1,ConstraintKind::Radius,{1},"r"}};
    QString error;
    auto back=Sketch::fromJson(s.toJson(),&error);
    u.check(back && error.isEmpty(),"round trip parses");
    u.check(back && QJsonDocument(back->toJson()).toJson()==QJsonDocument(s.toJson()).toJson(),"byte identical sketch round trip");
    FluidDesign d=FluidDesign::empty(); d.sketches.append(s);
    auto design=FluidDesign::fromJson(d.toJson(),&error);
    u.check(design && design->serialize()==d.serialize(),"design preserves typed sketches");
    s.entities[0].b=99;
    u.check(!Sketch::fromJson(s.toJson(),&error) && error.contains("point"),"missing point refused");
    s.entities[0].b=1; s.constraints[0].refs={99};
    u.check(!Sketch::fromJson(s.toJson(),&error),"missing constraint entity refused");
    s.constraints[0].refs={0}; s.points.append(s.points[0]);
    u.check(!Sketch::fromJson(s.toJson(),&error),"duplicate identity refused");
    Sketch labelled;
    labelled.id = "s";
    labelled.points = {{0, 0, 0}, {1, 1, 0}};
    labelled.entities = {{0, EntityKind::Line, 0, 1}};
    labelled.constraints = {{0, ConstraintKind::Distance, {0, 1}, "1"}};
    const QByteArray before = QJsonDocument(labelled.toJson()).toJson();
    u.check(!before.contains("driven") && !before.contains("label"), "unset driven and label add no JSON keys");
    labelled.constraints.first().driven = true;
    labelled.constraints.first().label = QPointF(1.5, -2);
    auto labelledBack = Sketch::fromJson(labelled.toJson(), nullptr);
    u.check(labelledBack && labelledBack->constraints.first().driven && labelledBack->constraints.first().label == QPointF(1.5, -2), "driven and label round-trip");
}
UNIT_SUITE(sketchLegacyJson) {
    auto d=FluidDesign::empty();d.parameters={{Authoring::newAuthorId(),"width","2",false}};
    QJsonObject raw{{"id",Authoring::newAuthorId()},{"plane","xy"},
      {"points",QJsonArray{QJsonObject{{"id",0},{"x",0},{"y",0}},QJsonObject{{"id",1},{"x","width"},{"y",0}},QJsonObject{{"id",2},{"x","width"},{"y",1}},QJsonObject{{"id",3},{"x",0},{"y",1}}}},
      {"entities",QJsonArray{QJsonObject{{"kind","line"},{"a",0},{"b",1}},QJsonObject{{"kind","line"},{"a",1},{"b",2}},QJsonObject{{"kind","line"},{"a",2},{"b",3}},QJsonObject{{"kind","line"},{"a",3},{"b",0}}}}};
    auto json=d.toJson();json["sketches"]=QJsonArray{raw};QString error;auto migrated=FluidDesign::fromJson(json,&error);
    u.check(migrated&&migrated->sketches.size()==1,"FM3 declared line sketch still loads: "+error);
    if(migrated){auto s=migrated->sketches[0];auto result=solve(s,Evaluator(*migrated));u.check(result.status==SketchStatus::FullyConstrained,"legacy declared points remain fixed");u.near(s.points[1].x,2,0,"legacy coordinate expression evaluated with FM1 evaluator");
        migrated->parameters[0].expression="3";s=migrated->sketches[0];result=solve(s,Evaluator(*migrated));u.near(s.points[1].x,3,1e-10,"legacy coordinate parameter dependency retained");auto back=FluidDesign::fromJson(migrated->toJson(),&error);u.check(back&&back->serialize()==migrated->serialize(),"migration writes stable typed JSON");}
    auto bad=raw;auto points=bad["points"].toArray();auto p=points[1].toObject();p["x"]="missing";points[1]=p;bad["points"]=points;json["sketches"]=QJsonArray{bad};u.check(!FluidDesign::fromJson(json,&error),"bad legacy expression refused");
}
