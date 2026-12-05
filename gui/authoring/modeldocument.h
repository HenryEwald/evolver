#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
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
    // 21n: `optimizing_parameter` (or `optimising_parameter`): the value
    // joins the vertex coordinates as a degree of freedom of the iteration.
    // `delta` (pdelta, the finite-difference step) and `scale` (pscale, the
    // motion multiplier) are constant expressions, empty for the engine
    // defaults 0.0001 and 1 (src/lexinit2.c read_parameter); any parameter
    // may carry them (doc/datafile.htm#optimizing_parameter).
    bool optimizing=false;
    QString delta;
    QString scale;
    // 21e: `parameter NAME parameter_file "FILE"`: the values come from a
    // file of `element-number value` lines read when the datafile loads
    // (src/lexinit2.c, doc/misc.htm#parameter_file), and `value` is empty.
    // The spelling is kept as written; the engine opens it with path_open().
    QString valueFile;
};

// 21j: the energy and content integrands a constraint or boundary declares
// (src/lexinit2.c read_constraint/read_boundary).  `energy` is e1..eK and
// `content` c1..cK, exact expression text over x1..xN parsed with
// exparse(SDIM); empty means the block is absent.  The engine integrates them
// over the edges on the declaration (a soap film, K = N), or
// evaluates the one component on its vertices (a string, K = 1); energy adds
// to the total energy, content to the volume of each body whose facets hold
// those edges.  `contentRank` is the content_rank constant expression, empty
// for the engine default 0.  Nothing here is evaluated by the GUI.
struct DeclarationIntegrands {
    QVector<QString> energy;
    QVector<QString> content;
    QString contentRank;
    bool operator==(const DeclarationIntegrands &other) const {
        return energy==other.energy && content==other.content && contentRank==other.contentRank;
    }
    bool operator!=(const DeclarationIntegrands &other) const { return !(*this==other); }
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
    DeclarationIntegrands integrands;   // 21j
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
    // 21j: integrands over x1..xN (not p1..pk), and partner_hitting, a flag
    // for vertices with hit_partner (src/lexinit2.c).
    DeclarationIntegrands integrands;
    bool partnerHitting=false;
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
    // 21p: `element_modulus NAME`: a real scalar extra attribute of the
    // method's element type, declared above, whose value on each element
    // multiplies that element's contribution (engine errors 2123-2125).
    QString elementModulus;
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
    // 21p: `lagrange_multiplier`: the constant expression the engine takes
    // as the quantity's starting Lagrange multiplier (its pressure).
    QString lagrangeMultiplier;
    QVector<QuantityMethod> methods;
    // 21p: `function EXPR`: a compound quantity, a function of the values
    // of method instances and quantities declared above it
    // (doc/quants.htm, read_named_quantity() FUNCTION_).  It excludes a
    // method list (engine errors 1737/1740).
    QString function;
};

// 21m: a user extra attribute, `define <element> attribute NAME TYPE[n]...`
// (src/lexinit.c DEFINE_, doc/datafile.htm#extra decl).  `element` is
// vertex, edge, facet, body or facetedge (the reader's element types; any
// section spelling of them is read the same).  `type` is one of the numeric
// datatypes of src/skeleton.c datatype_name[] (real, integer, ulong_int,
// uchar, ushort_int, uint, long_int, char, short_int); `sizes` holds one
// integer literal per dimension, at most MAXARRAYDIMS = 8, and is empty for a
// scalar.  Rules are the ones measured on the CLI (validate()).  The
// `function` form is not offered: every datafile function attribute is
// refused by this engine (DATAFILE ERROR 2099) or ends it.
struct ExtraAttribute {
    AuthorId authorId;
    QString element="vertex";
    QString name;
    QString type="real";
    QVector<int> sizes;
    int count() const {   // values per element
        int n=1;
        for(const int size: sizes) n*=qMax(0,size);
        return n;
    }
    bool operator==(const ExtraAttribute &other) const {
        return authorId==other.authorId && element==other.element && name==other.name &&
               type==other.type && sizes==other.sizes;
    }
};

