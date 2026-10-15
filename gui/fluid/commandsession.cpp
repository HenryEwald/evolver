#include "commandsession.h"
#include "../authoring/modeldocument.h"
#include "units.h"
#include "evaluator.h"
#include <QQuaternion>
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

QVector<CommandField> CommandSession::fields() const
{
    auto rows = commandFields(commandKind, opened, commandContext);
    for (auto &row : rows) {
        if (row.type != CommandField::Selection && typed.contains(row.key))
            row.value = typed.value(row.key);
        if (row.type == CommandField::Selection && cleared.contains(row.key))
            row.value.clear();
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
    typed[key] = value;
    if (commandKind == CommandKind::Revolve && key == "axis_source") {
        commandContext.axisRef.clear();
        for (const auto &axis : opened.axes)
            if (axis.name == value)
                commandContext.axisRef = axis.id;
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
