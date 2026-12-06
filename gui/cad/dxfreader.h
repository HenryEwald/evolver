#pragma once
// D-259 (CAD import): ASCII DXF (R12 to 2018) to a Sketch. LINE, ARC,
// CIRCLE, LWPOLYLINE (bulges), POLYLINE, SPLINE and ELLIPSE are read;
// anything else is counted in warnings, never fatal. Errors name the line.
#include "../fluid/sketch.h"
#include <QIODevice>
#include <QStringList>
#include <functional>
#include <optional>
namespace Cad {
struct DxfOptions {
    QString layer;                           // empty: every layer
    QString targetUnits = "mm";              // m, cm, mm, um, in, ft
    double joinTolerance = 1e-6;             // target units
    std::function<bool()> cancelled;         // polled while reading
};
struct DxfResult { Fluid::Sketch sketch; QStringList layers, warnings; QString fileUnits; };
std::optional<DxfResult> readDxf(QIODevice &, const DxfOptions &, QString *error);
}
