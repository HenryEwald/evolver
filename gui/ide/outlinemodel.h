#pragma once
// Editor workspace (D-238, plan 5.1 and mockup legend 4, 5 and 7): the
// outline tree, the breadcrumb path and the folded-section summaries, built
// from an FeIndex and the text alone. No widget header: the panels show it.
#include "ide/feindex.h"

namespace Ide {

struct OutlineNode {
    QString icon;            // P parameter, ⚙ setting, # macro, C constraint, … (mockup)
    QString name, detail;
    int line=0, column=0;    // where a click puts the caret
    int endLine=0;           // last line the node covers (caret -> row)
    int symbol=-1;           // index into FeIndex::symbols, -1 for a group or a setting
    int errors=0;            // import errors inside the node
    QVector<OutlineNode> children;
    bool operator==(const OutlineNode &o) const {
        return icon==o.icon && name==o.name && detail==o.detail && line==o.line && column==o.column &&
               endLine==o.endLine && symbol==o.symbol && errors==o.errors && children==o.children;
    }
    bool operator!=(const OutlineNode &o) const { return !(*this==o); }
};

// Declarations (parameters, settings, macros, constraints, boundaries,
// quantities, method instances, attributes), then the element sections with
// counts and error counts, then read with its procedures.
QVector<OutlineNode> buildOutline(const FeIndex &, const QString &text);
// The deepest node path (indices from the top level) that holds `line`.
QVector<int> outlinePath(const QVector<OutlineNode> &, int line);

// "⋯ 12 vertices · 4 on constraint 1 · 4 fixed" for a section symbol.
QString foldSummary(const FeIndex &, int sectionSymbol);

// The breadcrumb path at a position: section, then element or block, then
// the token. Each crumb lists its siblings for the crumb's menu.
struct Crumb { QString text; int line=0, column=0; QVector<QPair<QString,QPair<int,int>>> siblings; };
QVector<Crumb> breadcrumbPath(const FeIndex &, int line, int column);
// "SOAPFILM · LINEAR · space dimension 3" (mockup crumb bar, right side).
QString shapeText(const ModelShape &);

}