// A global array declared in the datafile header.  The initializer is kept
// verbatim so partial brace lists retain their spelling and omitted zeros.
struct HeaderArray {
    AuthorId authorId;
    QString name;
    QString type="real";
    QVector<int> sizes;
    QString initializer;
    bool operator==(const HeaderArray &other) const {
        return authorId==other.authorId && name==other.name && type==other.type &&
               sizes==other.sizes && initializer==other.initializer;
    }
};

// 21m: one element's initial value of an extra attribute, the initializer
// text as the element line states it after the attribute name: one constant
// expression for a scalar; for an array nested braces (`{1, 2, 3}`,
// `{{1, 2}, {3, 4}}`) or, for a one-dimensional array only, values without
// braces (`0 0`).  Missing trailing entries are zero (the reader's rule).
struct AttributeValue {
    AuthorId attribute;
    QString value;
    bool operator==(const AttributeValue &other) const {
        return attribute==other.attribute && value==other.value;
    }
};

// 21m: an initializer read the way src/lexinit.c read_attribute_value()
// reads it: `entries` holds every value in row-major order, empty where the
// initializer leaves an entry out (the engine stores zero).  `error` is the
// engine's refusal (with its number) when the text is not an initializer
// for those sizes.
struct AttributeInitializer {
    QVector<QString> entries;
    QString error;
};
AttributeInitializer parseAttributeInitializer(const QString &text,const QVector<int> &sizes);
// The initializer the value editor writes for `entries` (row-major): a
// scalar's one expression, or nested braces `{a, b}` / `{{a, b}, {c, d}}`.
// An empty entry is written 0.
QString attributeInitializerText(const QVector<int> &sizes,const QVector<QString> &entries);
// The numeric datatype names the author model offers, in the engine's order.
const QStringList &attributeDatatypes();
// `[3][2]` for sizes {3, 2}; empty for a scalar.
QString attributeSizesText(const QVector<int> &sizes);

struct ElementProperties {
    bool fixed=false;
    bool noRefine=false;
    QVector<AuthorId> constraints;
    AuthorId boundary;       // V07: empty when the element is not on a boundary
    // V08-01: quantities and named method instances this element names.  The
    // engine applies a quantity's methods whose element type matches.
    QVector<AuthorId> quantities;
    // 21k: valued properties an element line states (src/lexinit.c
    // read_edges, read_faces), exact text as written, empty when absent.
    // `color` is an edge's or a facet's color (a facet's sets both sides),
    // `frontColor` / `backColor` a facet's sides: an integer or a color name
    // (the lexer reads a name as its number).  `density` is an edge's or a
    // facet's surface tension, a constant expression (also spelled
    // `tension`).  `tag` is a facet's integer tag.  `original` is the
    // element's `original` number, a positive integer the engine keeps in
    // place of the datafile label.  validate() refuses a value on an element
    // type whose reader ignores it.
    QString color;
    QString frontColor;
    QString backColor;
    QString density;
    QString tag;
    QString original;
    // 21l: element flags, measured on the CLI (src/lexinit.c).  `bare`:
    // vertices and edges; `hitPartner`: vertices; `noncontent`: edges and
    // facets; `noDisplay`: facets (`nodisplay` is the same token, an alias
    // spelling the kept text keeps, D-082).  `efixed` is an edge's fixed flag
    // spelled `efixed`: its own token (EFIXED_ sets FIXED on edges only), so
    // the model keeps it; it is meaningful only with `fixed`.  validate()
    // refuses a flag on an element type whose reader ignores it (warnings
    // 2105, 2110, 2115).
    bool efixed=false;
    bool bare=false;
    bool hitPartner=false;
    bool axialPoint=false; // vertex on a symmetry axis (src/lexinit.c)
    bool noncontent=false;
    bool noDisplay=false;
    // 21m: extra attribute initial values, in the order the line gives them.
    QVector<AttributeValue> extras;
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
    // 21s: interior points in tail-to-head order. Empty generates chord points.
    QVector<AuthorId> lagrangePoints;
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
    // 21s: complete triangular lattice, including corners and edge points.
    // Empty generates the list from the oriented boundary.
    QVector<AuthorId> lagrangePoints;
};

