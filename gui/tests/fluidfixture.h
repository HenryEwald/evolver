#pragma once
#include "sidesignfixture.h"
#include <QJsonArray>
inline Fluid::FluidDesign sessileDesign(double theta=60,bool gravity=true) {
    using namespace Fluid;auto d=siDesignFixture();d.gravity.enabled=gravity;d.mesh.targetLength="0.2";
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Plate";wall.kind=FeatureKind::Plate;wall.role=Role::Wall;wall.dims={{"width","10"},{"depth","10"},{"thickness","1"}};
    Feature drop;drop.id=Authoring::newAuthorId();drop.name="Drop";drop.fluid=d.fluids[1].id;drop.dims={{"width","1"},{"depth","1"},{"height","1"}};
    d.features={wall,drop};d.angles={{drop.fluid,wall.id,QString::number(theta,'g',17)}};return d;
}

inline Fluid::FluidDesign bridgeDesign(bool pinned=false) {
    using namespace Fluid;auto d=sessileDesign(90,false);d.features.clear();
    Feature liquid;liquid.id=Authoring::newAuthorId();liquid.name="Bridge";liquid.fluid=d.fluids[1].id;liquid.kind=FeatureKind::Cylinder;liquid.dims={{"radius","1"},{"height","2.5132741228718345"}};
    Feature bottom;bottom.id=Authoring::newAuthorId();bottom.name="Bottom";bottom.kind=pinned?FeatureKind::Ring:FeatureKind::Plate;bottom.role=pinned?Role::PinnedEdge:Role::Wall;bottom.dims=pinned?QMap<QString,QString>{{"radius","1"}}:QMap<QString,QString>{{"width","10"},{"depth","10"},{"thickness","1"}};
    auto top=bottom;top.id=Authoring::newAuthorId();top.name="Top";top.origin.z=liquid.dims["height"];if(!pinned){top.rotationAxis={"1","0","0"};top.rotationDegrees="180";}
    d.features={bottom,top,liquid};d.angles.clear();d.mesh.targetLength="0.2";d.study.refinements=1;return d;
}
inline Fluid::FluidDesign sphereDropDesign() {
    using namespace Fluid;auto d=sessileDesign(90,false);auto &wall=d.features[0];wall.name="Sphere";wall.kind=FeatureKind::Sphere;wall.dims={{"radius","2"}};wall.origin.z="-sqrt(3)";
    auto &drop=d.features[1];drop.kind=FeatureKind::SphericalCap;drop.dims={{"base_radius","1"},{"height","1"},{"support_radius","2"}};d.mesh.targetLength="0.15";d.study.refinements=1;return d;
}
inline Fluid::FluidDesign polygonPinDesign() {
    using namespace Fluid;auto d=sessileDesign(90,true);d.features.removeFirst();
    Sketch sketch;sketch.id=Authoring::newAuthorId();
    const double xy[4][2]={{-0.5,-0.5},{0.5,-0.5},{0.5,0.5},{-0.5,0.5}};
    for(int j=0;j<4;++j){sketch.points.append({j,xy[j][0],xy[j][1]});sketch.entities.append({j,EntityKind::Line,j,(j+1)%4});}
    d.sketches={sketch};
    Feature pin;pin.id=Authoring::newAuthorId();pin.name="Bottom lines";pin.kind=FeatureKind::Extrude;pin.role=Role::PinnedEdge;pin.sketch=sketch.id;
    auto top=pin;top.id=Authoring::newAuthorId();top.name="Top lines";top.origin.z="1";d.features.append(pin);d.features.append(top);d.study.refinements=1;return d;
}

inline Fluid::Id addScaleneSeedSource(Fluid::FluidDesign &d)
{
    using namespace Fluid;
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.name = "Scalene profile";
    sketch.points = {{0,-.65,-.35}, {1,.65,-.25}, {2,-.25,.60}};
    for (int i = 0; i < 3; ++i) {
        SketchEntity edge;
        edge.kind = EntityKind::Line;
        edge.id = edge.a = i;
        edge.b = (i + 1) % 3;
        sketch.entities << edge;
    }
    d.sketches << sketch;
    Feature source;
    source.id = Authoring::newAuthorId();
    source.name = "Scalene source";
    source.kind = FeatureKind::Extrude;
    source.role = Role::Ghost;
    source.sketch = sketch.id;
    source.distance = "1.2";
    source.symmetric = true;
    source.origin = {"0.25","0.3","0.2"};
    d.features << source;
    return source.id;
}
