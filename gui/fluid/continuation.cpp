#include "continuation.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
QString terminalCause(const StepOutcome &o){
    if(!o.converged)return "solve_failed";
    if(o.negative>0)return "unstable";
    for(const auto &event:{"contact_fold","wall_touch","self_proximity","loop_proximity"})if(o.events.contains(event))return event;
    return {};
}
ContinuationBranch::ContinuationBranch(const ContinuationSettings &settings,int direction):s(settings),dir(direction<0?-1:1){}
void ContinuationBranch::start(const StepOutcome &seed){
    good=s.v0;step=s.step;mode=Advancing;accepted.append({s.v0,seed});goodDump=seed.dump;goodCls=seed.cls;restore.clear();
    checkRange();
}
std::optional<double> ContinuationBranch::next() const {
    if(done)return {};
    if(retrying)return fail;
    if(mode!=Advancing)return (good+fail)/2;
    return std::clamp(good+dir*step,s.vMin,s.vMax);
}
QString ContinuationBranch::restoreFrom() const {return restore;}
void ContinuationBranch::accept(double v,const StepOutcome &o){
    accepted.append({v,o});good=v;goodDump=o.dump;goodCls=o.cls;restore.clear();retried=false;
}
void ContinuationBranch::boundary(double vOk,double vFail,const QString &why,bool terminal,const QString &to){
    found.append({vOk,vFail,why,terminal,goodCls,to});
}
void ContinuationBranch::failTerminal(double v,const QString &why){
    mode=BisectTerminal;fail=v;cause=why;restore=goodDump;
}
void ContinuationBranch::closeBracket(){
    if(mode==Advancing||std::fabs(fail-good)>s.minStep)return;
    if(mode==BisectClass){
        boundary(good,fail,"class_change",false,failCls);
        accepted.append({fail,failOutcome});good=fail;goodDump=failDump;goodCls=failCls;restore=failDump;retried=false;mode=Advancing;
    }else if(cause=="solve_failed"&&!retried){
        retried=retrying=true;restore=goodDump;
    }else{
        boundary(good,fail,cause,true);done=true;
    }
}
void ContinuationBranch::checkRange(){
    if(done||mode!=Advancing)return;
    if(good==(dir>0?s.vMax:s.vMin)){boundary(good,good,"range_end",false);done=true;}
}
void ContinuationBranch::record(double v,const StepOutcome &o){
    if(done)return;
    const auto c=terminalCause(o);const bool changed=c.isEmpty()&&o.cls!=goodCls;
    if(retrying){
        retrying=false;
        if(c.isEmpty()){
            if(changed)boundary(good,v,"class_change",false,o.cls);
            accept(v,o);mode=Advancing;step=s.minStep;checkRange();
        }else{boundary(good,fail,c,true);done=true;}
        return;
    }
    if(mode==Advancing){
        if(!c.isEmpty())failTerminal(v,c);
        else if(changed&&s.locateClassChanges){mode=BisectClass;fail=v;failOutcome=o;failDump=o.dump;failCls=o.cls;restore=goodDump;}
        else{
            if(changed)boundary(good,v,"class_change",false,o.cls);
            accept(v,o);step=std::min(2*step,s.step);
        }
    }else if(mode==BisectTerminal){
        if(!c.isEmpty())failTerminal(v,c);
        else{if(changed)boundary(good,v,"class_change",false,o.cls);accept(v,o);}
    }else{
        if(!c.isEmpty())failTerminal(v,c);
        else if(!changed)accept(v,o);
        else{fail=v;failOutcome=o;failDump=o.dump;failCls=o.cls;restore=goodDump;}
    }
    closeBracket();checkRange();
}
}
