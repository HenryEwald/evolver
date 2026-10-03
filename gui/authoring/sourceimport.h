#pragma once

#include "modeldocument.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace Authoring {

struct SourceToken {
    enum Kind { Whitespace, Comment, Identifier, Number, String, Punctuation } kind=Punctuation;
    qsizetype byteBegin=0;
    qsizetype byteEnd=0;
};

struct SourceFile {
    AuthorId authorId;
    QString path;
    QByteArray bytes;
    QString text;
    QString encoding;
    quint64 generation=0;
    QString newline;
    QVector<SourceToken> tokens;
};

struct SourceLink {
    AuthorId fileId;
    qsizetype byteBegin=0;
    qsizetype byteEnd=0;
    int tokenBegin=0;
    int tokenEnd=0;
    QString role;
    quint64 generation=0;
};

struct IncludeReference {
    AuthorId authorId;
    AuthorId sourceFileId;
    AuthorId referencedFileId;
    QString spelling;
    QString resolvedPath;
    SourceLink source;
};

struct OpaqueRegion {
    AuthorId authorId;
    QString label;
    QString coverageId;
    SourceLink source;
};

// 21d: spellings of one datafile keyword.  The lexer (src/datafile.lex,
// datafile_keywords[]) reads every spelling as the same token; a colon is
// whitespace to it (`whitespace` there), so `faces:` is the facets section.
// The importer compares keywords by `canonical`; the text keeps its spelling.
struct KeywordAlias {
    QString canonical;       // the spelling the model emission writes
    QStringList spellings;   // the other spellings, lower case
    QString coverageId;      // gui/authoring/coverage.csv row of the alias
    QString meaning;         // what the keyword means, for the editor
};
const QVector<KeywordAlias> &datafileKeywordAliases();
// Lower case, an alias spelling replaced by its canonical one.  A trailing
// colon is kept (formula:, scalar_integrand: read their value after it)
// except on a section keyword, where it changes nothing.
QByteArray canonicalKeyword(const QByteArray &word);

// One alias spelling in a source file, linked to its bytes.
struct AliasSpelling {
    QString spelling;
    QString canonical;
    QString coverageId;
    QString meaning;
    SourceLink source;
};

// 21e: a datafile `#define NAME replacement` macro.  The lexer
// (src/datafile.lex record_macro/macro) records the rest of the logical line
// (a backslash continues it; `//` and what follows are dropped) and puts it
// back in place of every later identifier token NAME, case-sensitively, the
// substitution rescanned with the definitions in force there; the latest
// definition wins.  Uses are expanded only in the datafile, not the read
// section, unless keep_macros is set (measured).  The importer does not
// expand: a converted field keeps the macro name, and each use is linked.
struct MacroUse {
    SourceLink source;       // the identifier's bytes
    QString expansion;       // what the lexer reads there, fully rescanned
    bool inMacro=false;      // inside a later macro's replacement
    bool inRead=false;       // in the read section (keep_macros)
};

struct MacroDefinition {
    AuthorId authorId;
    QString name;
    QString body;            // the replacement as recorded (comments removed)
    SourceLink source;       // the #define line and its continuation lines
    SourceLink nameSource;
    SourceLink bodySource;   // the replacement's bytes
    int redefines=-1;        // index of the earlier definition of this name
    bool recursive=false;    // a use would never finish expanding
    QVector<MacroUse> uses;
};

// 21e: the read section is a program (the Program dock imports it into
// blocks, V09/V12); the model records where it is, not its contents.
struct ProgramSection {
    SourceLink source;       // `read` to the end of the file
    int line=0;              // 1-based line of `read`
    bool hasCode=false;      // anything but comments after `read`
};

// 21e: a file the engine opens while it reads the datafile: a load_library
// dynamic library or a parameter's parameter_file of values.
struct StartupReference {
    QString kind;            // "load_library" or "parameter_file"
    QString spelling;        // the name as written, without quotes
    AuthorId owner;          // the parameter (parameter_file) or the document
    QString parameter;       // parameter_file: the parameter's name
    SourceLink source;       // the quoted name's bytes
};

// Where the engine would open `spelling`: src/utility.c path_open() for a
// parameter file (the name as given, from the engine's working directory,
// then each EVOLVERPATH directory, then the same with ".fe" added) and
// src/userfunc.c load_library() for a library (./name, EVOLVERPATH, the
// name).  `path` is empty and `why` says why when no candidate exists.
struct FileResolution {
    QString path;
    QString why;
    QStringList tried;
};
FileResolution resolveEngineFile(const QString &spelling,const QString &kind,
                                 const QString &workingDirectory,const QString &evolverPath);

// 21t2: doc/model.htm (flip_rotate) tells users to label axis vertices
// double_axial_point, but the engine has no such keyword.  The guidance the
// importer and the element-flag editor give for it.
QString doubleAxialGuidance();

