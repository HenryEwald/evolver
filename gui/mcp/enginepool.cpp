#include "enginepool.h"
#include <QPointer>
namespace Mcp {
EnginePool::EnginePool(QString path,QString work,Policy &p):policy(p)
{ launcher=[path,work,&p] { return new HeadlessWorkspace(path,work,p); }; }
EnginePool::EnginePool(Policy &p,std::function<HeadlessWorkspace*()> factory):policy(p),launcher(std::move(factory)) {}
EnginePool::~EnginePool() { const auto owned=active|closing; active.clear(); closing.clear(); for(auto *w:owned) delete w; }
HeadlessWorkspace *EnginePool::acquire(QString *why)
{
    why->clear();
    if(active.size()+closing.size()+processes>=policy.budget.engines) { *why="budget: engines"; return nullptr; }
    auto *w=launcher(); if(!w) { *why="Engine launch failed"; return nullptr; }
    if(!w->error().isEmpty()) { *why=w->error(); delete w; return nullptr; }
    w->setParent(this); active.insert(w); return w;
}
bool EnginePool::reserveProcess(QString *why)
{
    if(active.size()+closing.size()+processes>=policy.budget.engines) { *why="over_budget"; return false; }
    ++processes; return true;
}
void EnginePool::release(HeadlessWorkspace *w)
{
    if(!active.remove(w)) return;
    closing.insert(w); QPointer<EnginePool> self(this);
    w->shutdown([self,w] { if(self) self->closing.remove(w); w->deleteLater(); });
}
}
