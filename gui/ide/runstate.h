#pragma once
// Editor workspace (D-238, plan 5.8): which of Apply, Run procedure, Run
// selection, Run script and Breakpoint a document offers, and why not. Pure:
// the workspace fills RunState from the document and Shell's engine, and the
// ribbon, the ▶ menu and the keys all ask runAvailability.
#include <QString>

namespace Ide {

enum class RunAction { Apply, RunProcedure, RunSelection, RunScript, Breakpoint };

struct RunState {
    bool engine=false;          // a session engine is running (not exited or failed)
    bool busy=false;            // a command is running or the engine is at a prompt
    bool script=false;          // a .cmd document (Run script, never Apply)
    bool untitled=false;        // never saved: Apply and Run script need a file
    bool dirty=false;           // the text differs from the saved file
    bool inSync=false;          // IDE-6: the saved bytes are what the session loaded or read
    bool inRead=false;          // the caret or selection is in a .fe read section
};

// `enabled` false: `reason` says why. `label` is the menu text, which names
// the steps an action takes first ("Save, apply, then run").
struct RunAvailability { bool enabled=false; QString label, reason; bool needsApply=false, needsSave=false; };

RunAvailability runAvailability(RunAction, const RunState &, const QString &procedure={});

}
