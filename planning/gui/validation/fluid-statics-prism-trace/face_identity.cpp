// Observe the baseline face order with the same sketch entity IDs.
#include "fluid/fluiddesign.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include <QFile>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <iostream>

using namespace Fluid;

namespace {
std::optional<Face> yFace(const FluidDesign &design, qsizetype expectedFaces)
{
    QStringList diagnostics;
    const auto solids = evaluate(design, &diagnostics);
    if (!diagnostics.isEmpty() || solids.size() != 1 || solids[0].faces.size() != expectedFaces)
        return {};
    const auto &faces = solids[0].faces;
    for (const auto &face : faces) {
        if (face.loops.size() == 1 && face.loops[0].points.size() == 4
                && std::all_of(face.loops[0].points.cbegin(), face.loops[0].points.cend(),
                               [](Vec3 p) { return std::abs(p.y - 2) < 1e-12; }))
            return face;
    }
    return {};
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
    if (!source || source->features.size() != 1 || source->sketches.size() != 1
            || source->sketches[0].entities.size() != 4)
        return 2;
    auto reordered = *source;
    auto &entities = reordered.sketches[0].entities;
    std::rotate(entities.begin(), entities.begin() + 1, entities.end());
    const auto original = yFace(*source, 6);
    const auto permuted = yFace(reordered, 6);
    std::reverse(entities.begin(), entities.end());
    for (auto &entity : entities)
        std::swap(entity.a, entity.b);
    const auto reversed = yFace(reordered, 6);
    if (!original || !permuted || !reversed)
        return 1;
    std::cout << "Shared +y wall, original index " << original->index
              << ", after cyclic entity reorder " << permuted->index
              << ", after reversing entity order and directions " << reversed->index << "\n";

    auto open = *source;
    open.features[0].profileOpen = true;
    auto &openSketch = open.sketches[0];
    openSketch.constraints.clear();
    const auto removed = std::find_if(openSketch.entities.begin(), openSketch.entities.end(),
        [](const SketchEntity &entity) { return entity.id == 3; });
    if (removed == openSketch.entities.end())
        return 2;
    openSketch.entities.erase(removed);
    const auto firstOpen = yFace(open, 3);
    std::reverse(openSketch.entities.begin(), openSketch.entities.end());
    const auto secondOpen = yFace(open, 3);
    if (!firstOpen || !secondOpen)
        return 1;
    std::cout << "Open +y wall, outward y " << firstOpen->outward.y
              << ", after reversing storage order " << secondOpen->outward.y << "\n";

    const Vec3 outward{0, 1, 0};
    const bool closedNormals = norm(original->outward - outward) < 1e-12
        && norm(permuted->outward - outward) < 1e-12
        && norm(reversed->outward - outward) < 1e-12;
    const bool openTurns = std::abs(firstOpen->outward.y) > 1 - 1e-12
        && norm(firstOpen->outward + secondOpen->outward) < 1e-12;
    return !(closedNormals && original->index != permuted->index && openTurns);
}
