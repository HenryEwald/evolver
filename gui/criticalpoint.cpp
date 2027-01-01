#include "criticalpoint.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace Critical {
namespace {
QString num(double x) { return QString::number(x, 'g', 17); }
QString onOff(bool on) { return on ? "on" : "off"; }

// Each foreach goes in its own braces: Evolver 2.30c misreads a foreach
// that follows another foreach whose body has three assignments (D-243).
QString eachVertex(const QString &body) { return "{ foreach vertex gui_cp_v do { " + body + " } }"; }
QString eachFacet(const QString &body) { return "{ foreach facet gui_cp_f do { " + body + " } }"; }

QStringList axes(const EngineState &e) { return e.dimension == 2 ? QStringList{"x", "y"} : QStringList{"x", "y", "z"}; }

// attribute[1..3] := coordinates, attribute[4..] := every boundary parameter.
// sizeof(p) is the most parameters any boundary declares, 0 in a model
// without boundaries. A vertex off a boundary may use the space for its own
// values, so it is copied too.
QString eachParameter(const QString &body)
{
    return eachVertex("for (gui_cp_i := 1; gui_cp_i <= sizeof(p); gui_cp_i += 1) { " + body + " }");
}
QString saveCoordinates(const EngineState &e, const QString &attribute)
{
    QStringList body;
    const auto a = axes(e);
    for (int i = 0; i < a.size(); ++i)
        body << QString("gui_cp_v.%1[%2] := gui_cp_v.%3").arg(attribute).arg(i + 1).arg(a[i]);
    return eachVertex(body.join("; ")) + "; " + eachParameter(QString("gui_cp_v.%1[gui_cp_i+3] := gui_cp_v.p[gui_cp_i]").arg(attribute));
}
// recalc places a boundary vertex from its parameters, so they must all be
// back before it. For a vertex on constraints it clears the one-sided hits and
// sets them again from the position (project_v_constr, RESET_ONESIDEDNESS), so
// the saved coordinates bring the saved hit state back. Constraints are never
// unset here: a restore must not be able to lose one (FIX-243).
QString loadCoordinates(const EngineState &e, const QString &attribute)
{
    QStringList body;
    const auto a = axes(e);
    for (int i = 0; i < a.size(); ++i)
        body << QString("gui_cp_v.%1 := gui_cp_v.%2[%3]").arg(a[i], attribute).arg(i + 1);
    return eachParameter(QString("gui_cp_v.p[gui_cp_i] := gui_cp_v.%1[gui_cp_i+3]").arg(attribute)) + "; " + eachVertex(body.join("; ")) + "; recalc";
}
// Largest vertex distance from the coordinates in attribute, over mean edge.
QString distance(const EngineState &e, const QString &attribute, const QString &meanEdge)
{
    QStringList terms;
    const auto a = axes(e);
    for (int i = 0; i < a.size(); ++i)
        terms << QString("(%1-%2[%3])^2").arg(a[i], attribute).arg(i + 1);
    return "max(vertex, sqrt(" + terms.join("+") + "))/" + meanEdge;
}
// Normal displacement of a vertex from the saved surface (soapfilm only).
QString normalDisplacement(const QString &vertex)
{
    QStringList terms;
    const QStringList a{"x", "y", "z"};
    for (int i = 0; i < 3; ++i)
        terms << QString("(%1%2-%1gui_cp_x0[%3])*%1gui_cp_n[%3]").arg(vertex, a[i]).arg(i + 1);
    return terms.join("+");
}
// The saved surface for mode, perturb and restore: the globals gui_cp_count,
// gui_cp_lbar and gui_cp_e0, coordinates, vertex normals and facet colours.
// gui_cp_painted is 1 while the facets have the colours of a mode.
QString saveSnapshot(const EngineState &e)
{
    QString text = "gui_cp_count := vertex_count; gui_cp_lbar := sum(edge,length)/edge_count; gui_cp_e0 := total_energy; " + saveCoordinates(e, "gui_cp_x0");
    if (e.soapfilm && e.dimension == 3)
        text += "; " + eachVertex("gui_cp_v.gui_cp_n[1] := gui_cp_v.vertexnormal[1]; gui_cp_v.gui_cp_n[2] := gui_cp_v.vertexnormal[2]; gui_cp_v.gui_cp_n[3] := gui_cp_v.vertexnormal[3]");
    if (e.soapfilm)
        text += "; " + eachFacet("gui_cp_f.gui_cp_col[1] := gui_cp_f.frontcolor; gui_cp_f.gui_cp_col[2] := gui_cp_f.backcolor") + "; gui_cp_painted := 0";
    return text;
}
// Puts the saved facet colours back after a mode was shown (FIX-483). Colours
// that the user gave the facets since then stay.
QString unpaint(const EngineState &e)
{
    if (!e.soapfilm) return {};
    return "if gui_cp_painted then { " + eachFacet("gui_cp_f.frontcolor := gui_cp_f.gui_cp_col[1]; gui_cp_f.backcolor := gui_cp_f.gui_cp_col[2]")
        + "; gui_cp_painted := 0 }; ";
}
QString restoreLine() { return "printf \"gui_cp_restored %.17g %.17g\\n\", total_energy, gui_cp_e0"; }
QString refuseLine() { return "printf \"gui_cp_restore_failed %d %d\\n\", vertex_count, gui_cp_count"; }

// Second-order settings for a probe, and their way back.
struct Wrap { QString on, off; };
Wrap settings(const EngineState &e, bool linearMetric, bool normalModes, const StudyHooks &study)
{
    Wrap w;
    if (linearMetric != e.linearMetric) {
        w.on += "linear_metric " + onOff(linearMetric) + "; ";
        w.off += "linear_metric " + onOff(e.linearMetric) + "; ";
    }
    if (normalModes != e.hessianNormal) {
        w.on += "hessian_normal " + onOff(normalModes) + "; ";
        w.off += "hessian_normal " + onOff(e.hessianNormal) + "; ";
    }
    // R-5: the gap is an energy only while gap_quant is an energy.
    if (study.gapConstant != 0) {
        w.on += "gap_constant := 0; set gap_quant info_only; ";
        w.off = "set gap_quant energy; gap_constant := " + num(study.gapConstant) + "; " + w.off;
    }
    // CC-9: rigid-mode pins fixed at their current value.
    for (const auto &pin : study.pins) {
        w.on += pin + ".target := " + pin + ".value; fix " + pin + "; ";
        w.off = "unfix " + pin + "; " + w.off;
    }
    return w;
}
// Topology changes would make the saved copy unusable; hold them off.
Wrap topology(const EngineState &e)
{
    Wrap w;
    if (e.autopop) { w.on += "autopop off; "; w.off += "autopop on; "; }
    if (e.autochop) { w.on += "autochop off; "; w.off += "autochop on; "; }
    return w;
}
QString leading(const StudyHooks &study)
{
    // The converted gap quantity exists only after conversion (R-5).
    return definitions() + (study.gapConstant != 0 ? "convert_to_quantities\n" : QString());
}
// Move along the eigenvector nearest lambda so the largest vertex move is
// `amplitude` mean edges: a unit move measures the eigenvector's size.
// eigenprobe(lambda, n) leaves its eigenvector in the vertex force, but
// move follows the vertex velocity, so the vector is copied across (D-243).
// The step is sized from the largest velocity, so the surface moves once:
// a trial move of 1 can throw a small model far outside its constraints.
// The probe sits just below lambda: at an exact eigenvalue the shifted
// Hessian is singular and the inverse iteration returns no direction.
QString moveAlong(const EngineState &e, const StudyHooks &study, double lambda, double amplitude, int sign, bool metric, bool normal)
{
    const auto w = settings(e, metric, normal, study);
    QStringList copy, speed;
    for (int i = 1; i <= e.dimension; ++i) {
        copy << QString("gui_cp_v.__velocity[%1] := gui_cp_v.__force[%1]").arg(i);
        speed << QString("__velocity[%1]^2").arg(i);
    }
    const double probe = lambda - (1e-4 * std::fabs(lambda) + 1e-8);
    return w.on + "eigenprobe(" + num(probe) + ",100); gui_cp_lambda := last_eigenvalue; " + eachVertex(copy.join("; "))
        + "; gui_cp_m := max(vertex where not fixed, sqrt(" + speed.join("+") + ")); "
        + "if gui_cp_m > 0 then { gui_cp_s := " + QString::number(sign) + "*" + num(amplitude) + "*gui_cp_lbar/gui_cp_m; move gui_cp_s } else gui_cp_s := 0; "
        + w.off + "recalc";
}
QString probeCounts(const StudyHooks &study) { return study.pins.isEmpty() ? "eigenprobe -1e-6" : "eigenprobe 0"; }
double value(const QString &text, bool *ok = nullptr)
{
    bool good = false;
    const double v = text.toDouble(&good);
    if (ok) *ok = good && std::isfinite(v);
    return good ? v : NAN;
}
const QRegularExpression &countsPattern()
{
    static const QRegularExpression re("Eigencounts:\\s*(\\d+)\\s*<,\\s*(\\d+)\\s*==,\\s*(\\d+)\\s*>");
    return re;
}
QString sci(double x) { return QString::number(x, 'g', 3); }
// The Newton iterate: coordinates only, so a step's size can be measured.
QString saveIterate(const EngineState &e)
{
    QStringList body;
    const auto a = axes(e);
    for (int i = 0; i < a.size(); ++i)
        body << QString("gui_cp_v.gui_cp_x[%1] := gui_cp_v.%2").arg(i + 1).arg(a[i]);
    return eachVertex(body.join("; ")) + "; ";
}
}

