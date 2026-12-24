#pragma once
// Critical point tools (D-243): what kind of point is the surface on?
//
// Pure logic, no window and no engine. These functions build the Evolver
// commands the Stability page sends through Shell::dispatch and read back the
// lines those commands print. The engine stays the numerical authority: every
// number here was printed by the engine; this file only turns the numbers
// into a label.
//
// Every command that moves the surface first saves the coordinates and every
// boundary parameter in vertex attributes, and puts them back before it
// ends, so a check never changes the user's surface. The attributes are
// defined by definitions(), which goes outside any redirected block.
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cmath>

namespace Critical {

// The engine settings a command must leave as it found them. They come from
// the published state (second_order, topology_settings, representation,
// space_dimension), read when the command is built.
struct EngineState {
    bool linearMetric = false;   // second_order.linear_metric
    bool hessianNormal = true;   // second_order.normal
    bool autopop = false;        // topology_settings.autopop
    bool autochop = false;       // topology_settings.autochop
    bool soapfilm = true;        // representation == "soapfilm": vertex normals exist
    int dimension = 3;           // space_dimension: 2 or 3 coordinates
};

// The same settings from the engine's own published state.
EngineState engineState(const QJsonObject &publishedValues);

// Rigid-mode pins and the generated gap energy of a fluid study (CC-9, R-5).
// Both are empty for a model that is not a generated study.
struct StudyHooks {
    QStringList pins;            // quantities fixed at their current value
    double gapConstant = 0;      // 0 when the study has no gap energy
};

struct ClassifyOptions {
    EngineState engine;
    StudyHooks study;
    bool linearMetric = true;    // classify with linear_metric on
    bool normalModes = true;     // hessian_normal on while classifying
    bool residual = true;        // one g step on a saved copy measures the residual
    int newtonSteps = 3;
    int ritzCount = 5;
};

// Attribute definitions shared by every command here. They must be sent as
// their own lines, outside a `{ ... } >>> file` block.
QString definitions();
// Save every vertex's coordinates and boundary parameters (up to 8) in one of
// the real[11] attributes definitions() makes (gui_cp_c for a caller outside
// this file), and put them back; loadSurface ends with recalc, which sets the
// one-sided wall hits from the position. Put back only while vertex_count is what it was at the save.
QString saveSurface(const EngineState &, const QString &attribute);
QString loadSurface(const EngineState &, const QString &attribute);

// Newton check, Hessian inertia and the lowest Ritz values, then restore.
// The returned text is several lines: definitions (and convert_to_quantities
// when the study has a gap) first, the work as the last line.
QString classifyCommand(const ClassifyOptions &);

struct ClassifyResult {
    bool valid = false;          // inertia, Ritz values and every Newton step were printed
    QString error;               // why not valid
    QVector<double> newtonSteps; // largest vertex move per step, in mean edge lengths
    QVector<double> energyChanges;
    // Disjoint, and they sum to the engine's count: a Ritz value in the zero
    // band is taken out of the bin the probe put it in (FIX-246).
    int negative = 0, zero = 0, positive = 0;
    QVector<double> ritz;        // the lowest eigenvalues with negative modes, else those nearest zero
    double lambdaMin = NAN;      // lowest Ritz value
    double lambdaNearZero = NAN; // Ritz value nearest zero: the one that decides marginal
    double shift = NAN;          // the ritz shift the engine used
    double normalResidual = NAN, tangentialResidual = NAN, totalResidual = NAN;
    double energy = NAN, restoredEnergy = NAN;
    double meanEdge = NAN;
    int vertices = 0, edges = 0, facets = 0;
    bool restoreTried = false;   // the restore ran, whatever its energy
    bool restored = false;       // it ran and the starting energy came back (FIX-245)
    bool linearMetric = false, normalModes = true;
    bool gapOff = false;         // the check ran with the gap energy off (R-5)
    int hessianIndex = -1;       // last "Index: N" the Newton steps printed, -1 if none
};
// zeroTolerance: a Ritz value with |v| <= this counts as a zero mode.
// asked: the options the command was built from. A listing with fewer Newton
// steps or Ritz values than they request is not valid.
// The energy a restore must bring back: equal up to rounding, both finite.
bool sameEnergy(double, double);
ClassifyResult parseClassify(const QString &text, double zeroTolerance = 1e-6, const ClassifyOptions &asked = {});

enum class PointType { Unknown, NotCritical, Minimum, Saddle, Marginal };
struct Thresholds {
    double newton = 1e-6;        // last Newton step, in mean edge lengths, that counts as converged
    double zero = 1e-6;          // |lambda| that counts as a zero mode
    double marginal = 1e-4;      // |lambda_min| below this is marginal
};
struct Verdict {
    PointType type = PointType::Unknown;
    int index = 0;               // number of negative modes for a saddle
    QString label;               // "Minimum", "Saddle, index 1", ...
    QString certificate;         // one line under the label
    QString explanation;         // a sentence or two for the reader
};
Verdict verdict(const ClassifyResult &, const Thresholds & = {});
QString typeName(PointType);
// The label a sweep row gets from the counts it already records. A sweep
// point is accepted only after its relax converged, so no Newton column.
PointType rowType(int negative, int neutral, double lambdaMin, const Thresholds & = {});

// Mode viewer: move the surface along the Hessian eigenvector nearest
// `lambda` so the largest vertex move is amplitude mean edges, and colour
// facets by normal displacement (blue in, red out). The first call saves the
// surface and its facet colours; later calls start from that saved copy.
struct ModeOptions {
    EngineState engine;
    StudyHooks study;
    double lambda = 0;           // a Ritz value from Classify
    int mode = 1;                // 1-based, only for the printed tag
    double amplitude = 0.05;     // in mean edge lengths
    int sign = 1;                // +1 or -1
    bool linearMetric = true, normalModes = true;
    bool saved = false;          // a copy is already saved: start from it
    bool colour = true;
};
QString modeCommand(const ModeOptions &);
// Put the saved surface and its facet colours back.
QString restoreCommand(const EngineState &);
// Put back the copy Classify saved, for a check the engine stopped with an
// error before its own restore ran.
QString restoreClassifyCommand(const EngineState &);
struct ModeResult {
    bool valid = false; QString error;
    int mode = 0; double lambda = NAN, step = NAN, moved = NAN, energyChange = NAN;
    QVector<int> bins;           // facets per colour bin, blue to red
};
ModeResult parseMode(const QString &);
// restored: the restore ran and the saved energy came back.
struct RestoreResult { bool restored = false; double energy = NAN, original = NAN; QString error; };
RestoreResult parseRestore(const QString &);

// Perturb and relax: from the saved surface, move along the mode by
// +amplitude and -amplitude, relax each with plain g until the relative
// energy change is below tolerance (at most maxSteps), record each result's
// energy, distance and inertia, keep each result's coordinates for Load, and
// put the surface back.
struct PerturbOptions {
    EngineState engine;
    StudyHooks study;
    double lambda = 0; int mode = 1;
    double amplitude = 0.05;
    bool plus = true, minus = true;
    double tolerance = 1e-7;     // relative energy change per step
    int maxSteps = 500;
    bool classify = true;        // inertia of each result
    bool linearMetric = true, normalModes = true;
    bool saved = false;
};
QString perturbCommand(const PerturbOptions &);
// Show one side's relaxed result (the saved surface stays saved for Restore).
QString loadSideCommand(const EngineState &, int sign);
struct PerturbSide {
    int sign = 0; bool valid = false; QString error;
    double pushEnergy = NAN;     // energy just after the push
    double pushDistance = NAN;   // largest vertex move of the push, in mean edges
    QVector<double> energies;    // energy after each relax step
    int steps = 0; double energy = NAN, energyChange = NAN, distance = NAN;
    double lastChange = NAN;     // relative energy change of the last relax step
    bool settled = false;        // the relax stopped on tolerance, not on the step limit
    int negative = -1, zero = -1, positive = -1;
    bool kept = false;           // coordinates saved for Load
    bool fellAway = false;       // it ended lower and farther away than the push alone
};
struct PerturbResult {
    bool valid = false; QString error;
    double startEnergy = NAN; bool restored = false;
    QVector<PerturbSide> sides;
    QString summary;             // one sentence: comes back, falls away, ...
};
PerturbResult parsePerturb(const QString &, double tolerance = 1e-7);

// Lambda_min tracking. A sample is one Classify on one mesh.
struct Sample {
    int vertices = 0, facets = 0; double meanEdge = NAN, lambdaMin = NAN; bool linearMetric = false;
    PointType type = PointType::Unknown; double energy = NAN;
};
// Refinement level of each sample: 0 for the coarsest, +1 for each halving of
// the mean edge (rounded), so r gives 0, 1, 2, ...
QVector<int> refinementLevels(const QVector<Sample> &);
// The x value where a series crosses zero, by linear interpolation between
// the last point at or above zero and the next below it; NaN when it doesn't.
double zeroCrossing(const QVector<double> &x, const QVector<double> &y);

// Convergence monitor. One sample per relax step from engine output: the
// engine's own "N. area: A energy: E scale: s" lines, with the normal
// residual merged in where a monitored loop printed "gui_residual_step".
// A "gui_point <label>" line starts a point; a FLUID_SWEEP row closes one.
struct Residual { int step = 0; double energy = NAN, relativeChange = NAN, normal = NAN; };
struct Trace {
    QString label;               // from the gui_point line or the sweep row
    QVector<Residual> samples;
    bool finished = false;       // a later point began, or the transcript said so
};
// Append the complete lines of `text` to traces (the last trace continues).
// Returns the unparsed tail so the caller can keep it for the next read.
QString appendTranscript(QVector<Trace> &traces, const QString &text);
enum class TraceState { Running, Converged, Stalled };
// Converged: the last relative change is below tolerance. Stalled: the last
// `flatSteps` changes are each above tolerance but the energy moved less
// than tolerance * flatSteps in total, relative.
TraceState traceState(const Trace &, double tolerance = 1e-7, int flatSteps = 100);
// The monitored relax loop: the converge loop (same variables, so its
// convergence reads stay valid) plus a residual line every 10 steps.
// soapfilm picks the normal component; otherwise the planar velocity.
QString monitoredRelax(int limit, double tolerance, bool soapfilm);
// The command that starts a point in the monitor: printf "gui_point label".
QString pointMarker(const QString &label);

}
