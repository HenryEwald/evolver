#pragma once
#include "fluiddesign.h"
#include <QUndoCommand>
#include <functional>

// MD-7: document edits have no engine or Author undo dependency.
class SetDesignCommand : public QUndoCommand {
public:
    SetDesignCommand(Fluid::FluidDesign &target, const Fluid::FluidDesign &before,
                     const Fluid::FluidDesign &after, const QString &text,
                     std::function<void()> changed, int mergeId = -1);
    void undo() override;
    void redo() override;
    int id() const override;
    bool mergeWith(const QUndoCommand *) override;
    const Fluid::FluidDesign &documentBefore() const { return before; }
    const Fluid::FluidDesign &documentAfter() const { return after; }
private:
    Fluid::FluidDesign &target;
    Fluid::FluidDesign before, after;
    std::function<void()> changed;
    int mergeId;
};
