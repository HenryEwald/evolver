#pragma once

#include "modeldocument.h"

#include <QByteArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace Authoring {

// V09 program IR.  A ProgramDocument is an ordered top-level block of
// statements plus the variables those statements assign.  Order is semantic:
// statements are emitted, and therefore executed by Evolver, exactly in list
// order.  Nothing here evaluates a statement; the emitted source runs as one
// ordinary Evolver program (`read` of a command file, or a datafile read
// section) and the interpreter is the only execution authority.
//
// V09 statement kinds are the top level of the `program.sequence`,
// `program.variables` and `program.io` rows plus registry operation blocks
// (`program.action_blocks`).  Control flow, selectors, procedures, arrays and
// text import are V10-V12.

struct ProgramVariable {
    AuthorId authorId;
    QString name;
};

struct Statement {
    enum class Kind { Action, Assignment, Print, Printf };
    AuthorId authorId;
    Kind kind=Kind::Action;
    // Action: a foreign key into the accepted action registry
    // (gui/actions.cpp) and that action's typed parameter values.
    QString actionId;
    QMap<QString,QString> arguments;
    // Assignment: the variable, bound by its AuthorId, and the operator.
    AuthorId variable;
    QString assignOperator=":=";
    // Assignment / Print: one exact Evolver expression (a V06 tree's source).
    QString expression;
    // Printf: the text between the quotes of an Evolver string literal,
    // exactly as written (escapes such as \n are kept as typed), and one
    // exact expression per conversion.
    QString format;
    QVector<QString> values;
};

// The emitted source of a program.  Every statement owns two lines: its
// statement line (role `statement`) and the blank line after it (role
// `separator`).  The engine reports an error either on the statement's own
// line or, when the parser has already consumed the newline, on the next one
// (measured for runtime and syntax errors, V09); both lie inside the
// statement's span, so a diagnostic maps to exactly one block.  Field spans
// (`fields`) give sub-line roles: `action`, `argument:<id>`, `variable`,
// `operator`, `expression`, `format`, `value:i`.
struct ProgramEmission {
    QByteArray source;
    QVector<GeneratedSpan> spans;
    QVector<GeneratedSpan> fields;
    int firstLine=1;   // line of the first program byte in `source`'s file
};

// Where an engine diagnostic lands in a program.
struct ProgramLocation {
    AuthorId statement;     // empty when the line is outside every statement
    int index=-1;           // statement index in the top-level block
    bool exact=false;       // inside the statement's own two-line span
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
    const ProgramVariable *variableNamed(const QString &name) const;
    int statementIndex(const AuthorId &id) const;

    // Guidance and refusals before any engine.  Errors block Check, Run and
    // export; warnings are left to the engine.  `modelParameters` are the
    // parameter names the target model declares.
    QList<Diagnostic> validate(const QStringList &modelParameters={}) const;
    static bool hasErrors(const QList<Diagnostic> &diagnostics);
    // Why `name` cannot be a program variable, or empty when it can.
    static QString variableNameProblem(const QString &name);

    // The one Evolver statement a block emits, without comment or newline;
    // empty with `error` set when the block is not complete.
    QString statementSource(const Statement &statement,QString *error=nullptr) const;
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
    ProgramLocation locate(const ProgramEmission &emission,int line) const;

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
class ProgramEditor {
public:
    ProgramEditor();

    const ProgramDocument &program() const { return states[cursor].program; }
    QByteArray source() const { return program().emitCommandFile().source; }

    void newProgram();
    bool load(const QByteArray &json,QString *why);

    // Insert at `index` (-1 appends).  A new block gets a fresh AuthorId.
    // For an assignment, `variableName` names the variable: an existing one
    // is bound by its AuthorId, a new one is created in the same entry.
    bool insertStatement(Statement statement,int index,const QString &action,QString *why,
                         const QString &variableName={});
    bool replaceStatement(const AuthorId &id,Statement statement,const QString &action,QString *why,
                          const QString &variableName={});
    bool removeStatement(const AuthorId &id,QString *why);
    bool moveStatement(const AuthorId &id,int delta,QString *why);
    // The variable named `name`, created (one history entry with the block
    // that first assigns it) when it does not exist yet.
    AuthorId variableForName(ProgramDocument &draft,const QString &name) const;
    bool renameVariable(const AuthorId &id,const QString &name,QString *why);
    // Remove variables no statement assigns.
    void pruneVariables(ProgramDocument &draft) const;

    QStringList modelParameters;

    bool canUndo() const { return cursor>0; }
    bool canRedo() const { return cursor+1<states.size(); }
    bool undo();
    bool redo();
    int historyCursor() const { return cursor; }
    QStringList historyActions() const;

private:
    struct State { ProgramDocument program; QString action; };
    QVector<State> states;
    int cursor=0;
    static constexpr int historyLimit=200;
    bool commit(ProgramDocument draft,const QString &action,QString *why);
};

} // namespace Authoring
