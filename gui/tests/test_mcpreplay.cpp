#include "unit.h"
#include "mcp/tools_replay.h"
#include "mcp/enginepool.h"
UNIT_SUITE(mcpReplay)
{
    using Mcp::replayVerdict;
    u.check(replayVerdict("Enter command: EVOLVER_REPLAY_ENERGY 1.2345678901234567\r\n","1.2345678901234567")=="pass","engine decimals compare at full precision");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1.0000000000005\n","1")=="pass","fixed relative tolerance accepts close energy");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1.000000000002\n","1").startsWith("fail "),"relative mismatch fails");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1\nEVOLVER_REPLAY_ENERGY 2\n","2")=="pass","warm replay compares final marker");
    for(const auto &s:{"no marker","EVOLVER_REPLAY_ENERGY nan\n","printf \"EVOLVER_REPLAY_ENERGY %g\\n\",x\n"}) u.check(replayVerdict(s,"1").startsWith("error "),"missing or nonnumeric marker refused");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 0\n","0")=="pass","zero energy comparison");
    Mcp::Policy policy; policy.budget.engines=1; Mcp::EnginePool pool(policy,[] { return new Mcp::HeadlessWorkspace; }); QString why;
    u.check(pool.reserveProcess(&why) && !pool.acquire(&why),"CLI reservation counts against shared engine budget");
    pool.releaseProcess(); auto *worker=pool.acquire(&why);
    u.check(worker && !pool.reserveProcess(&why),"engine worker excludes CLI beyond budget"); pool.release(worker);
}
