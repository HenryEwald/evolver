// Geometry-only baseline probe using the existing frozen GUI unit archive.
#include "fluid/fluiddesign.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include <QFile>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

using namespace Fluid;

namespace {
constexpr Vec3 translation{4, -3, 2};

Vec3 rotate(Vec3 p)
{
    return {(p.x + 8*p.y + 4*p.z)/9, (8*p.x + p.y - 4*p.z)/9,
            (-4*p.x + 4*p.y - 7*p.z)/9};
}

bool check(const char *label, const FluidDesign &design, qsizetype count, double scale,
           double expectedVolume, Vec3 expectedMoment, Vec3 wallNormal, Vec3 axis = {0,0,1})
{
    QStringList diagnostics;
    const auto solids = evaluate(design, &diagnostics);
    if (!diagnostics.isEmpty() || solids.size() != 1 || solids[0].faces.size() != count) {
        std::cout << "FAIL " << label << " " << diagnostics.join("; ").toStdString() << "\n";
        return false;
    }
    const auto &solid = solids[0];
    double volume = 0;
    Vec3 moment{};
    bool wallFound = false, lowCapFound = false, highCapFound = false;
    for (const auto &face : solid.faces) {
        if (face.surface.type != SurfaceType::Plane || face.loops.size() != 1
                || face.loops[0].points.size() < 3
                || norm(face.surface.axis - face.outward) > 1e-12)
            return false;
        const auto &points = face.loops[0].points;
        for (qsizetype i = 1; i + 1 < points.size(); ++i) {
            const Vec3 a = points[0]*(1/scale), b = points[i]*(1/scale), c = points[i+1]*(1/scale);
            if (dot(cross(b-a, c-a), face.outward) <= 0)
                return false;
            const double dv = dot(a, cross(b,c))/6;
            volume += dv;
            moment = moment + (a+b+c)*(dv/4);
        }
        wallFound |= norm(face.outward + wallNormal) <= 1e-12;
        lowCapFound |= norm(face.outward + axis) <= 1e-12;
        highCapFound |= norm(face.outward - axis) <= 1e-12;
    }
    const double scaledVolume = solid.volume/(scale*scale*scale);
    const auto difference = moment - expectedMoment;
    const bool good = wallFound && lowCapFound && highCapFound
        && std::abs(scaledVolume-expectedVolume) <= 1e-12
        && std::abs(volume-expectedVolume) <= 1e-12
        && std::max({std::abs(difference.x), std::abs(difference.y), std::abs(difference.z)}) <= 1e-12;
    std::cout << std::setprecision(17) << (good ? "PASS " : "FAIL ") << label << " faces " << count
              << " volume " << volume << " moment (" << moment.x << "," << moment.y
              << "," << moment.z << ")\n";
    return good;
}

bool checkOpenWall(FluidDesign design)
{
    auto &sketch = design.sketches[0];
    const auto coordinateX = [&](int id) {
        for (const auto &point : sketch.points)
            if (point.id == id)
                return point.x;
        return std::nan("");
    };
    const auto edge = std::find_if(sketch.entities.begin(), sketch.entities.end(),
        [&](const auto &entity) { return coordinateX(entity.a) == -3 && coordinateX(entity.b) == -3; });
    if (edge == sketch.entities.end())
        return false;
    sketch.entities.erase(edge);
    sketch.constraints.clear();
    design.features[0].profileOpen = true;
    QStringList diagnostics;
    const auto solids = evaluate(design, &diagnostics);
    const bool good = diagnostics.isEmpty() && solids.size() == 1 && solids[0].volume == 0
        && solids[0].faces.size() == 3 && std::all_of(solids[0].faces.begin(), solids[0].faces.end(),
            [](const Face &face) { return face.surface.type == SurfaceType::Plane && face.outward.z == 0; });
    std::cout << (good ? "PASS " : "FAIL ") << "open rectangle produces three planar lateral faces\n";
    return good;
}

void place(FluidDesign &design, double unitSize, bool reverseAxis)
{
    auto &feature = design.features[0];
    feature.origin = {QString::number(translation.x*unitSize), QString::number(translation.y*unitSize),
                      QString::number(translation.z*unitSize)};
    feature.rotationAxis = reverseAxis ? Vec3Expr{"-1","0","2"} : Vec3Expr{"1","1","0"};
    feature.rotationDegrees = QString::number(2*std::acos(reverseAxis ? 2.0/3 : 1.0/3)
                                             *180/std::acos(-1.0), 'g', 17);
    feature.distance = QString::number(4*unitSize);
    for (auto &point : design.sketches[0].points) {
        point.x *= unitSize;
        point.y *= reverseAxis ? -unitSize : unitSize;
    }
}
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    QFile file(QString::fromLocal8Bit(argv[1]));
    if (!file.open(QIODevice::ReadOnly))
        return 2;
    QString error;
    const auto source = FluidDesign::fromJson(QJsonDocument::fromJson(file.readAll()).object(), &error);
    if (!source || source->features.size() != 1 || source->sketches.size() != 1) {
        std::cerr << error.toStdString() << "\n";
        return 2;
    }
    bool ok = check("shared rectangle", *source, 6, 1, 96, {}, {0,-1,0});
    ok &= checkOpenWall(*source);
    const auto axis = rotate({0,0,1});
    auto placed = *source;
    place(placed, 1, false);
    ok &= check("rotated rectangle", placed, 6, 1, 96, {384,-288,192}, rotate({0,-1,0}), axis);
    auto reversed = *source;
    place(reversed, 1, true);
    auto &entities = reversed.sketches[0].entities;
    std::reverse(entities.begin(), entities.end());
    for (auto &entity : entities)
        std::swap(entity.a, entity.b);
    ok &= check("reversed rectangle", reversed, 6, 1, 96, {384,-288,192}, rotate({0,-1,0}), axis);
    auto triangle = *source;
    auto &sketch = triangle.sketches[0];
    sketch.points = {{1,0,0}, {2,6,0}, {3,0,3}};
    sketch.entities.resize(3);
    for (int i = 0; i < 3; ++i) {
        sketch.entities[i] = {};
        sketch.entities[i].id = i;
        sketch.entities[i].kind = EntityKind::Line;
        sketch.entities[i].a = i+1;
        sketch.entities[i].b = (i+1)%3+1;
    }
    sketch.constraints.clear();
    place(triangle, 1, false);
    ok &= check("rotated triangle", triangle, 5, 1, 36, {184,-40,56},
                rotate(unit(Vec3{-1,-2,0})), axis);
    for (const bool millimetres : {true, false}) {
        auto dimensional = *source;
        dimensional.units.system = "si";
        dimensional.units.length = millimetres ? "mm" : "m";
        place(dimensional, millimetres ? 1 : 0.001, false);
        ok &= check(millimetres ? "millimetres" : "metres", dimensional, 6, 0.001, 96,
                    {384,-288,192}, rotate({0,-1,0}), axis);
    }
    return ok ? 0 : 1;
}
