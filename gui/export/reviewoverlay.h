#pragma once
// SE-FIT E5 (D-EXP-8): scientific overlays for saved frames. Pure functions on
// the engine's own numbers: per-vertex mean curvature, vertex normals and
// coordinates, and per-body volume and density, written by the disposable
// reader engine (overlayCommand) and parsed here. Nothing comes from the
// viewport.
//
// Declared conventions:
//  - Mean curvature H = (k1 + k2) / 2 in 1 / model length. Positive where the
//    surface bends away from the side its written facet normals point to (a
//    sphere with outward facets has H = +1/R). The engine value is signed by
//    its own vertexnormal, so H = H_engine * sign(vertexnormal . mesh normal).
//  - Unsupported vertices carry no value (never zero): open-boundary,
//    non-manifold or inconsistently oriented edges, ambiguous normals, missing
//    or mismatched vertices. Non-linear models have no field at all.
//  - Interpolation: a facet takes the mean of its supported corner values
//    (flat per facet); a facet with none is drawn in the no-data colour.
//  - Volume centroid: closed polyhedral body surface (front facets as-is,
//    back facets reversed), tetrahedra from the origin.
//  - Mass center: sum(rho V c) / sum(rho V); unavailable when any closed body
//    has no density (engine density 0).
#include "stlexport.h"
#include <QColor>
#include <QHash>
#include <QString>
#include <QVector>

namespace Fluid { struct DesignScene; }

namespace ReviewOverlay {

using StlExport::Vec3;

struct VertexRead { double h = 0; Vec3 normal{0, 0, 0}; Vec3 x{0, 0, 0}; };
struct BodyRead { QString body; double volume = 0, density = 0; };
struct FrameRead {
    QHash<QString, VertexRead> vertices;   // by vertex id, as printed
    QVector<BodyRead> bodies;
};

// The interpreter command the reader runs; it overwrites path (forward slashes).
QString overlayCommand(const QString &path);
// Parses the command's output. Empty on success, else the reason.
QString parseFrameRead(const QByteArray &text, FrameRead *out);

struct Curvature {
    QString problem;                  // non-empty: no field for this frame
    QHash<QString, double> vertex;    // supported vertices, declared sign
    int unsupported = 0;              // vertices without a value
    double low = 0, high = 0;         // over supported vertices
    double mean = 0, rmsDeviation = 0;
};
Curvature curvature(const StlExport::Source &source, const FrameRead &read);
// One value per plan triangle (plan corners are exact copies of source
// coordinates); NaN where no corner is supported.
QVector<double> triangleValues(const StlExport::Plan &plan, const StlExport::Source &source, const Curvature &field);

struct Centroid {
    QString body;
    bool available = false;
    QString problem;                  // why not available
    double volume = 0;                // polyhedral, model length^3
    double engineVolume = 0, density = 0;
    QString note;                     // e.g. engine volume differs
    Vec3 c{0, 0, 0};
};
QVector<Centroid> volumeCentroids(const StlExport::Source &source, const FrameRead &read);

struct MassCenter { bool available = false; QString problem; Vec3 c{0, 0, 0}; double mass = 0; };
MassCenter massCenter(const QVector<Centroid> &bodies);

// Colour ramp for t in [0, 1] (cyan, green, yellow), clamped.
QColor ramp(double t);
// Recolours scene.triangles (1:1 with the plan's triangles) from values over
// [low, high]; NaN entries get noData. False when the sizes differ.
bool colourScene(Fluid::DesignScene &scene, const QVector<double> &values, double low, double high, const QColor &noData);

}
