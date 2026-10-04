#pragma once

#include "modeldocument.h"

#include <QHash>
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
    ArrayElement,
    // 21g: a built-in matrix or special function (src/command.yac rexpr
    // rules MATRIX_INVERSE_, MATRIX_DETERMINANT_, DOT_, SIZEOF_, IS_DEFINED_,
    // VALID_ELEMENT_, VALID_CONSTRAINT_, VALID_BOUNDARY_ and USERFUNC_), and
    // a whole array named as the operand of one (the grammar's arraylvalue).
    Special,
    ArrayName,
    // 21h: a string expression of src/command.yac stringexpr other than one
    // quoted literal.  `text` names the form: "concat" (adjacent quoted
    // literals, the grammar's quotation_concat; children the literals),
    // "sprintf" (children [format, values...]), or a string keyword leaf:
    // "date_and_time", "datafilename", "warning_messages", "transform_expr".
    // A keyword's spelling is kept.
    StringExpr,
    // 21h: a user string variable read by name (the lexer's STRINGGLOBAL_).
    StringVariable,
    // 21i: one element, as src/command.yac `single` names it, used as the
    // element of an attribute.  `text` is the form: "name" (an element
    // name bound by an enclosing foreach or aggregate, in `qualifier`),
    // "indexed" (type[index]; children [index]) or "sub" (an indexed
    // subelement of another element, parent.type[index]; children
    // [parent, index]).  `element` is the element type (for "name" the
    // binding's type when known) and `spelling` the type word as written.
    ElementRef,
    // 21i: an indexed attribute (the grammar's `ggetattrib indexset`):
    // children [attribute, index, index...], such as vv.newx[2] or x[1].
    IndexedAttribute,
    // 21i: a named quantity, method instance or optimizing parameter value
    // (src/command.yac rexpr QUANTITY_NAME_ '.' ..., METHOD_NAME_ '.' ...,
    // TOTAL_ QUANTITY_NAME_ and IDENT_ '.' DELTA_/SCALE_).  `qualifier` is
    // the name as written, `text` the canonical attribute (value, modulus,
    // pressure, target, tolerance, volconst, fixed, energy, info_only,
    // conserved, pdelta, pscale) with its spelling in `spelling`, and
    // `generator` the `total` keyword as written for `total name` (text is
    // then "value").  `element` is "quantity", "method_instance" or
    // "parameter" when the name is known, else empty.
    QuantityValue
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
    QString generator;    // Aggregate: vertices/edges/facets/bodies/facetedges;
                          // 21g valid_element: the element word as written
    QString binding;      // Aggregate: optional element name
    bool hasPredicate=false;
    // 21v: Aggregate over the subelements of one element (vv.edges,
    // edge[i].vertex, ff.vertex[1].edges): its last child is that element, an
    // ElementRef read outside the aggregate's scope.  With an empty
    // `generator` the aggregate runs over that one element itself.
    bool hasOrigin=false;
    QString coverageId;   // Opaque: the authoring coverage row that owns it
    int begin=-1,end=-1;  // character span in the imported text, when imported
    // Unary [operand]; Binary [left,right]; Conditional [test,then,else];
    // Call and FunctionCall [arguments]; Attribute [index] when indexed;
    // Aggregate [body] or [body,predicate], then 21v [origin]; ArrayElement [indices].
    // Special: its operands in source order (valid_element [index], with
    // `element` the canonical element type; usrN none, `text` the lexeme).
    QVector<Expr> children;
};

