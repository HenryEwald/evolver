#pragma once
#include "generator.h"
#include "freebody.h"
#include "seamseed.h"
namespace Fluid {
struct ZeroVaneLayout {
    Id bodyFeature, obstacleFeature, containerFeature;
    Containment container;
    VaneSet set;
    VaneConstraints constraints;
    SeedState state;
    SeedSummary summary;
    SeamSeed seed;
    double tankVolume = 0;
    Vec3 tankMoment;
    QStringList errors;
};
bool zeroVaneDesign(const FluidDesign &);
ZeroVaneLayout zeroVaneLayout(const FluidDesign &);
GeneratedStudy generateZeroVanes(const FluidDesign &, const GenerateOptions & = {});
}
