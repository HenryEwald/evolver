#include "unit.h"
#include "fluid/criticalfill.h"
#include <limits>
UNIT_SUITE(criticalFill)
{
    using namespace Fluid; CriticalFillPlan p; int rounds=0;
    while(p.state=="running" && rounds<10) {
        const auto fills=nextFills(p); u.check(fills.size()==4,"four interior probes per round");
        for(int i=fills.size()-1;i>=0;--i) recordProbe(p,{fills[i],fills[i]<0.6925?FillProbe::Yes:FillProbe::No,QString::number(p.probes.size())});
        ++rounds;
    }
    u.check(p.state=="done" && p.lo<=0.6925 && p.hi>=0.6925 && p.hi-p.lo<=p.tolerance && rounds==4,"step at0.6925 bracket converges in four rounds");
    u.check(p.probes.size()==16 && nextFills(p).isEmpty(),"all run evidence retained after completion");
    CriticalFillPlan mixed; const auto fills=nextFills(mixed);
    recordProbe(mixed,{fills[0],FillProbe::No,"a"});
    u.check(mixed.lo==0 && mixed.hi==1 && nextFills(mixed).size()==3,"partial round preserves bracket and skips recorded fill");
    for(int i=1;i<fills.size();++i) recordProbe(mixed,{fills[i],i==1?FillProbe::Yes:FillProbe::No,QString::number(i)});
    u.check(mixed.state=="non_monotone" && mixed.probes.size()==4,"No then Yes refuses nonmonotone event without discarding probes");
    CriticalFillPlan failed; recordProbe(failed,{0.2,FillProbe::Failed,"failed-run"});
    u.check(failed.state=="failed" && failed.probes.first().runId=="failed-run","failed probe stops planner with evidence");
    CriticalFillPlan pending; recordProbe(pending,{0.2,FillProbe::Unknown,{}}); recordProbe(pending,{0.2,FillProbe::Yes,"resolved"});
    u.check(pending.probes.size()==1 && pending.probes.first().runId=="resolved","unknown placeholder replaced by actual probe");
    recordProbe(pending,{0.2,FillProbe::No,"contradiction"}); u.check(pending.state=="failed","contradictory duplicate refused");
    CriticalFillPlan many; many.perRound=201; u.check(nextFills(many).size()==201,"point budget belongs to caller rather than pure planner");
    for(int mode=0;mode<4;++mode) {
        CriticalFillPlan bad; if(mode==0) bad.lo=bad.hi; if(mode==1) bad.tolerance=0; if(mode==2) bad.perRound=0; if(mode==3) bad.hi=std::numeric_limits<double>::quiet_NaN();
        u.check(nextFills(bad).isEmpty(),"invalid bounds cannot produce probes"); recordProbe(bad,{0.5,FillProbe::Yes,{}}); u.check(bad.state=="failed","invalid plan reports failure");
    }
}
