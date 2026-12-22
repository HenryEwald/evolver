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

struct Facet {
    QString ordinal;            // engine facet ordinal (1-based, as text)
    QStringList vertices;       // vertex ordinals in facet orientation
    QString front, back;        // body ordinals, empty when none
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
};

// Element pages exactly as the bridge publishes them (src/bridge.c,
// protocol D-042). Each returns an empty string or the reason it refused.
QString addVertexPage(Source &source, const QJsonObject &page);
QString addFacetPage(Source &source, const QJsonObject &page);
// Model checks before planning: string, simplex, sdim != 3, torus and
// symmetry quotients are refused (transform copies are E2).
QString unsupported(const Source &source);

enum class Selection { Body, FreeFacets, AllFacets };
struct Options {
    Selection selection = Selection::AllFacets;
    QString body;               // body ordinal for Selection::Body
    double scale = 1.0;         // output length per model length
    QString unit = "model length";   // what one output length means, for the sidecar
    int digits = 12;            // significant digits of ASCII coordinates (6..17)
    bool binary = false;        // binary STL stores float32 whatever digits says
};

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
    bool closed() const { return triangles > 0 && boundaryEdges == 0 && nonManifoldEdges == 0; }
};

struct Plan {
    QString problem;            // non-empty: nothing can be written
    QVector<std::array<Vec3, 3>> triangles;   // output units, written winding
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
// Writes the STL then its sidecar with AtomicWrite. Refuses without writing
// when the source identity changed, the plan has a problem, or an open
// surface was not acknowledged. A failed write leaves any destination as it was.
bool save(const QString &path, const Source &source, const Options &options, const Plan &plan,
          bool acknowledgedOpen, const Identity &now, QString *problem, const Writer &writer = {});
QString staleReason(const Source &source, const Identity &now);

}
