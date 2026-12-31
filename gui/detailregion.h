#pragma once
#include "snapshot.h"
#include <QMatrix4x4>
#include <optional>

// D-301: which part of a mesh over the snapshot ceiling the engine should
// send in detail. The engine merges vertices to fit; the client only says
// where it looks. Planes are a.x <= b in model display space.
namespace DetailRegion {
using Planes = QVector<std::array<double,4>>;
// The four sides of what `clip` (projection * modelview) shows, widened by
// `margin` so that a small pan needs no new picture.
Planes sides(const QMatrix4x4 &clip,double margin);
bool contains(const Planes &planes,const double point[3]);
// Every facet of the picture is a facet of the mesh in this view. Samples large
// scenes, because it runs for every frame.
bool covers(const Snapshot &scene,const QMatrix4x4 &clip);
// This facet is one of the mesh, not one merged to fit.
bool real(const Snapshot &scene,const Snapshot::Facet &facet);
// The region to ask for now: an empty list is the whole model, nothing means
// the picture on screen already serves this view.
std::optional<Planes> wanted(const Snapshot &scene,const QMatrix4x4 &clip);
}
