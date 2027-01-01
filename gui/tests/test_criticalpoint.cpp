#include "unit.h"
#include "actions.h"
#include "criticalpoint.h"
#include "fluid/results.h"
#include "fluid/meshloop.h"
#include "fluid/meshtarget.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cmath>

// Transcripts below are the gui_* lines and Eigencounts lines the engine
// printed for each command on a real model (planning/gui/validation/
// critical-point/checks.txt has the runs they come from).
namespace {
const char *catbodyMinimum =
    "gui_cp_start 7.6157417659161304 0.2276016137494625 216 600 384\n"
    "gui_residual 0.002724252568786729 0.0032985250211182765 0.0042780625724134075\n"
    "gui_newton 1 0.00023243716879046215 -5.0171998822179376e-07\n"
    "gui_newton 2 2.7192654825722958e-08 0\n"
    "gui_newton 3 4.1360999921326219e-12 -8.8817841970012523e-16\n"
    "gui_cp_probe\n"
    "Eigencounts:    0 <,  0 ==,  167 > \n"
    "gui_cp_shift -0.001\n"
    "Eigencounts:    0 <,  0 ==,  167 > \n"
    "gui_ritz 1 6.8386192019663659\n"
    "gui_ritz 2 6.8386192019663685\n"
    "gui_ritz 3 9.3709992102408979\n"
    "gui_ritz 4 9.3709992102408979\n"
    "gui_ritz 5 13.670898214569409\n"
    "gui_cp_settings 1 1 0\n"
    "gui_cp_classify_restored 7.6157417659161304\n";
const char *catenoidSaddle =
    "gui_cp_start 20.655655995863167 0.18086273616752402 816 2352 1536\n"
    "gui_residual 7.9469474509814011e-08 0.0012873525382599293 0.0012873525407127921\n"
    "gui_newton 1 2.1097550923570871e-15 3.5527136788005009e-15\n"
    "gui_newton 2 2.1097550923570871e-15 0\n"
    "gui_newton 3 1.503615376305111e-15 -3.5527136788005009e-15\n"
    "gui_cp_probe\n"
    "Eigencounts:    1 <,  0 ==,  719 > \n"
    "Eigencounts:    1 <,  0 ==,  719 > \n"
    "Eigencounts:    0 <,  0 ==,  720 > \n"
    "gui_cp_shift -2\n"
    "Eigencounts:    0 <,  0 ==,  720 > \n"
    "gui_ritz 1 -1.5265806619912197\n"
    "gui_ritz 2 0.60186396747035831\n"
    "gui_ritz 3 0.60186396747037652\n"
    "gui_ritz 4 2.8171960108591918\n"
    "gui_ritz 5 4.0480321608848531\n"
    "gui_ritz 6 4.0480321608850849\n"
    "gui_cp_settings 1 1 0\n"
    "gui_cp_classify_restored 20.655655995863167\n";
const char *saddlePerturb =
    "Eigencounts:    0 <,  0 ==,  720 > \n"
    "gui_side 1 20.655397083414559 0.01831454810701004 0.050000000000000031\n"
    "gui_relax 1 1 20.655382613053671\n"
    "gui_relax 1 2 20.655368216257209\n"
    "gui_side_end 1 80 20.654839008841755 -0.00081698702141252966 0.084750551625700679 4.7182693492062423e-07\n"
    "Eigencounts:    1 <,  0 ==,  719 > \n"
    "gui_side_kept 1\n"
    "Eigencounts:    0 <,  0 ==,  720 > \n"
    "gui_side -1 20.655402897279028 -0.018314548107010036 0.050000000000000031\n"
    "gui_relax -1 1 20.655388721574198\n"
    "gui_side_end -1 80 20.654775380123965 -0.00088061573920228398 0.087991142870345498 5.6075128788320993e-07\n"
    "Eigencounts:    1 <,  0 ==,  719 > \n"
    "gui_side_kept -1\n"
    "gui_cp_restored 20.655655995863167 20.655655995863167\n";
const char *minimumPerturb =
    "gui_side 1 7.6166011139472793 0.015854364795424254 0.05\n"
    "gui_side_end 1 49 7.6156678004558085 -7.3965460321900878e-05 0.017470517413720261 9.8327438717614391e-08\n"
    "Eigencounts:    0 <,  0 ==,  167 > \n"
    "gui_side_kept 1\n"
    "gui_side -1 7.6165931203312702 -0.015780445368801292 0.05\n"
    "gui_side_end -1 49 7.6156677732530298 -7.3992663100597156e-05 0.01747191057385199 9.8222484944718319e-08\n"
    "Eigencounts:    0 <,  0 ==,  167 > \n"
    "gui_side_kept -1\n"
    "gui_cp_restored 7.6157417659161304 7.6157417659161304\n";
}

