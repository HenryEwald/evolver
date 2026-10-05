#pragma once
#include "../fluid/fluiddesign.h"
inline Fluid::FluidDesign sessileDesign(double theta=60,bool gravity=true) {
    using namespace Fluid;auto d=FluidDesign::empty();d.gravity.enabled=gravity;d.mesh.targetLength="0.2";
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Plate";wall.kind=FeatureKind::Plate;wall.role=Role::Wall;wall.dims={{"width","10"},{"depth","10"},{"thickness","1"}};
    Feature drop;drop.id=Authoring::newAuthorId();drop.name="Drop";drop.fluid=d.fluids[1].id;drop.dims={{"width","1"},{"depth","1"},{"height","1"}};
    d.features={wall,drop};d.angles={{drop.fluid,wall.id,QString::number(theta,'g',17)}};return d;
}
