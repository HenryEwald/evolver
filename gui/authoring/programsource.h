#pragma once

#include "programdocument.h"
#include "sourceimport.h"

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace Authoring {

// V12 program text import and lossless synchronization (D-075).
//
// `importProgramText` reads Evolver command text (a `.cmd` file or a
// datafile's read section) into a ProgramDocument.  It is an import adapter
// over the V09-V11 IR, not another Evolver interpreter: it follows the
// engine's measured statement boundaries (a newline ends a top-level command
// unless brackets are open, a `procedure`/`function` header is being read or
// the line ends in an operator or control keyword; inside braces commands are
// separated by ';'), binds every name through the same scopes the validator
// uses, and keeps the exact bytes of every expression.  Valid built-in syntax
// the IR does not model becomes an Opaque block with its exact text and the
// coverage row that owns it.  Text is invalid only for lexical and
// structural errors the engine always rejects (unclosed brackets, strings or
// comments, a control statement without its keyword, `else` on a new line
// at the top level, a missing ';' between commands in braces); invalid text
// never produces a document.
//
// Every block records where its text, owned comments, terminator, fields and
// inner blocks are (ProgramStatementSyntax).  `patchProgramText` uses that
// map to rewrite only the bytes owned by blocks a visual edit changed:
// untouched blocks, comments, spacing and spellings are copied byte for byte.
// Every patch is re-imported and must read back as the edited document, or it
// is refused.

struct ProgramToken {
    enum Kind { Space, Newline, Comment, Splice, Identifier, Number, String, Character, Punct };
    Kind kind=Punct;
    qsizetype begin=0,end=0;
    QString text;
    int line=1;
};

// Where a compound block's inner blocks are.  A braced body's region is the
// text between its braces (after any comment on the opening line); an
// unbraced body (a single statement, `if c then x`) is that statement's text.
struct ProgramContainerSyntax {
    bool braced=false;
    qsizetype begin=0,end=0;
};

struct ProgramStatementSyntax {
    qsizetype leadBegin=0;      // owned leading trivia: comment lines and blank lines above it
    qsizetype begin=0,end=0;    // the statement's own text
    qsizetype terminatorEnd=0;  // after its ';' when it has one, else `end`
    qsizetype trailingEnd=0;    // after a comment it owns on its last line, else `terminatorEnd`
    qsizetype headerEnd=0;      // compound: end of the header, before the body
    int line=0,lastLine=0;      // first and last line of the text (numbered from firstLine)
    bool terminated=false;
    QMap<QString,QPair<qsizetype,qsizetype>> fields;   // field role -> bytes
    QMap<QString,ProgramContainerSyntax> containers;   // "body", "else", "init", "step"
};

struct ProgramImport {
    bool valid=false;
    ProgramDocument program;
    QList<SourceDiagnostic> diagnostics;   // any Error means the text is invalid
    QHash<AuthorId,ProgramStatementSyntax> syntax;
    qsizetype prefixEnd=0;                  // file header trivia that stays when the first block moves
    ProgramEmission emission;               // source = the bytes; one span per line; field spans
    QVector<OpaqueRegion> opaque;           // one per Opaque block, with its coverage row
    int restoredIds=0;                      // block AuthorIds read back from `// @author` comments
    int hintedIds=0;                        // block AuthorIds kept from the hint document
    QStringList identityChanges;            // 21b: ambiguous matches given new AuthorIds, by block label
};

struct ProgramImportOptions {
    // Blocks and entities that match this document keep its AuthorIds, so
    // a re-read of edited text keeps selections, bindings and Undo identity.
    const ProgramDocument *hint=nullptr;
    int firstLine=1;                        // line number of the first byte (a read section)
    QString path;                           // named in diagnostics
};

ProgramImport importProgramText(const QByteArray &bytes,const ProgramImportOptions &options={});

// The read section of a datafile: the byte offset just after its `read`
// line and the line number there; -1 when the datafile has none.
qsizetype readSectionStart(const QByteArray &datafile,int *firstLine=nullptr);

// Semantic equality: the same blocks in the same tree shape, with the same
// kinds, operations, bindings (entity roles and identity pattern, not
// AuthorIds) and expressions (compared as parsed trees, so spacing does not
// matter).  `difference` names the first block that differs.
bool sameProgram(const ProgramDocument &a,const ProgramDocument &b,QString *difference=nullptr);

// The canonical text of one block and its inner blocks, without AuthorId
// comments, as the Format action writes it.
QString canonicalStatementText(const ProgramDocument &program,const Statement &statement,int depth);

struct ProgramPatch {
    QByteArray text;
    ProgramDocument program;   // `after` as read back from `text`, with after's AuthorIds
    QStringList changed;       // labels of the blocks whose bytes were rewritten
    QString how;               // one line for the history and the status bar
};

// Rewrite `text`, whose import is `before`, so that it reads as `after`,
// changing only bytes owned by changed blocks.  nullopt with `why` when the
// patch would not read back as `after`.
std::optional<ProgramPatch> patchProgramText(const QByteArray &text,const ProgramDocument &before,
                                             const ProgramDocument &after,QString *why);

// The coverage row that owns a kind of opaque text, and the continuation
// card that closes that row.
QString opaqueCoverage(const QString &text);
QString continuationCard(const QString &coverage);

} // namespace Authoring