UNIT_SUITE(criticalClassify) {
    using namespace Critical;
    auto r = parseClassify(catbodyMinimum);
    u.check(r.valid && r.negative == 0 && r.zero == 0 && r.positive == 167, "catbody inertia read from the counts after the probe marker");
    u.check(r.newtonSteps.size() == 3 && r.restored && r.restoredEnergy == r.energy, "catbody Newton steps and exact restore");
    u.near(r.lambdaMin, 6.8386192019663659, 1e-12, "catbody lowest Ritz value");
    auto v = verdict(r);
    u.check(v.type == PointType::Minimum && v.label == "Minimum" && v.certificate == "certified by the Newton check", "catbody is a certified minimum");
    u.check(v.explanation.contains("square of the last"), "quadratic Newton convergence is named");

    auto s = parseClassify(catenoidSaddle);
    u.check(s.valid && s.negative == 1 && s.positive == 719, "saddle inertia: the ritz shift's own counts are not read as the inertia");
    u.near(s.shift, -2, 0, "shift bracket below the negative mode");
    u.near(s.lambdaMin, -1.5265806619912197, 1e-12, "saddle lowest Ritz value");
    u.near(s.lambdaNearZero, 0.60186396747035831, 1e-12, "Ritz value nearest zero");
    v = verdict(s);
    u.check(v.type == PointType::Saddle && v.index == 1 && v.label == "Saddle, index 1", "thin catenoid is a saddle of index 1");
    u.check(v.explanation.startsWith("The first Newton step is already") && v.explanation.contains("1 negative mode,"), "saddle explanation");

    // Marginal: a converged point whose nearest-zero mode is tiny.
    QString marginal = catbodyMinimum;
    marginal.replace("gui_ritz 1 6.8386192019663659", "gui_ritz 1 2e-5");
    v = verdict(parseClassify(marginal));
    u.check(v.type == PointType::Marginal && v.explanation.contains("can't decide"), "small lowest mode is marginal");
    // A zero mode is a Ritz value within tolerance; it sits in the ">" count.
    QString zero = catbodyMinimum;
    zero.replace("gui_ritz 1 6.8386192019663659", "gui_ritz 1 3e-8");
    r = parseClassify(zero);
    u.check(r.zero == 1 && r.positive == 166 && verdict(r).type == PointType::Marginal, "a Ritz value within tolerance is a zero mode, and marginal");

    // Not critical: steps that don't shrink, and steps that do.
    QString rough = catbodyMinimum;
    rough.replace("gui_newton 1 0.00023243716879046215", "gui_newton 1 0.951").replace("gui_newton 2 2.7192654825722958e-08", "gui_newton 2 0.152")
        .replace("gui_newton 3 4.1360999921326219e-12", "gui_newton 3 0.749");
    v = verdict(parseClassify(rough));
    u.check(v.type == PointType::NotCritical && v.explanation.contains("don't shrink"), "steps 0.95, 0.15, 0.75 don't shrink");
    QString closing = catbodyMinimum;
    closing.replace("gui_newton 3 4.1360999921326219e-12", "gui_newton 3 1e-5");
    closing.replace("gui_newton 1 0.00023243716879046215", "gui_newton 1 0.1").replace("gui_newton 2 2.7192654825722958e-08", "gui_newton 2 0.01");
    v = verdict(parseClassify(closing));
    u.check(v.type == PointType::NotCritical && v.explanation.contains("critical point is near"), "shrinking but unconverged steps");

    // Missing pieces and a failed put-back.
    u.check(!parseClassify("gui_cp_start 1 1 1 1 1\n").valid, "no counts is not classified");
    u.check(verdict(parseClassify("")).label == "Not classified", "empty transcript");
    QString failed = catbodyMinimum;
    failed.replace("gui_cp_classify_restored 7.6157417659161304", "gui_cp_restore_failed 210 216");
    r = parseClassify(failed);
    u.check(!r.restored && r.error.contains("could not be put back"), "mesh change during the check is reported");

    // R-5: a gap study's check runs without the gap, and says so.
    QString gap = catbodyMinimum;
    gap.replace("gui_cp_settings 1 1 0", "gui_cp_settings 1 1 1");
    u.check(parseClassify(gap).gapOff && verdict(parseClassify(gap)).explanation.contains("without the gap"), "gap caveat");
    u.check(!verdict(r).explanation.contains("without the gap") && !parseClassify(catbodyMinimum).gapOff, "no caveat without a gap");

    u.check(rowType(1, 0, -0.3) == PointType::Saddle && rowType(0, 1, 0.5) == PointType::Marginal && rowType(0, 0, 5e-5) == PointType::Marginal
                && rowType(0, 0, 0.2) == PointType::Minimum && rowType(0, 0, NAN) == PointType::Unknown, "sweep row types");
}