struct Body {
    AuthorId authorId;
    QString sourceLabel;
    QVector<OrientedRef> boundary;
    std::optional<QString> targetVolume;
    std::optional<QString> density;
    // 21k: src/lexinit.c read_bodies(): a prescribed pressure and a volume
    // constant (constant expressions; the engine refuses pressure with a
    // target volume, error 1203) and the `original` number.  Empty is absent.
    QString pressure;
    QString volconst;
    QString original;
    QVector<AttributeValue> extras;   // 21m
};

// V08-02: representation, element order and integration orders.  Every
// value is a datafile header setting (src/lexinit.c) and is emitted only when
// it differs from the engine default, except the representation and order
// keywords, which are always written.

// 21o: the datafile header's evolution settings (src/lexinit.c).  The flags
// are bare keywords (AUTOPOP_, AUTOPOP_QUARTIC_, MEAN_CURV_ for
// area_normalization, EFFECTIVE_AREA_, JIGGLE_, RUNGE_KUTTA_); autochop and
// diffusion read one constant expression, empty meaning the line is absent
// (the toggle off); scale reads one constant expression, empty for the
// engine's 0.1, and `fixed` after it puts the scale in fixed mode.  A
// missing value is refused (engine warnings 1080, 1079, 1103; the reader
// then misreads the next line).  conj_grad is no header keyword (SYNTAX ERROR
// 1106, measured): it is a read-section toggle.
struct EvolutionSettings {
    bool autopop=false;
    bool autopopQuartic=false;
    QString autochop;          // autochop length
    bool areaNormalization=false;
    bool effectiveArea=false;
    bool jiggle=false;
    bool rungeKutta=false;
    QString diffusion;         // diffusion coefficient
    QString scale;
    bool scaleFixed=false;
    bool operator==(const EvolutionSettings &o) const {
        return autopop==o.autopop && autopopQuartic==o.autopopQuartic && autochop==o.autochop &&
               areaNormalization==o.areaNormalization && effectiveArea==o.effectiveArea && jiggle==o.jiggle &&
               rungeKutta==o.rungeKutta && diffusion==o.diffusion && scale==o.scale && scaleFixed==o.scaleFixed;
    }
    bool operator!=(const EvolutionSettings &o) const { return !(*this==o); }
    bool empty() const { return *this==EvolutionSettings{}; }
};

