#pragma once
#include "designscene.h"
namespace Fluid {
// Presentation of the Design document, never engine geometry.
void appendSketchScene(DesignScene &, const FluidDesign &, const QSet<Id> &hidden,
                       const Id &editing, QStringList *errors);
}