// ---- catalog --------------------------------------------------------------
struct FunctionInfo { QString name; int arity=1; QString token; QString summary; };
struct OperatorInfo {
    QString op, label; int precedence=0; bool binary=true; bool rightAssociative=false;
    ValueType result=ValueType::Numeric; QString summary;
};
// A built-in element attribute: one src/command.yac getattrib rule (and the
// predefined vertexnormal and constraint-list extra attributes), with the
// element types the engine reads it for, measured on the CLI for every
// element type (21i, planning/gui/validation/21i-references).  `token` is the
// lexer token, `spellings` every src/datafile.lex spelling of it, `error` the
// engine error for another element type and `dimensions` the number of
// indexes an array attribute takes (0: a scalar; vertexnormal and the
// constraint lists are arrays).
struct AttributeInfo {
    QString name; QStringList elements; QString summary;
    QString token; QStringList spellings; QString error; int dimensions=0; QString note;
    QString helpFile, helpAnchor;
};
// 21i: an attribute of a named quantity, method instance or optimizing
// parameter (`owners` lists which), read as name.attribute.  `datafile`
// tells whether a datafile value may read it (measured: `.value` ends the
// CLI in a parameter value and never finishes in a constraint formula).
struct QuantityAttributeInfo {
    QString name; QStringList owners; QString summary;
    QString helpFile, helpAnchor; bool datafile=true;
};
// 21i: a user extra attribute (`define vertex attribute newx real[3]`):
// its element type, number of indexes and data type.
struct ExtraAttributeInfo { QString name; QString element; int dimensions=0; QString type; };
struct SymbolInfo {
    QString name; QString category; QString summary; bool mutableValue=false;
    // 21f: internal variables only.  `mutability` is read_only, read_write or
    // set_only (assignable but not readable in an expression); `canonical`
    // names the variable an alias spelling means; `guard` the build the
    // name needs (empty: every build); `note` a measured engine warning;
    // `volatileValue` a value that changes between reads (random, clock).
    QString mutability; QString canonical; QString guard; QString note;
    bool volatileValue=false;
    QString helpFile, helpAnchor;   // doc/<helpFile>#<helpAnchor>
};
// 21f: a src/datafile.lex colornames entry: the integer the lexer reads,
// the canonical name of that integer and a display swatch (#rrggbb; empty
// for clear).
struct ColorInfo { QString name; int value=0; QString canonical; QString summary; QString swatch; };

// 21g: a built-in matrix or special function.  `operands` names each
// operand's kind in order: "array" (a whole array, the grammar's
// arraylvalue), "numeric", "string", "sized" (sizeof: an array, an array
// extra attribute or a string), "element" (valid_element: type[index]).
// `statement` marks matrix_multiply, a command (src/command.yac vcommand)
// that is a Program block, not a value.  `errors` are the engine errors the
// checks cite, measured on the CLI.
struct SpecialInfo {
    QString name; QString token; QStringList operands; bool infix=false; bool statement=false;
    ValueType result=ValueType::Numeric; QString summary; QString errors;
    QString helpFile, helpAnchor;
};
// 21g: a src/userfunc.c user function of this build, read as `usrN`.
struct UserFunctionInfo { int number=0; QString name; QString formula; QString summary; };
// 21h: a string expression form (Kind::StringExpr).  `token` is the lexer's
// token; `formatArgument` whether the engine's sprintf/printf accepts it as
// a %s value (src/evalmore.c accepts a literal, a string variable, sprintf
// without values, date_and_time and datafilename; measured ERROR 3111 for
// the others); `volatileValue` a value that changes between reads.
struct StringFormInfo {
    QString name; QString token; QString label; QString summary; bool formatArgument=true;
    bool volatileValue=false; QString helpFile, helpAnchor;
};
// 21h: one conversion of an sprintf format, as src/evalmore.c reads it: a
// '%' then every character up to the first letter, which is the conversion.
struct FormatConversion {
    enum Class { String, Integer, Real, Unrecognized, Incomplete } kind=Unrecognized;
    int begin=0, end=0;   // in the decoded format text
    QString text;         // the conversion as written, such as %-69s
};