EngineState engineState(const QJsonObject &values)
{
    EngineState e;
    const auto second = values.value("second_order").toObject();
    e.linearMetric = second.value("linear_metric").toBool();
    e.hessianNormal = second.value("normal").toBool(true);
    const auto topology = values.value("topology_settings").toObject();
    e.autopop = topology.value("autopop").toBool(); e.autochop = topology.value("autochop").toBool();
    const auto representation = values.value("representation").toString();
    e.soapfilm = representation.isEmpty() || representation == "soapfilm";
    e.dimension = values.value("space_dimension").toString().toInt() == 2 ? 2 : 3;
    return e;
}

QString definitions()
{
    return "define vertex attribute gui_cp_x0 real[11]\n"
           "define vertex attribute gui_cp_c real[11]\n"
           "define vertex attribute gui_cp_x real[3]\n"
           "define vertex attribute gui_cp_n real[3]\n"
           "define vertex attribute gui_cp_xp real[11]\n"
           "define vertex attribute gui_cp_xm real[11]\n"
           "define facet attribute gui_cp_col integer[2]\n"
           "define facet attribute gui_cp_dn real\n";
}

QString saveSurface(const EngineState &e, const QString &attribute) { return saveCoordinates(e, attribute); }
QString loadSurface(const EngineState &e, const QString &attribute) { return loadCoordinates(e, attribute); }

