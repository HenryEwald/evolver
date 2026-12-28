#include "enginepool.h"
#include <QPointer>
#include <QCryptographicHash>
#include <QFile>
namespace Mcp {
EnginePool::EnginePool(QString path,QString work,Policy &p):policy(p),executablePath(path)
{ launcher=[this,path,work,&p] { return new HeadlessWorkspace(path,work,p,nullptr,launchThreads); }; }
EnginePool::EnginePool(Policy &p,std::function<HeadlessWorkspace*()> factory):policy(p),launcher(std::move(factory)) {}
EnginePool::~EnginePool() { const auto owned=active|closing; active.clear(); closing.clear(); for(auto *w:owned) delete w; }
static QString executableHash(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(path.isEmpty() || !file.open(QIODevice::ReadOnly) || !hash.addData(&file)
       || file.error()!=QFile::NoError || !file.atEnd() || file.pos()==0) return {};
    return QString::fromLatin1(hash.result().toHex());
}
bool EnginePool::matchesBuild(const QString &build) const
{
    return !build.isEmpty() && executableHash(executablePath)==build;
}
QString EnginePool::build() const { return executableHash(executablePath); }
HeadlessWorkspace *EnginePool::acquire(QString *why,QString *pinnedBuild,bool interactive,int threads)
{
    why->clear();
    launchThreads=threads>0?threads:!interactive?1:policy.engineThreads>0?policy.engineThreads:kDefaultEngineThreads;
    if(active.size()+closing.size()+processes>=policy.budget.engines) { *why="budget: engines"; return nullptr; }
    QString build;
    if(pinnedBuild) {
        build=executableHash(executablePath);
        if(build.isEmpty()) {
            *why="Cannot verify engine executable"; return nullptr;
        }
        if(!pinnedBuild->isEmpty() && build!=*pinnedBuild) {
            *why="Engine executable changed before launch"; return nullptr;
        }
    }
    auto *w=launcher(); if(!w) { *why="Engine launch failed"; return nullptr; }
    if(!w->error().isEmpty()) { *why=w->error(); delete w; return nullptr; }
    if(pinnedBuild) {
        if(w->engineBuild()!=build) { *why="Engine executable changed during launch"; delete w; return nullptr; }
        *pinnedBuild=build;
    }
    w->setParent(this); active.insert(w); return w;
}
bool EnginePool::reserveProcess(QString *why)
{
    if(active.size()+closing.size()+processes>=policy.budget.engines) { *why="over_budget"; return false; }
    ++processes; return true;
}
void EnginePool::release(HeadlessWorkspace *w,std::function<void()> done)
{
    if(!active.remove(w)) { if(done) done(); return; }
    closing.insert(w); QPointer<EnginePool> self(this);
    w->shutdown([self,w,done] { if(self) self->closing.remove(w); w->deleteLater(); if(self && done) done(); });
}
}
