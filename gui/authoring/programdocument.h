#pragma once

#include "modeldocument.h"
#include "sourceimport.h"

#include <QByteArray>
#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <optional>

namespace Authoring {

// V09 program IR, extended by V10 with nested control flow and element
// selectors.  A ProgramDocument is an ordered top-level block of statements
// plus the variables those statements assign.  Order is semantic: statements
// are emitted, and therefore executed by Evolver, exactly in tree order.
// Nothing here evaluates a statement; the emitted source runs as one ordinary
// Evolver program (`read` of a command file, or a datafile read section) and
// the interpreter is the only execution authority.
//
// V09 statement kinds are the top level of the `program.sequence`,
// `program.variables` and `program.io` rows plus registry operation blocks
// (`program.action_blocks`).  V10 adds compound and repeated blocks, if/else,
// while, do-while, for and foreach loops, break and continue
// (`program.sequence`, `program.if`, `program.loops`, `program.flow`), and the
// element generator, set/unset, element-attribute assignment and element
// operation blocks of `program.selectors` and `program.element_ops`.
// V11 adds procedure and function definition blocks with typed parameters,
// return, procedure call blocks, local variables, array definitions and
// array-element assignment (`program.procedures`, `program.functions`,
// `program.variables`, `program.arrays`, `program.flow`), with user function
// calls and array elements as expression nodes.  Every name a block declares
// is an entity bound by AuthorId; the validator resolves every name through
// the engine's scopes (measured, D-074).  The rest of the selector and
// mutation grammar is card V10a; remaining V11a scope was split among
// phase-21 cards. 21y types procedure and function prototypes.
//
// V12 (D-075) imports program text (programsource.h): a later procedure or
// function definition of the same name is a redefinition bound to the same
// entity; command definitions `name := { ... }` and single-letter
// redefinitions `x :::= { ... }` are Command blocks called without an
// argument list; and valid built-in syntax the IR does not model yet is an
// Opaque block that keeps its exact text and names the coverage row (and so
// the continuation card) that owns it.  Opaque blocks never count as visual
// coverage.
// 21y adds permanent command blocks (`name ::= { ... }`) and a typed
// prototype flag on procedure/function blocks.
// 21z adds errprintf and binary_printf as printf variants, output
// redirection of print and printf blocks, and abort and quit blocks
// (`program.io`, `program.flow`).
// 21aa adds file and system command blocks, exec, backquoted commands
// before an assigned value, redirection of any simple command, whole-model
// list reports, the graphics output menu with its answers and the
// subcommand prompt (`program.files`, `program.exec`,
// `program.action_blocks`).

// A named entity of the program.
//   global     a global variable or array; created by its first assignment or
//              define (the engine creates it when it parses the block)
//   local      declared by a `local` block; in scope from there to the end of
//              the enclosing block (src/command.yac add_local_var)
//   parameter  an argument of a procedure or function; in scope in its body
//   procedure  a callable defined by a procedure block (called as a command)
//   function   a callable defined by a function block (called in expressions)
//   command    V12: a command defined by `name := { ... }` or a single letter
//              redefined by `x :::= { ... }`; called as `name` or `name N`
struct ProgramVariable {
    AuthorId authorId;
    QString name;
    QString role="global";
    QString type;        // parameter and function: "real" or "integer"
    AuthorId owner;      // local: its Local block; parameter and callable: the definition block
};

// A callable or array the engine already knows (the state snapshot's
// `symbols`, D-057), used as guidance only.  argumentCount -1 is unknown.
struct EngineSymbol {
    QString name;
    QString kind;        // procedure, function, array, variable, ...
    int argumentCount=-1;
    QStringList argumentNames,argumentTypes;
};

// An element generator (src/command.yac `element_gen`).
//   All       vertex                   every element of a type
//   Index     vertex[<index>]          one element by its number
//   Relative  <parent>.vertex          the vertices of an enclosing foreach's
//                                      element, named by that foreach's binding
//   Bound     <parent>                 the enclosing foreach's element itself
//                                      (the target of an element attribute
//                                      assignment; 21w: also of set/unset and
//                                      of an element operation, `set ff color
//                                      red`, `fix ff`)

// `parent` is the AuthorId of the enclosing foreach block, so renaming its
// binding renames every use.  `binding` names the generated element inside the
// block that owns the selector; `where` is the predicate, evaluated with the
// generated element in scope.
//
// 21v adds facetedge generators and
//   Path      edge[<i>].vertex[<j>].edge   a chain of subelements (the
//             ff.vertex[<j>].facet         grammar's singlep eltype and
//             edge[<i>].vertex[<j>]        INDEXED_SUBTYPE_): it starts at
//                                          the enclosing foreach `parent`, or
//                                          without one at steps[0], which is
//                                          then indexed; every later step is a
//                                          subelement of the one before and
//                                          every step but the last is indexed.
// A Path whose last step is indexed generates one element.  `element` is the
// last step's element and `index` is unused.  A chain the older sources
// express (`vertex[3]`, `ff.vertex`) is never a Path (normalized()).
struct SelectorStep {
    QString element;                   // vertex, edge, facet, body or facetedge
    QString index;                     // empty: every such subelement
    bool operator==(const SelectorStep &o) const { return element==o.element && index==o.index; }
};

struct ElementSelector {
    enum class Source { All, Index, Relative, Bound, Path };
    QString element="vertex";          // vertex, edge, facet, body or facetedge (21v)
    Source source=Source::All;
    QString index;
    AuthorId parent;
    QString binding;
    QString where;
    QVector<SelectorStep> steps;       // Path only
    // A Path that is plain `type[index]` or `name.type` becomes Index or
    // Relative, so text and dock agree on one form; `element` follows the
    // last step.
    ElementSelector normalized() const;
    // Whether the generator names one element (type[index], a Path ending in
    // an index, the enclosing element itself).
    bool single() const;
};

struct Statement {
    enum class Kind { Action, Assignment, Print, Printf,
                      // V10 compound blocks
                      Block, If, While, DoWhile, For, Foreach,
                      // V10 element blocks and flow control
                      SetAttribute, ElementAssign, ElementVerb, Break, Continue,
                      // V11 definitions, declarations, calls and return
                      Procedure, Function, Local, DefineArray, Return, Call,
                      // V12 command definitions and imported text kept as written
                      Command, Opaque,
                      // 21w: fix or unfix a named quantity or optimizing
                      // parameter (src/command.yac FIX_ QUANTITY_NAME_, FIX_
                      // IDENT_): `verb` fix or unfix, the name in `callee`
                      FixNamed, DefineAttribute, DefineConstraint,
                      // 21z: abort (src/command.yac ABORT_) and quit, spelled
                      // quit, exit or bye in `verb` (QUIT_, the q command)
                      Abort, Quit,
                      // 21aa: file and system commands, exec, whole-model list
                      // reports, the prompting graphics menu and the
                      // subcommand prompt (see the 21aa fields below)
                      File, Exec, Report, GraphicsMenu, Subcommand,
                      // 21ac1: a built-in runtime command form with no
                      // registry operation (see the 21ac1 fields below)
                      Runtime };

