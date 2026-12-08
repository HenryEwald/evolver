#include "commandsession.h"
#include "../authoring/modeldocument.h"
#include "units.h"
#include "evaluator.h"
#include <QQuaternion>
#include <algorithm>
#include <cmath>
namespace Fluid {
QString commandIconName(CommandKind kind)
{
    switch (kind) {
    case CommandKind::Extrude: return "ev-extrude";
    case CommandKind::Revolve: return "ev-revolve";
    case CommandKind::Box: return "ev-box";
    case CommandKind::Cylinder: return "ev-cylinder";
    case CommandKind::Sphere: return "ev-sphere";
    case CommandKind::SphericalCap: return "ev-liquid";
    case CommandKind::Plate: return "ev-plate";
    case CommandKind::Rod: return "ev-cylinder";
    case CommandKind::Ring: return "ev-pinned";
    case CommandKind::CylinderTank: return "ev-tank";
    case CommandKind::BoxTank: return "ev-tank";
    case CommandKind::DomedTank: return "ev-tank-domed";
    case CommandKind::Move: return "ev-move";
    case CommandKind::Rotate: return "ev-rotate";
    case CommandKind::PlaceOnFace: return "ev-place";
    case CommandKind::FillTank: return "ev-fill";
    case CommandKind::OffsetPlane: return "ev-plane";
    case CommandKind::Axis: return "ev-axis";
    case CommandKind::Measure: return "ev-measure";
    case CommandKind::ConvertFace: return "ev-wall";
    case CommandKind::FitFace: return "ev-classify";
    case CommandKind::SectionToSketch: return "ev-section";
    case CommandKind::ConvertBody: return "ev-revolve";
    case CommandKind::Combine: return "ev-extrude";
    case CommandKind::Pattern: return "ev-pattern";
    case CommandKind::Split: return "ev-trim";
    case CommandKind::OffsetFace: return "ev-offset";
    }
    return {};
}

CommandSession::CommandSession(CommandKind kind, const FluidDesign &before, const CommandContext &context)
    : commandKind(kind), opened(before), commandContext(context)
{
    if (commandContext.edited.isEmpty() && commandContext.newId.isEmpty())
        commandContext.newId = Authoring::newAuthorId();
}

QString CommandSession::title() const
{
    const QString label = commandLabel(commandKind);
    return editing() ? "Edit " + label : label;
}

QString CommandSession::iconName() const
{
    return commandIconName(commandKind);
}

namespace {
// The Extrude extent modes, as designcommandmodel.cpp lists them (D-207).
const QStringList extentChoices = {"Distance", "Volume", "Liquid fill fraction", "Through all (infinite)", "Two sides", "Up to face", "Up to next"};
const QStringList extentValueLabels = {"Distance", "Gas volume", "Liquid fill fraction", "Display length", "Distance each side", "Distance", "Distance"};
const QStringList extentKeys = {"distance", "volume", "fill", "infinite", "two", "face", "next"};
const QString tubeResult = "Tube wall (fluid inside)";
const QStringList tubeRows = {"display_length", "contact_angle", "gap_energy", "gap_constant"};
int savedExtent(const Feature *e)
{
    return e ? qMax(0, extentKeys.indexOf(e->dims.value("extent", "distance"))) : 0;
}
QString extentDefault(const Feature *e, int mode)
{
    if (e && mode == savedExtent(e))
        return mode == 0 || mode >= 4 ? e->distance : e->dims.value("extent_value");
    if (mode == 0 || mode >= 4)
        return e ? e->distance : "1";
    return mode == 1 ? "1" : "0.5";
}
}

static int extentMode(const QVector<CommandField> &rows)
{
    for (const auto &row : rows)
        if (row.key == "extent")
            return qMax(0, extentChoices.indexOf(row.value));
    return -1;
}

QVector<CommandField> CommandSession::fields() const
{
    auto rows = commandFields(commandKind, opened, commandContext);
    for (auto &row : rows) {
        if (row.type != CommandField::Selection && typed.contains(row.key))
            row.value = typed.value(row.key);
        if (row.type == CommandField::Selection && cleared.contains(row.key))
            row.value.clear();
    }
    // D-259 Task 17: Target shows for Join, Cut and Intersect, the hole rim
    // for Cut, and the bore contact angle for a rim bored as a wall.
    QString operation, rim;
    for (const auto &row : rows) {
        if (row.key == "operation")
            operation = row.value;
        if (row.key == "rim")
            rim = row.value;
    }
    if (!operation.isEmpty())
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const CommandField &row) {
            return (row.key == "targets" && operation == "New") || (row.key == "rim" && operation != "Cut")
                || (row.key == "bore_angle" && (operation != "Cut" || rim != "Bore as wall"));
        }), rows.end());
    // D-259 Task 26: each pattern shows only its own rows.
    QString pattern;
    for (const auto &row : rows)
        if (row.key == "pattern")
            pattern = row.value;
    if (!pattern.isEmpty())
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const CommandField &row) {
            const bool step = row.key == "dx" || row.key == "dy" || row.key == "dz";
            return (step && pattern != "Linear") || (row.key == "count" && pattern == "Mirror") || (row.key == "angle" && pattern != "Circular")
                || (row.key == "offset" && pattern != "Mirror");
        }), rows.end());
    // Each extent mode keeps its own typed value in the shared value row, so
    // switching modes and back loses nothing. Away from Gas only Distance is
    // offered; a non-default mode still selected stays visible and refuses.
    const int mode = extentMode(rows);
    if (mode < 0)
        return rows;
    QString role, result, gap;
    for (const auto &row : rows) {
        if (row.key == "role")
            role = row.value;
        if (row.key == "result")
            result = row.value;
        if (row.key == "gap_energy")
            gap = row.value;
    }
    // CC-5 (Task 36): a Tube wall is a Wall that extends by a distance or
    // through all; its own rows show only for that result.
    const bool tube = result == tubeResult;
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const CommandField &row) {
        if (tubeRows.contains(row.key) && !tube)
            return true;
        if (row.key == "display_length" && mode != 3)
            return true;
        if (row.key == "fluid" && tube)
            return true;
        if (row.key == "distance" && tube && mode == 3)
            return true;
        if (row.key == "distance" && (mode == 5 || mode == 6))
            return true;
        if (row.key == "extent_to" && mode != 5)
            return true;
        return row.key == "gap_constant" && gap != "true";
    }), rows.end());
    for (auto &row : rows) {
        if (row.key == "role" && tube) {
            row.value = "Wall";
            row.choices = {"Wall"};
        }
        if (row.key == "extent" && tube)
            row.choices = mode == 0 || mode == 3 ? QStringList{extentChoices[0], extentChoices[3]} : QStringList{extentChoices[0], extentChoices[3], extentChoices[mode]};
        else if (row.key == "extent" && role != "Gas") {
            row.choices = QStringList{extentChoices[0], extentChoices[4], extentChoices[5], extentChoices[6]};
            if (!row.choices.contains(extentChoices[mode]))
                row.choices << extentChoices[mode];
        }
        if (row.key == "distance") {
            row.label = extentValueLabels[mode];
            const QString key = "distance|" + extentKeys[mode];
            row.value = typed.contains(key) ? typed.value(key) : extentDefault(opened.feature(commandContext.edited), mode);
        }
    }
    return rows;
}