// A label needs a complete listing, a restore that worked and disjoint counts.
UNIT_SUITE(criticalEvidence) {
    using namespace Critical;
    auto edited = [](const char *base, const QString &from, const QString &to) { QString t = base; return t.contains(from) ? t.replace(from, to) : QString("fixture changed"); };
    // FIX-245: the restore marker proves an attempt, the energy proves the result.
    const QString back = "classify_restored 7.6157417659161304";
    for (const char *energy : {"7.61", "7.6157418", "nan", "inf", "words"}) {
        const auto r = parseClassify(edited(catbodyMinimum, back, QString("classify_restored ") + energy));
        u.check(!r.valid && !r.restored && r.error.contains("energy") && verdict(r).label == "Not classified", QString("restored energy %1 is no restore: %2").arg(energy, r.error));
    }
    u.check(!parseClassify(edited(catbodyMinimum, "gui_cp_start 7.6157417659161304", "gui_cp_start nan")).valid, "a start without an energy proves no restore");
    auto r = parseClassify(edited(catbodyMinimum, back, "classify_restored 7.6157417659161322"));
    u.check(r.valid && r.restored, "a rounding difference is a restore");
    u.check(!parseRestore("gui_cp_restored 1.5 2\n").restored && !parseRestore("gui_cp_restored nan nan\n").restored, "Restore needs the saved energy back");
    auto p = parsePerturb(edited(saddlePerturb, "gui_cp_restored 20.655655995863167", "gui_cp_restored 20.65"));
    u.check(!p.valid && !p.restored, "Perturb needs the saved energy back");
    u.check(restoreClassifyCommand(EngineState{}).contains("total_energy, gui_cp_cenergy") && classifyCommand({}).contains("gui_cp_cenergy := total_energy"), "Put surface back prints the saved energy, not the new one twice");

    // FIX-246: pins put the probe at 0, so a near-zero negative mode is already in the "<" count.
    ClassifyOptions pinned; pinned.study.pins = {"pin_a"}; pinned.ritzCount = 1;
    auto counts = [](int below, int equal, int above, const QStringList &modes) {
        QString t = QString("gui_cp_start 2 0.1 8 12 6\ngui_newton 1 1e-9 0\ngui_newton 2 1e-9 0\ngui_newton 3 1e-9 0\ngui_cp_probe\nEigencounts: %1 <, %2 ==, %3 >\n").arg(below).arg(equal).arg(above);
        for (int i = 0; i < modes.size(); ++i) t += QString("gui_ritz %1 %2\n").arg(i + 1).arg(modes[i]);
        return t + "gui_cp_settings 1 1 0\ngui_cp_classify_restored 2\n";
    };
    struct Bins { int below, equal, above; QStringList modes; int negative, zero, positive; PointType type; bool pins; const char *name; };
    const Bins bins[] = {
        {1, 0, 0, {"-3e-8"}, 0, 1, 0, PointType::Marginal, true, "a lone near-zero negative mode"},
        {1, 0, 9, {"-3e-8", "2", "3"}, 0, 1, 9, PointType::Marginal, true, "a near-zero negative mode"},
        {0, 0, 9, {"3e-8", "2"}, 0, 1, 8, PointType::Marginal, true, "a near-zero positive mode"},
        {0, 1, 8, {"0", "2"}, 0, 1, 8, PointType::Marginal, true, "an exact zero mode"},
        {1, 0, 9, {"-2", "3", "4"}, 1, 0, 9, PointType::Saddle, true, "an ordinary negative mode"},
        {2, 0, 8, {"-2", "-3e-8", "4e-8", "3"}, 1, 2, 7, PointType::Saddle, true, "negative, near-zero negative and near-zero positive"},
        {0, 0, 9, {"-3e-8"}, 0, 1, 8, PointType::Marginal, false, "a near-zero negative mode with the probe at -1e-6"},
        {1, 0, 9, {"-2", "-3e-8"}, 1, 1, 8, PointType::Saddle, false, "both with the probe at -1e-6"},
    };
    for (const auto &b : bins) {
        ClassifyOptions o = pinned; if (!b.pins) o.study.pins.clear();
        const auto c = parseClassify(counts(b.below, b.equal, b.above, b.modes), 1e-6, o);
        u.check(c.valid && c.negative == b.negative && c.zero == b.zero && c.positive == b.positive && verdict(c).type == b.type,
                QString("%1: %2 / %3 / %4 %5").arg(b.name).arg(c.negative).arg(c.zero).arg(c.positive).arg(c.error));
        u.check(c.negative + c.zero + c.positive == b.below + b.equal + b.above, QString("%1: the bins sum to the engine's count").arg(b.name));
    }

    // FIX-247: every requested step and mode, in order and finite.
    const QString first = "gui_newton 1 0.00023243716879046215 -5.0171998822179376e-07\n", second = "gui_newton 2 2.7192654825722958e-08 0\n";
    auto refused = [&](const QString &text, const char *what, const ClassifyOptions &o = {}) { const auto c = parseClassify(text, 1e-6, o); u.check(!c.valid && verdict(c).type == PointType::Unknown, QString("%1 is not classified: %2").arg(what, c.error)); };
    refused(edited(catbodyMinimum, first + second, ""), "only the last Newton row");
    refused(edited(catbodyMinimum, second, ""), "a missing middle Newton row");
    refused(edited(catbodyMinimum, "gui_newton 3 4.1360999921326219e-12 -8.8817841970012523e-16\n", ""), "a missing last Newton row");
    refused(edited(catbodyMinimum, first + second, second + first), "Newton rows out of order");
    refused(edited(catenoidSaddle, "gui_ritz 1 -1.5265806619912197", "gui_ritz 1 words"), "a nonnumeric first mode");
    refused(edited(catenoidSaddle, "gui_ritz 1 -1.5265806619912197", "gui_ritz 1 nan"), "a first mode that is nan");
    refused(edited(catenoidSaddle, "gui_ritz 1 -1.5265806619912197\n", ""), "a missing first mode");
    refused(edited(catenoidSaddle, "gui_ritz 6 4.0480321608850849\n", ""), "a missing last mode");
    refused(edited(catenoidSaddle, "gui_ritz 6 4.0480321608850849\n", "gui_ritz\n"), "a cut off last mode");
    ClassifyOptions one; one.newtonSteps = 1;
    u.check(parseClassify(edited(catbodyMinimum, second + "gui_newton 3 4.1360999921326219e-12 -8.8817841970012523e-16\n", ""), 1e-6, one).valid, "one step is enough when one was asked for");
    refused(catbodyMinimum, "more steps than asked for", one);

    // FIX-248: falling away compares the end with the push, so both must be measured.
    const QString side = "gui_side 1 1.9 0.01 0.05\ngui_relax 1 1 1.6\ngui_side_end 1 1 1.5 -0.5 3 1e-9\ngui_side_kept 1\ngui_cp_restored 2 2\n";
    p = parsePerturb(side);
    u.check(p.valid && p.sides[0].fellAway, "lower and farther than the push falls away");
    const struct { const char *from, *to, *name; } holes[] = {
        {"1.9 0.01 0.05", "1.9 0.01 nan", "push distance"}, {"1.9 0.01 0.05", "nan 0.01 0.05", "push energy"}, {"1.9 0.01 0.05", "1.9 0.01", "cut off push distance"},
        {"1.5 -0.5 3", "nan -0.5 3", "end energy"}, {"1.5 -0.5 3", "1.5 nan 3", "energy change"}, {"1.5 -0.5 3", "1.5 -0.5 nan", "end distance"}};
    for (const auto &h : holes) {
        p = parsePerturb(QString(side).replace(h.from, h.to));
        u.check(!p.valid && !p.sides[0].fellAway && p.summary.isEmpty() && !p.error.isEmpty(), QString("no conclusion without the %1: %2").arg(h.name, p.error));
    }
    p = parsePerturb(QString(side).replace("1.9 0.01 0.05", "1.9 0.01 nan").replace("1.5 -0.5 3", "1.5 -0.5 0"));
    u.check(!p.valid && !p.sides[0].fellAway, "the reported case, a surface back at the start, is no descent");
}

