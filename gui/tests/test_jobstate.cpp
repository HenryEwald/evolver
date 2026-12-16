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

    // U3 step 1: a run of parts (sweep points) and its persisted word.
    u.check(classifyParts(false, false, 0, 3) == Terminal::Done && persistedWord(Terminal::Done) == "ok",
            "all parts ran: done, persisted ok");
    u.check(classifyParts(true, false, 0, 0) == Terminal::Cancelled && persistedWord(Terminal::Cancelled) == "cancelled",
            "Stop before any part ran: cancelled in job and status.json");
    u.check(classifyParts(true, false, 0, 2) == Terminal::Partial && persistedWord(Terminal::Partial) == "partial",
            "Stop after parts ran: partial in job and status.json");
    u.check(classifyParts(true, false, 1, 1) == Terminal::Partial, "Stop after a failed part: partial");
    u.check(classifyParts(false, false, 1, 3) == Terminal::Partial, "a failed part: partial");
    u.check(classifyParts(false, true, 0, 2) == Terminal::Partial, "an error after parts ran: partial");
    u.check(classifyParts(false, true, 0, 0) == Terminal::Partial,
            "an error before any part (budget refusal) keeps the partial word");
    u.check(classifyParts(true, true, 0, 0) == Terminal::Cancelled, "an error while stopping with no part: cancelled");
    for (int c = 0; c < 2; ++c) for (int e = 0; e < 2; ++e) for (int f = 0; f < 2; ++f) for (int n = 0; n < 3; ++n) {
        const auto t = classifyParts(c, e, f, n + f);
        u.check(classify(c, false, t == Terminal::Partial) == t,
                "the job's own classify of the partial flag gives the same word as status.json");
    }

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
