#include "unit.h"
#include "agentlog.h"
UNIT_SUITE(agentLog)
{
    AgentLog log; u.check(log.status()=="disconnected","initial disconnected state");
    log.client="test"; u.check(log.status()=="connected","connected idle");
    log.activeCalls=2; u.check(log.status()=="working","concurrent activity");
    log.paused=true; u.check(log.status()=="paused","pause takes precedence");
    log.append("engine_command",{{"command",QString(150,'x')}},"done",123);
    u.check(log.rows[0].arguments.size()==80 && log.rows[0].milliseconds==123 && log.rows[0].outcome=="done","bounded argument summary and measured duration");
    u.check(log.rows[0].time.isValid() && log.rows[0].tool=="engine_command","time and tool retained");
    for(int i=0;i<501;++i) log.append(QString::number(i),{},i%2?"error":"done",0);
    u.check(log.rows.size()==500 && log.rows.first().tool=="1" && log.rows.last().outcome=="done","bounded log retains latest calls in order");
    log.client.clear(); u.check(log.status()=="disconnected","disconnect overrides pause");
}