UNIT_SUITE(criticalCommands) {
    using namespace Critical;
    ClassifyOptions o;
    QString c = classifyCommand(o);
    u.check(c.startsWith(definitions()) && c.count("define vertex attribute") >= 6, "classify defines its attributes first");
    u.check(c.contains("gui_cp_i <= sizeof(p)"), "parameter loop follows the space the model declares");
    u.check(c.contains("linear_metric on") && c.contains("linear_metric off"), "linear_metric toggled on and back");
    u.check(c.contains("printf \"gui_cp_probe\\n\"") && c.contains("ritz(gui_cp_sh, gui_cp_rc)"), "probe marker and shifted ritz");
    u.check(!c.contains("gap_quant") && !c.contains("convert_to_quantities"), "no gap handling without a gap");
    o.engine.linearMetric = true;
    c = classifyCommand(o);
    u.check(!c.contains("linear_metric on;"), "linear_metric already on is left alone");
    o.study.gapConstant = 1; o.study.pins = {"pin_Water_axis"};
    c = classifyCommand(o);
    u.check(c.contains("convert_to_quantities\n") && c.contains("set gap_quant info_only") && c.contains("gap_constant := 1"), "gap off for the probe and back on (R-5)");
    u.check(c.contains("fix pin_Water_axis") && c.contains("unfix pin_Water_axis"), "pins fixed for the probe (CC-9)");
    u.check(c.contains("gui_cp_settings %d %d %d\\n\", 1, 1, 1"), "gap flag printed");
    o.engine.autopop = true;
    u.check(classifyCommand(o).contains("autopop off") && classifyCommand(o).contains("autopop on"), "autopop held off during the check");

    ModeOptions m; m.lambda = -1.5266;
    const QString mode = modeCommand(m);
    u.check(mode.contains("eigenprobe(-1.5267"), "probe sits just below the eigenvalue");
    u.check(mode.contains("__velocity[1] := gui_cp_v.__force[1]") && mode.contains("move gui_cp_s"), "eigenvector copied from force to velocity, then moved");
    u.check(mode.contains("gui_mode_bins"), "facet colour bins");
    m.saved = true;
    u.check(modeCommand(m).contains("if vertex_count == gui_cp_count then"), "a later mode starts from the saved copy");
    EngineState string; string.soapfilm = false; string.dimension = 2;
    m.engine = string; m.saved = false;
    const QString flat = modeCommand(m);
    u.check(!flat.contains("gui_mode_bins") && !flat.contains(".z") && !flat.contains("vertexnormal"), "string model: no z, normals or colours");

    const QString restore = restoreCommand(EngineState{});
    u.check(!restore.contains("constraint") && restore.contains("gui_cp_v.p[gui_cp_i] := gui_cp_v.gui_cp_x0[gui_cp_i+3]") && restore.contains("frontcolor := gui_cp_f.gui_cp_col[1]"),
            "restore changes no constraint membership and puts every parameter and the colours back");
    u.check(restoreClassifyCommand(EngineState{}).contains("gui_cp_c[1]") && restoreClassifyCommand(EngineState{}).contains("gui_cp_ccount"), "Classify's own copy can be put back");

    PerturbOptions p; p.lambda = 6.8;
    const QString perturb = perturbCommand(p);
    u.check(perturb.count("printf \"gui_side %d") == 2 && perturb.contains("gui_cp_xp") && perturb.contains("gui_cp_xm"), "both sides relaxed and kept");
    p.minus = false;
    u.check(perturbCommand(p).count("printf \"gui_side %d") == 1, "one side only");
    u.check(loadSideCommand(EngineState{}, -1).contains("gui_cp_xm[1]") && loadSideCommand(EngineState{}, -1).contains("gui_cp_loaded"), "load the minus side");

    const QString relax = monitoredRelax(200, 1e-9, true);
    u.check(relax.contains("gui_residual_step") && relax.contains("gui_converge_steps < 200") && relax.contains("vertexnormal"), "monitored relax prints one line per step");
    u.check(!monitoredRelax(200, 1e-9, false).contains("vertexnormal"), "string relax has no normal");
}

UNIT_SUITE(criticalPerturb) {
    using namespace Critical;
    auto r = parsePerturb(saddlePerturb);
    u.check(r.valid && r.restored && r.sides.size() == 2, "both sides parsed and the surface put back");
    u.check(r.sides[0].negative == 1 && r.sides[0].positive == 719, "counts after the relax, not the probe's own counts before it");
    u.check(r.sides[0].energies.size() == 2 && r.sides[0].steps == 80 && !r.sides[0].settled && r.sides[0].kept, "side relax history");
    u.near(r.sides[0].pushDistance, 0.05, 1e-12, "push distance");
    u.check(r.summary.startsWith("Both sides fell to lower energy") && r.summary.contains("Neither side settled"), "saddle falls away on both sides");

    r = parsePerturb(minimumPerturb);
    u.check(r.valid && r.sides[0].settled && r.sides[1].settled, "minimum sides settle");
    u.check(r.summary == "Both sides came back to the starting energy, so the point behaves as a minimum along this mode.",
            "tangential drift on a minimum still reads as coming back");

    QString one = minimumPerturb;
    one.replace("gui_side_end -1 49 7.6156677732530298 -7.3992663100597156e-05 0.01747191057385199", "gui_side_end -1 49 7.4 -0.2157 0.4");
    r = parsePerturb(one);
    u.check(r.summary.startsWith("One side fell"), "one side falls");
    QString broken = minimumPerturb;
    broken.replace("gui_cp_restored 7.6157417659161304 7.6157417659161304", "gui_cp_restore_failed 200 216");
    u.check(!parsePerturb(broken).valid && parsePerturb(broken).error.contains("could not be put back"), "mesh change while relaxing");

    auto mode = parseMode("gui_mode 1 -1.5265806619912143 0.01831454810701004 0.050000000000000031 -0.0002589124486078731\ngui_mode_bins 0 0 384 384 768\n");
    u.check(mode.valid && mode.bins.size() == 5 && mode.bins[4] == 768, "mode line and bins");
    u.near(mode.energyChange, -0.0002589124486078731, 1e-18, "mode energy change");
    auto back = parseRestore("gui_cp_restored 20.655655995863167 20.655655995863167\n");
    u.check(back.restored && back.energy == back.original, "restore line");
    u.check(!parseRestore("gui_cp_restore_failed 1 2\n").restored, "restore refused");
}

