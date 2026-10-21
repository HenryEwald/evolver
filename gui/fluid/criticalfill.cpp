#include "criticalfill.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
bool valid(const CriticalFillPlan &p)
{ return std::isfinite(p.lo) && std::isfinite(p.hi) && std::isfinite(p.tolerance) && p.lo>=0 && p.hi<=1 && p.lo<p.hi && p.tolerance>0 && p.perRound>0; }
QVector<double> roundFills(const CriticalFillPlan &p)
{
    QVector<double> fills;
    for(int i=0;i<p.perRound;++i) { const double f=p.lo+(p.hi-p.lo)*((double(i)+1)/(double(p.perRound)+1)); if(f>p.lo && f<p.hi) fills.append(f); }
    return fills;
}
}
QVector<double> nextFills(const CriticalFillPlan &p)
{
    if(p.state!="running" || !valid(p) || p.hi-p.lo<=p.tolerance) return {};
    auto result=roundFills(p);
    result.erase(std::remove_if(result.begin(),result.end(),[&](double f) { return std::any_of(p.probes.begin(),p.probes.end(),[f](const FillProbe &q) { return q.fill==f; }); }),result.end());
    return result;
}
void recordProbe(CriticalFillPlan &p,const FillProbe &q)
{
    if(p.state!="running") return;
    if(!valid(p) || !std::isfinite(q.fill) || q.fill<0 || q.fill>1 || q.event<FillProbe::Unknown || q.event>FillProbe::Failed) { p.state="failed"; return; }
    auto existing=std::find_if(p.probes.begin(),p.probes.end(),[&](const FillProbe &r) { return r.fill==q.fill; });
    if(existing==p.probes.end()) p.probes.append(q);
    else if(existing->event==FillProbe::Unknown) *existing=q;
    else if(existing->event!=q.event || existing->runId!=q.runId) { p.state="failed"; return; }
    if(q.event==FillProbe::Failed) { p.state="failed"; return; }
    const auto round=roundFills(p);
    if(round.size()!=p.perRound) { p.state="failed"; return; }
    for(double f:round) if(std::none_of(p.probes.begin(),p.probes.end(),[f](const FillProbe &r) { return r.fill==f && (r.event==FillProbe::Yes || r.event==FillProbe::No); })) return;
    auto sorted=p.probes; std::sort(sorted.begin(),sorted.end(),[](const FillProbe &a,const FillProbe &b) { return a.fill<b.fill; });
    bool no=false;
    for(const auto &r:sorted) {
        if(r.event==FillProbe::No) no=true;
        else if(r.event==FillProbe::Yes && no) { p.state="non_monotone"; return; }
    }
    for(const auto &r:sorted) {
        if(r.event==FillProbe::Yes) p.lo=std::max(p.lo,r.fill);
        if(r.event==FillProbe::No) p.hi=std::min(p.hi,r.fill);
    }
    if(p.hi-p.lo<=p.tolerance) p.state="done";
}
}