QString classifyCommand(const ClassifyOptions &o)
{
    const auto &e = o.engine;
    const auto w = settings(e, o.linearMetric, o.normalModes, o.study);
    const auto t = topology(e);
    const int ritz = o.ritzCount + (o.study.pins.isEmpty() ? 0 : 1);
    QString body = "local gui_cp_k; local gui_cp_e1; local gui_cp_n0; local gui_cp_l; local gui_cp_sc; local gui_cp_ng; local gui_cp_sh; local gui_cp_j; local gui_cp_rc; "
                   "gui_cp_n0 := vertex_count; gui_cp_ccount := vertex_count; gui_cp_cenergy := total_energy; gui_cp_l := sum(edge,length)/edge_count; gui_cp_sc := scale; "
                   "printf \"gui_cp_start %.17g %.17g %d %d %d\\n\", total_energy, gui_cp_l, vertex_count, edge_count, facet_count; "
                   + saveCoordinates(e, "gui_cp_c") + "; ";
    if (o.residual) {
        // __velocity after one 'g' step is the projected force at the saved
        // shape: the residual. The step itself is undone at once.
        const QString speed = e.dimension == 2 ? "__velocity[1]^2+__velocity[2]^2" : "__velocity[1]^2+__velocity[2]^2+__velocity[3]^2";
        const QString along = "(__velocity[1]*vertexnormal[1]+__velocity[2]*vertexnormal[2]+__velocity[3]*vertexnormal[3])";
        body += t.on + "'g' 1; ";
        if (e.soapfilm && e.dimension == 3)
            body += "printf \"gui_residual %.17g %.17g %.17g\\n\", sqrt(sum(vertex, " + along + "^2)), sqrt(abs(sum(vertex, " + speed + " - " + along + "^2))), sqrt(sum(vertex, " + speed + ")); ";
        else
            body += "printf \"gui_residual nan nan %.17g\\n\", sqrt(sum(vertex, " + speed + ")); ";
        body += loadCoordinates(e, "gui_cp_c") + "; scale := gui_cp_sc; " + t.off;
    }
    body += w.on + saveIterate(e);
    body += "for (gui_cp_k := 1; gui_cp_k <= " + QString::number(o.newtonSteps) + "; gui_cp_k += 1) { gui_cp_e1 := total_energy; hessian; "
            "printf \"gui_newton %d %.17g %.17g\\n\", gui_cp_k, " + distance(e, "gui_cp_x", "gui_cp_l") + ", total_energy-gui_cp_e1; " + saveIterate(e) + " }; ";
    // The inertia comes first; ritz then lists the values nearest its shift.
    // With negative modes the shift is moved below the lowest eigenvalue
    // (doubling until no eigenvalue is below it), so ritz lists the lowest
    // ones, negatives first; otherwise it lists the ones nearest zero.
    // ritz sizes eigenvalues to the modes it found: a small model has fewer
    // than asked, and reading past them would end the command before the
    // surface is put back (FIX-431).
    body += "printf \"gui_cp_probe\\n\"; " + probeCounts(o.study) + "; gui_cp_ng := eigen_neg; gui_cp_sh := -1e-3; gui_cp_j := 0; "
            "if gui_cp_ng > 0 then { gui_cp_sh := -1; eigenprobe gui_cp_sh; while (eigen_neg > 0 and gui_cp_j < 60) do { gui_cp_sh := 2*gui_cp_sh; eigenprobe gui_cp_sh; gui_cp_j += 1 } }; "
            "gui_cp_rc := " + QString::number(ritz) + " + minimum(gui_cp_ng, 10); "
            "printf \"gui_cp_shift %.17g\\n\", gui_cp_sh; ritz(gui_cp_sh, gui_cp_rc); "
            "for (gui_cp_k := 1; gui_cp_k <= minimum(gui_cp_rc, sizeof(eigenvalues)); gui_cp_k += 1) { printf \"gui_ritz %d %.17g\\n\", gui_cp_k, eigenvalues[gui_cp_k] }; ";
    body += QString("printf \"gui_cp_settings %d %d %d\\n\", ") + (o.linearMetric ? "1" : "0") + ", " + (o.normalModes ? "1" : "0") + ", "
            + (o.study.gapConstant != 0 ? "1" : "0") + "; ";
    body += w.off;
    body += "if vertex_count == gui_cp_n0 then { " + loadCoordinates(e, "gui_cp_c") + "; printf \"gui_cp_classify_restored %.17g\\n\", total_energy } "
            "else printf \"gui_cp_restore_failed %d %d\\n\", vertex_count, gui_cp_n0";
    return leading(o.study) + "{ " + body + " }";
}

bool sameEnergy(double a, double b)
{
    // 1e-9 relative; the small absolute part is for an energy near zero.
    return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= 1e-9 * std::max(std::fabs(a), std::fabs(b)) + 1e-12;
}
namespace {
QString energyChanged(double now, double before)
{
    return QString("the restore ran, but the energy is %1 and was %2, so the surface may not be as it was").arg(now, 0, 'g', 15).arg(before, 0, 'g', 15);
}
}

