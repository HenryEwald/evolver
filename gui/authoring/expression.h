#pragma once

#include "modeldocument.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace Authoring {

// V06 visual expressions.  An Expr is the typed tree of one Evolver expression.
// It is a projection used to build, display, check and emit source; it is never
// evaluated here.  The isolated engine remains the only numerical authority,
// so a Number keeps its exact lexeme and is never rounded through binary64.
namespace Expressions {

enum class Kind {
    Hole,             // an unfilled operand left by a visual gesture
    Number,           // exact numeric lexeme
    String,           // quoted string literal, spelling retained
    Constant,         // pi, e, G
    Symbol,           // parameter or other user variable, by name
    InternalVariable, // compiled read-only/read-write internal variable
    Attribute,        // element attribute: bare, binding.attr or type[index].attr
    Unary,            // - + !
    Binary,           // arithmetic, comparison, boolean and datafile '='
    Conditional,      // cond ? then : else
    Call,             // registered math function
    Aggregate,        // sum/avg/max/min/count over an element generator
    Opaque,           // valid-looking text of a family not yet converted
    // V11: a user-defined function call name(args) and an array element
    // name[i][j].  Both are bound by name in the text; the program document
    // resolves the name through its scopes (src/command.yac FUNCTION_IDENT_,
    // ARRAYIDENT_ indexset).
    FunctionCall,
    ArrayElement
};

enum class ValueType { Unknown, Numeric, Boolean, String };

struct Expr {
    AuthorId authorId;
    Kind kind=Kind::Hole;
    // Canonical meaning: the lexeme for Number/String, operator or function
    // name for Unary/Binary/Call, symbol/variable/attribute name, aggregate
    // function, or the exact text of an Opaque region.
    QString text;
    // Source spelling when it differs from the canonical meaning, such as
    // `and` for `&&`, `mod` for `%` or `SIN` for `sin`.  Emission uses it.
    QString spelling;
    QString numberClass;  // Number: integer, real, hex or binary
    QString element;      // Attribute: vertex/edge/facet/body/facetedge when indexed
    QString qualifier;    // Attribute: aggregate binding name, as in ff.area
    QString generator;    // Aggregate: vertices/edges/facets/bodies/facetedges
    QString binding;      // Aggregate: optional element name
    bool hasPredicate=false;
    QString coverageId;   // Opaque: the authoring coverage row that owns it
    int begin=-1,end=-1;  // character span in the imported text, when imported
    // Unary [operand]; Binary [left,right]; Conditional [test,then,else];
    // Call and FunctionCall [arguments]; Attribute [index] when indexed;
    // Aggregate [body] or [body,predicate]; ArrayElement [indices].
    QVector<Expr> children;
};

// ---- catalog --------------------------------------------------------------
struct FunctionInfo { QString name; int arity=1; QString token; QString summary; };
struct OperatorInfo {
    QString op, label; int precedence=0; bool binary=true; bool rightAssociative=false;
    ValueType result=ValueType::Numeric; QString summary;
};
struct AttributeInfo { QString name; QStringList elements; QString summary; };
struct SymbolInfo { QString name; QString category; QString summary; bool mutableValue=false; };

const QList<FunctionInfo> &unaryFunctions();   // src/datafile.lex mathfunc_keywords
const QList<FunctionInfo> &binaryFunctions();  // src/datafile.lex mathfunc2_keywords
const QList<OperatorInfo> &operators();
const QList<AttributeInfo> &attributes();
const QList<SymbolInfo> &constants();
const QList<SymbolInfo> &internalVariables();  // V06 subset; V06a closes the table
const QStringList &aggregateFunctions();
const QStringList &elementGenerators();         // plural generator words
QString elementOfGenerator(const QString &generator);   // facets -> facet
const FunctionInfo *findFunction(const QString &name);
const OperatorInfo *findOperator(const QString &op,bool binary);
const AttributeInfo *findAttribute(const QString &name);
// Keywords recognized as expression families not converted in V06, with the
// coverage row that owns them.  They import as labelled Opaque nodes.
QString deferredFamily(const QString &keyword);

// ---- context --------------------------------------------------------------
struct Context {
    // V07 adds BoundaryComponent: one coordinate function x_i(p1..pk) of a
    // parametric boundary, read by src/lexinit2.c read_boundary() with
    // boundary_expr_flag set so p1..p9 are the boundary's own parameters.
    // V08-01 adds MethodIntegrand: a method instance's scalar, vector or form
    // integrand component, parsed with exparse(SDIM) (or 2*SDIM for
    // SPEC_EXTRADIM methods), so coordinates x1..xN are in scope.
    enum Where { Command, DatafileValue, ConstraintFormula, BoundaryComponent,
                 MethodIntegrand } where=Command;
    QStringList parameters;        // declared user symbols in scope
    bool allowUnknownSymbols=false; // report an unknown name as a warning only
    int spaceDimension=0;          // coordinates x1..xN exist when N>0 (0: unchecked)
    int boundaryParameters=0;      // BoundaryComponent: p1..pk are in scope
    int integrandCoordinates=0;    // MethodIntegrand: coordinates in scope (0: spaceDimension)
    // V10: element scopes that enclose the expression, outermost first, as
    // (binding name, element).  A program foreach, set or element operation
    // opens one; the name may be empty.  Inside, bare attributes refer to the
    // innermost element and name.attr to the named one, exactly as the
    // engine's element_gen scope (src/command.yac) resolves them.
    QVector<QPair<QString,QString>> elements;
    // V11: user-defined functions (name, argument count) and arrays (name,
    // number of dimensions) in scope.  A name absent here is reported as an
    // unknown function or array (a warning with allowUnknownSymbols).
    QVector<QPair<QString,int>> functions;
    QVector<QPair<QString,int>> arrays;
};

// V07 domain helpers.  A coordinate name (x, y, z, w or xN) gives its 1-based
// axis, anything else 0; a boundary parameter (p1..p9, exactly as the lexer's
// PARAM_ token) gives its index, anything else 0.
int coordinateIndex(const QString &name);
int boundaryParameterIndex(const QString &name);
// Replace every boundary parameter symbol pN with a copy of values[N-1],
// leaving the rest of the tree untouched.  Used to state a boundary point as
// exact expressions; nothing is evaluated.
Expr substituteBoundaryParameters(const Expr &expr,const QVector<Expr> &values);

// ---- construction helpers -------------------------------------------------
Expr hole();
Expr number(const QString &lexeme);
Expr string(const QString &quotedLexeme);
Expr constant(const QString &name);
Expr symbol(const QString &name);
Expr internalVariable(const QString &name);
Expr attribute(const QString &name,const QString &qualifier={});
Expr elementAttribute(const QString &element,Expr index,const QString &name);
Expr unary(const QString &op,Expr operand);
Expr binary(const QString &op,Expr left,Expr right);
Expr conditional(Expr test,Expr then,Expr otherwise);
Expr call(const QString &function,QVector<Expr> arguments);
Expr aggregate(const QString &function,const QString &generator,Expr body,
               std::optional<Expr> predicate={},const QString &binding={});
Expr functionCall(const QString &name,QVector<Expr> arguments);   // V11
Expr arrayElement(const QString &name,QVector<Expr> indices);     // V11
void assignIds(Expr &expr);   // fills every missing AuthorId

// ---- literals ---------------------------------------------------------------
// Classifies a numeric lexeme exactly as src/datafile.lex tokenizes it:
// integer, real (with [DdEe] exponent), 0x hex or [01]+[Bb] binary.  Returns an
// empty string for text that is not one numeric token.
QString classifyNumber(const QString &lexeme);
int significantDigits(const QString &lexeme);

// ---- import, emission, display, validation --------------------------------
struct ParseResult {
    std::optional<Expr> expr;
    QList<Diagnostic> diagnostics;   // syntax errors; empty on success
    int errorOffset=-1;
};
ParseResult parse(const QString &text,const Context &context={});

// Canonical readable Evolver source with the minimum parentheses that the
// src/command.yac precedence table requires.  Literal and keyword spellings
// are retained.  `listSafe` wraps a non-atomic result in parentheses so it can
// stand as one item of a whitespace-separated datafile list.
QString emitSource(const Expr &expr,bool listSafe=false);
// Human formula (Unicode operators, function notation) for display only.
QString display(const Expr &expr);
// One line per node, for trees, logs and evidence.
QString describe(const Expr &expr);
bool structurallyEqual(const Expr &left,const Expr &right);

ValueType typeOf(const Expr &expr);
QString typeName(ValueType type);
// Guidance only: arity, operand types, attribute scope, generator, literals
// and holes.  The Evolver parser remains the final authority.
QList<Diagnostic> validate(const Expr &expr,const Context &context={});
bool hasErrors(const QList<Diagnostic> &diagnostics);
QStringList opaqueCoverage(const Expr &expr);

// Path addressing for visual editing: child indices from the root.
using Path=QVector<int>;
const Expr *at(const Expr &root,const Path &path);
Expr *at(Expr &root,const Path &path);

// ---- visual editing session -------------------------------------------------
// A field editor for one expression.  Each gesture is one bounded entry in its
// own history, like typing in a line edit before the field is committed; the
// author document receives one entry when the result is committed to a field.
class Builder {
public:
    Builder();
    const Expr &root() const { return states[cursor].root; }
    const Path &selection() const { return states[cursor].selection; }
    const Expr *selected() const { return at(root(),selection()); }
    void select(const Path &path);