    AuthorId authorId;
    Kind kind=Kind::Action;
    // Action: a foreign key into the accepted action registry
    // (gui/actions.cpp) and that action's typed parameter values.
    QString actionId;
    QMap<QString,QString> arguments;
    // Assignment: the variable, bound by its AuthorId, and the operator.
    // ElementAssign uses the operator as well.
    AuthorId variable;
    QString assignOperator=":=";
    // Assignment / Print / SetAttribute / ElementAssign: one exact Evolver
    // expression (a V06 tree's source).
    QString expression;
    // Printf: the text between the quotes of an Evolver string literal,
    // exactly as written (escapes such as \n are kept as typed), and one
    // exact expression per conversion.
    QString format;
    QVector<QString> values;

    // ---- V10 ----------------------------------------------------------------
    // If / While / DoWhile / For: the test.  Block: the repeat count, empty
    // for a plain compound block `{ ... }`.
    QString condition;
    // Block, If (then), While, DoWhile, For and Foreach: the body, in order.
    QVector<Statement> body;
    // If: the else body; `hasElse` keeps an empty else distinct from none.
    QVector<Statement> elseBody;
    bool hasElse=false;
    // For: at most one simple statement each (the grammar's `commandsemic`
    // initializer and the increment command).
    QVector<Statement> init,step;
    // Foreach, SetAttribute, ElementVerb: the generator.  ElementAssign: the
    // target element (Index or Bound).
    ElementSelector selector;
    // ElementVerb: list, refine, delete, ... (see elementVerbs()).  21v:
    // histogram and loghistogram are ElementVerbs written
    // `histogram(<generator>, <expression>)`, the value in `expression`
    // with the generated element in scope.
    // SetAttribute: "set" or "unset".
    QString verb;
    // SetAttribute / ElementAssign: the attribute keyword (x, color, fixed...).
    // 21w: any other name is a user extra attribute (`define vertex attribute
    // newx real[3]`), which the engine resolves when it reads the block.
    // SetAttribute also takes "quantity" and "method_instance", with the
    // name in `callee` (`set facet quantity q`, `unset edge method_instance
    // m`), and unset "constraint"/"boundary" with the number in `expression`.
    QString attribute;
    // 21w: the indexes of an array attribute (`newx[1]`, `x[2]`,
    // `fbox[2*i-1]`), one exact expression each.
    QVector<QString> attributeIndices;
    // Break / Continue: how many enclosing loops.
    int levels=1;

