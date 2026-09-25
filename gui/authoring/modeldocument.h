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
    // 21e: `parameter NAME parameter_file "FILE"`: the values come from a
    // file of `element-number value` lines read when the datafile loads
    // (src/lexinit2.c, doc/misc.htm#parameter_file), and `value` is empty.
    // The spelling is kept as written; the engine opens it with path_open().
    QString valueFile;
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

// V08-01: one method instance, a src/quantity.c basic_gen_methods[] method
// with its own modulus, flags and integrand.  A named instance is a
// `method_instance` declaration; an inline one (empty name) lives inside one
// quantity, as `method NAME ...` on the quantity, and the engine names it
// <quantity><n>_<method>.  Every value is exact text the engine evaluates.
struct MethodInstance {
    AuthorId authorId;
    QString name;                  // empty for an inline instance
    QString method;                // basic_gen_methods[] spelling
    QString modulus;               // constant expression; empty is the default 1
    bool global=false;             // applies to every element of its type
    bool ignoreFixed=false;
    bool ignoreConstraints=false;
    QString parameter1;            // parameter_1 constant expression, or empty
    QString kVectorOrder;          // k_vector_order integer, or empty
    QString scalarIntegrand;       // scalar_integrand expression
    QVector<QString> vectorIntegrand;   // vector_integrand q1..
    QVector<QString> formIntegrand;     // form_integrand q1..
};

// A quantity's method: an inline instance, or a reference to a named
// `method_instance`.  `globalMethod` is the `global_method` spelling, which
// applies a referenced instance to every element of its type.
struct QuantityMethod {
    bool inlineInstance=true;
    MethodInstance instance;       // inline only
    AuthorId reference;            // named instance, when not inline
    bool globalMethod=false;
};

struct Quantity {
    AuthorId authorId;
    QString name;
    QString role="energy";         // energy, fixed, conserved or info_only
    QString target;                // fixed only: the `= value` constant expression
    QString modulus;               // constant expressions; empty = engine default
    QString tolerance;
    QString volconst;
    QVector<QuantityMethod> methods;
};

struct ElementProperties {
    bool fixed=false;
    bool noRefine=false;
    QVector<AuthorId> constraints;
    AuthorId boundary;       // V07: empty when the element is not on a boundary
    // V08-01: quantities and named method instances this element names.  The
    // engine applies a quantity's methods whose element type matches.
    QVector<AuthorId> quantities;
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
    // V08-02: quadratic model only.  The vertex listed as this edge's third
    // point (its midpoint, which may be off the chord for a curved edge).
    // Empty means the emitter writes a generated midpoint vertex at the
    // chord midpoint, as the engine's linear_to_quad() would place it.
    AuthorId midpoint;
    // V08-03: torus model only.  One entry per space axis, -1, 0 or +1: the
    // head is the head vertex translated by sum(wrap[i] * period i), so the
    // edge crosses the cell face of period i (the `* + -` symbols that follow
    // an edge's vertices, src/lexinit.c read_edges()).  Empty is no crossing.
    QVector<int> wrap;
    // V08-03: a symmetry group's `wrap` value, exact integer expression text
    // encoding a group element (src/quotient.c); empty for the identity.
    QString wrapCode;
};

struct Facet {
    AuthorId authorId;
    QString sourceLabel;
    QVector<OrientedRef> boundary;
    ElementProperties properties;
    // V08-04: simplex model only.  The facet's surface_dimension + 1 vertices
    // in datafile order (src/lexinit.c read_faces); the order is the facet's
    // orientation, and an odd permutation of it is the opposite facet.  A
    // simplex facet has no edge boundary: the engine derives its edges.
    QVector<AuthorId> vertices;
};

struct Body {
    AuthorId authorId;
    QString sourceLabel;
    QVector<OrientedRef> boundary;
    std::optional<QString> targetVolume;
    std::optional<QString> density;
};

