#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace Authoring {

using AuthorId = QString;

AuthorId newAuthorId();
bool isAuthorId(const AuthorId &id);

struct Diagnostic {
    enum Severity { Error, Warning } severity=Error;
    QString code;
    QString message;
    AuthorId authorId;
    QString field;
};

struct OrientedRef {
    AuthorId target;
    bool reversed=false;
};

struct Parameter {
    AuthorId authorId;
    QString name;
    QString value;
    bool optimizing=false;
    QString delta;
    QString scale;
};

struct Constraint {
    AuthorId authorId;
    QString sourceLabel;
    QString formula;
    bool convex=false;
    bool nonnegative=false;
    bool nonpositive=false;
    bool nonwall=false;
};

struct ElementProperties {
    bool fixed=false;
    bool noRefine=false;
    QVector<AuthorId> constraints;
};

struct Vertex {
    AuthorId authorId;
    QString sourceLabel;
    QVector<QString> coordinates;
    ElementProperties properties;
};

struct Edge {
    AuthorId authorId;
    QString sourceLabel;
    AuthorId tail;
    AuthorId head;
    ElementProperties properties;
};

struct Facet {
    AuthorId authorId;
    QString sourceLabel;
    QVector<OrientedRef> boundary;
    ElementProperties properties;
};

struct Body {
    AuthorId authorId;
    QString sourceLabel;
    QVector<OrientedRef> boundary;
    std::optional<QString> targetVolume;
    std::optional<QString> density;
};

struct ModelSettings {
    int spaceDimension=3;
    QString representation="soapfilm";
    QString order="linear";
};

struct GeneratedSpan {
    AuthorId authorId;
    QString role;
    qsizetype byteBegin=0;
    qsizetype byteEnd=0;
    int line=0;
};

struct Emission {
    QByteArray source;
    QVector<GeneratedSpan> spans;
};

class ModelDocument {
public:
    static constexpr int FormatVersion=1;

    AuthorId authorId;
    ModelSettings settings;
    QVector<Parameter> parameters;
    QVector<Constraint> constraints;
    QVector<Vertex> vertices;
    QVector<Edge> edges;
    QVector<Facet> facets;
    QVector<Body> bodies;

    static ModelDocument linearSoapFilm();
    QList<Diagnostic> validate() const;
    Emission emitCanonical() const;
    QJsonObject toJson() const;
    QByteArray serialize() const;
    static std::optional<ModelDocument> deserialize(const QByteArray &bytes,
                                                     QList<Diagnostic> *diagnostics);
};

} // namespace Authoring