ClassifyResult parseClassify(const QString &text, double zeroTolerance, const ClassifyOptions &asked)
{
    ClassifyResult r;
    auto lines = text.split('\n');
    bool counts = false, start = false, probe = false;
    QString listing;   // the first gap in the numbered rows
    for (auto line : lines) {
        line = line.trimmed();
        const auto f = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (f.isEmpty()) continue;
        if (f[0] == "gui_cp_start" && f.size() >= 6) {
            start = true; r.energy = value(f[1]); r.meanEdge = value(f[2]);
            r.vertices = f[3].toInt(); r.edges = f[4].toInt(); r.facets = f[5].toInt();
        } else if (f[0] == "gui_residual" && f.size() >= 4) {
            r.normalResidual = value(f[1]); r.tangentialResidual = value(f[2]); r.totalResidual = value(f[3]);
        } else if (f[0] == "gui_newton") {
            // Rows are numbered from 1; the certificate reads them by position (FIX-247).
            bool a = false, b = false;
            const double step = value(f.value(2), &a), change = value(f.value(3), &b);
            if (!a || !b) { if (listing.isEmpty()) listing = "a Newton step printed no number"; continue; }
            if (f[1].toInt() != r.newtonSteps.size() + 1 && listing.isEmpty()) listing = "a Newton step is missing from the listing";
            r.newtonSteps.append(step); r.energyChanges.append(change);
        } else if (f[0] == "gui_ritz") {
            bool ok = false;
            const double v = value(f.value(2), &ok);
            if (!ok) { if (listing.isEmpty()) listing = "an eigenvalue printed no number"; continue; }
            if (f[1].toInt() != r.ritz.size() + 1 && listing.isEmpty()) listing = "an eigenvalue is missing from the listing";
            r.ritz.append(v);
        } else if (f[0] == "gui_cp_probe") {
            probe = true;
        } else if (f[0] == "gui_cp_shift" && f.size() >= 2) {
            r.shift = value(f[1]);
        } else if (f[0] == "gui_cp_settings" && f.size() >= 3) {
            r.linearMetric = f[1] == "1"; r.normalModes = f[2] == "1";
            r.gapOff = f.size() >= 4 && f[3] == "1";
        } else if (f[0] == "gui_cp_classify_restored" && f.size() >= 2) {
            r.restoreTried = true; r.restoredEnergy = value(f[1]);
        } else if (f[0] == "gui_cp_restore_failed") {
            r.restoreTried = false; r.error = "the mesh changed during the check, so the surface could not be put back";
        }
        // The inertia is the first count after the probe marker; later
        // counts come from the shift search and ritz, relative to their shift.
        const auto m = countsPattern().match(line);
        if (m.hasMatch() && probe && !counts) {
            counts = true;
            r.negative = m.captured(1).toInt();
            r.positive = m.captured(3).toInt() + m.captured(2).toInt();
        }
        static const QRegularExpression index("Index:\\s*(\\d+)");
        const auto im = index.match(line);
        if (im.hasMatch()) r.hessianIndex = im.captured(1).toInt();
    }
    r.restored = r.restoreTried && sameEnergy(r.restoredEnergy, r.energy);
    // What classifyCommand asked ritz for: one more with pins, and up to ten negative modes.
    // A small model has no more modes than its inertia counts.
    const int wanted = std::min(asked.ritzCount + (asked.study.pins.isEmpty() ? 0 : 1) + std::min(r.negative, 10), r.negative + r.positive);
    // Zero modes are the Ritz values within tolerance. With the probe at -1e-6
    // they sit in the ">" count; with pins it is at 0, and those below 0 sit in
    // the "<" count. The listing starts at the lowest mode when there are
    // negative ones, so what "<" holds beyond the values under the band is in it.
    int below = 0;
    for (double v : r.ritz) {
        if (std::fabs(v) <= zeroTolerance) ++r.zero;
        else if (v < 0) ++below;
        if (!(v >= r.lambdaMin)) r.lambdaMin = v;
        if (!(std::fabs(v) >= std::fabs(r.lambdaNearZero))) r.lambdaNearZero = v;
    }
    const int fromNegative = std::clamp(r.negative - below, 0, r.zero);
    r.zero = fromNegative + std::min(r.zero - fromNegative, r.positive);
    r.negative -= fromNegative;
    r.positive -= r.zero - fromNegative;
    if (r.error.isEmpty()) {
        if (!start) r.error = "the check did not start";
        else if (r.newtonSteps.isEmpty()) r.error = "the Newton steps did not run";
        else if (!counts) r.error = "the Hessian inertia was not printed";
        else if (r.ritz.isEmpty() && listing.isEmpty()) r.error = "no Ritz values were printed";
        else if (!listing.isEmpty()) r.error = listing;
        else if (r.newtonSteps.size() != asked.newtonSteps) r.error = QString("%1 Newton steps were printed, %2 were asked for").arg(r.newtonSteps.size()).arg(asked.newtonSteps);
        else if (r.ritz.size() != wanted) r.error = QString("%1 eigenvalues were printed, %2 were asked for").arg(r.ritz.size()).arg(wanted);
        else if (!r.restoreTried) r.error = "the surface was not put back";
        else if (!r.restored) r.error = energyChanged(r.restoredEnergy, r.energy);
    }
    r.valid = r.error.isEmpty();
    return r;
}

QString typeName(PointType t)
{
    switch (t) {
    case PointType::Minimum: return "Minimum";
    case PointType::Saddle: return "Saddle";
    case PointType::Marginal: return "Marginal";
    case PointType::NotCritical: return "Not a critical point";
    case PointType::Unknown: break;
    }
    return "Unknown";
}

