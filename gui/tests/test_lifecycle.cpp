// gui/tests/test_lifecycle.cpp
#include "unit.h"
#include "fluid/lifecycle.h"

UNIT_SUITE(designLifecycle)
{
    using namespace Fluid;
    LifecycleFacts f;
    u.check(stageOf(f) == DesignStage::Empty && nextStep(f).actionId.isEmpty(), "empty design has no action");
    f.hasContent = true;
    u.check(stageOf(f) == DesignStage::NotSaved && nextStep(f).actionId == "design.save", "unsaved design asks for Save");
    f.saved = true;
    u.check(stageOf(f) == DesignStage::NotApplied && nextStep(f).label == "Apply", "saved design asks for Apply");
    f.appliedEarlier = true;
    u.check(stageOf(f) == DesignStage::ChangedSinceApply, "older applied version is Changed since Apply");
    f.appliedMatches = true;
    f.engineReady = true;
    u.check(stageOf(f) == DesignStage::Applied && nextStep(f).actionId == "design.study_solve", "applied design asks for Solve");
    u.check(reportPrerequisite(f).isEmpty(), "Update report usable once applied and ready");
    u.check(virtualWorkPrerequisite(f).contains("variable offset"), "virtual work explains missing movable wall");
    f.movableWalls = true;
    u.check(virtualWorkPrerequisite(f).isEmpty(), "virtual work usable with a movable wall");
    u.check(stabilityPrerequisite(f).isEmpty(), "stability usable once the report is, under -p too (D-170 lifted, D-243)");
    f.running = true;
    u.check(stageOf(f) == DesignStage::Running && nextStep(f).actionId == "design.study_stop", "running offers Stop");
    u.check(reportPrerequisite(f).startsWith("Wait"), "report waits for the run");
    f.running = false;
    f.reportCurrent = true;
    u.check(stageOf(f) == DesignStage::Reported && stageLabel(stageOf(f)) == "Reported", "reported stage");
    u.check(sweepPrerequisite(f).startsWith("Configure"), "sweep asks for configuration first");
    f.sweepConfigured = true;
    u.check(sweepPrerequisite(f).isEmpty(), "configured sweep on an applied design can run");
    LifecycleFacts other;
    other.hasContent = other.saved = true;
    u.check(reportPrerequisite(other).startsWith("Apply this design"), "unapplied design names Apply");
    for (int s = 0; s <= int(DesignStage::Reported); ++s)
        u.check(!stageLabel(DesignStage(s)).isEmpty(), QString("label for stage %1").arg(s));
}