UNIT_SUITE(criticalTracking) {
    using namespace Critical;
    QVector<Sample> s(3);
    s[0].meanEdge = 0.4; s[1].meanEdge = 0.2; s[2].meanEdge = 0.1;
    const auto levels = refinementLevels(s);
    u.check(levels == QVector<int>({0, 1, 2}), "refinement levels from halving mean edge");
    u.near(zeroCrossing({1, 2, 3}, {0.4, 0.1, -0.2}), 2 + 1.0 / 3, 1e-12, "zero crossing interpolated");
    u.check(std::isnan(zeroCrossing({1, 2}, {0.4, 0.1})), "no crossing");

    QVector<Trace> traces;
    // A worker transcript: command headers, an echoed marker, engine lines.
    QString tail = appendTranscript(traces, "\n# Regime map: printf \"gui_point V 1.25, theta 30\\n\"\nEnter command: gui_point V 1.25, theta 30\n"
                                            "  1. area:  3.10000000000000 energy:  2.00000000000000  scale: 0.1\n  1. area:  3.1 energy:  1.5 sca");
    u.check(traces.size() == 1 && traces[0].label == "V 1.25, theta 30" && traces[0].samples.size() == 1, "point begins at its marker, not at the echoed command");
    u.check(tail == "  1. area:  3.1 energy:  1.5 sca", "incomplete line kept for the next read");
    tail = appendTranscript(traces, tail + "le: 0.1\ngui_residual_step 10 1.5000000000000002 0.004\n");
    u.check(traces[0].samples.size() == 2 && traces[0].samples[1].normal == 0.004, "monitored line adds the residual to the step with the same energy");
    u.near(traces[0].samples[1].relativeChange, 0.5 / 1.5, 1e-12, "relative energy change");
    appendTranscript(traces, "gui_point V 1.5, theta 30\n");
    u.check(traces.size() == 2 && traces[0].finished && !traces[1].finished, "next point finishes the last");
    appendTranscript(traces, "gui_point V 1.75, theta 30\n");
    u.check(traces.size() == 2 && traces[1].label == "V 1.75, theta 30", "a point with no steps is replaced, not kept empty");
    // The applied engine's Fluid Sweep: rows close points, no markers.
    QVector<Trace> sweep;
    appendTranscript(sweep, " 10. area: 1 energy: 4 scale: 0.2\n  9. area: 1 energy: 3.9 scale: 0.2\nFLUID_SWEEP,0.25,0,none,1,0,0,0,0,0,0,3.9,0,10\n 10. area: 1 energy: 3.8 scale: 0.2\n");
    u.check(sweep.size() == 2 && sweep[0].finished && sweep[0].label == "value 0.25" && sweep[0].samples.size() == 2 && sweep[1].samples.size() == 1,
            "a sweep row closes its point and the next steps start another");
    const auto relax = monitoredRelax(500, 1e-8, true);
    u.check(relax.contains("gui_converge_steps imod 10 == 0") && relax.contains("vertexnormal[3]") && relax.contains("gui_converge_steps < 500"),
            "monitored relax prints the normal residual every 10 steps");
    u.check(pointMarker("V 1.5, theta 30 %\"") == "printf \"gui_point V 1.5, theta 30 %%'\\n\"", "marker text is printf-safe");

    Trace t;
    for (int i = 0; i < 5; ++i) { Residual r; r.step = i + 1; r.energy = 1 + std::pow(10.0, -i); if (i) r.relativeChange = std::fabs(std::pow(10.0, -i) - std::pow(10.0, 1 - i)) / r.energy; t.samples.append(r); }
    u.check(traceState(t, 1e-7) == TraceState::Running, "still moving");
    Residual last; last.step = 6; last.energy = t.samples.last().energy; last.relativeChange = 0; t.samples.append(last);
    u.check(traceState(t, 1e-7) == TraceState::Converged, "converged at tolerance");
    Trace flat;
    for (int i = 0; i < 120; ++i) { Residual r; r.step = i + 1; r.energy = 1 + 1e-12 * i; r.relativeChange = 2e-7; flat.samples.append(r); }
    u.check(traceState(flat, 1e-7, 100) == TraceState::Stalled, "flat but never below tolerance is stalled");
}

// The restore on the real engine (FIX-243, FIX-244). Each model runs in the
// command-line Evolver, which compiles the same sources as evolver-engine.
// Every vertex is printed before and after: coordinates, membership and wall
// hit of each constraint, and each boundary parameter.
namespace {
QString restoreCli()
{
    const auto named = qEnvironmentVariable("EVOLVER_CAD_GATE_CLI");
    if (!named.isEmpty()) return QFile::exists(named) ? QFileInfo(named).absoluteFilePath() : QString();
    QDir dir(QCoreApplication::applicationDirPath());
    do {
        for (const char *name : {"bin/evolver.exe", "bin/evolver"})
            if (QFile::exists(dir.filePath(name))) return dir.filePath(name);
    } while (dir.cdUp());
    return {};
}
struct RestoreModel {
    const char *name, *text;
    int constraints;
    const char *changes;         // what one g step must change: "hits" or "parameters"
    bool classify = true;
};
// Short strings that one step moves onto a wall, off a wall or along a boundary.
// The engine releases a wall hit only in a model with a fixed quantity, so the
// models that leave a wall have a spare one on a vertex beside it.
#define RESTORE_SPARE "quantity spare fixed = 0.5 method vertex_scalar_integral\nscalar_integrand: x\n"
const RestoreModel restoreModels[] = {
    {"one wall reached", "constraint 1 nonnegative\nformula: y\n"
     "vertices\n1 -1 -0.5 0 fixed\n2 -0.3 0.02 0 constraint 1\n3 0.3 0.02 0 constraint 1\n4 1 -0.5 0 fixed\nedges\n1 1 2\n2 2 3\n3 3 4\n", 1, "hits"},
    {"one wall left", "constraint 1 nonnegative\nformula: y\n" RESTORE_SPARE
     "vertices\n1 -1 0.5 0 fixed\n2 -0.3 0 0 constraint 1\n3 0.3 0 0 constraint 1\n4 1 0.5 0 fixed\n5 0.5 0.3 0 spare\nedges\n1 1 2\n2 2 3\n3 3 5\n4 5 4\n", 1, "hits"},
    {"two adjacent walls reached", "constraint 1 nonnegative\nformula: x\nconstraint 2 nonnegative\nformula: y\nconstraint 3\nformula: z\n"
     "vertices\n1 -1 -0.2 0 fixed\n2 0.02 0.03 0 constraint 1 2 3\n3 -0.2 -1 0 fixed\n4 -0.1 -0.6 0.1\nedges\n1 1 2\n2 2 4\n3 4 3\n", 3, "hits"},
    {"two adjacent walls left", "constraint 1\nformula: z\nconstraint 2 nonnegative\nformula: x\nconstraint 3 nonnegative\nformula: y\n" RESTORE_SPARE
     "vertices\n1 1 0.2 0 fixed\n2 0 0 0 constraint 1 2 3\n3 0.2 1 0 fixed\n4 0.4 0.9 0.3 spare\nedges\n1 1 2\n2 2 4\n3 4 3\n", 3, "hits"},
    {"boundaries with one, two and three parameters", "boundary 1 parameters 1\nx1: cos(p1)\nx2: sin(p1)\nx3: 0\n"
     "boundary 2 parameters 2\nx1: p1\nx2: p2\nx3: 1 + p1^2 + p2^2\nboundary 3 parameters 3\nx1: p1\nx2: p2\nx3: p3 + 0.1*p1*p2\n"
     "vertices\n1 0.3 boundary 1\n2 0.2 0.4 boundary 2\n3 -0.1 0.3 2 boundary 3\n4 0.5 -0.5 2.5\n5 0 0 3 fixed\nedges\n1 1 2\n2 2 3\n3 3 4\n4 4 5\n", 0, "parameters", false},   // hessian crashes with three parameters (FIX-405)
    {"boundaries with one and two parameters", "boundary 1 parameters 1\nx1: cos(p1)\nx2: sin(p1)\nx3: 0\n"
     "boundary 2 parameters 2\nx1: p1\nx2: p2\nx3: 1 + p1^2 + p2^2\n"
     "vertices\n1 0.3 boundary 1\n2 0.2 0.4 boundary 2\n3 0.5 -0.5 2.5\n4 0 0 3 fixed\nedges\n1 1 2\n2 2 3\n3 3 4\n", 0, "parameters"},
};
QString stateLine(const char *tag, int constraints)
{
    QString text = QString("{ foreach vertex sv do { printf \"%1 %d %.17g %.17g %.17g on\", sv.id, sv.x, sv.y, sv.z; ").arg(tag);
    for (int c = 1; c <= constraints; ++c)
        text += QString("if sv on_constraint %1 then printf \" %1\"; if sv hit_constraint %1 then printf \"hit\"; ").arg(c);
    return text + "printf \" p\"; for ( si := 1 ; si <= sizeof(p) ; si += 1 ) { printf \" %.17g\", sv.p[si] }; printf \"\\n\" } }\n";
}
QStringList stateOf(const QString &log, const QString &tag)
{
    QStringList rows;
    for (auto line : log.split('\n')) {
        const int at = line.indexOf(tag + ' ');
        if (at >= 0) rows << line.mid(at + tag.size() + 1).trimmed();
    }
    return rows;
}
// The part of each row a step has to change for the check to mean anything.
QStringList partOf(const QStringList &rows, const QString &part)
{
    QStringList out;
    for (const auto &row : rows) out << (part == "hits" ? row.section(" on", 1).section(" p", 0, 0) : row.section(" p", 1));
    return out;
}
}