namespace {
// R-5: the gap energy has no Hessian, so the check ran without it.
Verdict withGapNote(Verdict v, const ClassifyResult &r)
{
    if (r.valid && r.gapOff)
        v.explanation += " The gap energy has no Hessian, so this check used the energy without the gap; a drop the gap holds against a wall can look unrelaxed here.";
    return v;
}
Verdict classify(const ClassifyResult &r, const Thresholds &t);
}

Verdict verdict(const ClassifyResult &r, const Thresholds &t) { return withGapNote(classify(r, t), r); }

namespace {
Verdict classify(const ClassifyResult &r, const Thresholds &t)
{
    Verdict v;
    if (!r.valid) {
        v.label = "Not classified";
        v.certificate = r.error;
        v.explanation = "Nothing was concluded. The engine's own messages are in the console.";
        return v;
    }
    const double last = r.newtonSteps.last();
    const bool converged = last <= t.newton;
    const bool flat = r.zero > 0 || (std::isfinite(r.lambdaNearZero) && std::fabs(r.lambdaNearZero) <= t.marginal);
    // Quadratic: each step is at most about the square of the one before.
    bool quadratic = r.newtonSteps.size() >= 2;
    for (int i = 1; i < r.newtonSteps.size(); ++i) {
        const double before = r.newtonSteps[i - 1], now = r.newtonSteps[i];
        if (before > t.newton && now > 10 * before * before) quadratic = false;
    }
    if (!converged) {
        // Shrinking: every step smaller than the one before.
        bool shrinking = r.newtonSteps.size() >= 2;
        for (int i = 1; i < r.newtonSteps.size(); ++i)
            if (!(r.newtonSteps[i] < r.newtonSteps[i - 1])) shrinking = false;
        if (flat && shrinking) {
            v.type = PointType::Marginal;
            v.label = "Marginal";
            v.certificate = "Newton converges slowly; λ_min is near zero";
            v.explanation = QString("The last Newton step is %1 mean edges and shrinks only slowly, which is what a nearly singular Hessian does. "
                                    "The point is close to a fold or a bifurcation.").arg(sci(last));
        } else {
            v.type = PointType::NotCritical;
            v.label = "Not a critical point";
            v.certificate = QString("Newton step still %1 mean edges").arg(sci(last));
            v.explanation = shrinking ? "The steps shrink, so a critical point is near. Relax further and check again."
                                      : "The steps don't shrink, so the surface is not near a critical point. Relax further.";
        }
        return v;
    }
    const double first = r.newtonSteps.first();
    const QString check = first <= t.newton
        ? QString("The first Newton step is already %1 mean edges, so the surface sits on a critical point.").arg(sci(first))
        : quadratic ? "Each Newton step is about the square of the last, so the surface is on a true critical point."
                    : QString("The last Newton step is %1 mean edges, so the surface is on a critical point.").arg(sci(last));
    v.certificate = "certified by the Newton check";
    if (r.negative > 0) {
        v.type = PointType::Saddle;
        v.index = r.negative;
        v.label = QString("Saddle, index %1").arg(r.negative);
        v.explanation = check + QString(" It has %1 negative mode%2, so perturbing along %3 lowers the energy.")
            .arg(r.negative).arg(r.negative == 1 ? "" : "s").arg(r.negative == 1 ? "it" : "them");
        if (flat) v.explanation += QString(" Another mode is %1, so it is also near a fold.").arg(sci(r.lambdaNearZero));
    } else if (flat) {
        v.type = PointType::Marginal;
        v.label = "Marginal";
        v.explanation = check + QString(" The mode nearest zero is %1, so the second-order test can't decide. Check again on a finer mesh, or perturb along that mode.").arg(sci(r.lambdaNearZero));
    } else {
        v.type = PointType::Minimum;
        v.label = "Minimum";
        v.explanation = check + " Every mode is positive, so it is a local minimum.";
    }
    return v;
}

} // namespace

PointType rowType(int negative, int neutral, double lambdaMin, const Thresholds &t)
{
    if (negative > 0) return PointType::Saddle;
    if (neutral > 0 || (std::isfinite(lambdaMin) && std::fabs(lambdaMin) <= t.marginal)) return PointType::Marginal;
    if (!std::isfinite(lambdaMin)) return PointType::Unknown;
    return PointType::Minimum;
}

QString modeCommand(const ModeOptions &o)
{
    const auto &e = o.engine;
    QString work = moveAlong(e, o.study, o.lambda, o.amplitude, o.sign >= 0 ? 1 : -1, o.linearMetric, o.normalModes) + "; ";
    work += "printf \"gui_mode %d %.17g %.17g %.17g %.17g\\n\", " + QString::number(o.mode) + ", gui_cp_lambda, gui_cp_s, "
            + distance(e, "gui_cp_x0", "gui_cp_lbar") + ", total_energy-gui_cp_e0";
    if (o.colour && e.soapfilm && e.dimension == 3) {
        // Bins of the facet's mean normal displacement over the largest one.
        work += "; gui_cp_dmax := 0; " + eachFacet("gui_cp_f.gui_cp_dn := avg(gui_cp_f.vertex, " + normalDisplacement("") + "); if abs(gui_cp_f.gui_cp_dn) > gui_cp_dmax then gui_cp_dmax := abs(gui_cp_f.gui_cp_dn)")
              + "; if gui_cp_dmax > 0 then { gui_cp_painted := 1; " + eachFacet("set gui_cp_f color (gui_cp_f.gui_cp_dn < -0.6*gui_cp_dmax ? blue : gui_cp_f.gui_cp_dn < -0.2*gui_cp_dmax ? lightblue : gui_cp_f.gui_cp_dn <= 0.2*gui_cp_dmax ? lightgray : gui_cp_f.gui_cp_dn <= 0.6*gui_cp_dmax ? lightred : red)")
              + " }; printf \"gui_mode_bins %d %d %d %d %d\\n\", count(facet where color==blue,1), count(facet where color==lightblue,1), count(facet where color==lightgray,1), count(facet where color==lightred,1), count(facet where color==red,1)";
    }
    QString body = "local gui_cp_m; local gui_cp_s; local gui_cp_lambda; local gui_cp_dmax; ";
    if (!o.saved)
        body += saveSnapshot(e) + "; " + work;
    else
        body += "if vertex_count == gui_cp_count then { " + loadCoordinates(e, "gui_cp_x0") + "; " + work + " } else " + refuseLine();
    return leading(o.study) + "{ " + body + " }";
}

