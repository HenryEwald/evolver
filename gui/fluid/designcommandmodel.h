// gui/fluid/designcommandmodel.h
// Pure model of the Design command dialogs (R5): which fields a command shows
// and the Design document that results from the values. No widget, no engine.
#pragma once
#include "faceconvert.h"
#include "geometry.h"
#include <QMap>
#include <QPointF>
#include <functional>
#include <QStringList>
#include <optional>
namespace Fluid {
enum class CommandKind { Extrude, Revolve, Box, Cylinder, Sphere, SphericalCap, Plate, Rod, Ring, CylinderTank, BoxTank,
    Move, Rotate, PlaceOnFace, FillTank, OffsetPlane, Axis, Measure, DomedTank,
    ConvertFace, FitFace,     // D-259 (appended)
    SectionToSketch,          // D-259 Task 15
    ConvertBody,              // D-259 Task 22
    Combine, Pattern, Split, OffsetFace };   // D-259 Tasks 24-27
struct CommandField {
    enum Type { Expression, Choice, Check, Selection };
    QString key, label, value;
    Type type = Expression;
    QStringList choices;
};
struct PickedFace { Id feature; int index = -1; };
struct CommandContext {
    Id feature;                 // the selected feature: target of Move, Rotate, PlaceOnFace; the tank of FillTank
    Id sketch;                  // Extrude, Revolve
    int profileIndex = 0;       // index into profiles(), or into openChains() when profileOpen
    bool profileOpen = false;
    int axisEntity = -1;        // Revolve about a construction line of the sketch
    Id axisRef;                 // Revolve about a global or named construction axis
    QVector<PickedFace> faces;  // PlaceOnFace: moving face, then target face
    Id edited;                  // an existing feature, plane or axis to replace in place; keeps its id and position
    Id newId;                   // optional id for a created record, so a preview and its commit agree
    QVector<SourceFace> sourceFaces;   // ConvertFace: the selected reference faces in the design frame (SI); feature is the reference
    // SectionToSketch: the reference (feature) cut by a plane of the design
    // frame (SI), as polylines in the plane's (eu, ev) coordinates (SI).
    std::function<QVector<QVector<QPointF>>(const PlaneFrame &)> section;
    // D-259 Task 22 ConvertBody: the selected reference converted with the
    // command values (gui/cad/bodyconvert.h), or nothing with the reason.
    std::function<std::optional<FluidDesign>(const FluidDesign &, const QMap<QString, QString> &, QString *)> convertBody;
};
// The command's display name, the dialog title.
QString commandLabel(CommandKind);
Id revolveAxisRef(const FluidDesign &, const QString &choice);
// The fields a dialog shows, valued from the edited record when there is one and defaults otherwise.
QVector<CommandField> commandFields(CommandKind, const FluidDesign &, const CommandContext &);
// The design after the command, or nothing with the reason in `why`. `values` keys are the field keys;
// a missing key takes the field's default. Measure never changes a design.
std::optional<FluidDesign> applyCommand(const FluidDesign &before, CommandKind, const QMap<QString, QString> &values,
                                        const CommandContext &, QString *why);
// Measure (read only). Distances in the faces' units (SI), the angle in degrees between the outward normals.
struct Measurement {
    double centroidDistance = 0;
    double closestDistance = 0;     // between sampled points of both faces
    double angleDegrees = 0;
    double areaA = 0;
    double areaB = 0;
};
Measurement measureFaces(const Face &, const Face &);
}
