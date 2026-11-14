#include "unit.h"
#include "fluid/continuation.h"
using namespace Fluid;
namespace {
struct Model {
    bool spuriousUsed=false;int calls=0;
    StepOutcome at(double v){
        ++calls;StepOutcome o;o.dump=QString("dump-%1").arg(calls);o.cls=v<2.2?"A":"B";o.energy=v;
        if(v>1.40&&v<1.45&&!spuriousUsed){spuriousUsed=true;return o;}
        o.converged=true;o.negative=v<0.5||v>3.7?1:0;return o;
    }
};
struct Run { QVector<ContinuationPoint> points;QVector<ContinuationBoundary> found;int calls=0;bool restoreOk=true; };
Run drive(const ContinuationSettings &s,int direction){
    Model model;ContinuationBranch branch(s,direction);auto seed=model.at(s.v0);seed.dump="seed";branch.start(seed);
    QString last="seed";int guard=0;Run run;
    while(!branch.finished()&&guard++<500){
        const auto v=branch.next();if(!v)break;
        const auto count=branch.points().size();const auto outcome=model.at(*v);branch.record(*v,outcome);
        const auto points=branch.points();if(branch.finished())break;
        if(points.size()==count)run.restoreOk&=branch.restoreFrom()==last;
        else{
            const bool classAccept=!branch.restoreFrom().isEmpty();
            last=points.last().outcome.dump;
            run.restoreOk&=classAccept?branch.restoreFrom()==last:branch.restoreFrom().isEmpty();
        }
    }
    run.points=branch.points();run.found=branch.boundaries();run.calls=model.calls-1;return run;
}
}
UNIT_SUITE(continuation){
    u.check(terminalCause({})=="solve_failed","unconverged is solve_failed");
    StepOutcome o;o.converged=true;u.check(terminalCause(o).isEmpty(),"clean outcome accepted");
    o.events={"mirror_touch"};u.check(terminalCause(o).isEmpty(),"mirror touch is not terminal for a drop");
    o.events={"loop_proximity","self_proximity","wall_touch"};u.check(terminalCause(o)=="wall_touch","event order");
    o.events={"loop_proximity","contact_fold"};u.check(terminalCause(o)=="contact_fold","a folded contact line is named before the geometric events");
    o.negative=2;u.check(terminalCause(o)=="unstable","instability before events");
    ContinuationSettings s;s.v0=1;s.vMin=0;s.vMax=10;s.step=0.25;s.minStep=0.01;
    auto up=drive(s,1);
    const ContinuationBoundary *cls=nullptr,*end=nullptr;bool near14=false;
    for(const auto &b:up.found){if(b.cause=="class_change")cls=&b;if(b.terminal)end=&b;near14|=b.vOk>1.3&&b.vOk<1.5;}
    u.check(cls&&cls->vOk<=2.2&&cls->vFail>=2.2&&cls->vFail-cls->vOk<=0.01&&cls->from=="A"&&cls->to=="B","class boundary brackets 2.2");
    u.check(end&&end->cause=="unstable"&&end->vOk<=3.7&&end->vFail>=3.7&&end->vFail-end->vOk<=0.01,"terminal unstable boundary at 3.7");
    u.check(!near14,"no boundary near the spurious failure");
    bool inside=true;for(const auto &p:up.points)inside&=p.v>=0.5&&p.v<=3.7;u.check(inside,"accepted points inside existence range");
    u.check(up.restoreOk,"restore rule on the up branch");u.check(up.calls<=40,QString("record calls %1").arg(up.calls));
    bool energies=true;for(const auto &p:up.points)energies&=p.outcome.converged&&p.outcome.energy==p.v;u.check(energies,"accepted points keep their outcomes");
    auto down=drive(s,-1);bool lower=false;for(const auto &b:down.found)lower|=b.terminal&&b.cause=="unstable"&&b.vFail<=0.5&&b.vOk>=0.5&&b.vOk-b.vFail<=0.01;
    u.check(lower,"terminal boundary at 0.5 going down");u.check(down.restoreOk,"restore rule on the down branch");
    auto hit=s;hit.step=0.21;auto spurious=drive(hit,1);bool retried=false;for(const auto &p:spurious.points)retried|=p.v>1.40&&p.v<1.45;
    bool spuriousBoundary=false;for(const auto &b:spurious.found)spuriousBoundary|=b.vOk>1.3&&b.vOk<1.5;
    u.check(retried&&!spuriousBoundary,"bisection crosses a spurious solve failure");u.check(spurious.restoreOk,"restore rule through the retry");
    auto bounded=s;bounded.vMax=3;auto range=drive(bounded,1);
    u.check(!range.found.isEmpty()&&range.found.last().cause=="range_end"&&!range.found.last().terminal&&range.found.last().vOk==3,"vMax ends with range_end");
    ContinuationSettings mute=s;mute.locateClassChanges=false;auto rough=drive(mute,1);bool wide=false;for(const auto &b:rough.found)wide|=b.cause=="class_change"&&b.vFail-b.vOk>0.01;
    u.check(wide,"class change recorded without locating when disabled");
    Model always;ContinuationSettings dead=s;ContinuationBranch failing(dead,1);StepOutcome seed;seed.converged=true;seed.cls="A";seed.dump="seed";failing.start(seed);int guard=0;
    while(!failing.finished()&&guard++<100){StepOutcome bad;failing.record(*failing.next(),bad);}
    u.check(failing.finished()&&failing.boundaries().size()==1&&failing.boundaries()[0].cause=="solve_failed"&&guard<20,"persistent solve failure ends after one retry");
}
