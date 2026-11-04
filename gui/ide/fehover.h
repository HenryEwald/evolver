#pragma once
// Editor workspace (D-238, plan 5.5): hover records and the structure help
// of shaped declaration blocks, as markup-free data for the popups. The
// shapes are src/lexinit2.c read_constraint/read_boundary and
// read_instance_attr as recorded in doc/datafile.htm; nothing is evaluated.
#include "ide/feindex.h"

namespace Ide {

struct BlockPart { QString name; bool present=false; };
struct BlockShape {
    bool valid=false;
    QString title;           // "boundary 2 parameters 1"
    QString help;            // what the block needs here (dimension, parameters)
    int headerLine=-1, endLine=-1;
    QVector<BlockPart> parts;
    bool complete() const { for(const auto &p:parts) if(!p.present) return false; return true; }
};
// The block around `line` in the header (constraint, boundary, quantity,
// method_instance), read from the text so it follows typing at once.
BlockShape blockShape(const FeIndex &, const QString &text, int line);

}
