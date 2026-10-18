// gui/fluid/lifecycle.h
#pragma once
#include <QString>

namespace Fluid {
// D-211 / VA-04, VA-15, VA-16: where the open design stands relative to the
// applied model. Facts are gathered by Shell from existing state only.
enum class DesignStage { Empty, NotSaved, NotApplied, ChangedSinceApply, Applied, Running, Reported };
struct LifecycleFacts {
    bool hasContent = false;      // features, sketches or datafile text
    bool saved = false;           // the design has a file path
    bool appliedMatches = false;  // engine holds exactly this design (hash and generation)
    bool appliedEarlier = false;  // engine holds an older version of this same file
    bool running = false;         // a solve or another engine command is running
    bool reportCurrent = false;   // the current report belongs to this applied design
    bool engineReady = false;
    bool sweepConfigured = false;
    bool movableWalls = false;    // some wall has a variable offset
    bool threaded = false;        // engine started with -p (D-170)
};
struct NextStep {
    QString label;      // button text, e.g. "Apply"
    QString actionId;   // registry id, e.g. "design.study_apply"; empty = none
    QString reason;     // one sentence shown under the disabled controls
};
DesignStage stageOf(const LifecycleFacts &);
QString stageLabel(DesignStage);
NextStep nextStep(const LifecycleFacts &);
QString reportPrerequisite(const LifecycleFacts &);       // empty when Update report is usable
QString virtualWorkPrerequisite(const LifecycleFacts &);
QString stabilityPrerequisite(const LifecycleFacts &);
QString sweepPrerequisite(const LifecycleFacts &);
}