    // ---- V11 ----------------------------------------------------------------
    // Procedure / Function: `variable` is the callable, `parameters` its
    // parameter entities in order, `dataType` a function's return type and
    // `body` the definition's command block.  Local: `variable` is the local
    // it declares.  DefineArray: `variable` is the array, `dataType` its
    // element type and `values` one dimension expression each.  Return: an
    // optional `expression`.  Call: `variable` is the program procedure, or
    // `callee` names a procedure the engine defines outside the program;
    // `values` are the argument expressions.  Assignment: `indices` holds one
    // index expression per dimension when the target is an array element.
    QVector<AuthorId> parameters;
    QString dataType;
    bool prototype=false; // Procedure/Function: declaration ending in ';', with no body.
    QVector<QString> indices;
    QString callee;
    // DefineAttribute: element type in `verb`, attribute name in `attribute`,
    // element datatype in `dataType`, and dimensions in `values`.

    // ---- V12 ----------------------------------------------------------------
    // Command: `variable` is the command entity, `body` its command block.
    // A single-letter name is emitted `x :::= {`, any other `name := {`.
    // Call of a command (or, with `verb` "command", of an engine command
    // named by `callee`): emitted without an argument list, `condition` is an
    // optional repeat count (`name 3` runs it three times, measured).
    // Action: `spelling` "letter" emits the registry's bare single-letter
    // form (`g 5`, `r`) exactly as imported, instead of the explicit form.
    // Opaque: `text` is the exact source of valid built-in syntax that has no
    // visual editor yet and `coverage` the coverage row that owns it.
    QString spelling;
    QString text;
    QString coverage;

    // ---- 21f ----------------------------------------------------------------
    // Assignment: an internal variable target (src/datafile.lex
    // internal_variables), as spelled; `variable` is then empty.  The engine
    // refuses a read-only one (SYNTAX ERROR 1414).
    QString internal;

    // ---- 21z ----------------------------------------------------------------
    // Printf: `verb` names the command: empty for printf, "errprintf"
    // (standard error) or "binary_printf" (binary bytes on standard output).
    // Print and Printf: an output redirection (src/command.yac `command
    // REDIRECT_ stringexpr`): `redirect` is ">>" (append to a file), ">>>"
    // (overwrite it) or "|" (pipe to a shell command), empty for none, and
    // `target` the exact string expression that names the file or command.
    QString redirect;
    QString target;

    // ---- 21aa ----------------------------------------------------------------
    // File: `verb` is read, load, permload, addload, dump, logfile,
    // keylogfile, system, chdir, postscript, ooglfile, binary_off_file or
    // shell, and `expression` the exact string expression that names the
    // file, directory or command (empty for a bare `dump` or `read`); logfile
    // and keylogfile take `spelling` "off" (or "on") instead.  `target`
    // stays the redirection's.
    // Exec: `expression` is the string expression holding the commands.
    // Report: `verb` is topinfo, bottominfo, attributes, procedures,
    // constraint, boundary, quantity or method_instance (`list <verb>`);
    // `expression` holds a constraint or boundary number or name, `callee` a
    // quantity or method instance name.
    // GraphicsMenu: the `P` output menu with the answers its prompts read
    // from the program's following lines.  `verb` is the menu choice (0-7),
    // `values` the answers after it in prompt order (the file name last) and
    // `spelling` "quoted" for 'P' or "numbered" for `P 6` (no choice line).
    // Subcommand: a nested command prompt; `body` holds the commands it
    // reads, and the closing `q` returns to the program.
    // Redirection (21z `redirect`/`target`) applies to any simple command
    // and to a braced block (redirectable()).
    // Assignment: `init` holds the backquoted commands the engine runs before
    // the value (src/command.yac `rexpr : backquote commands BACKQUOTE_COMMA_
    // rexpr`), emitted `name := ` + "`" + commands + "`, value".
    // ---- 21ac1 ---------------------------------------------------------------
    // Runtime: `verb` is a runtimeCommands() word exactly as the engine
    // spells it (g, U, r, u, V, recalc, quiet, autodisplay, conj_grad,
    // hessian_seek, solve, reorder_storage, clipped); `condition` is the repeat
    // count of g, U, r, u and V, and `spelling` quiet's "on" or "off" (empty: bare,
    // which the engine reads as on).  Forms the action registry already
    // types (`g 5`, `r`, `conj_grad on`, `hessian_seek 2`) stay Action blocks.
    // ---- 21ac2 ---------------------------------------------------------------
    // Call with `verb` "builtin" is also one of geometryCommands():
    // wrap_vertex(v, w), vertex_merge(v1, v2), edge_merge(e1, e2) and
    // facet_merge(f1, f2), the keyword in `callee` and two `values`.
    // ---- 21ac3 ---------------------------------------------------------------
    // Command with `spelling` "bare" is a definition without braces,
    // `name := command` (src/command.yac `newlvalue vcommand`): `body` holds
    // exactly one view command that bareCommandProblem() accepts, emitted on
    // the definition's line.  Its AuthorId rides on that line's comment as
    // `// @author <command> body <uuid>`.
    static bool redirectable(Kind kind) {
        return kind==Kind::Action || kind==Kind::Assignment || kind==Kind::Print || kind==Kind::Printf ||
               kind==Kind::SetAttribute || kind==Kind::ElementVerb || kind==Kind::Call || kind==Kind::File ||
               kind==Kind::Exec || kind==Kind::Report || kind==Kind::GraphicsMenu || kind==Kind::Block ||
               kind==Kind::Subcommand || kind==Kind::Runtime;
    }
    bool backquoted() const { return kind==Kind::Assignment && !init.isEmpty(); }

