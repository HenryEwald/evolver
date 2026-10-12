#pragma once
#include "generator.h"
class QJsonObject;
namespace Fluid {
struct PhysicalResults;
struct ReportResult;
// D-191: quantities are assigned only after final body ownership is known.
void addBodyMoments(GeneratedStudy &);
void addPhysicalCentroids(PhysicalResults &, const GeneratedStudy &, const QJsonObject &, const ReportResult &);
}
