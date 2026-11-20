#include "unit.h"
#include "mcp/enginepool.h"
#include <QPointer>
UNIT_SUITE(mcpPool)
{
    Mcp::Policy policy; policy.budget.engines=1;
    int launched=0; Mcp::EnginePool pool(policy,[&] { ++launched; return new Mcp::HeadlessWorkspace; });
    QString why; auto *first=pool.acquire(&why);
    u.check(first && why.isEmpty() && pool.inUse()==1 && launched==1,"fake launcher acquired once");
    u.check(!pool.acquire(&why) && why=="budget: engines" && launched==1,"budget refuses before launch");
    pool.release(first); u.check(pool.inUse()==0,"release accounting");
    auto *second=pool.acquire(&why); u.check(second && launched==2,"reacquire after release");
    pool.release(second); pool.release(second); u.check(pool.inUse()==0,"duplicate release ignored");
    QPointer<Mcp::HeadlessWorkspace> released;
    {
        Mcp::EnginePool owner(policy,[] { return new Mcp::HeadlessWorkspace; });
        released=owner.acquire(&why); owner.release(released);
    }
    u.check(released.isNull(),"pool destruction owns released objects awaiting deferred deletion");
}