    bool isCompound() const {
        return kind==Kind::Block || kind==Kind::If || kind==Kind::While || kind==Kind::DoWhile ||
               kind==Kind::For || kind==Kind::Foreach ||
               ((kind==Kind::Procedure || kind==Kind::Function) && !prototype) ||
               kind==Kind::Command || kind==Kind::Subcommand;
    }
    bool bareCommand() const { return kind==Kind::Command && spelling=="bare"; }   // 21ac3
    bool isDefinition() const { return kind==Kind::Procedure || kind==Kind::Function; }
    // 21x-targets: an Assignment to a named quantity's target, modulus,
    // tolerance or volconst, a method instance's modulus or a variable's
    // pdelta/pscale (src/command.yac QUANTITY_NAME_ '.' TARGET_ ..., lvalue
    // IDENT_ '.' DELTA_).  The owner's name is in `callee`, the attribute as
    // written in `attribute`; `variable` and `internal` stay empty.
    bool attributeTarget() const { return kind==Kind::Assignment && !attribute.isEmpty(); }
    // A loop in the engine's sense: BREAK and CONTINUE count these
    // (src/yexparse.c loopbase).  A repeated block is not one (measured:
    // `{ ... break } 5` is engine error 1388).
    bool isLoop() const {
        return kind==Kind::While || kind==Kind::DoWhile || kind==Kind::For || kind==Kind::Foreach;
    }
};

// Where a block sits: its parent block (empty for the top level), the slot of
// the parent ("body", "else", "init", "step") and its index there.
struct StatementPath {
    AuthorId parent;
    QString slot="body";
    int index=-1;
};

// Measured engine rules for V10 element blocks (see D-073).
// 21w: `model` names the only model representation a verb works in
// (t1_edgeswap: string, engine error 3910 otherwise).
struct ElementVerbInfo {
    QString verb; QStringList elements; QString code; QString summary; QString model={}; QString modelCode={};
};
// 21w: every src/command.yac set_attrib, setattrib and unsetattrib keyword,
// with the element types the engine accepts for `set`, `unset` and the
// element attribute assignment `name.attr := value`, measured per element
// type (planning/gui/validation/21w-elementops/engine-rules.txt).
//   elements        set accepts these (error `code` otherwise); empty with
//                   `setRefused`: set is refused on every type
//   takesValue      set takes a value
//   unsetElements   unset accepts these (error `unsetCode`); empty: unset is
//                   not in the grammar (ERROR 3988)
//   unsetValue      unset takes a value (constraint N, boundary N)
//   assignElements  name.attr := value accepts these (`assignCode`); empty:
//                   not assignable (ERROR 3574, missing attribute)
//   indexes         the attribute takes up to this many indexes (x[2])
struct ElementAttributeInfo {
    QString name; QStringList elements; bool takesValue=true; QString code; QString summary;
    QStringList unsetElements; QString unsetCode; bool unsetValue=false;
    QStringList assignElements; QString assignCode;
    int indexes=0;
    QString setRefused;   // why set is refused (a measured engine failure)
    QString help;         // doc/<file>#<anchor>
};
const QList<ElementVerbInfo> &elementVerbs();
const QList<ElementAttributeInfo> &elementAttributes();
const ElementVerbInfo *findElementVerb(const QString &verb);
const ElementAttributeInfo *findElementAttribute(const QString &name);
// 21w: element operations the grammar has but the author refuses, with the
// measured reason (show enters the graphics prompt).
QString refusedElementVerb(const QString &verb);
// 21w: whether `name` can be a user extra attribute name in a set or an
// element attribute assignment (an identifier that is not an engine keyword).
bool extraAttributeName(const QString &name);
// Which element types an element of `parent` type generates as `p.<child>`
// (src/yexparse.c INIT_SUBELEMENT_ and the evaluator, measured in 21v); empty
// when allowed, else the engine's reason with its error number.  `simplex`
// adds the simplex model's iterator limits (1402/1404/1405/1407/1408).
QString subelementProblem(const QString &parent,const QString &child,bool simplex=false);

// The emitted source of a program.  Every simple statement owns its
// statement line (role `statement`); a compound block also owns its header
// (`statement`), an `else` line and its closing line (`close`).  Each
// top-level block also owns the blank line after it (`separator`): the
// engine reports an error on the statement's own line or, when the parser has
// already consumed the newline, on the next one, and it reports a runtime
// error inside a compound block after the whole block was read, on the line
// after its closing line (measured, V09/V10).  Field spans (`fields`) give
// sub-line roles: `action`, `argument:<id>`, `variable`, `operator`,
// `expression`, `format`, `value:i`, `condition`, `selector`, `index`,
// `binding`, `where`, `verb`, `attribute`; V11 adds `name`, `return_type`,
// `parameter:i`, `type`, `callee` and `index:i`; 21z adds `redirect` and
// `target`.  21aa: a graphics menu block's answer lines have role `answer`
// and carry no AuthorId comment (the prompt would read it as part of the
// answer); a subcommand's closing `q` line is its `close`.
struct ProgramEmission {
    QByteArray source;
    QVector<GeneratedSpan> spans;
    QVector<GeneratedSpan> fields;
    int firstLine=1;   // line of the first program byte in `source`'s file
};

// Where an engine diagnostic lands in a program.
struct ProgramLocation {
    AuthorId statement;     // the innermost block; empty when outside every block
    int index=-1;           // index of its top-level block
    QString label;          // the block's label in the dock ("3", "3.2", "3.else.1")
    bool exact=false;       // inside the block's own lines
    QString explanation;
};

class ProgramDocument {
public:
    static constexpr int FormatVersion=1;

