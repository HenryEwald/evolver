#pragma once
#include "prismwall.h"
#include <array>
#include <memory>
namespace Fluid {
struct InterfaceInput {
    QVector<Vec3> vertices;                       // same units as the profile
    QVector<std::array<int,3>> facets;            // free facets of one body
    std::shared_ptr<const PrismProfile> profile;  // host
};
struct InterfaceLoop { QVector<int> vertices; int component = -1; int winding = 0; QVector<int> patches; };   // patches sorted, unique
struct InterfaceResult {
    int components = 0;
    QVector<InterfaceLoop> loops;
    bool occludes = false;
    QString cls;          // "Free drop", "Plug", "Sleeve", "Bridge", "Side drop", "End-cap drop", "Flat drop", "Drop", "Unclassified"
    QString signature;    // interfaceSignature()
    QStringList errors;   // "nonmanifold contact loop", ...
};
// CC-8: advisory; engine values stay authoritative. Components and loops are
// numbered from their contents, so signatures survive vertex renumbering.
InterfaceResult classifyInterface(const InterfaceInput &);
// "c<components> " then per loop "l<component>:<winding>{<patch names joined by ,>}", loops sorted.
QString interfaceSignature(const InterfaceResult &, const PrismProfile &);
}