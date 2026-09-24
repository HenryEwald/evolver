#pragma once

#include "modeldocument.h"

#include <QHash>
#include <QList>
#include <QString>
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
    QList<SourceDiagnostic> currentDiagnostics;
    std::optional<ModelDocument> hint;
};

} // namespace Authoring
