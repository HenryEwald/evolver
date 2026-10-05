#include "designcommands.h"
SetDesignCommand::SetDesignCommand(Fluid::FluidDesign &t, const Fluid::FluidDesign &b,
    const Fluid::FluidDesign &a, const QString &text, std::function<void()> c, int m)
    : QUndoCommand(text), target(t), before(b), after(a), changed(std::move(c)), mergeId(m) {}
void SetDesignCommand::undo() { target=before; changed(); }
void SetDesignCommand::redo() { target=after; changed(); }
int SetDesignCommand::id() const { return mergeId; }
bool SetDesignCommand::mergeWith(const QUndoCommand *command)
{
    const auto other=dynamic_cast<const SetDesignCommand *>(command);
    if(!other || &target!=&other->target || mergeId<0 || mergeId!=other->mergeId ||
       after.serialize()!=other->before.serialize()) return false;
    after=other->after; return true;
}