QString CommandSession::value(const QString &key) const
{
    for (const auto &row : fields()) {
        if (row.key == key)
            return row.value;
    }
    return {};
}

void CommandSession::setValue(const QString &key, const QString &value)
{
    if (key == "distance") {
        const int mode = extentMode(fields());
        if (mode >= 0) {
            typed["distance|" + extentKeys[mode]] = value;
            return;
        }
    }
    typed[key] = value;
    if (commandKind == CommandKind::Revolve && key == "axis_source") {
        commandContext.axisRef = revolveAxisRef(opened, value);
        if (!commandContext.axisRef.isEmpty())
            commandContext.axisEntity = -1;
        if (commandContext.axisRef.isEmpty() && commandContext.axisEntity < 0)
            cleared.insert("axis");
        else
            cleared.remove("axis");
    }
}

bool CommandSession::beginGizmo()
{
    gizmoStart.clear();
    if ((commandKind != CommandKind::Move && commandKind != CommandKind::Rotate) || !opened.feature(commandContext.feature))
        return false;
    const QStringList keys = commandKind == CommandKind::Move ? QStringList{"dx", "dy", "dz"} : QStringList{"axis_x", "axis_y", "axis_z", "degrees"};
    const Evaluator evaluator(opened);
    for (const auto &key : keys) {
        const auto number = evaluator.value(value(key), nullptr);
        if (!number || !std::isfinite(*number))
            return false;
        gizmoStart[key] = *number;
    }
    return true;
}

