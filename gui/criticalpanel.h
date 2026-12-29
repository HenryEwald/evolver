#pragma once
// D-243: RESULTS > STABILITY (Classify point, Modes, Perturb, Track lambda_min)
// and STUDY > MONITOR (Convergence).
//
// The Stability dock's buttons build their commands with criticalpoint.h and
// send them through Shell::dispatch with origin "Stability", so History and an
// exported script hold every command; each command's printed lines go to a
// temporary file and are parsed when the command finishes. Nothing here
// computes a number: the engine prints them all.
//
// The Convergence monitor only reads output the engine already prints: the
// applied engine's text, the private seed-sweep children's text and the
// regime-map workers' transcripts. It never sends a command.
#include <QString>
#include <optional>
class Shell;

namespace Critical {

// Opens the dock for a stability.* id (Classify point also starts the check
// when the engine is ready); false for any other id.
bool runAction(Shell &, const QString &id);

// The panel's button or list `object` (stabilityShowMode, ...): builds and shows
// the dock on the tab that holds it, and sends nothing. False for any other name.
bool showControl(Shell &, const QString &object);
// What the dock shows, for a tutorial's stability.* values (tutorial/designvalue.h).
std::optional<QString> panelValue(Shell &, const QString &what);

// Shell engine hooks. Each is a no-op until the Stability dock exists,
// except the monitor's feed, which always keeps the applied engine's traces.
void engineFinished(Shell &, const QString &outcome);   // a command ended ("ok", "error", "engine replaced", ...)
void engineStateChanged(Shell &);                        // a published boundary
void engineIdle(Shell &);                                // the shell's own display command ended
void engineOutput(Shell &, const QString &text);         // the applied engine's printed text
void childOutput(Shell &, const QString &source, const QString &text);   // a private engine's printed text

// The monitor's traces for one source, for tests and the verify route.
int monitorTraceCount(Shell &, const QString &source);

}
