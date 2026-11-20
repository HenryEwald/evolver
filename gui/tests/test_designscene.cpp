#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/designscene.h"
using namespace Fluid;
UNIT_SUITE(designScene) {
    auto d=siDesignFixture(); Feature f;f.id="box";f.dims={{"width","2"},{"depth","3"},{"height","4"}};d.features={f};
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
    // Offset plate copies must rotate around the chosen world axis, once.
    d.units.system = "dimensionless";
    f.kind = FeatureKind::Plate;
    f.role = Role::Obstacle;
    f.origin = {"2", "0", "0"};
    f.dims = {{"width", "1"}, {"depth", "1"}, {"copies", "4"}};
    d.features = {f};
    QStringList errors;
    scene = tessellateDesign(d, tokens, {}, {}, &errors);
    u.check(errors.isEmpty() && scene.triangles.size() == 8, "four obstacle copies give four two-triangle plates");
    u.near(scene.low[0], -2.5, 1e-6, "opposite obstacle bound");
    u.near(scene.high[1], 2.5, 1e-6, "quarter-turn obstacle bound");
    if (!scene.triangles.isEmpty()) {
        u.near(scene.triangles[0].rgba[0], 1, 1e-7, "orange obstacle red");
        u.near(scene.triangles[0].rgba[1], 180.0/255, 1e-7, "orange obstacle green");
        u.near(scene.triangles[0].rgba[3], .4, 1e-7, "obstacle 40 percent alpha");
    }
    u.check(tessellateDesign(d, tokens, {f.id}, {}, &errors).triangles.isEmpty(), "hide all obstacle copies");
    Sketch sketch;
    sketch.id = "outline";
    sketch.plane = SketchPlane::XZ;
    sketch.points = {{0, 0, 0}, {1, 1, 0}, {2, 1, 2}, {3, 0, 2}};
    sketch.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2},
                       {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    d.sketches = {sketch};
    d.features[0].sketch = sketch.id;
    d.features[0].dims = {{"copies", "4"}};
    scene = tessellateDesign(d, tokens, {}, {}, &errors);
    u.check(errors.isEmpty() && scene.triangles.size() == 8, "closed XZ sketch obstacle draws without extrusion dimensions");
    d.sketches[0].entities.removeLast();
    scene = tessellateDesign(d, tokens, {}, {}, &errors);
    u.check(scene.triangles.isEmpty() && errors.join(';').contains("closed simple planar profile"), "open obstacle keeps shared refusal diagnostic");
}