    AuthorId authorId;
    QVector<ProgramVariable> variables;
    QVector<Statement> statements;      // the top-level block, in order

    static ProgramDocument empty();

    const ProgramVariable *variable(const AuthorId &id) const;
    // A global variable, array or callable by name (locals and parameters
    // are resolved through scopes with resolve()).
    const ProgramVariable *variableNamed(const QString &name) const;

    // ---- V11 scopes ------------------------------------------------------
    // The entity `name` denotes at position `index` of the parent's slot,
    // resolved as the engine's parser does: the innermost local or parameter
    // in scope, else a program global, array or callable.  nullptr when the
    // program has none (a model parameter or a new name).
    const ProgramVariable *resolve(const QString &name,const AuthorId &parent,const QString &slot,
                                   int index) const;
    // The same at the position of an existing block.
    const ProgramVariable *resolveAt(const QString &name,const AuthorId &block) const;
    // The definition block of a callable, or nullptr.
    const Statement *definitionOf(const AuthorId &callable) const;
    // Dimensions of an array from its first define block; 0 for a scalar.
    int arrayDimensions(const AuthorId &variable) const;
    // 21h: the globals that hold a string after the last block, in parse
    // order: `name := text` makes one, `name := number` undoes it.
    QStringList stringVariables() const;
    // 21i: every expression field of every block, in document order, with
    // the element scopes that enclose it (binding name, element), outermost
    // first, exactly as the validator parses it: a foreach, set or element
    // operation opens its element for its predicate, a set's value and a
    // foreach's body.  Empty fields are left out.
    struct ExpressionField {
        const Statement *statement=nullptr;
        QString field;   // expression, condition, value, index, selector index, where
        QString text;
        QVector<QPair<QString,QString>> elements;
    };
    QVector<ExpressionField> expressionFields() const;
    // V12: every definition block of a callable (procedure, function or
    // command) in parse order; the first is its declaration, later ones are
    // redefinitions (the engine replaces the body, measured).
    QVector<const Statement *> definitionsOf(const AuthorId &callable) const;
    // "procedure fill ( real base, integer count )"
    QString signature(const AuthorId &callable) const;
    // Where an entity is visible, for the variables table.
    QString scopeDescription(const ProgramVariable &v) const;
    // Index of a top-level block, or of the top-level block containing a
    // nested one; -1 when the id is unknown.
    int statementIndex(const AuthorId &id) const;