UNIT_SUITE(criticalRestore) {
    using namespace Critical;
    const QString cli = restoreCli();
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN criticalRestore: no bin/evolver above this program and EVOLVER_CAD_GATE_CLI is not set\n";
        return;
    }
    QTemporaryDir dir;
    auto run = [&](const RestoreModel &m, const QString &commands) {
        QFile fe(dir.filePath("model.fe")), cmd(dir.filePath("commands.cmd"));
        u.check(fe.open(QIODevice::WriteOnly) && fe.write(QByteArray("STRING\nspace_dimension 3\nscale 0.1 fixed\n") + m.text) > 0 && cmd.open(QIODevice::WriteOnly)
                    && cmd.write(commands.toUtf8()) > 0, QString("%1: model written").arg(m.name));
        fe.close(); cmd.close();
        QProcess p;
        p.setWorkingDirectory(dir.path());
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(cli, {"-x", "-f", "commands.cmd", "model.fe"});
        p.write("q\nq\n");
        p.closeWriteChannel();
        const bool finished = p.waitForFinished(60000);
        if (!finished) { p.kill(); p.waitForFinished(5000); }
        const QString log = QString::fromLocal8Bit(p.readAll());
        const bool ok = finished && p.exitStatus() == QProcess::NormalExit && !log.contains("ERROR") && log.contains("DONE");
        u.check(ok, QString("%1: the engine ran every command").arg(m.name));
        if (!ok) QTextStream(stdout) << log.right(1500) << '\n';
        return log;
    };
    EngineState e; e.soapfilm = false;
    ClassifyOptions classify; classify.engine = e; classify.normalModes = true; classify.ritzCount = 1;
    {
        // FIX-431: one free vertex has fewer modes than Classify and the fluid check list.
        const RestoreModel small{"one free vertex", "constraint 1\nformula: z\n"
            "vertices\n1 0 0 0 fixed\n2 0.4 0.3 0 constraint 1\n3 1 0 0 fixed\nedges\n1 1 2\n2 2 3\n", 1, ""};
        auto few = classify; few.ritzCount = 5;
        for (bool normal : {true, false}) {
            few.normalModes = normal;
            const QString log = run(small, "g 20\n" + stateLine("BEFORE", 1) + classifyCommand(few) + "\n" + stateLine("AFTER", 1) + "printf \"DONE\\n\"\n");
            const auto r = parseClassify(log, 1e-6, few);
            u.check(r.valid && r.restored && !r.ritz.isEmpty() && r.ritz.size() < 5 && r.ritz.size() == r.negative + r.zero + r.positive,
                    QString("%1 modes of 5 asked are classified: %2").arg(r.ritz.size()).arg(r.error));
            const auto before = stateOf(log, "BEFORE");
            u.check(!before.isEmpty() && before == stateOf(log, "AFTER"), "Classify puts the small model back");
        }
        const QString log = run(small, "g 20\n" + Fluid::stabilityCommand() + "\nprintf \"DONE\\n\"\n");
        const auto s = Fluid::parseStability(log);
        u.check(s.valid && !s.values.isEmpty() && s.values.size() < 5, "the fluid stability check lists the modes there are");
    }
    for (const auto &m : restoreModels) {
        auto state = [&](const char *tag) { return stateLine(tag, m.constraints); };
        auto same = [&](const QString &log, const QString &what) {
            const auto before = stateOf(log, "BEFORE"), after = stateOf(log, "AFTER");
            const bool ok = !before.isEmpty() && before == after;
            u.check(ok, QString("%1: %2 leaves coordinates, membership, hits and parameters as they were").arg(m.name, what));
            for (int i = 0; !ok && i < before.size(); ++i)
                if (before[i] != after.value(i)) QTextStream(stdout) << "  before " << before[i] << "\n  after  " << after.value(i) << '\n';
        };
        // One step from the saved surface, then the restore every caller uses.
        QString log = run(m, definitions() + "recalc\n" + state("BEFORE") + saveSurface(e, "gui_cp_c") + "\ng 1\n" + state("TRIAL") + loadSurface(e, "gui_cp_c") + "\n"
                                 + state("AFTER") + "g 1\n" + state("NEXT") + "printf \"DONE\\n\"\n");
        u.check(partOf(stateOf(log, "BEFORE"), m.changes) != partOf(stateOf(log, "TRIAL"), m.changes), QString("%1: the step changes the %2").arg(m.name, m.changes));
        same(log, "a step and its restore");
        // The step after the restore repeats the first one: nothing hidden changed.
        u.check(stateOf(log, "TRIAL") == stateOf(log, "NEXT"), QString("%1: the next step repeats the first").arg(m.name));

        if (!m.classify) continue;
        log = run(m, "recalc\n" + state("BEFORE") + classifyCommand(classify) + "\n" + state("AFTER") + "printf \"DONE\\n\"\n");
        u.check(log.contains("gui_cp_classify_restored"), QString("%1: Classify reaches its restore").arg(m.name));
        same(log, "Classify");

        // Modes, Perturb and Load restore the same way. Classify runs first, as on
        // the Stability page: it also sets the pressures a fixed quantity needs.
        ModeOptions mode; mode.engine = e; mode.lambda = 1; mode.colour = false;
        log = run(m, "recalc\n" + state("BEFORE") + classifyCommand(classify) + "\n" + modeCommand(mode) + "\n" + state("TRIAL") + restoreCommand(e) + "\n" + state("AFTER") + "printf \"DONE\\n\"\n");
        u.check(parseMode(log).valid && stateOf(log, "BEFORE") != stateOf(log, "TRIAL"), QString("%1: Show mode moves the surface").arg(m.name));
        same(log, "Show mode and Restore");
        PerturbOptions perturb; perturb.engine = e; perturb.lambda = 1; perturb.maxSteps = 5; perturb.classify = false;
        log = run(m, "recalc\n" + state("BEFORE") + classifyCommand(classify) + "\n" + perturbCommand(perturb) + "\n" + state("AFTER") + loadSideCommand(e, 1) + "\n" + state("TRIAL") + restoreCommand(e) + "\n"
                         + state("LAST") + "printf \"DONE\\n\"\n");
        same(log, "Perturb");
        u.check(!stateOf(log, "BEFORE").isEmpty() && stateOf(log, "BEFORE") != stateOf(log, "TRIAL") && stateOf(log, "BEFORE") == stateOf(log, "LAST"),
                QString("%1: Load shows a side and Restore puts the start back").arg(m.name));
    }
}

