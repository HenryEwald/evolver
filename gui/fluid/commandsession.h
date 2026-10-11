// gui/fluid/commandsession.h
// The widget-free state behind one CommandDialog (R5): the document the
// dialog opened on, the values typed so far and the picked selections. It
// only ever proposes a design; the Shell commits it through applyDesignEdit.
#pragma once
#include "designcommandmodel.h"
#include "commandhandles.h"
#include <QMap>
#include <QSet>
#include <optional>
namespace Fluid {
class CommandSession {
public:
    // A created record gets a fixed newId here, so every preview and the
    // commit build the same document.
    CommandSession(CommandKind, const FluidDesign &before, const CommandContext &);
    CommandKind kind() const { return commandKind; }
    QString title() const;
    QString iconName() const;
    bool editing() const { return !commandContext.edited.isEmpty(); }
    const FluidDesign &before() const { return opened; }
    const CommandContext &context() const { return commandContext; }
    // The rows, valued from the typed text where there is some.
    QVector<CommandField> fields() const;
    QString value(const QString &key) const;
    void setValue(const QString &key, const QString &value);
    // What applyCommand receives: every non-selection field, typed or default.
    QMap<QString, QString> values() const;
    // A new pick; typed values of fields that still exist are kept.
    void setContext(const CommandContext &);
    // The selection box's x: forgets what that box holds. In edit mode the record's own sketch
    // would otherwise show through, so the box stays empty and proposed() refuses until a re-pick.
    void clearSelection(const QString &key);
    bool beginGizmo();
    void dragGizmo(int axis, double distanceSI, double degrees);
    bool beginHandle(const QString &key);
    void dragHandle(double displacement);
    // The design after the command, or nothing with the reason in `why`.
    // Never changes before().
    std::optional<FluidDesign> proposed(QString *why) const;
private:
    CommandKind commandKind;
    FluidDesign opened;
    CommandContext commandContext;
    QMap<QString, QString> typed;
    QSet<QString> cleared;      // selection keys emptied with x in edit mode, until picked again
    QMap<QString, double> gizmoStart;
    std::optional<CommandHandle> handleStart;
};
QString commandIconName(CommandKind);
}
