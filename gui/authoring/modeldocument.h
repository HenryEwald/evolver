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

// A level-set constraint f(x1..xN) = 0 (or one-sided f >= 0 / f <= 0) in the
// model's N-dimensional space.  `formula` is exact expression text; a top-level
// '=' is allowed and read by the engine as lhs - rhs.
struct Constraint {
    AuthorId authorId;
    QString sourceLabel;
    QString formula;
    bool convex=false;
    bool nonnegative=false;
    bool nonpositive=false;
    bool nonwall=false;
    bool global=false;       // V07: applies to every vertex without assignment
};

// V07: a parametric boundary x_i = f_i(p1..pk), i = 1..N.  A vertex on it is
// stored by its k parameter values instead of N coordinates, exactly as the
// datafile states it; its position is the components with p substituted.
struct Boundary {
    AuthorId authorId;
    QString sourceLabel;
    int parameterCount=1;
    QVector<QString> components;   // one exact expression per space dimension
    bool convex=false;
    bool nonwall=false;
};

struct ElementProperties {
    bool fixed=false;
    bool noRefine=false;
    QVector<AuthorId> constraints;
    AuthorId boundary;       // V07: empty when the element is not on a boundary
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
    QVector<GeneratedSpan> spans;    // one per emitted line (V02 contract)
    // V07: sub-line field spans - a parameter value, constraint formula,
    // boundary component, or one vertex coordinate / boundary parameter.
    // Field indices in roles are zero-based, as in V03 source links.
    QVector<GeneratedSpan> fields;
};

class ModelDocument {
public:
    static constexpr int FormatVersion=1;

    AuthorId authorId;
    ModelSettings settings;
    QVector<Parameter> parameters;
    QVector<Constraint> constraints;
    QVector<Boundary> boundaries;
    QVector<Vertex> vertices;
    QVector<Edge> edges;
    QVector<Facet> facets;
    QVector<Body> bodies;

    static ModelDocument linearSoapFilm();
    static ModelDocument linearString();
    // Errors block Preview/Apply; warnings are guidance the engine decides.
    QList<Diagnostic> validate() const;
    static bool hasErrors(const QList<Diagnostic> &diagnostics);

    // ---- V07 declaration lookup and domain description ----------------------
    const Constraint *constraint(const AuthorId &id) const;
    const Boundary *boundary(const AuthorId &id) const;
    // Exact coordinate expressions of a vertex: its own coordinates, or for a
    // boundary vertex the boundary components with p1..pk replaced by its
    // parameter values.  Nothing is evaluated.  Empty if text does not parse.
    QVector<QString> vertexPosition(const Vertex &vertex) const;
    // Human domain statements: the space a declaration lives in and what an
    // element's assignments leave free.
    QString constraintDomain(const Constraint &constraint) const;
    QString boundaryDomain(const Boundary &boundary) const;
    QString vertexDomain(const Vertex &vertex) const;
    QString propertySummary(const ElementProperties &properties) const;
    Emission emitCanonical() const;
    QJsonObject toJson() const;
    QByteArray serialize() const;
    static std::optional<ModelDocument> deserialize(const QByteArray &bytes,
                                                     QList<Diagnostic> *diagnostics);
};

} // namespace Authoring