// V08-02: representation, element order and integration orders.  Every
// value is a datafile header setting (src/lexinit.c) and is emitted only when
// it differs from the engine default, except the representation and order
// keywords, which are always written.
struct ModelSettings {
    int spaceDimension=3;
    QString representation="soapfilm";   // string, soapfilm or simplex (V08-04)
    // V08-04: simplex only, `surface_dimension`: facets are k-simplices of
    // k + 1 vertices in R^N, 1 <= k <= N.  A soap film is k = 2 and a string
    // k = 1 without the keyword; any other representation keeps 2.
    int surfaceDimension=2;
    QString order="linear";              // linear, quadratic or lagrange
    int lagrangeOrder=0;                 // lagrange only: 1..20 (MAXLAGRANGE)
    // integral_order, integral_order_1d, integral_order_2d: exact integer
    // text, empty for the engine default.
    QString integralOrder;
    QString integralOrder1D;
    QString integralOrder2D;
    // V08-03: periodic and quotient-space models.  `periodic` is empty,
    // "torus" or "torus_filled"; `periods` is empty (the engine's unit cell)
    // or N period vectors of N exact expressions each, row i being period i
    // as `periods` lists it.  `displayPeriods` is the optional display cell.
    // `symmetryGroup` is a src/registry.c sym_register[] name or empty; the
    // group's own parameters (rotation_order, screw_angle, ...) are ordinary
    // document parameters.
    QString periodic;
    QVector<QVector<QString>> periods;
    QVector<QVector<QString>> displayPeriods;
    QString symmetryGroup;
    // 21e: `keep_macros` keeps the datafile's #define macros active for the
    // read section and later commands (doc/datafile.htm#keep_macros);
    // `keep_originals` keeps datafile element numbers as engine ids, like
    // the -i option (doc/datafile.htm#keep_originals).
    bool keepMacros=false;
    bool keepOriginals=false;
    // 21e: `load_library "FILE"` lines, in order: dynamic libraries of
    // compiled functions the engine loads while reading the datafile
    // (doc/datafile.htm#load_library).  Only an engine built with ENABLE_DLL
    // loads one; any other refuses the datafile (error 2204).
    QStringList loadLibraries;
};

// V08-02: a quadratic edge's midpoint as emitted.  `generated` midpoints have
// no author record; the emitter writes them after the author vertices, owned
// by their edge, with the label given here.
struct EmittedMidpoint {
    AuthorId edge;
    AuthorId vertex;            // author vertex, or empty when generated
    QString label;
    QVector<QString> coordinates;
    bool generated=false;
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
    QVector<MethodInstance> methodInstances;   // V08-01: named instances only
    QVector<Quantity> quantities;               // V08-01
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
    // ---- V08-01 quantities and method instances -----------------------------
    const Quantity *quantity(const AuthorId &id) const;
    const MethodInstance *methodInstance(const AuthorId &id) const;
    // The name an element line uses for a quantity or named instance.
    QString quantityTargetName(const AuthorId &id) const;
    // What a quantity or instance computes, stated from the method catalog:
    // role, element types and integrand domain.
    QString quantityDomain(const Quantity &quantity) const;
    QString instanceDomain(const MethodInstance &instance) const;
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
    // ---- V08-02 representation and element order ---------------------------
    // What the settings mean for this document: the representation's element
    // kinds, the order's points per edge/facet and which the engine creates.
    QString settingsDomain() const;
    // Quadratic only: every edge's midpoint in emission order, author or
    // generated.  Empty for linear and Lagrange documents.
    QVector<EmittedMidpoint> quadraticMidpoints() const;
    // ---- V08-03 periodic and symmetry models ------------------------------
    bool torus() const { return !settings.periodic.isEmpty(); }
    // The cell and quotient the settings declare, and what an edge's wrap
    // means: the period crossing it encodes, or the group element code.
    QString periodicDomain() const;
    QString edgeWrapText(const Edge &edge) const;
    // The torus period vectors as numbers when every entry is a plain number
    // (the unit cell when `periods` is empty); advisory, never sent anywhere.
    std::optional<QVector<QVector<double>>> numericPeriods() const;
    // ---- V08-04 higher-dimensional coordinates and simplex incidence --------
    bool simplex() const { return settings.representation=="simplex"; }
    // The dimension of a facet: surface_dimension for a simplex, else 2.
    int facetDimension() const { return simplex()?settings.surfaceDimension:2; }
    // The space and the elements it holds, for the higher-dimensional form.
    QString dimensionDomain() const;
    // A simplex facet's vertex labels in order, its orientation as the sign
    // of the permutation that sorts them (relative to ascending labels), and,
    // when every coordinate is a plain number and the facet is a hypersurface
    // (k = N - 1), its oriented content as the cone from the origin:
    // det(v0..vN-1) / N!.  A body's content is the sum over its oriented
    // facets.  Advisory only; the engine is the numerical authority.
    QString simplexVertexText(const Facet &facet) const;
    int simplexPermutationSign(const Facet &facet) const;
    QString simplexOrientationText(const Facet &facet) const;
    std::optional<double> simplexContent(const Facet &facet) const;
    std::optional<double> bodyContent(const Body &body) const;
    Emission emitCanonical() const;
    QJsonObject toJson() const;
    QByteArray serialize() const;
    static std::optional<ModelDocument> deserialize(const QByteArray &bytes,
                                                     QList<Diagnostic> *diagnostics);
};

} // namespace Authoring
