#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/gizmo.h"
#include "fluid/vecmath.h"
using namespace Fluid;
UNIT_SUITE(designGizmo) {
    auto d=siDesignFixture();Feature b;b.id="box";b.dims={{"width","1"},{"depth","1"},{"height","1"}};
    Feature p;p.id="plate";p.kind=FeatureKind::Plate;p.role=Role::Wall;p.dims={{"width","4"},{"depth","4"},{"thickness","0.2"}};p.origin.z="2";
    d.features={b,p};auto solids=evaluate(d,nullptr);
    auto r=placeOnFace(b,solids[0].faces[0],solids[1].faces[1],{0,0,0.002});
    u.near(r.origin.z,0.002,1e-12,"box bottom on plate top");u.near(r.degrees,0,1e-12,"opposite normals need no rotation");
    p.rotationAxis={"1","0","0"};p.rotationDegrees="20";d.features={b,p};solids=evaluate(d,nullptr);
    r=placeOnFace(b,solids[0].faces[0],solids[1].faces[1],{0,0,0.002});
    u.near(r.degrees,20,1e-10,"tilted plate rotation");
    QMatrix4x4 clip;clip.ortho(-2,2,-2,2,-2,2);
    u.near(axisDragDistance(clip,{400,400},{0,0,0},{1,0,0},{200,200},{300,200}),1,1e-9,"100 pixel X drag is one model unit");
    u.near(axisDragDistance(clip,{400,400},{0,0,0},{0,0,1},{200,200},{300,200}),0,0,"view-normal axis does not divide by zero");
    auto scene=tessellate({solids[0]},Theme::tokens(Theme::Scheme::Dark),{},{});
    QMatrix4x4 close;close.ortho(-0.002,0.002,-0.002,0.002,-0.01,0.01);
    const auto pick=pickDesign(scene,close,{400,400},{200,200});
    u.check(pick.hit&&pick.feature==b.id&&pick.face==1,"nearest design face picked");
    u.check(!pickDesign(scene,close,{400,400},{10,10}).hit,"pick miss");
    DesignEdge annotation{{-.0003f, -.0003f, .001f, .0003f, -.0003f, .001f}, "sketch", 7};
    scene.sketchEdges.append(annotation);
    const auto curve = pickDesign(scene, close, {400, 400}, {200, 231});
    u.check(curve.hit && curve.feature == "sketch" && curve.face == 7, "visible sketch layer owns a click within the curve's pixel radius");
    const auto faceOnly = pickDesign(scene, close, {400, 400}, {200, 231}, true);
    u.check(faceOnly.hit && faceOnly.feature == b.id && faceOnly.face == 1, "face support and placement ignore the sketch annotation layer");
}