const QList<FunctionInfo> &unaryFunctions();   // src/datafile.lex mathfunc_keywords
const QList<FunctionInfo> &binaryFunctions();  // src/datafile.lex mathfunc2_keywords
const QList<OperatorInfo> &operators();
const QList<AttributeInfo> &attributes();
const QList<SymbolInfo> &constants();
const QList<SymbolInfo> &internalVariables();  // 21f: all 104 src/datafile.lex internal_variables
const SymbolInfo *findInternalVariable(const QString &name);   // any case, aliases included
// 21f: why `name := value` is refused by the engine (empty when it is
// accepted); `warning` receives a measured engine warning the assignment gives.
QString internalAssignmentProblem(const SymbolInfo &info,const QString &spelling={},QString *warning=nullptr);
const QList<ColorInfo> &colors();               // 21f: src/datafile.lex colornames
const ColorInfo *findColor(const QString &name);
Expr color(const QString &name);                // a color name as a Constant node
const QList<SpecialInfo> &specialFunctions();   // 21g: the nine keywords of expr.matrix and expr.misc
const SpecialInfo *findSpecial(const QString &name);   // any case
// 21w: the element creation functions new_vertex, new_edge, new_facet and
// new_body (Special nodes; each returns the new element's id).
const QList<SpecialInfo> &creationFunctions();
const SpecialInfo *findCreation(const QString &name);   // any case
// 21g: the user functions this build's src/userfunc.c provides (usr1, usr2).
const QList<UserFunctionInfo> &userFunctions();
// The number a `usrN` lexeme reads as (src/datafile.lex: case-sensitive
// "usr" then digits only, atoi), or -1 when the text is not one.
int userFunctionNumber(const QString &lexeme);
// The contexts in which the engine evaluates a user function with the
// coordinates it needs (measured: a command, a parameter value and an
// aggregate crash the CLI with an access violation).
bool userFunctionContext(int where);
// 21g construction: a special function with its operands, and a whole-array
// operand.  `element` is valid_element's element word.
Expr special(const QString &name,QVector<Expr> operands,const QString &element={});
Expr arrayName(const QString &name);
Expr userFunction(const QString &lexeme);
// 21h: the string expression forms and the string construction helpers.
const QList<StringFormInfo> &stringForms();     // concat, sprintf and the four keywords
const StringFormInfo *findStringForm(const QString &name);   // any case
Expr concat(QVector<Expr> literals);            // adjacent quoted literals
Expr sprintfExpr(Expr format,QVector<Expr> values,const QString &spelling={});
Expr stringKeyword(const QString &name);        // date_and_time, datafilename, ...
Expr stringVariable(const QString &name);
// The text a quoted literal stands for, with src/evalmore.c reduce_string's
// escapes applied (\n \t \b \r \\ \q, and \c for any other c).
QString decodeString(const QString &quotedLexeme);
// A quoted literal for plain text.  A quote is written \q (the manual's
// escape); a backslash is written \\.
QString quoteText(const QString &text);
// The text a format expression stands for, when it is fixed at authoring
// time (a literal or adjacent literals); std::nullopt otherwise.
std::optional<QString> constantString(const Expr &expr);
// The conversions of a decoded format, as the engine reads them (%% is a
// literal percent; %0.0s and %.0s are removed first).
QVector<FormatConversion> formatConversions(const QString &format);
// 21i: quantity and parameter attributes, and the relative element rules.
const QList<QuantityAttributeInfo> &quantityAttributes();
const QuantityAttributeInfo *findQuantityAttribute(const QString &name);   // any case
// Why `parent.child[i]` names no element (src/yexparse.c INDEXED_SUBTYPE_,
// errors 1418-1423 as measured), or empty when the engine accepts it.
QString subelementIndexProblem(const QString &parent,const QString &child);
// 21i construction.  quantityValue(name, attribute) is name.attribute;
// totalValue(name) is `total name` (`keyword` its spelling).
Expr quantityValue(const QString &name,const QString &attribute);
Expr totalValue(const QString &name,const QString &keyword="total");
Expr elementName(const QString &binding,const QString &element={});
Expr indexedElement(const QString &element,Expr index);
Expr subelement(Expr parent,const QString &element,Expr index);
// An attribute of an element: `vertex[1].x` and `ff.x` keep their V06/V10
// forms; a subelement gives the relative form.
Expr attributeOf(Expr element,const QString &name);
Expr indexedAttribute(Expr attribute,QVector<Expr> indices);
// The element type an ElementRef names (empty when unknown).
QString elementTypeOf(const Expr &ref);
// The extra attributes a datafile or command text defines with
// `define <type> attribute <name> <datatype>[dims]...` (src/command.yac
// defextra, the datafile's define lines), in order; comments are skipped.
QVector<ExtraAttributeInfo> extraAttributesIn(const QString &text);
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
    // 21p adds QuantityFunction: a compound quantity's `function` (src/lexinit2.c
    // read_named_quantity() FUNCTION_, exparse(0)): no coordinates, and the
    // values of method instances and quantities declared above it.
    enum Where { Command, DatafileValue, ConstraintFormula, BoundaryComponent,
                 MethodIntegrand, QuantityFunction } where=Command;
    QStringList parameters;        // declared user symbols in scope
    bool allowUnknownSymbols=false; // report an unknown name as a warning only
    QString representation;       // empty: unknown; string, soapfilm or simplex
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
    // 21h: user variables that hold a string here (the lexer reads their
    // name as STRINGGLOBAL_).  Such a name imports as a StringVariable.
    QStringList strings;
    // 21i: the named quantities and method instances the engine or the
    // model knows (the lexer reads them as QUANTITY_NAME_ / METHOD_NAME_),
    // and the user extra attributes.  A name absent here is still accepted
    // as name.value (a warning with allowUnknownSymbols).
    QStringList quantities;
    QStringList methodInstances;
    QVector<ExtraAttributeInfo> extraAttributes;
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
// 21v: an aggregate over the subelements of `origin` (an ElementRef), or over
// `origin` itself when `generator` is empty.  aggregateElement() is the
// element type an aggregate generates (empty when unknown).
Expr aggregateOf(const QString &function,Expr origin,const QString &generator,Expr body,
                 std::optional<Expr> predicate={},const QString &binding={});
