#pragma once
// SE-FIT E1 (D-EXP-1): validated STL export from exact engine element pages.
//
// Pure logic, no widgets and no engine: the caller pages vertices and facets
// through Engine::queryElements (live revision) or a disposable headless
// engine (retained mesh) and feeds the pages here. Coordinates come only from
// the engine's decimal strings (gui/AGENTS.md rule 1), never from display
// buffers.
//
// Orientation convention. A facet's corners are listed in facet orientation
// and its normal follows the right-hand rule. The bridge's front_body is
// get_facet_body(f), the body the normal points out of (cube.fe face 1 lists
// vertices 1,2,6,5, normal -y, and is a face of body 1 whose interior is +y);
// back_body is the body on the normal side. A body
// selection therefore keeps facets whose front_body is the body and reverses
// those whose back_body is the body, so every exported normal points out of
// the body and a closed body has positive signed volume.
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>
#include <QStringList>
#include <QVector>
#include <array>
#include <functional>

namespace StlExport {

using Vec3 = std::array<double, 3>;
// SE-FIT E2 (D-EXP-4): a homogeneous 4x4 matrix, row-major, applied to the
// column vector (x, y, z, 1) and normalised by the last component, exactly as
// graphgen.c applies view_transforms.
using Matrix = std::array<double, 16>;

struct Facet {
    QString ordinal;            // engine facet ordinal (1-based, as text)
    QStringList vertices;       // vertex ordinals in facet orientation
    QString front, back;        // body ordinals, empty when none
    bool noTransform = false;   // engine no_transform attribute: never copied by view transforms
};

// What the export was taken from. Identity is rechecked on save.
struct Source {
    QString kind = "current";   // "current" (live revision) or "retained" (saved mesh)
    QString label;              // datafile or dump name shown in the dock
    QString representation, modelType;
    int spaceDimension = 3;
    bool torus = false, symmetry = false;
    quint64 generation = 0, revision = 0;   // live identity
    QByteArray sha256;                       // retained identity (dump file digest)
    QHash<QString, Vec3> vertices;           // vertex ordinal -> engine coordinates
    QHash<QString, bool> onConstraint;       // vertex ordinal -> carries a constraint or boundary
    QVector<Facet> facets;
    QStringList bodies;                      // body ordinals referenced by facets, sorted
    QStringList notes;                       // reading notes (for example omitted midpoints)
    // Engine view transforms (display.view_transform_matrices), index 0
    // normally the identity. Empty when the model has none or the engine
    // does not publish them.
    QVector<Matrix> transforms;
    int transformCount = 0;                  // display.view_transform_matrix_count
    bool transformsTruncated = false;        // the published list was cut by the detail budget
};
// Reads display.view_transform_* from a state "display" object into source.
// Returns an empty string or the reason a matrix was refused.
QString addTransforms(Source &source, const QJsonObject &display);

// Element pages exactly as the bridge publishes them (src/bridge.c,
// protocol D-042). Each returns an empty string or the reason it refused.
QString addVertexPage(Source &source, const QJsonObject &page);
QString addFacetPage(Source &source, const QJsonObject &page);
// The queries that read every element of one type (FIX-480). The first page goes by
// offset. Later ones name packed IDs: the engine keeps room for named elements
// before it lists parameters and quantities, so many more fit on a page.
class ElementWalk {
public:
    explicit ElementWalk(const QString &type = {}) : kind(type) {}
    QString type() const { return kind; }
    QJsonObject query() const;
    // Takes the answer to query(); false when it does not advance. done() then
    // tells whether it was the last page.
    bool take(const QJsonObject &page);
    bool done() const { return finished; }
private:
    QString kind;
    qint64 next = 0, found = 0;   // the next 0-based index, and valid elements so far
    quint64 base = 0;             // the packed ID of index 0, once known
    bool finished = false;
};
// Model checks before planning: string, simplex, sdim != 3, torus and
// symmetry quotients are refused (transform copies are E2).
QString unsupported(const Source &source);

enum class Selection { Body, FreeFacets, AllFacets };
// Transformed copies (D-EXP-4). Reflections are export defined; view
// transforms are the engine's own matrices. The original is always copy 0,
// except for AllViewTransforms, which writes exactly the engine's list (as the
// display does) plus the no_transform facets once, untransformed.
enum class Operation { None, ReflectX, ReflectY, ReflectZ, ViewTransform, AllViewTransforms };
enum class Seam { Merge, Keep };
constexpr int kMaxCopies = 64;
constexpr int kMaxTriangles = 2000000;
struct Options {
    Selection selection = Selection::AllFacets;
    QString body;               // body ordinal for Selection::Body
    double scale = 1.0;         // output length per model length
    QString unit = "model length";   // what one output length means, for the sidecar
    int digits = 12;            // significant digits of ASCII coordinates (6..17)
    bool binary = false;        // binary STL stores float32 whatever digits says
    Operation operation = Operation::None;
    int transformIndex = 1;     // engine view transform for Operation::ViewTransform
    int copies = 1;             // apply the operation 1..copies times (1..kMaxCopies)
    Seam seam = Seam::Merge;
};
const char *operationWord(Operation op);
Matrix identity();
Matrix reflection(int axis);    // 0 = x, 1 = y, 2 = z
double determinant(const Matrix &m);
// Empty, or why the matrix cannot be used (not affine, singular, not finite).
QString matrixProblem(const Matrix &m);
bool sameMatrix(const Matrix &a, const Matrix &b);   // after normalising by w, within 1e-12

struct Diagnostics {
    int sourceFacets = 0;       // facets selected before degenerate removal
    int triangles = 0;          // written
    int reversed = 0;           // selected facets written in reverse orientation
    int degenerate = 0;         // zero-area triangles omitted
    int fanned = 0;             // non-triangular facets fan-triangulated
    int boundaryEdges = 0;      // edges used by one written triangle
    int openLoops = 0;          // connected components of the boundary edges
    int nonManifoldEdges = 0;   // edges used by more than two triangles
    int inconsistentEdges = 0;  // edges used twice in the same direction
    int wallEdges = 0;          // boundary edges with both ends on a constraint or boundary
    double signedVolume = 0;    // output units^3; meaningful when closed
    Vec3 lo{0, 0, 0}, hi{0, 0, 0};   // bounds in output units
    // Transformed copies (D-EXP-4).
    int copies = 1;             // copies written, the original included
    int skippedCopies = 0;      // copies whose matrix repeats an earlier one
    int reflectedCopies = 0;    // copies with a negative determinant (winding reversed)
    int trianglesPerCopy = 0;   // triangles of copy 0 before seam removal; -1 when copies differ
    int trianglesBeforeSeam = 0;
    int seamFacesRemoved = 0;   // coincident faces from different copies removed
    int weldedVertices = 0;     // copy vertices snapped onto an earlier copy's vertex
    double weldTolerance = 0;   // output units; 0 when nothing is welded
    bool closed() const { return triangles > 0 && boundaryEdges == 0 && nonManifoldEdges == 0; }
};

struct Plan {
    QString problem;            // non-empty: nothing can be written
    QVector<std::array<Vec3, 3>> triangles;   // output units, written winding
    QVector<Matrix> copyMatrices;              // matrix of each written copy
    // Viewport preview data (SE-FIT Screen 12, D-EXP-5), output units like triangles.
    QVector<int> triangleCopy;                 // copy index of each written triangle (0 = original)
    QVector<std::array<Vec3, 2>> boundarySegments;   // edges used by one written triangle
    QVector<std::array<Vec3, 2>> seamSegments;       // edges shared by triangles of different copies
    Diagnostics d;
    QStringList notes;
    bool needsAcknowledgement() const { return problem.isEmpty() && !d.closed(); }
};

Plan plan(const Source &source, const Options &options);
QByteArray ascii(const Plan &plan, const Options &options, const QString &solidName);
QByteArray binary(const Plan &plan, const QString &header);
// Assumptions sidecar written beside the STL as <file>.json.
QJsonObject sidecar(const Source &source, const Options &options, const Plan &plan);

struct Identity {
    quint64 generation = 0, revision = 0;
    QByteArray sha256;
    bool available = false;     // false: the source is gone (engine restarted, file removed)
};
using Writer = std::function<qint64(QSaveFile &, const QByteArray &)>;
// Writes the STL and its sidecar together or not at all. Refuses without writing
// when the source identity changed, the plan has a problem, or an open
// surface was not acknowledged. A failed write leaves any destination as it was.
bool save(const QString &path, const Source &source, const Options &options, const Plan &plan,
          bool acknowledgedOpen, const Identity &now, QString *problem, const Writer &writer = {});
QString staleReason(const Source &source, const Identity &now);

}