QString restoreClassifyCommand(const EngineState &e)
{
    return "{ if vertex_count == gui_cp_ccount then { " + loadCoordinates(e, "gui_cp_c") + "; printf \"gui_cp_restored %.17g %.17g\\n\", total_energy, gui_cp_cenergy } else printf \"gui_cp_restore_failed %d %d\\n\", vertex_count, gui_cp_ccount }";
}

QString restoreCommand(const EngineState &e)
{
    return "{ if vertex_count == gui_cp_count then { " + unpaint(e) + loadCoordinates(e, "gui_cp_x0") + "; " + restoreLine() + " } else " + refuseLine() + " }";
}

ModeResult parseMode(const QString &text)
{
    ModeResult r;
    for (auto line : text.split('\n')) {
        const auto f = line.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (f.isEmpty()) continue;
        if (f[0] == "gui_mode" && f.size() >= 6) {
            r.mode = f[1].toInt(); r.lambda = value(f[2]); r.step = value(f[3]); r.moved = value(f[4]); r.energyChange = value(f[5]);
            r.valid = std::isfinite(r.lambda) && std::isfinite(r.moved);
        } else if (f[0] == "gui_mode_bins" && f.size() >= 6) {
            for (int i = 1; i <= 5; ++i) r.bins.append(f[i].toInt());
        } else if (f[0] == "gui_cp_restore_failed") {
            r.valid = false; r.error = "the mesh changed since the surface was saved";
            return r;
        }
    }
    if (!r.valid && r.error.isEmpty()) r.error = "the mode was not computed";
    if (r.valid && !(r.step != 0)) { r.valid = false; r.error = "the eigenvector came back empty, so the surface did not move"; }
    return r;
}

RestoreResult parseRestore(const QString &text)
{
    RestoreResult r;
    for (auto line : text.split('\n')) {
        const auto f = line.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (f.size() >= 3 && f[0] == "gui_cp_restored") {
            r.energy = value(f[1]); r.original = value(f[2]); r.restored = sameEnergy(r.energy, r.original);
            r.error = r.restored ? QString() : energyChanged(r.energy, r.original);
        }
        if (!f.isEmpty() && f[0] == "gui_cp_restore_failed") { r.restored = false; r.error = "the mesh changed since the surface was saved, so it can't be put back"; }
    }
    if (!r.restored && r.error.isEmpty()) r.error = "the restore did not finish";
    return r;
}

QString perturbCommand(const PerturbOptions &o)
{
    const auto &e = o.engine;
    const auto t = topology(e);
    const auto w = settings(e, o.linearMetric, o.normalModes, o.study);
    QString work = t.on;
    for (int sign : {1, -1}) {
        if ((sign > 0 && !o.plus) || (sign < 0 && !o.minus)) continue;
        const QString s = QString::number(sign);
        work += loadCoordinates(e, "gui_cp_x0") + "; " + moveAlong(e, o.study, o.lambda, o.amplitude, sign, o.linearMetric, o.normalModes) + "; ";
        work += "printf \"gui_side %d %.17g %.17g %.17g\\n\", " + s + ", total_energy, gui_cp_s, " + distance(e, "gui_cp_x0", "gui_cp_lbar") + "; ";
        work += "gui_cp_steps := 0; do { gui_cp_prev := total_energy; 'g'; gui_cp_steps := gui_cp_steps + 1; printf \"gui_relax %d %d %.17g\\n\", " + s + ", gui_cp_steps, total_energy } "
                "while (gui_cp_steps < " + QString::number(o.maxSteps) + " and abs(gui_cp_prev - total_energy) > " + num(o.tolerance) + "*abs(total_energy) and breakflag == 0); ";
        work += "printf \"gui_side_end %d %d %.17g %.17g %.17g %.17g\\n\", " + s + ", gui_cp_steps, total_energy, total_energy-gui_cp_e0, " + distance(e, "gui_cp_x0", "gui_cp_lbar")
              + ", abs(gui_cp_prev - total_energy)/maximum(abs(total_energy), 1e-300); ";
        if (o.classify)
            work += w.on + probeCounts(o.study) + "; " + w.off;
        const QString kept = sign > 0 ? "gui_cp_xp" : "gui_cp_xm";
        work += "if vertex_count == gui_cp_count then { " + saveCoordinates(e, kept) + "; printf \"gui_side_kept %d\\n\", " + s + " }; ";
    }
    work += "if vertex_count == gui_cp_count then { " + loadCoordinates(e, "gui_cp_x0") + "; " + restoreLine() + " } else " + refuseLine() + "; " + t.off;
    QString body = "local gui_cp_m; local gui_cp_s; local gui_cp_lambda; local gui_cp_steps; local gui_cp_prev; ";
    if (!o.saved)
        body += saveSnapshot(e) + "; " + work;
    else
        // First, so that a stopped relax leaves no mode colours either.
        body += "if vertex_count == gui_cp_count then { " + unpaint(e) + work + " } else " + refuseLine();
    return leading(o.study) + "{ " + body + " }";
}