    // ---- tree navigation (V10) ------------------------------------------
    const Statement *find(const AuthorId &id) const;
    Statement *find(const AuthorId &id);
    std::optional<StatementPath> pathOf(const AuthorId &id) const;
    // The container a path's slot names; nullptr when the parent does not
    // exist or has no such slot.
    QVector<Statement> *container(const AuthorId &parent,const QString &slot);
    const QVector<Statement> *container(const AuthorId &parent,const QString &slot) const;
    // Enclosing blocks, outermost first (not including the block itself).
    QVector<const Statement *> ancestors(const AuthorId &id) const;
    // Every block in execution (pre-)order with its depth and slot; a For's
    // init and step come before its body.
    struct Row { const Statement *statement; int depth; QString slot; AuthorId parent; };
    QVector<Row> rows() const;
    // "3", "3.2", "3.else.1", "4.init"
    QString label(const AuthorId &id) const;
    // Every exact expression text a block holds, with its field role.
    static QVector<QPair<QString,QString>> expressionFields(const Statement &statement);

    // Guidance and refusals before any engine.  Errors block Check, Run and
    // export; warnings are left to the engine.  `modelParameters` are the
    // parameter names the target model declares.
    // 21v: `representation` is the target model's (string, soapfilm or
    // simplex); simplex adds the iterator limits of subelementProblem().
    QList<Diagnostic> validate(const QStringList &modelParameters={},
                               const QVector<EngineSymbol> &engineSymbols={},
                               const QString &representation={}) const;
    static bool hasErrors(const QList<Diagnostic> &diagnostics);
    // Why `name` cannot be a program variable, or empty when it can.
    static QString variableNameProblem(const QString &name);
    // Why `name` cannot name a generated element, or empty.
    static QString bindingNameProblem(const QString &name);
    // V11: why `name` cannot be a parameter, local, array or callable name.
    // V12: role "command" accepts a single letter (a letter redefinition).
    static QString declarationNameProblem(const QString &name,const QString &role);
    // 21x-targets: the attributes an assignment may set on an owner of kind
    // "quantity", "method_instance" or "variable" (canonical spellings), why
    // `attribute` with operator `op` cannot be assigned on that owner with
    // the engine's measured error (empty when it can), and the manual page
    // and anchor ("quants.htm#quantity target") that documents it.
    static QStringList attributeTargets(const QString &ownerKind);
    static QString attributeTargetProblem(const QString &owner,const QString &ownerKind,const QString &attribute,
                                          const QString &op);
    static QString attributeTargetManual(const QString &ownerKind,const QString &attribute);
    // 21z: the manual page and anchor of an output or flow block
    // ("commands.htm#errprintf", "commands.htm#redirection", ...).
    static QString outputManual(const Statement &statement);
    // 21z: the measured effect of abort and quit on a running program.
    static QString flowEffect(const Statement &statement);
    // 21aa: the measured effect of a file, exec, report, menu or subcommand
    // block (21aa-files/engine-rules.txt), and its manual page and anchor.
    static QString fileEffect(const Statement &statement);
    static QString fileManual(const Statement &statement);
    // 21aa: the File verbs, Report verbs and graphics menu choices, and the
    // answers a menu choice reads (prompt names, file name last).
    static const QStringList &fileVerbs();
    static const QStringList &reportVerbs();
    static QStringList menuPrompts(const QString &choice);
    // 21ac1: the built-in runtime command forms a Runtime block holds, in
    // Program dock order.  `argument` is "none", "repeat" (an optional
    // repeat count in `condition`), "count" (a required one) or "state" (an
    // optional on or off in `spelling`).  The effect is measured on the CLI
    // (planning/gui/validation/21ac1-runtime/engine-rules.txt).
    struct RuntimeCommand { QString verb,title,argument,manual,effect; };
    static const QList<RuntimeCommand> &runtimeCommands();
    static const RuntimeCommand *runtimeCommand(const QString &verb);
    // 21ac2: the built-in geometry commands written as calls of two numbers
    // (src/command.yac vcommand WRAP_VERTEX_, MERGE_VERTEX_, MERGE_EDGE_,
    // MERGE_FACET_).  A Call block holds one with `verb` "builtin", the
    // keyword as spelled in `callee` and the two argument expressions in
    // `values`.  `element` is the element type the first argument (and,
    // for a merge, the second) numbers; `first` and `second` name the two
    // arguments.  Measured on the CLI
    // (planning/gui/validation/21ac2-geometry/engine-rules.txt).
    struct GeometryCommand { QString verb,title,element,first,second,syntaxError,manual,effect; };
    static const QList<GeometryCommand> &geometryCommands();
    static const GeometryCommand *geometryCommand(const QString &name);   // any case
    // 21ac3: the commands a definition without braces holds in the editor:
    // show or show_expr of an element generator, transform_expr "word" and
    // transforms on/off (the eight forms of the 21ac audit).  Empty when
    // `body` is one of them, else why not.  The engine accepts any vcommand
    // there; the editor types the others in braces, which the engine reads
    // the same.  Effects measured on the CLI
    // (planning/gui/validation/21ac3-transforms/engine-rules.txt).
    static QString bareCommandProblem(const Statement &body);
    static QString bareCommandEffect(const Statement &body);
    // 21aa: the model loads of the program (load and permload blocks), in
    // document order, for the shell's model origin after a Run.
    QVector<const Statement *> modelLoads() const;