// FIX-483: the colours of a mode go when Perturb or Load puts another shape in
// its place, and colours the user gives the facets after that stay.
UNIT_SUITE(criticalColours) {
    using namespace Critical;
    const QString cli = restoreCli();
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN criticalColours: no bin/evolver above this program and EVOLVER_CAD_GATE_CLI is not set\n";
        return;
    }
    QTemporaryDir dir;
    QFile fe(dir.filePath("film.fe"));
    u.check(fe.open(QIODevice::WriteOnly) && fe.write("vertices\n1 0 0 0 fixed\n2 1 0 0 fixed\n3 1 1 0 fixed\n4 0 1 0 fixed\n5 0.5 0.5 0.1\n"
        "edges\n1 1 2 fixed\n2 2 3 fixed\n3 3 4 fixed\n4 4 1 fixed\n5 1 5\n6 2 5\n7 3 5\n8 4 5\nfaces\n1 1 6 -5\n2 2 7 -6\n3 3 8 -7\n4 4 5 -8\n") > 0, "film written");
    fe.close();
    auto colours = [](const char *tag) { return QString("foreach facet ff do printf \"%1 %d %d %d\\n\", ff.id, ff.frontcolor, ff.backcolor\n").arg(tag); };
    ModeOptions mode; mode.lambda = 1;
    PerturbOptions perturb; perturb.lambda = 1; perturb.maxSteps = 5; perturb.classify = false; perturb.saved = true;
    const QString own = "set facet frontcolor green where id < 20\nset facet backcolor yellow where id > 10\n";
    QFile cmd(dir.filePath("commands.cmd"));
    u.check(cmd.open(QIODevice::WriteOnly) && cmd.write((definitions() + "r\nr\ng 20\n" + own + colours("BEFORE") + modeCommand(mode) + "\n" + colours("MODE")
        + perturbCommand(perturb) + "\n" + colours("PERTURB") + modeCommand(([&] { auto again = mode; again.saved = true; return again; })()) + "\n"
        + loadSideCommand(EngineState{}, 1) + "\n" + colours("LOAD") + "set facet color magenta\n" + colours("USER") + perturbCommand(perturb) + "\n"
        + loadSideCommand(EngineState{}, -1) + "\n" + restoreCommand(EngineState{}) + "\n" + colours("KEPT") + "print \"DONE\"\n").toUtf8()) > 0, "commands written");
    cmd.close();
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setWorkingDirectory(dir.path());
    p.start(cli, {"-x", "-f", "commands.cmd", "film.fe"});
    p.write("q\nq\n");
    p.closeWriteChannel();
    if (!p.waitForFinished(60000)) { p.kill(); p.waitForFinished(5000); }
    const QString log = QString::fromLocal8Bit(p.readAll());
    u.check(log.contains("DONE") && !log.contains("ERROR"), "the engine ran every command");
    if (!log.contains("DONE")) QTextStream(stdout) << log.right(1500) << '\n';
    const auto before = stateOf(log, "BEFORE"), shown = stateOf(log, "MODE");
    u.check(before.size() >= 64 && shown.size() == before.size() && shown != before, "Show mode colours the facets");
    if (before.size() < 64 || shown.size() != before.size() || shown == before)
        QTextStream(stdout) << before.size() << " rows before, " << shown.size() << " with the mode: " << before.mid(0, 3).join(" | ") << " / " << shown.mid(0, 3).join(" | ") << '\n'
                            << log.mid(log.indexOf("gui_mode ")).left(300) << '\n';
    u.check(stateOf(log, "PERTURB") == before, "Perturb gives every facet its own two colours back");
    u.check(stateOf(log, "LOAD") == before, "a loaded side has them too");
    u.check(stateOf(log, "USER") != before && stateOf(log, "KEPT") == stateOf(log, "USER"), "later colours of the user stay through Perturb, Load and Restore");
    const QString text = perturbCommand(perturb);
    u.check(text.indexOf("gui_cp_f.frontcolor :=") > 0 && text.indexOf("gui_cp_f.frontcolor :=") < text.indexOf("eigenprobe"), "the colours go back before the first push, so a stop keeps them");
}