QString loadSideCommand(const EngineState &e, int sign)
{
    const QString kept = sign > 0 ? "gui_cp_xp" : "gui_cp_xm";
    return "{ if vertex_count == gui_cp_count then { " + unpaint(e) + loadCoordinates(e, kept) + "; printf \"gui_cp_loaded %d %.17g\\n\", "
        + QString::number(sign > 0 ? 1 : -1) + ", total_energy } else " + refuseLine() + " }";
}

PerturbResult parsePerturb(const QString &text, double tolerance)
{
    PerturbResult r;
    PerturbSide *side = nullptr;
    QString changed;
    bool failed = false, ended = false; // counts belong to a side only after its relax ended
    for (auto line : text.split('\n')) {
        line = line.trimmed();
        const auto f = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (f.isEmpty()) continue;
        if (f[0] == "gui_side" && f.size() >= 3) {
            PerturbSide s; s.sign = f[1].toInt(); s.pushEnergy = value(f[2]);
            if (f.size() >= 5) s.pushDistance = value(f[4]);
            r.sides.append(s); side = &r.sides.last(); ended = false;
        } else if (f[0] == "gui_relax" && f.size() >= 4 && side) {
            side->energies.append(value(f[3]));
        } else if (f[0] == "gui_side_end" && f.size() >= 6 && side) {
            side->steps = f[2].toInt(); side->energy = value(f[3]); side->energyChange = value(f[4]); side->distance = value(f[5]);
            if (f.size() >= 7) { side->lastChange = value(f[6]); side->settled = side->lastChange <= tolerance; }
            side->valid = std::isfinite(side->energy); ended = true;
        } else if (f[0] == "gui_side_kept" && side) {
            side->kept = true;
        } else if (f[0] == "gui_cp_restored" && f.size() >= 3) {
            r.startEnergy = value(f[2]); r.restored = sameEnergy(value(f[1]), r.startEnergy);
            if (!r.restored) changed = energyChanged(value(f[1]), r.startEnergy);
        } else if (f[0] == "gui_cp_restore_failed") {
            failed = true;
        }
        const auto m = countsPattern().match(line);
        if (m.hasMatch() && side && ended && side->negative < 0) { side->negative = m.captured(1).toInt(); side->zero = m.captured(2).toInt(); side->positive = m.captured(3).toInt(); }
    }
    if (failed) r.error = "the mesh changed while relaxing, so the surface could not be put back";
    else if (r.sides.isEmpty()) r.error = "no side was relaxed";
    else if (!r.restored) r.error = changed.isEmpty() ? QString("the surface was not put back") : changed;
    for (const auto &s : r.sides) if (!s.valid && r.error.isEmpty()) r.error = "a side did not finish relaxing";
    // The comparison below needs every one of these (FIX-248).
    for (const auto &s : r.sides)
        if (r.error.isEmpty() && !(std::isfinite(s.pushEnergy) && std::isfinite(s.pushDistance) && std::isfinite(s.energyChange) && std::isfinite(s.distance)))
            r.error = "a side printed no number for its push or its end, so the two can't be compared";
    r.valid = r.error.isEmpty();
    if (!r.valid) return r;
    // Falls away: the relax kept going downhill past the push, so the energy
    // ends lower than the start by more than the push changed it, and the
    // surface ends farther from the start than the push put it. Comes back:
    // anything else. Tangential drift lowers the energy a little on a true
    // minimum too, but it moves the surface back toward the start (D-243).
    int away = 0, back = 0;
    for (auto &s : r.sides) {
        const double scale = std::max(1.0, std::fabs(r.startEnergy));
        const double push = std::fabs(s.pushEnergy - r.startEnergy);
        const bool lower = s.energyChange < -std::max({push, tolerance * scale, 1e-12});
        const bool farther = s.distance > s.pushDistance;
        s.fellAway = lower && farther;
        if (s.fellAway) ++away; else ++back;
    }
    if (away == 0)
        r.summary = r.sides.size() == 1 ? "The side came back to the starting energy, so the point behaves as a minimum along this mode."
                                        : "Both sides came back to the starting energy, so the point behaves as a minimum along this mode.";
    else if (back == 0)
        r.summary = r.sides.size() == 1 ? "The side fell to lower energy, so the point is a saddle along this mode."
                                        : "Both sides fell to lower energy, so the point is a saddle along this mode.";
    else
        r.summary = "One side fell to lower energy, so the point is a saddle along this mode.";
    int unsettled = 0;
    for (const auto &s : r.sides) if (!s.settled) ++unsettled;
    if (unsettled > 0)
        r.summary += unsettled == r.sides.size() && r.sides.size() > 1 ? " Neither side settled within the step limit, so the final energies are not converged."
                                                                         : " A side did not settle within the step limit, so its final energy is not converged.";
    return r;
}