    // The one Evolver statement a simple block emits, without comment,
    // terminator or newline; empty with `error` set when the block is not
    // complete.  For a compound block it is the header line's text.
    QString statementSource(const Statement &statement,QString *error=nullptr) const;
    // The generator text of a selector ("ff.vertex vv where vv.z > 0").
    QString selectorSource(const ElementSelector &selector,bool withWhere=true) const;
    // A one-line human description for block lists.
    QString describe(const Statement &statement) const;

    // Deterministic canonical emission.  `commandFile` is a standalone `.cmd`
    // file with a header; `readSection` is the text that follows a datafile's
    // `read` line, and its spans are numbered from `firstLine`.
    ProgramEmission emitCommandFile() const;
    ProgramEmission emitReadSection(int firstLine) const;
    // A datafile made of a model's canonical emission followed by this
    // program as its read section.  Model spans are kept; program spans are
    // returned in `program` with their datafile line numbers.
    QByteArray emitDatafile(const ModelDocument &model,ProgramEmission *program) const;
    QByteArray emitDatafile(const QByteArray &modelSource,ProgramEmission *program) const;

    // Map an engine diagnostic line in the emitted file to its block.
    // `detailLine` is the inner statement line the engine appends to a
    // runtime error ("(source file F, line N)") when it names the same file,
    // else 0.
    ProgramLocation locate(const ProgramEmission &emission,int line,int detailLine=0) const;
    // The "(source file F, line N)" suffix of an engine error message.
    static bool sourceDetail(const QString &message,QString *file,int *line);

    QJsonObject toJson() const;
    QByteArray serialize() const;
    static std::optional<ProgramDocument> deserialize(const QByteArray &bytes,
                                                      QList<Diagnostic> *diagnostics);

private:
    ProgramEmission emitProgram(bool header,int firstLine) const;
};

// A program document with its own bounded author history, separate from the
// model document's, from console history and from the simulation.  Each
// completed gesture is one entry; a refused gesture records nothing.
//
// V12 (D-075): each history state also holds the program's text.  A program
// authored visually has no text of its own and is its canonical emission; a
// program imported from text keeps those exact bytes, and each visual edit
// patches only the bytes of the blocks it changed (patchProgramText).  Undo
// restores the document and its text together.
class ProgramEditor {
public:
    ProgramEditor();

    const ProgramDocument &program() const { return states[cursor].program; }
    // The program's text: the imported and patched bytes, or the canonical
    // emission of a program authored visually.
    QByteArray source() const;
    bool canonical() const { return states[cursor].text.isEmpty(); }
    // The text with its line spans and field spans, for Run, Check, the
    // source map and diagnostic mapping.
    ProgramEmission emission() const;
    // A datafile: the model followed by this program's text as its read
    // section (see ProgramDocument::emitDatafile).
    QByteArray datafile(const QByteArray &modelSource,ProgramEmission *program) const;
    // How the last visual edit reached the text.
    QString lastPatch;

