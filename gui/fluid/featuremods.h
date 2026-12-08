#pragma once
// D-259 Phase C7: feature modifiers applied while a design is evaluated.
//  Pattern:  linear or circular copies of a feature, or its mirror image
//            across XY, XZ or YZ (dims pattern, pattern_*); the copies are
//            made at evaluation, so they follow every edit of the source.
//  Split:    a body cut by a plane, keeping one side or both (dims split_*);
//            each kept side gains the cut face (Face::splitFace) a symmetry
//            study can mark. Planar faces are clipped exactly, cylinders and
//            cones only by planes across their axis; other faces are refused.
#include "geometry.h"
#include <optional>
namespace Fluid {
class Evaluator;
// Called by evaluate() on each feature's placed solid: the pattern or mirror
// copies (appended to `extra`) and the split (the solid replaced by its kept
// sides). Errors name the feature.
void applyFeatureModifiers(const Feature &, const Evaluator &, Solid &, QVector<Solid> &extra, QStringList &errors);
// The surface moved by d along its own normal (plane axis; away from the
// axis or centre; away from the tube centre); refused when it degenerates.
std::optional<Surface> offsetSurface(const Surface &, double d, QString *why);
}
