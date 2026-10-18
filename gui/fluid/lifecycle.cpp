// gui/fluid/lifecycle.cpp
#include "lifecycle.h"

namespace Fluid {
DesignStage stageOf(const LifecycleFacts &f)
{
    if (!f.hasContent)
        return DesignStage::Empty;
    if (f.running && f.appliedMatches)
        return DesignStage::Running;
    if (!f.saved)
        return DesignStage::NotSaved;
    if (f.appliedMatches)
        return f.reportCurrent ? DesignStage::Reported : DesignStage::Applied;
    return f.appliedEarlier ? DesignStage::ChangedSinceApply : DesignStage::NotApplied;
}

QString stageLabel(DesignStage s)
{
    switch (s) {
    case DesignStage::Empty: return "Empty";
    case DesignStage::NotSaved: return "Not saved";
    case DesignStage::NotApplied: return "Not applied";
    case DesignStage::ChangedSinceApply: return "Changed since Apply";
    case DesignStage::Applied: return "Applied";
    case DesignStage::Running: return "Running";
    case DesignStage::Reported: return "Reported";
    }
    return {};
}

NextStep nextStep(const LifecycleFacts &f)
{
    switch (stageOf(f)) {
    case DesignStage::Empty:
        return {"Start a design", {}, "Sketch, create a solid or start from a template."};
    case DesignStage::NotSaved:
        return {"Save", "design.save", "Apply needs a saved design file."};
    case DesignStage::NotApplied:
        return {"Apply", "design.study_apply", "The engine does not hold this design yet."};
    case DesignStage::ChangedSinceApply:
        return {"Apply", "design.study_apply", "The design changed after the last Apply."};
    case DesignStage::Applied:
        return {"Solve", "design.study_solve", "Applied. Solve, then Update report."};
    case DesignStage::Running:
        return {"Stop", "design.study_stop", "Running. Stop requests a safe cancellation."};
    case DesignStage::Reported:
        return {"Update report", "fluid.report", "The report is current for this applied design."};
    }
    return {};
}

QString reportPrerequisite(const LifecycleFacts &f)
{
    const auto stage = stageOf(f);
    if (stage == DesignStage::Running)
        return "Wait for the run to finish, or Stop it.";
    if (stage != DesignStage::Applied && stage != DesignStage::Reported)
        return "Apply this design to get results (STUDY \u203a Apply).";
    if (!f.engineReady)
        return "The engine is busy; wait until it is ready.";
    return {};
}

QString virtualWorkPrerequisite(const LifecycleFacts &f)
{
    const QString report = reportPrerequisite(f);
    if (!report.isEmpty())
        return report;
    if (!f.movableWalls)
        return "No wall has a variable offset. Turn it on in the wall's Properties.";
    return {};
}

QString stabilityPrerequisite(const LifecycleFacts &f)
{
    const QString report = reportPrerequisite(f);
    if (!report.isEmpty())
        return report;
    if (f.threaded)
        return "Restart the engine without -p: threaded constrained Hessian (D-170).";
    return {};
}

QString sweepPrerequisite(const LifecycleFacts &f)
{
    if (!f.sweepConfigured)
        return "Configure a sweep first (Sweep\u2026).";
    const auto stage = stageOf(f);
    if (stage != DesignStage::Applied && stage != DesignStage::Reported)
        return "Apply this design before Run sweep.";
    if (!f.engineReady)
        return "The engine is busy; wait until it is ready.";
    return {};
}
}
