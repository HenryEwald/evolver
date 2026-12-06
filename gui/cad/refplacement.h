#pragma once
// D-259 (CAD import): where a reference body sits in the design. The cache
// holds the part in SI in its file frame; the ReferenceBody places it:
// p = origin + R(axis, degrees) (scale * U(up) p_file), with U turning the
// file's up axis to +z. Display only; never part of evaluate().
#include "../fluid/fluiddesign.h"
#include "../fluid/wallfields.h"
#include <optional>
namespace Cad {
struct Placement {
    QString up = "+z";
    double scale = 1;
    Fluid::Vec3 axis{0, 0, 1};
    double radians = 0;
    Fluid::Vec3 origin;                      // SI
};
// The file's up axis ("+x" .. "-z") turned to +z by a right-handed rotation.
Fluid::Vec3 turnUp(const QString &up, const Fluid::Vec3 &);
std::optional<Placement> placement(const Fluid::FluidDesign &, const Fluid::ReferenceBody &, QString *why);
Fluid::Vec3 place(const Placement &, const Fluid::Vec3 &fileSI);
}
