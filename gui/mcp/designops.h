#pragma once
#include "../fluid/fluiddesign.h"
#include <QJsonArray>
#include <QStringList>

namespace Mcp {
struct OpResult { bool ok = true; int failedIndex = -1; QString error; QStringList changed; };
// Transactional authoring only: expressions are retained, never evaluated here.
OpResult applyDesignOps(Fluid::FluidDesign &design, const QJsonArray &ops);
}
