#pragma once
// Editor workspace (D-238, plan 5.5): hover records and the structure help
// of shaped declaration blocks, as markup-free data for the popups. The
// shapes are src/lexinit2.c read_constraint/read_boundary and
// read_instance_attr as recorded in doc/datafile.htm; nothing is evaluated.
#include "ide/feindex.h"
#include "ide/manualindex.h"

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
// Task 16: one hover card. `rows` are (label, value) pairs; `state` marks a
// row that holds (1), fails (-1) or warns (2). The session row exists only
// when the caller says the text is in sync with the session (IDE-6).
struct HoverRow { QString label, value; int state=0; };
struct HoverRecord {
    bool valid=false;
    QString kind;            // element, symbol, macro, keyword, method
    QString title, subtitle;
    QVector<HoverRow> rows;
    QStringList footerActions;   // "Go to definition|F12": the action and its key
    QString manualAnchor;    // "commands.htm#hessian"
    Range range;             // the token the card is about
};
HoverRecord hoverAt(const FeIndex &,const QString &text,int line,int column,const ManualIndex *manual,
                    bool inSync=false,const QString &sessionValue=QString());
// The keyword, command or attribute under a position, for F1 (empty if none).
QString keywordAt(const QString &text,bool script,int line,int column);

// The block around `line` in the header (constraint, boundary, quantity,
// method_instance), read from the text so it follows typing at once.
BlockShape blockShape(const FeIndex &, const QString &text, int line);

}
