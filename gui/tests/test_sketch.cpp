#include "unit.h"
#include "fluid/sketch.h"
#include "fluid/fluiddesign.h"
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
}
