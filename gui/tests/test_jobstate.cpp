// gui/tests/test_jobstate.cpp
// Architecture E4: shared job identity and terminal-state rule.
#include "unit.h"
#include "jobstate.h"

UNIT_SUITE(jobState)
{
    using namespace Jobs;
    u.check(classify(false, false, false) == Terminal::Done, "a run with no error, cancellation or missing part is done");
    u.check(classify(false, false, true) == Terminal::Partial, "a missing or failed part is partial, never done");
    u.check(classify(true, false, false) == Terminal::Cancelled, "a cancelled run is cancelled, never done");
    u.check(classify(true, false, true) == Terminal::Partial, "a cancelled run with completed and failed parts is partial");
    u.check(classify(false, true, false) == Terminal::Failed && classify(false, true, true) == Terminal::Failed,
            "an error is failed");
    u.check(classify(true, true, false) == Terminal::Cancelled, "an error after Stop is cancelled");
    u.check(terminalWord(Terminal::Done) == "done" && terminalWord(Terminal::Partial) == "partial" &&
            terminalWord(Terminal::Failed) == "failed" && terminalWord(Terminal::Cancelled) == "cancelled" &&
            terminalWord(Terminal::None).isEmpty(), "terminal words match the MCP job states");

    Ticket t;
    u.check(!t.current(0) || t.token == 0, "a new ticket has no start");
    const auto first = t.begin();
    u.check(t.current(first), "a start is current");
    u.check(t.settle(first, Terminal::Done) && !t.settle(first, Terminal::Failed) && t.terminal == Terminal::Done,
            "a start settles exactly once");
    const auto second = t.begin();
    u.check(!t.current(first) && !t.settle(first, Terminal::Failed) && t.current(second),
            "a late result of an earlier start is dropped after a new start");
    u.check(t.cancel() && !t.current(second) && !t.settle(second, Terminal::Done),
            "nothing settles after cancel; the cancelled start reports no completion");
    u.check(!t.cancel(), "cancelling with no live start reports nothing to cancel");
    const auto third = t.begin();
    u.check(third > second && t.current(third) && !t.settle(third, Terminal::None),
            "a start after cancel is current again; None is not a terminal state");
}
