// Editor workspace Task 27: the plan 5.8 state table (D-238).
#include "unit.h"
#include "ide/runstate.h"

using namespace Ide;

UNIT_SUITE(runstate)
{
    RunState none;                                   // no session engine
    u.check(runAvailability(RunAction::Apply,none).enabled &&
            runAvailability(RunAction::Apply,none).label=="Start the engine and load","no engine: Apply starts one and loads");
    u.check(!runAvailability(RunAction::RunProcedure,none,"gogo").enabled &&
            runAvailability(RunAction::RunProcedure,none,"gogo").reason=="no simulation","no engine: Run procedure says no simulation");
    u.check(!runAvailability(RunAction::RunSelection,none).enabled,"no engine: Run selection is off");
    u.check(!runAvailability(RunAction::Breakpoint,none).enabled,"no engine: breakpoints are off");

    RunState sync; sync.engine=true; sync.inSync=true;
    u.check(runAvailability(RunAction::Apply,sync).label=="Reload","in sync: Apply reloads");
    const auto runSync=runAvailability(RunAction::RunProcedure,sync,"gogo");
    u.check(runSync.enabled && !runSync.needsApply && runSync.label=="Run gogo in session","in sync: Run gogo in session (card J)");
    // FIX-177: a datafile line is no command, also when the session holds the same text.
    const auto selSync=runAvailability(RunAction::RunSelection,sync);
    u.check(!selSync.enabled && selSync.reason.contains("datafile"),"in sync, outside read: Run selection off with a reason");
    RunState syncRead=sync; syncRead.inRead=true;
    u.check(runAvailability(RunAction::RunSelection,syncRead).enabled,"in sync, in read: Run selection on");
    RunState syncScript=sync; syncScript.script=true;
    u.check(runAvailability(RunAction::RunSelection,syncScript).enabled,"in sync .cmd: Run selection on");
    u.check(runAvailability(RunAction::Breakpoint,sync).enabled,"in sync: breakpoints on");

    RunState differs; differs.engine=true;            // saved, not what the session holds
    u.check(runAvailability(RunAction::Apply,differs).label=="Apply","differs: Apply loads the saved file");
    const auto runDiffers=runAvailability(RunAction::RunProcedure,differs,"gogo");
    u.check(runDiffers.enabled && runDiffers.needsApply && !runDiffers.needsSave && runDiffers.label=="Apply file, then run gogo",
            "differs: Apply file, then run gogo (card J)");
    u.check(!runAvailability(RunAction::RunSelection,differs).enabled,"differs, outside read: Run selection off");
    RunState differsRead=differs; differsRead.inRead=true;
    const auto selDiffers=runAvailability(RunAction::RunSelection,differsRead);
    u.check(selDiffers.enabled && selDiffers.label.contains("text differs"),"differs: Run selection notes text differs");
    u.check(!runAvailability(RunAction::Breakpoint,differs).enabled,"differs: breakpoints wait for Apply");

    RunState dirty=differs; dirty.dirty=true;
    const auto applyDirty=runAvailability(RunAction::Apply,dirty);
    u.check(applyDirty.enabled && applyDirty.needsSave && applyDirty.label=="Save, then load","dirty: Apply saves, then loads");
    const auto runDirty=runAvailability(RunAction::RunProcedure,dirty,"gogo");
    u.check(runDirty.needsSave && runDirty.needsApply && runDirty.label=="Save, apply, then run gogo","dirty: Save, apply, then run");
    u.check(!runAvailability(RunAction::RunSelection,dirty).enabled,"dirty .fe outside read: Run selection off");
    RunState dirtyRead=dirty; dirtyRead.inRead=true;
    u.check(runAvailability(RunAction::RunSelection,dirtyRead).enabled,"dirty .fe in read: Run selection on");
    RunState dirtyScript=dirty; dirtyScript.script=true;
    u.check(runAvailability(RunAction::RunSelection,dirtyScript).enabled,"dirty .cmd: Run selection on");
    u.check(!runAvailability(RunAction::Breakpoint,dirty).enabled,"dirty: breakpoints off");

    RunState busy=sync; busy.busy=true; busy.inRead=true;
    u.check(!runAvailability(RunAction::Apply,busy).enabled,"busy: Apply waits (Open is refused while busy)");
    u.check(!runAvailability(RunAction::RunProcedure,busy).enabled && !runAvailability(RunAction::RunSelection,busy).enabled,
            "busy: runs off");
    u.check(runAvailability(RunAction::Breakpoint,busy).enabled,"busy: toggling a breakpoint is allowed");

    RunState script; script.engine=true; script.script=true;
    u.check(!runAvailability(RunAction::Apply,script).enabled,"a .cmd is not applied");
    u.check(runAvailability(RunAction::RunScript,script).label=="Run script","a saved .cmd runs as a script");
    u.check(runAvailability(RunAction::RunProcedure,script,"probe").needsApply,
            "after an unsuccessful script read a procedure requires another read");
    script.inSync=true;
    u.check(!runAvailability(RunAction::RunProcedure,script,"probe").needsApply,
            "a synchronized script can call its procedure directly");
    RunState fe; fe.engine=true;
    u.check(!runAvailability(RunAction::RunScript,fe).enabled,"a .fe is not run as a script");
    RunState untitled; untitled.engine=true; untitled.untitled=true;
    u.check(!runAvailability(RunAction::Apply,untitled).enabled,"an untitled document needs Save as first");
}