    void reset(Expr root,const QString &action="New expression");
    bool replaceSelected(Expr node,const QString &action);
    bool setLiteral(const QString &lexeme);             // Number in place of selection
    bool wrapUnary(const QString &op);                   // selection becomes the operand
    bool wrapBinary(const QString &op,bool selectionOnLeft=true); // other side a hole
    bool wrapCall(const QString &function);             // selection is the first argument
    bool wrapConditional();                             // selection is the test
    bool wrapAggregate(const QString &function,const QString &generator,
                       const QString &binding={},bool withPredicate=false);
    // V11: the selection becomes the first argument of a user function
    // (the others are holes), or the first index of an array element.
    bool wrapFunctionCall(const QString &name,int arity);
    bool wrapArrayElement(const QString &name,int dimensions);
    bool clearSelected();                               // back to a hole
    bool importText(const QString &text,const Context &context,QList<Diagnostic> *diagnostics);
    bool selectNextHole();

    QString source(bool listSafe=false) const { return emitSource(root(),listSafe); }
    bool canUndo() const { return cursor>0; }
    bool canRedo() const { return cursor+1<states.size(); }
    bool undo();
    bool redo();
    int historySize() const { return states.size(); }
    QStringList history() const;

private:
    struct State { Expr root; Path selection; QString action; };
    QVector<State> states;
    int cursor=0;
    void push(Expr root,Path selection,const QString &action);
};

} // namespace Expressions
} // namespace Authoring
