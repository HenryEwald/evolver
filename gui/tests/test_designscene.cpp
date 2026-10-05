#include "unit.h"
#include "fluid/designscene.h"
using namespace Fluid;
UNIT_SUITE(designScene) {
    auto d=FluidDesign::empty(); Feature f;f.id="box";f.dims={{"width","2"},{"depth","3"},{"height","4"}};d.features={f};
    auto tokens=Theme::tokens(Theme::Scheme::Dark);
    auto scene=tessellate(evaluate(d,nullptr),tokens,{},{});
    u.check(scene.triangles.size()==12,"box twelve triangles");
    u.near(scene.low[0],-0.001,1e-10,"box low x");u.near(scene.high[2],0.004,1e-10,"box high z");
    u.near(scene.triangles[0].rgba[3],0.55,1e-7,"liquid alpha");
    u.check(tessellate(evaluate(d,nullptr),tokens,{f.id},{}).triangles.isEmpty(),"hidden box omitted");
    d.features[0].role=Role::Wall;scene=tessellate(evaluate(d,nullptr),tokens,{},{});
    u.near(scene.triangles[0].rgba[3],1,0,"wall opaque");
    d.features[0].role=Role::Ghost;scene=tessellate(evaluate(d,nullptr),tokens,{},{});
    u.near(scene.triangles[0].rgba[3],0.2,1e-7,"ghost alpha");
    d.features[0].kind=FeatureKind::Cylinder;d.features[0].dims={{"radius","1"},{"height","2"}};
    scene=tessellate(evaluate(d,nullptr),tokens,{},{});int faces[3]={};for(const auto &t:scene.triangles)++faces[t.face];
    u.check(faces[0]==64&&faces[1]==64&&faces[2]==128,"cylinder two 64 triangle caps and 128 side triangles");
    u.near(scene.high[0],0.001,1e-10,"cylinder bound");
    d.features[0].kind=FeatureKind::Sphere;d.features[0].dims={{"radius","1"}};
    scene=tessellate(evaluate(d,nullptr),tokens,{},{});
    u.check(!scene.triangles.isEmpty(),"sphere visible");u.near(scene.high[2],0.001,1e-10,"sphere pole bound");
}
