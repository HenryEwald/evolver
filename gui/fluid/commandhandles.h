#pragma once
#include "designcommandmodel.h"
#include <cmath>
namespace Fluid {
struct CommandHandle {
    QString key, label;
    Vec3 anchor, direction, radial;
    double value = 0;             // length in SI, or degrees for angular handles
    double factor = 1;            // half-width and symmetric extrusion handles
    double minimum = 0, maximum = INFINITY;
    bool angular = false;
};
QVector<CommandHandle> commandHandles(CommandKind, const FluidDesign &proposal,
                                     const CommandContext &);
// Total displacement from press; clamped to the command's valid interval.
double draggedHandleValue(const CommandHandle &, double displacement);
}