const Expr *aggregateOrigin(const Expr &aggregate);
QString aggregateElement(const Expr &aggregate);
// 21v: on_constraint, hit_constraint, on_boundary, on_quantity and
// on_method_instance: a Special node whose children are [argument] and, with
// `hasOrigin`, the ElementRef it tests (ee.on_constraint 1).  The argument is
// a number or a name (a constraint, boundary, quantity or method instance).
bool membershipTest(const QString &name);
Expr membershipOf(const QString &keyword,Expr argument,std::optional<Expr> element={});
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
// 21c: the same emission, except that a node equal to one in `kept` (by
// AuthorId, with the same structure) is written as its kept text: the
// spacing and inner parentheses it was imported with.  A changed node is
// canonical around its unchanged children, so one subexpression edit changes
// only that subexpression's text.
QString emitPreserving(const Expr &expr,const QHash<AuthorId,QPair<Expr,QString>> &kept,bool listSafe=false);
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
    // 21g: the selection becomes the first operand of a special function
    // (the index for valid_element, whose element type is `element`); the
    // other operands are holes.  usrN replaces the selection.
    bool wrapSpecial(const QString &name,const QString &element={});
    // 21w: new_vertex/new_edge/new_facet with the selection as the first
    // operand and `operands` in all; new_body replaces the selection.
    bool wrapCreation(const QString &name,int operands=0);

    // 21h: a string form at the selection.  sprintf takes the selection as
    // its format and adds one empty value per conversion of a fixed format;
    // concat takes the selection as its first literal and adds an empty
    // second; a keyword replaces the selection.  addOperand() appends an
    // empty value (or literal) to the sprintf or concat that is selected or
    // encloses the selection.
    bool wrapString(const QString &form);
    bool addOperand();
    // 21i: element paths of the selected attribute.  ofElement() gives the
    // selected attribute (or the attribute of a selected indexed attribute)
    // the element `ref` (a name, type[index] or subelement); throughSubelement
    // inserts one step `.type[<index>]` after its element, the index a hole;
    // addAttributeIndex() indexes the selected attribute (or adds one more
    // index), the index a hole.
    bool ofElement(Expr ref);
    bool throughSubelement(const QString &element);
    bool addAttributeIndex();
    bool clearSelected();                               // back to a hole
    bool importText(const QString &text,const Context &context,QList<Diagnostic> *diagnostics);
    bool selectNextHole();

    QString source(bool listSafe=false) const { return emitSource(root(),listSafe); }
    // 21c: the text with every node still as imported by importText() kept
    // in its imported spelling.
    QString preservingSource(bool listSafe=false) const { return emitPreserving(root(),spelled,listSafe); }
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
    QHash<AuthorId,QPair<Expr,QString>> spelled;   // 21c: imported node -> its text
    void push(Expr root,Path selection,const QString &action);
};

} // namespace Expressions
} // namespace Authoring
