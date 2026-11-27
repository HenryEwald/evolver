#include "unit.h"
#include "criticalpoint.h"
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

UNIT_SUITE(criticalCommands) {
    using namespace Critical;
    ClassifyOptions o;
    QString c = classifyCommand(o);
    u.check(c.startsWith(definitions()) && c.count("define vertex attribute") >= 6, "classify defines its attributes first");
    u.check(c.contains("sizeof(__v_constraint_list) > 0"), "constraint loop guarded for models without constraints");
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
    u.check(restore.contains("unset gui_cp_v constraint gui_cp_q") && restore.contains("set gui_cp_v constraint gui_cp_q") && restore.contains("frontcolor := gui_cp_f.gui_cp_col[1]"),
            "restore releases and rejoins changed one-sided hits and puts colours back");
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