// 21u: the background metric and the header's view and display defaults
// (src/lexinit.c METRIC_, CONFORMAL_, KLEIN_METRIC_, VIEW_MATRIX_,
// DISPLAY_ORIGIN_, CLIP_COEFF, SLICE_COEFF, INTERP_BDRY_PARAM_,
// ZOOM_VERTEX_, ZOOM_RADIUS_).  Every value is exact text, empty for none.
struct MetricViewSettings {
    // `metric` (an N x N grid of coordinate formulas) or `conformal_metric`
    // (one scalar formula); empty for the Euclidean metric.  The reader keeps
    // one metric, so the two are one choice.
    QString metricKind;
    QVector<QVector<QString>> metric;
    QString conformalMetric;
    bool kleinMetric=false;            // klein_metric: the Klein hyperbolic metric
    // view_matrix: the (N+1) x (N+1) homogeneous view as constant expressions.
    QVector<QVector<QString>> viewMatrix;
    QVector<QString> displayOrigin;    // N constants
    // clip_coeff = {{...},...}: up to MAXCLIPS (10) planes of N+1 values;
    // slice_coeff = {...}: one plane of N+1 values.
    QVector<QVector<QString>> clipCoeff;
    QVector<QString> sliceCoeff;
    bool interpBdryParam=false;        // interp_bdry_param
    QString zoomVertex;                // a vertex label
    QString zoomRadius;                // a constant expression
    bool operator==(const MetricViewSettings &o) const {
        return metricKind==o.metricKind && metric==o.metric && conformalMetric==o.conformalMetric &&
               kleinMetric==o.kleinMetric && viewMatrix==o.viewMatrix && displayOrigin==o.displayOrigin &&
               clipCoeff==o.clipCoeff && sliceCoeff==o.sliceCoeff && interpBdryParam==o.interpBdryParam &&
               zoomVertex==o.zoomVertex && zoomRadius==o.zoomRadius;
    }
    bool operator!=(const MetricViewSettings &o) const { return !(*this==o); }
    bool empty() const { return *this==MetricViewSettings{}; }
};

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
    // 21t1: the torus display mode the model starts in (raw_cells, clipped or
    // connected).  The engine has these as commands only (src/evalmore.c),
    // so it is emitted as the first read-section line.  Empty leaves the
    // engine's default display.
    QString torusDisplay;
    // 21t: each view transform is a homogeneous (N+1) x (N+1) matrix.
    // The two declarations have different engine semantics, so keep the kind.
    QString viewTransformKind; // view_transforms or view_transform_generators
    QVector<QVector<QVector<QString>>> viewTransforms;
    QVector<bool> viewSwapColors;
    QVector<QString> viewTransformColors;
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
    // 21l: `symmetric_content`: body volumes use the symmetric form of the
    // divergence integrand (doc/datafile.htm#symmetric_content).
    bool symmetricContent=false;
    // `everything_quantities`: every energy, volume and content becomes a
    // named quantity at load, like the -q option (src/lexinit.c sets
    // option_q).  Quadratic symmetric content needs it (ERROR 1038,
    // src/filmq.c).
    bool everythingQuantities=false;
    // 21n: `constraint_tolerance` (a vertex satisfies a level-set constraint
    // within it; engine default 1e-12) and `scale_limit` (the upper bound of
    // the iteration's scale factor; engine default 1): constant expressions,
    // empty for the default.  The global target_tolerance is no datafile
    // header keyword (SYNTAX ERROR 1106, measured); a fixed quantity's own
    // `tolerance` is the datafile's target tolerance (Quantity::tolerance).
    QString constraintTolerance;
    QString scaleLimit;
    // 21q: datafile gravity_constant, an exact constant expression. Empty
    // leaves the engine default (1); zero explicitly disables gravity.
    QString gravityConstant;
    // 21q1-4: accepted legacy header energies. A present key with an empty
    // value is a bare flag; Wulff stores the unquoted filename. The key is
    // canonical, while a source patch keeps the original keyword spelling.
    QMap<QString,QString> legacyEnergies;
    // 21r: header physical settings. A present empty value is a bare switch;
    // mobility_tensor is stored as N rows of N formula cells.
    QMap<QString,QString> physicalSettings;
    QVector<QVector<QString>> mobilityTensor;
    // Imported header identity declarations are displayed but not editable.
    QMap<QString,QString> identityMetadata;
    // Source observations for contextual metadata (element/quantity fields).
    // These are informational and are never emitted as header declarations.
    QMap<QString,QString> identityObservations;
    // 21o: the header's evolution toggles and scale (EvolutionSettings).
    EvolutionSettings evolution;
    // 21p: default method names (src/lexinit.c LENGTH_METHOD_NAME_,
    // AREA_METHOD_NAME_, VOLUME_METHOD_NAME_): a compiled method or a
    // method_instance name, empty for the engine's default.  Any of them
    // converts the model to named quantities while it loads.  In R^2 the
    // reader stores volume_method_name as the area method.
    QString lengthMethodName;
    QString areaMethodName;
    QString volumeMethodName;
    // 21p: hessian_special_normal_vector c1..cN: N expressions of the
    // coordinates, empty for none (doc/datafile.htm).
    QVector<QString> hessianNormal;
    MetricViewSettings metricView;       // 21u
};