    void newProgram();
    bool load(const QByteArray &json,QString *why);
    // V12: replace the program with imported text as one history entry.  The
    // text is kept exactly; blocks and entities that match the current
    // program keep their AuthorIds.  Invalid text changes nothing and
    // returns its diagnostics.
    bool importText(const QByteArray &bytes,const QString &action,QString *why,
                    QList<SourceDiagnostic> *diagnostics=nullptr,int firstLine=1);
    // Open text as a new baseline (history starts here).
    bool openText(const QByteArray &bytes,QString *why,QList<SourceDiagnostic> *diagnostics=nullptr);
    // The explicit Format action: the canonical emission replaces the text,
    // as one history entry.
    bool formatText(QString *why);
    // V13: append command text (console history) after the program's text as
    // one history entry.  The existing text keeps its bytes and its blocks
    // keep their AuthorIds; invalid text changes nothing.
    bool appendText(const QByteArray &bytes,const QString &action,QString *why,
                    QList<SourceDiagnostic> *diagnostics=nullptr);
    // V13: unsaved changes.  A new, opened or saved program is the saved
    // state; any history move that changes its text or document is modified.
    bool modified() const { return savedKey!=stateKey(); }
    void markSaved() { savedKey=stateKey(); }

    // Insert at `index` (-1 appends).  A new block gets a fresh AuthorId.
    // For an assignment, `variableName` names the variable: an existing one
    // is bound by its AuthorId, a new one is created in the same entry.
    bool insertStatement(Statement statement,int index,const QString &action,QString *why,
                         const QString &variableName={},const QVector<QPair<QString,QString>> &parameters={});
    // V10: insert into a compound block's slot ("body", "else", "init",
    // "step"); an empty parent is the top level.
    // V11: `variableName` also names a local, an array or a callable; a
    // definition's `parameters` are (name, type) pairs.
    bool insertInto(const AuthorId &parent,const QString &slot,Statement statement,int index,
                    const QString &action,QString *why,const QString &variableName={},
                    const QVector<QPair<QString,QString>> &parameters={});
    // Replace a block's own fields; a compound block keeps its inner blocks.
    bool replaceStatement(const AuthorId &id,Statement statement,const QString &action,QString *why,
                          const QString &variableName={},const QVector<QPair<QString,QString>> &parameters={});
    bool removeStatement(const AuthorId &id,QString *why);
    // Move within its own container.
    bool moveStatement(const AuthorId &id,int delta,QString *why);
    // Move to the end of the previous sibling compound block (its else body
    // when it has one), or out of the parent to just after it.
    bool indentStatement(const AuthorId &id,QString *why);
    bool outdentStatement(const AuthorId &id,QString *why);
    // The variable named `name`, created (one history entry with the block
    // that first assigns it) when it does not exist yet.
    AuthorId variableForName(ProgramDocument &draft,const QString &name) const;
    bool renameVariable(const AuthorId &id,const QString &name,QString *why);
    // Rename the element name a foreach block binds; every name.attr inside
    // it and every selector that names it follows.
    bool renameBinding(const AuthorId &foreach,const QString &name,QString *why);
    // Remove entities no block declares, assigns or calls.
    void pruneVariables(ProgramDocument &draft) const;

    // V11: set a definition block's parameters from (name, type) pairs.
    // Existing parameters keep their AuthorIds by position; a renamed one is
    // renamed in the body as renameVariable() does.
    bool setParameters(ProgramDocument &draft,const AuthorId &definition,
                       const QVector<QPair<QString,QString>> &parameters,QString *why) const;
    // Rename an entity in `draft` and every reference that resolves to it,
    // scope by scope; false with `why` when the new name is refused.
    static bool renameEntity(ProgramDocument &draft,const AuthorId &id,const QString &name,QString *why);

    QStringList modelParameters;
    QVector<EngineSymbol> engineSymbols;
    QString modelRepresentation;   // 21v: the target model's, for validate()

    bool canUndo() const { return cursor>0; }
    bool canRedo() const { return cursor+1<states.size(); }
    bool undo();
    bool redo();
    int historyCursor() const { return cursor; }
    QStringList historyActions() const;

private:
    struct State { ProgramDocument program; QString action; QByteArray text; };
    QVector<State> states;
    int cursor=0;
    mutable QByteArray cachedKey;
    QByteArray savedKey;
    QByteArray stateKey() const { return source()+'\0'+program().serialize(); }
    mutable ProgramEmission cachedEmission;
    static constexpr int historyLimit=200;
    bool commit(ProgramDocument draft,const QString &action,QString *why);
    bool bindVariables(ProgramDocument &draft,Statement &statement,const QString &variableName,QString *why,
                       const AuthorId &parent,const QString &slot,int index) const;
};

} // namespace Authoring