struct SourceDiagnostic {
    Diagnostic::Severity severity=Diagnostic::Error;
    QString code;
    QString message;
    AuthorId fileId;
    AuthorId authorId;
    qsizetype byteOffset=0;
    int line=0;
    int column=0;
    bool approximate=false;
};

struct MappedDiagnostic {
    AuthorId fileId;
    AuthorId authorId;
    qsizetype byteOffset=0;
    int line=0;
    int column=0;
    bool approximate=false;
};

// Owns the exact editable root source and the last completely valid structured
// projection. Includes are references only: importing never opens or executes
// them. A failed text import changes sourceBytes(), but not document().
class SourceDocument {
public:
    // 21a: `hint` is a previous projection of this text (an opened author
    // document); nodes it names by label keep their AuthorIds.
    static SourceDocument importRoot(const QByteArray &bytes, const QString &path={},
                                     const ModelDocument *hint=nullptr);

    // 21c: `source` is kept text that imports as `from`; the result is that
    // text changed so it imports as `to`, touching only the bytes of what
    // changed.  A linked field (coordinate, value, formula, volume ...) is
    // rewritten by its differing middle bytes; an element or declaration
    // line whose words change is patched word by word (its label spelling,
    // spacing, comments and unconverted words stay); a removed node takes
    // its lines, continuation lines and the comment lines directly above
    // it; an inserted node is written after its previous sibling (or into
    // its section, which is created when missing).  The result is imported
    // again and must equal `to`.  The editor may supply its already checked
    // current import and receive that read-back import for its new state.
    // Nothing (with `why`) when it cannot be
    // written that way: a settings change, a reordering, a multi-line change.
    static std::optional<QByteArray> patchModel(const QByteArray &source,const ModelDocument &from,
                                                const ModelDocument &to,QString *why=nullptr,
                                                const SourceDocument *cachedBase=nullptr,
                                                SourceDocument *readback=nullptr);

    bool replaceText(const QByteArray &bytes);
    bool editVertexCoordinate(const AuthorId &vertexId, int coordinate,
                              const QByteArray &replacement);
    bool writeCurrent(const QString &path, QString *error=nullptr) const;

    const SourceFile &rootFile() const { return root; }
    const QByteArray &sourceBytes() const { return root.bytes; }
    const ModelDocument &document() const { return lastValid; }
    bool hasValidDocument() const { return haveValid; }
    bool currentTextValid() const { return currentValid; }
    quint64 validGeneration() const { return projectionGeneration; }
    const QVector<IncludeReference> &includes() const { return includeRecords; }
    const QVector<OpaqueRegion> &opaqueRegions() const { return opaqueRecords; }
    const QList<SourceDiagnostic> &diagnostics() const { return currentDiagnostics; }
    // 21b: nodes of the text an import could not match to one previous node
    // (a repeated // @author comment, a label whose previous id was taken);
    // they have new AuthorIds.  Empty when every identity is unambiguous.
    const QString &identityChange() const { return identity; }
    // 21d: every alias spelling of the current text (before its read
    // section), in file order.
    const QVector<AliasSpelling> &aliasSpellings() const { return aliasRecords; }
    // 21e: the text's macros in file order, its read section and the files
    // it makes the engine open.
    const QVector<MacroDefinition> &macros() const { return macroRecords; }
    const std::optional<ProgramSection> &readSection() const { return readRecord; }
    const QVector<StartupReference> &startupFiles() const { return startupRecords; }
    // What the canonical emission cannot write back, so regenerating the
    // text would drop it: its macros, a read section with code, includes.
    QStringList keptSource() const;
    // 21e: the text with macro `index`'s replacement bytes set to `body`
    // (one line), or nothing with `why`.  Only those bytes change.
    std::optional<QByteArray> withMacroBody(int index,const QString &body,QString *why=nullptr) const;
    QVector<SourceLink> links(const AuthorId &id) const { return validLinks.value(id); }

    MappedDiagnostic mapDiagnostic(const QString &sourceFile, int line,
                                   int column=1) const;

private:
    SourceFile root;
    ModelDocument lastValid;
    bool haveValid=false;
    bool currentValid=false;
    quint64 projectionGeneration=0;
    QHash<AuthorId,QVector<SourceLink>> validLinks;
    QVector<IncludeReference> includeRecords;
    QVector<OpaqueRegion> opaqueRecords;
    QVector<AliasSpelling> aliasRecords;
    QVector<MacroDefinition> macroRecords;
    std::optional<ProgramSection> readRecord;
    QVector<StartupReference> startupRecords;
    QList<SourceDiagnostic> currentDiagnostics;
    QString identity;
    std::optional<ModelDocument> hint;
};

} // namespace Authoring