// 21n: one `suppress_warning N` or `unsuppress_warning N` header line.  The
// engine keeps a list of suppressed warning numbers while it reads the
// datafile and afterwards (src/lexinit.c, at most MAXSUPPRESS = 100):
// suppress appends N, unsuppress removes one entry N.  Lines are read in
// order, so a warning is silenced only from its suppress line on.
struct WarningControl {
    AuthorId authorId;
    bool suppress=true;
    int number=0;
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
    QVector<WarningControl> warningControls;    // 21n: in datafile order
    QVector<ExtraAttribute> attributes;         // 21m: extra attribute declarations
    QVector<HeaderArray> headerArrays;          // 21x-array-headers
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
    // ---- 21n warning controls and optimizing parameters -------------------------
    // The warning numbers the engine suppresses after the warning lines, in
    // the order its list holds them (unsuppress moves the last entry into the
    // removed one's place, as src/lexinit.c does).
    QVector<int> suppressedWarnings() const;
    // What a parameter's optimization settings mean: fixed or optimizing,
    // with the step and motion scale the engine uses.
    QString optimizationText(const Parameter &parameter) const;
    // ---- 21m extra attributes -------------------------------------------------
    const ExtraAttribute *attribute(const AuthorId &id) const;
    const HeaderArray *headerArray(const AuthorId &id) const;
    // What a declaration holds: its element type, datatype and shape, and
    // how many elements of the document give it a value.
    QString attributeDomain(const ExtraAttribute &attribute) const;
    // Every element's value of one attribute: (element kind, label, value).
    struct AttributeUse { QString kind; QString label; AuthorId element; QString value; };
    QVector<AttributeUse> attributeUses(const AuthorId &attribute) const;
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
    // 21j: the number of components the engine integrates for this model: 1
    // for a string (evaluated on vertices), N for a soap film (a vector field
    // integrated over edges), C(N, k-1) for a k-dimensional simplex model.
    int integrandComponents() const;
    // What a declaration's integrands add and where the engine evaluates them.
    QString integrandDomain(const DeclarationIntegrands &integrands) const;
    // The declaration (constraint or boundary) with id, its integrands.
    const DeclarationIntegrands *integrands(const AuthorId &id) const;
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
    // ---- 21k advisory values and orientation --------------------------------
    // The value of constant expression text with the declared parameters'
    // own values substituted: numbers, pi and e, parameters, + - * / ^,
    // unary signs, parentheses and the unary and binary math functions.
    // Anything else (a macro, an internal variable, a coordinate) has no
    // advisory value.  Never sent to an engine; the engine is the authority.
    std::optional<double> advisoryValue(const QString &text) const;
    // 21o: the engine reads a `scale` line directly after a parameter
    // declaration as that parameter's pscale (measured).  The emission writes
    // the evolution settings after the parameters and tolerances, scale last;
    // when scale would be the only line there, it goes above the parameters
    // if it reads none (scaleLeadsHeader) and is refused if it reads one
    // (scaleFollowsParameter).
    bool evolutionReadsParameter(const QString &text) const;
    bool scaleLeadsHeader() const;
    bool scaleFollowsParameter() const;
    // A vertex's position in R^3 from advisoryValue() of vertexPosition().
    std::optional<QVector<double>> advisoryPosition(const Vertex &vertex) const;
    // The signed volume a soap-film body in R^3 encloses by its oriented
    // facets (each facet a fan from its vertex centroid, as the engine
    // refines a polygon), when every position has an advisory value and the
    // body is closed (each edge bounds two of its facets).  Positive when
    // the facet normals point out of the body.  Not for a string, simplex or
    // quotient model.
    std::optional<double> advisoryBodyVolume(const Body &body) const;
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
