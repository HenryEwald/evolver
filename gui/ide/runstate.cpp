// Editor workspace (D-238): see runstate.h. The rows of plan 5.8:
//   no session engine   Apply starts one and loads; runs and breakpoints off
//   text in sync        Apply reloads; everything on
//   outside read        Run selection off in a .fe: its lines are no commands
//   text differs, saved Apply loads; Run procedure is "Apply, then run";
//                       Run selection runs with a "text differs" note
//   text dirty          Apply saves first; Run procedure "Save, apply, then
//                       run"
//   engine busy         Apply waits (an Explore Open is refused while busy,
//                       so the Editor says so instead of queueing); runs off,
//                       Stop on; breakpoints may be toggled (Task 28)
#include "ide/runstate.h"

namespace Ide {

RunAvailability runAvailability(RunAction action,const RunState &s,const QString &procedure)
{
    RunAvailability a;
    auto off=[&](const QString &why) { a.enabled=false; a.reason=why; return a; };
    auto on=[&](const QString &label) { a.enabled=true; a.label=label; return a; };
    const QString name=procedure.isEmpty()?QStringLiteral("procedure"):procedure;
    switch(action) {
    case RunAction::Apply:
        if(s.script) return off("a command file is read with Run script, not loaded as a model");
        if(s.untitled) return off("save the document to a file first");
        if(s.busy) return off("the engine is busy; wait for it or press Stop");
        a.needsSave=s.dirty;
        if(!s.engine) return on(s.dirty?"Save, start the engine and load":"Start the engine and load");
        return on(s.dirty?"Save, then load":s.inSync?"Reload":"Apply");
    case RunAction::RunScript:
        if(!s.script) return off("only a .cmd document is run as a script");
        if(s.untitled) return off("save the script to a file first");
        if(!s.engine) return off("no simulation");
        if(s.busy) return off("the engine is busy; wait for it or press Stop");
        a.needsSave=s.dirty;
        return on(s.dirty?"Save, then run script":"Run script");
    case RunAction::RunProcedure:
        if(!s.engine) return off("no simulation");
        if(s.busy) return off("the engine is busy; wait for it or press Stop");
        if(s.inSync) return on("Run "+name+" in session");
        if(s.untitled) return off("save the document to a file first");
        a.needsApply=true; a.needsSave=s.dirty;
        if(s.script) return on(s.dirty?"Save, run script, then run "+name:"Run script, then run "+name);
        return on(s.dirty?"Save, apply, then run "+name:"Apply file, then run "+name);
    case RunAction::RunSelection:
        if(!s.engine) return off("no simulation");
        if(s.busy) return off("the engine is busy; wait for it or press Stop");
        // FIX-177: the engine answers a datafile line with a syntax error.
        if(!s.script && !s.inRead) return off("a datafile line is not a command; put the caret or selection in the read section");
        return on(s.inSync?QStringLiteral("Run selection"):QStringLiteral("Run selection (text differs)"));
    case RunAction::Breakpoint:
        if(!s.engine) return off("no simulation");
        if(s.dirty) return off("save and Apply first");
        if(!s.inSync) return off("Apply first: the session holds other text");
        return on(s.busy?QStringLiteral("Toggle breakpoint (sent when ready)"):QStringLiteral("Toggle breakpoint"));
    }
    return a;
}

}
