#pragma once
// What a disposable engine made of a datafile, as the exercise checks take it.
#include "authoring/validation.h"
#include "tutorial/exercise.h"

namespace Tutorial {

inline EngineRun engineRun(const Authoring::ValidationResult &result)
{
    EngineRun run;
    run.accepted = result.accepted;
    run.failure = result.failure;
    run.state = result.state;
    static const QStringList infrastructure = {"executable does not exist", "timed out", "working directory",
                                               "Could not create", "Could not write"};
    for (const auto &k : infrastructure) run.infrastructure |= !result.accepted && result.failure.contains(k);
    for (const auto &d : result.engineDiagnostics)
        if (d.severity == "error" && !d.message.trimmed().isEmpty()) {
            run.firstError = (d.line > 0 ? QString("line %1: ").arg(d.line) : QString()) + d.message.trimmed();
            break;
        }
    return run;
}

} // namespace Tutorial