QVector<int> refinementLevels(const QVector<Sample> &samples)
{
    QVector<int> out;
    double coarsest = 0;
    for (const auto &s : samples) if (std::isfinite(s.meanEdge) && s.meanEdge > coarsest) coarsest = s.meanEdge;
    for (const auto &s : samples)
        out.append(coarsest > 0 && std::isfinite(s.meanEdge) && s.meanEdge > 0 ? int(std::lround(std::log2(coarsest / s.meanEdge))) : 0);
    return out;
}

double zeroCrossing(const QVector<double> &x, const QVector<double> &y)
{
    for (int i = 0; i + 1 < x.size() && i + 1 < y.size(); ++i) {
        const double a = y[i], b = y[i + 1];
        if (!std::isfinite(a) || !std::isfinite(b)) continue;
        if ((a >= 0 && b < 0) || (a < 0 && b >= 0)) {
            if (a == b) return x[i];
            return x[i] + (x[i + 1] - x[i]) * a / (a - b);
        }
    }
    return NAN;
}

QString appendTranscript(QVector<Trace> &traces, const QString &text)
{
    const int end = text.lastIndexOf('\n');
    const QString complete = end >= 0 ? text.left(end) : QString();
    const QString tail = end >= 0 ? text.mid(end + 1) : text;
    static const QRegularExpression prompt("^(Enter command:\\s*)+");
    static const QRegularExpression energyLine("^\\d+\\.\\s+\\S+:\\s+(\\S+)\\s+energy:\\s+(\\S+)\\s+scale:");
    static const QRegularExpression monitored("^gui_residual_step\\s+(\\d+)\\s+(\\S+)\\s+(\\S+)");
    static const QRegularExpression point("^gui_point\\s+(.*)$");
    auto current = [&]() -> Trace & {
        if (traces.isEmpty() || traces.last().finished) traces.append(Trace{});
        return traces.last();
    };
    auto add = [&](double energy, double normal) {
        auto &t = current();
        // A monitored line repeats the energy of the engine's own line for
        // the same step, at full precision; the engine prints 15 digits.
        if (!t.samples.isEmpty() && std::isnan(t.samples.last().normal) && std::isfinite(normal)
            && std::fabs(t.samples.last().energy - energy) <= 1e-12 * std::max(1.0, std::fabs(energy))) {
            t.samples.last().normal = normal; return;
        }
        Residual r; r.step = t.samples.size() + 1; r.energy = energy; r.normal = normal;
        if (!t.samples.isEmpty() && std::isfinite(t.samples.last().energy) && std::isfinite(energy))
            r.relativeChange = std::fabs(energy - t.samples.last().energy) / std::max(std::fabs(energy), 1e-300);
        t.samples.append(r);
    };
    for (const auto &raw : complete.split('\n')) {
        QString line = raw.trimmed();
        line.remove(prompt);
        if (line.isEmpty() || line.startsWith("# ")) continue;
        if (const auto m = point.match(line); m.hasMatch()) {
            if (!traces.isEmpty()) {
                if (traces.last().samples.isEmpty() && !traces.last().finished) traces.removeLast();
                else traces.last().finished = true;
            }
            Trace next; next.label = m.captured(1).trimmed(); traces.append(next);
            continue;
        }
        if (line.startsWith("FLUID_SWEEP,")) {
            // A sweep row closes the point it reports.
            const auto f = line.split(',');
            auto &t = current();
            if (t.label.isEmpty() && f.size() > 3)
                t.label = "value " + f[1] + (f[3] == "none" || f[3].isEmpty() ? QString() : ", " + f[3]);
            t.finished = true;
            continue;
        }
        if (const auto m = monitored.match(line); m.hasMatch()) { add(value(m.captured(2)), value(m.captured(3))); continue; }
        if (const auto m = energyLine.match(line); m.hasMatch()) add(value(m.captured(2)), NAN);
    }
    return tail;
}

TraceState traceState(const Trace &t, double tolerance, int flatSteps)
{
    if (t.samples.size() < 2) return TraceState::Running;
    const auto &last = t.samples.last();
    if (std::isfinite(last.relativeChange) && last.relativeChange <= tolerance) return TraceState::Converged;
    if (t.samples.size() > flatSteps) {
        const auto &from = t.samples[t.samples.size() - 1 - flatSteps];
        const double moved = std::fabs(last.energy - from.energy) / std::max(std::fabs(last.energy), 1e-300);
        if (std::isfinite(moved) && moved <= tolerance * flatSteps) return TraceState::Stalled;
    }
    return TraceState::Running;
}

QString monitoredRelax(int limit, double tolerance, bool soapfilm)
{
    const QString residual = soapfilm
        ? "sqrt(sum(vertex, (__velocity[1]*vertexnormal[1]+__velocity[2]*vertexnormal[2]+__velocity[3]*vertexnormal[3])^2))"
        : "sqrt(sum(vertex, __velocity[1]^2+__velocity[2]^2))";
    return "{ gui_converge_previous := 0; gui_converge_steps := 0; do { gui_converge_previous := total_energy; 'g'; gui_converge_steps := gui_converge_steps + 1; "
           "if gui_converge_steps imod 10 == 0 then printf \"gui_residual_step %d %.17g %.17g\\n\", gui_converge_steps, total_energy, " + residual + " } while (gui_converge_steps < "
           + QString::number(limit) + " and abs(gui_converge_previous - total_energy) > " + num(tolerance) + " and breakflag == 0) }";
}

QString pointMarker(const QString &label)
{
    QString safe = label;
    safe.replace('"', '\'').replace('\\', '/').replace('%', "%%").replace('\n', ' ');
    return "printf \"gui_point " + safe + "\\n\"";
}

}