// A model may redefine g and r; the generated solves and checks still take the
// built-in step, so they print and reach the same as without it (FIX-252).
UNIT_SUITE(builtInLetters) {
    using namespace Critical;
    const QString cli = restoreCli();
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN builtInLetters: no bin/evolver above this program and EVOLVER_CAD_GATE_CLI is not set\n";
        return;
    }
    QTemporaryDir dir;
    QFile fe(dir.filePath("cube.fe"));
    u.check(fe.open(QIODevice::WriteOnly) && fe.write("vertices\n1 0 0 0\n2 1 0 0\n3 1 1 0\n4 0 1 0\n5 0 0 1\n6 1 0 1\n7 1 1 1\n8 0 1 1\n"
        "edges\n1 1 2\n2 2 3\n3 3 4\n4 4 1\n5 5 6\n6 6 7\n7 7 8\n8 8 5\n9 1 5\n10 2 6\n11 3 7\n12 4 8\n"
        "faces\n1 1 10 -5 -9\n2 2 11 -6 -10\n3 3 12 -7 -11\n4 4 9 -8 -12\n5 5 6 7 8\n6 -4 -3 -2 -1\nbodies\n1 1 2 3 4 5 6 volume 1\n") > 0, "cube written");
    fe.close();
    ClassifyOptions classify; classify.residual = true; classify.ritzCount = 1;
    PerturbOptions perturb; perturb.lambda = 1; perturb.maxSteps = 5; perturb.classify = false;
    const QString classified = classifyCommand(classify);
    QString why;
    const QString converge = Actions::preview(*Actions::find("evolve.converge"), {{"tolerance", "1e-6"}, {"limit", "30"}}, &why);
    const QMap<QString, QString> commands{
        {"Run to convergence", converge},
        {"mesh target", Fluid::meshTargetCommand("fixed == 0", 1e-6, 30)},
        {"mesh loop", Fluid::meshLoopCommand("fixed == 0", 1e-6, 30, nullptr)},
        {"monitored relaxation", monitoredRelax(30, 1e-6, true)},
        {"Classify with a residual", classified},
        {"Perturb", classified + "\n" + perturbCommand(perturb)}};
    for (auto it = commands.begin(); it != commands.end(); ++it) {
        auto run = [&](const QString &redefine) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            QFile cmd(dir.filePath("commands.cmd"));
            if (cmd.open(QIODevice::WriteOnly)) cmd.write((definitions() + "r\n" + redefine + it.value() + "\nprintf \"AT %d %.17g\\n\", facet_count, total_energy\nprint \"DONE\"\n").toUtf8());
            cmd.close();
            p.setWorkingDirectory(dir.path());
            p.start(cli, {"-x", "-f", "commands.cmd", "cube.fe"});
            p.write("q\nq\n");
            p.closeWriteChannel();
            if (!p.waitForFinished(60000)) { p.kill(); p.waitForFinished(5000); }
            const QString log = QString::fromLocal8Bit(p.readAll());
            QStringList lines;
            for (const auto &line : log.split('\n'))
                if (line.contains(QRegularExpression("^\\s*(\\d+\\. |gui_|mt_|ml_|AT |T31|ERROR)"))) lines << line.trimmed();
            if (!log.contains("DONE")) lines << "the run did not end: " + log.right(300);
            return lines;
        };
        const auto standard = run({}), redefined = run("g :::= { printf \"T31 g\\n\" }\nr :::= { 'r'; 'r' }\n");
        u.check(standard.size() > 2 && standard.last().startsWith("AT 96 "), it.key() + ": runs on the standard letters");
        u.check(standard == redefined, it.key() + ": the same steps and result with g and r redefined");
        if (standard != redefined || standard.size() < 3)
            QTextStream(stdout) << "  standard  " << standard.mid(standard.size() - 3).join(" | ").left(400) << "\n  redefined " << redefined.mid(qMax(0, redefined.size() - 3)).join(" | ").left(400) << '\n';
    }
}

// Boundary parameter assignment stops at the declared count, on both paths
// and with an operator, and off a boundary at the space the model has (FIX-251).
UNIT_SUITE(boundaryParameterBounds) {
    const QString cli = restoreCli();
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN boundaryParameterBounds: no bin/evolver above this program and EVOLVER_CAD_GATE_CLI is not set\n";
        return;
    }
    QTemporaryDir dir;
    QFile fe(dir.filePath("model.fe"));
    u.check(fe.open(QIODevice::WriteOnly) && fe.write("STRING\nspace_dimension 3\nboundary 1 parameters 1\nx1: cos(p1)\nx2: sin(p1)\nx3: 0\n"
        "boundary 2 parameters 2\nx1: p1\nx2: p2\nx3: 1 + p1*p2\nvertices\n1 0.3 boundary 1\n2 0.2 0.4 boundary 2\n3 0 0 3 fixed\nedges\n1 1 2\n2 2 3\n") > 0, "model written");
    fe.close();
    struct Case { const char *command; bool accepted; const char *vertex; int parameter; double value; };
    const Case cases[] = {
        {"set vertex p1 0.5 where id==1", true, "1", 1, 0.5}, {"vertex[1].p1 := 0.6", true, "1", 1, 0.6}, {"vertex[1].p1 += 0.1", true, "1", 1, 0.7},
        {"set vertex p2 0.7 where id==1", false, "1", 2, 0}, {"vertex[1].p2 := 0.7", false, "1", 2, 0}, {"vertex[1].p2 += 0.7", false, "1", 2, 0},
        {"set vertex p2 0.5 where id==2", true, "2", 2, 0.5}, {"vertex[2].p2 := 0.6", true, "2", 2, 0.6}, {"vertex[2].p2 += 0.1", true, "2", 2, 0.7},
        {"set vertex p3 9 where id==2", false, "2", 2, 0.7}, {"vertex[2].p3 := 9", false, "2", 2, 0.7}, {"vertex[2].p3 += 9", false, "2", 2, 0.7},
        {"set vertex p2 5 where id==3", true, "3", 2, 5}, {"vertex[3].p2 := 6", true, "3", 2, 6}, {"vertex[3].p2 += 1", true, "3", 2, 7},
        {"set vertex p3 9 where id==3", false, "3", 2, 7}, {"vertex[3].p3 := 9", false, "3", 2, 7}, {"vertex[3].p3 += 9", false, "3", 2, 7},
    };
    QString text;
    for (const auto &c : cases) text += QString("print \"CASE\"\n%1\nprintf \"VALUE %.17g\\n\", vertex[%2].p%3\n").arg(c.command, c.vertex).arg(c.parameter);
    QProcess p;
    p.setWorkingDirectory(dir.path());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(cli, {"model.fe"});
    p.write(text.toUtf8() + "q\nq\n");
    p.closeWriteChannel();
    const bool finished = p.waitForFinished(60000);
    if (!finished) { p.kill(); p.waitForFinished(5000); }
    const auto parts = QString::fromLocal8Bit(p.readAll()).split("CASE");
    const int count = int(std::size(cases));
    u.check(finished && p.exitStatus() == QProcess::NormalExit && parts.size() == count + 1, "the engine answered every command");
    for (int i = 0; i < count && i + 1 < parts.size(); ++i) {
        const auto &c = cases[i];
        const int at = parts[i + 1].indexOf("VALUE ");
        const double value = at < 0 ? NAN : parts[i + 1].mid(at + 6).section('\n', 0, 0).trimmed().toDouble();
        const bool refused = parts[i + 1].contains("ERROR");
        u.check(refused == !c.accepted && std::fabs(value - c.value) < 1e-12, QString("%1 is %2").arg(c.command, c.accepted ? "accepted" : "refused and changes nothing"));
    }
}
