#pragma once
// Editor workspace (D-238, IDE-3b): the debounced whole-file analysis. It
// runs Authoring::SourceDocument::importRoot on the text and its own section
// scan over FeLexer lines, so a text the importer refuses still has sections,
// rows, labels and references. Labels and references are the integers the
// file states (src/lexinit.c read_vertices/read_edges/read_faces/read_bodies);
// nothing here evaluates an expression (IDE-2).
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

enum class SymbolKind { Parameter, Macro, Constraint, Boundary, Quantity, MethodInstance,
    ExtraAttribute, Procedure, Function, Variable, Vertex, Edge, Face, Body, Section, File };
struct Range { int line=0, column=0, endLine=0, endColumn=0; };   // 0-based, UTF-16 columns
inline bool rangeContains(const Range &r,int line,int column)
{
    if(line<r.line || line>r.endLine) return false;
    if(line==r.line && column<r.column) return false;
    if(line==r.endLine && column>r.endColumn) return false;
    return true;
}
// `value` is the declared value text: a parameter's value, a macro's body, a
// constraint's formula, a quantity's definition (never evaluated).
struct Symbol { SymbolKind kind; QString name; Range definition; Range selection; QString detail; int parent=-1; QString value; };
struct Reference { int symbol; Range range; bool negative=false; QString role; };  // role: tail, head, edge, face, vertex, use
// One element row: `refs` are the signed labels it lists (an edge's tail and
// head, a face's edges or a simplex face's vertices, a body's faces), in order.
struct ElementRow { SymbolKind type; int label; int line; int symbol; QVector<int> refs; QStringList attributes; };
struct ModelShape { QString representation="soapfilm"; QString order="linear"; int lagrangeOrder=1; int spaceDimension=3; };
struct IndexDiagnostic { int severity; QString code; QString message; Range range; };   // severity 0 error, 1 warning

class FeIndex {
public:
    static FeIndex build(const QString &text, const QString &path, bool script, quint64 revision);
    quint64 revision=0;
    bool script=false;                           // built as a .cmd script (command language throughout)
    ModelShape shape;
    QVector<Symbol> symbols; QVector<Reference> references; QVector<ElementRow> rows;
    QVector<IndexDiagnostic> diagnostics;            // import diagnostics mapped to ranges
    QVector<QPair<QString,QString>> includes;        // spelling, resolved path
    int symbolAt(int line, int column) const;        // definition or reference under a position, -1 if none
    QVector<int> referencesTo(int symbol) const;     // indices into references
    int findElement(SymbolKind type, int label) const;   // index into rows, -1 if none
    int findSymbol(SymbolKind kind, const QString &name) const;   // index into symbols, -1 if none
};

}
