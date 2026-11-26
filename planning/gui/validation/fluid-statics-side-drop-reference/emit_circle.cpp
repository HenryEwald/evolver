// Emit the baseline built-in drop on the same finite circular host as the hand case.
#include "fluid/fluiddesign.h"
#include "fluid/generator.h"
#include <QDir>
#include <QFile>
#include <iostream>

int main(int argc, char **argv)
{
    using namespace Fluid;
    if (argc != 3)
        return 2;
    const QDir out(QString::fromLocal8Bit(argv[1]));
    if (!out.exists())
        return 2;

    auto design = FluidDesign::empty();
    design.id = "circular-wall-drop-reference";
    design.name = "Circular wall drop reference";
    design.gravity.enabled = false;
    design.fluids[0].id = "ambient";
    design.fluids[1].id = "water";
    design.fluids[1].tension = "1";
    design.mesh.targetLength = QString::fromLocal8Bit(argv[2]);

    Sketch sketch;
    sketch.id = "circle";
    sketch.points = {{0, 0, 0}};
    SketchEntity circle;
    circle.id = 0;
    circle.kind = EntityKind::Circle;
    circle.centre = 0;
    circle.radius = 2;
    sketch.entities = {circle};
    design.sketches = {sketch};

    Feature wall;
    wall.id = "wall";
    wall.name = "Tube";
    wall.kind = FeatureKind::Extrude;
    wall.role = Role::Wall;
    wall.sketch = sketch.id;
    wall.distance = "4";
    wall.symmetric = true;
    wall.dims = {{"tube", "inside"}, {"gap_constant", "1"}};

    Feature drop;
    drop.id = "drop";
    drop.name = "Drop";
    drop.kind = FeatureKind::FluidShape;
    drop.role = Role::Liquid;
    drop.fluid = design.fluids[1].id;
    drop.dims = {{"host", wall.id}, {"shape", "drop"}, {"volume", "1"}, {"anchor_s", "0.25"}};
    design.features = {wall, drop};
    design.angles = {{drop.fluid, wall.id, "60"}};

    const auto study = generate(design);
    if (!study.errors.isEmpty()) {
        std::cerr << (study.errors + study.warnings).join("\n").toStdString() << '\n';
        return 1;
    }
    for (const auto &warning : study.warnings)
        std::cerr << warning.toStdString() << '\n';
    const auto save = [&](const char *name, const QByteArray &data) {
        QFile file(out.filePath(QString::fromLatin1(name)));
        return !data.isEmpty() && file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
            && file.write(data) == data.size();
    };
    return save("circle-native.evfd", design.serialize())
        && save("circle-native.fe", emitDatafile(study)) ? 0 : 1;
}
