#include "commandsession.h"
#include "../authoring/modeldocument.h"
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
    if (cleared.contains("sketch")) {
        if (why)
            *why = "Choose a sketch profile";
        return std::nullopt;
    }
    return applyCommand(opened, commandKind, values(), commandContext, why);
}
}