bool CommandSession::beginHandle(const QString &key)
{
    handleStart.reset();
    // A volume or fill extent is not dragged; there is no inverse from a length.
    if (key == "distance" && extentMode(fields()) > 0)
        return false;
    const auto after = proposed(nullptr);
    if (!after)
        return false;
    for (const auto &handle : commandHandles(commandKind, *after, commandContext)) {
        if (handle.key == key) {
            handleStart = handle;
            return true;
        }
    }
    return false;
}

void CommandSession::dragHandle(double displacement)
{
    if (!handleStart)
        return;
    const double number = draggedHandleValue(*handleStart, displacement);
    const double value = handleStart->angular ? number : fromSI(Quantity::Length, Fluid::effectiveUnits(opened.units).length, number);
    setValue(handleStart->key, QString::number(value, 'g', 17));
}

void CommandSession::dragGizmo(int axis, double distanceSI, double degrees)
{
    if (axis < 0 || axis > 2 || gizmoStart.isEmpty())
        return;
    if (commandKind == CommandKind::Move) {
        const QString key = QStringList{"dx", "dy", "dz"}[axis];
        setValue(key, QString::number(gizmoStart.value(key) + fromSI(Quantity::Length, Fluid::effectiveUnits(opened.units).length, distanceSI), 'g', 17));
        return;
    }
    const auto old = QQuaternion::fromAxisAndAngle(float(gizmoStart.value("axis_x")), float(gizmoStart.value("axis_y")), float(gizmoStart.value("axis_z")), float(gizmoStart.value("degrees")));
    const auto rotation = QQuaternion::fromAxisAndAngle(axis == 0 ? 1.f : 0.f, axis == 1 ? 1.f : 0.f, axis == 2 ? 1.f : 0.f, float(degrees)) * old;
    QVector3D direction;
    float angle;
    rotation.getAxisAndAngle(&direction, &angle);
    if (direction.lengthSquared() == 0)
        direction = QVector3D(0, 0, 1);
    setValue("axis_x", QString::number(direction.x(), 'g', 17));
    setValue("axis_y", QString::number(direction.y(), 'g', 17));
    setValue("axis_z", QString::number(direction.z(), 'g', 17));
    setValue("degrees", QString::number(angle, 'g', 17));
}

QMap<QString, QString> CommandSession::values() const
{
    QMap<QString, QString> out;
    for (const auto &row : fields()) {
        if (row.type != CommandField::Selection)
            out[row.key] = row.value;
    }
    return out;
}

void CommandSession::setContext(const CommandContext &context)
{
    const Id newId = commandContext.newId;
    commandContext = context;
    if (commandContext.edited.isEmpty() && commandContext.newId.isEmpty())
        commandContext.newId = newId;
    if (!commandContext.sketch.isEmpty()) {
        cleared.remove("sketch");
        cleared.remove("profile");
    }
    if (commandContext.axisEntity >= 0 || !commandContext.axisRef.isEmpty()) {
        cleared.remove("axis");
        typed.remove("axis_source");
    }
}

void CommandSession::clearSelection(const QString &key)
{
    if (editing() && (key == "sketch" || key == "profile")) {
        cleared.insert("sketch");
        cleared.insert("profile");
    }
    if (key == "sketch") {
        commandContext.sketch.clear();
        commandContext.profileIndex = 0;
        commandContext.profileOpen = false;
    } else if (key == "profile") {
        commandContext.profileIndex = 0;
        commandContext.profileOpen = false;
    } else if (key == "axis") {
        commandContext.axisEntity = -1;
        commandContext.axisRef.clear();
        cleared.insert("axis");
        typed.remove("axis_source");
    } else if (key == "moving" || key == "first") {
        commandContext.faces.clear();
    } else if (key == "target" || key == "second") {
        if (commandContext.faces.size() > 1)
            commandContext.faces.resize(1);
    } else if (key == "tank") {
        commandContext.feature.clear();
    }
}

std::optional<FluidDesign> CommandSession::proposed(QString *why) const
{
    if (cleared.contains("sketch") || cleared.contains("axis")) {
        if (why)
            *why = cleared.contains("axis") ? "Choose a revolve axis" : "Choose a sketch profile";
        return std::nullopt;
    }
    return applyCommand(opened, commandKind, values(), commandContext, why);
}
}
