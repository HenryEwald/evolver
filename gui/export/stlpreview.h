#pragma once
// SE-FIT Screen 12 (D-EXP-5): the STL export plan drawn in the viewport.
// Pure conversion from a plan to a design scene in model units, so the
// viewport's engine camera frames it like the live surface. Nothing is read
// from the viewport: the plan's triangles are the exact export triangles.
#include "stlexport.h"
#include "../fluid/designscene.h"
#include "../theme.h"

namespace StlExport {

// Wireframe edges are drawn only up to this many triangles.
constexpr int kPreviewWireframeTriangles = 50000;

struct PreviewCounts { int original = 0, copies = 0, boundary = 0, seam = 0; };

// Triangles of copy 0 use frontTint, other copies `finish`; open boundary
// edges go to windowLines (edgeConstraint, 2 px), seam edges shared by
// different copies to pinnedLines (accent, 3 px), triangle edges to meshLines.
// scale > 0 divides the plan's output units back to model units.
Fluid::DesignScene previewScene(const Plan &plan, double scale, const Theme::Tokens &tokens,
                                PreviewCounts *counts = nullptr);
// The viewport chip: "STL preview · <label>" and the written triangle count.
QString previewChip(const Plan &plan, const QString &label);

}
