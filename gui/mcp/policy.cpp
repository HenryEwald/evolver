#include "policy.h"
#include "../finalpath.h"
#include <QDir>
#include <QFileInfo>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include <cstdio>
#include <algorithm>
#include <cmath>
namespace Mcp {
// Two thirds of the cores, at most 13. On a 20-core PC a sweep gains little
// beyond 12 cases at once, and each case then costs more engine time.
int defaultEngines(int cores) { return std::clamp(std::max(cores*2/3,std::min(cores-1,4)),1,13); }
Budget defaultBudget() { Budget b; b.engines=defaultEngines(QThread::idealThreadCount()); return b; }
bool applyBudgetOption(Budget &budget,const QString &name,const QString &value,QString *error)
{
    if(error) error->clear();
    bool ok=false;
    if(name=="engines" || name=="sweep-points") {
        const int n=value.toInt(&ok),limit=name=="engines"?64:100000;
        if(ok && n>=1 && n<=limit) { if(name=="engines") budget.engines=n; else budget.sweepPoints=n; return true; }
    } else if(name=="job-hours" || name=="disk-gb") {
        const double n=value.toDouble(&ok),limit=name=="job-hours"?10000:1000;
        if(ok && std::isfinite(n) && n>0 && n<=limit) { if(name=="job-hours") budget.jobHours=n; else budget.diskGb=n; return true; }
    }
    if(error) *error="Invalid --"+name;
    return false;
}
static QString canonical(const QString &path)
{
    if(path.isEmpty() || path.contains(QChar::Null)) return {};
    QString absolute=QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QFileInfo existing(absolute); QStringList tail;
    while(!existing.exists()) {
        if(existing.isSymLink() || existing.isJunction()) return {}; // unresolved link is never a new file
        const QString parent=existing.absolutePath();
        if(parent==existing.absoluteFilePath()) return {};
        tail.prepend(existing.fileName()); existing.setFile(parent);
    }
    const QString base=finalPath(existing.absoluteFilePath());
    if(base.isEmpty() || (!tail.isEmpty() && !existing.isDir())) return {};
    return QDir::cleanPath(base+(tail.isEmpty()?QString():"/"+tail.join('/')));
}
void Policy::addRoot(const QString &directory,bool writable)
{
    const QString root=canonical(directory);
    if(!root.isEmpty()) roots.append({root,writable});
}
QString Policy::resolve(const QString &path,const QString &base) const
{ return QDir::cleanPath(QDir(base).absoluteFilePath(path)); }
bool Policy::allowed(const QString &path,bool write,QString *why) const
{
    why->clear(); const QString target=canonical(path);
    if(target.isEmpty()) { *why="Cannot resolve path"; return false; }
#ifdef Q_OS_WIN
    constexpr auto sensitivity=Qt::CaseInsensitive;
#else
    constexpr auto sensitivity=Qt::CaseSensitive;
#endif
    for(const auto &root:roots) {
        QString prefix=root.canonical;
        if(!prefix.endsWith('/')) prefix+='/';
        if((target.compare(root.canonical,sensitivity)==0 || target.startsWith(prefix,sensitivity)) && (!write || root.writable)) return true;
    }
    *why=write?"Path is outside writable roots":"Path is outside allowed roots"; return false;
}
bool Policy::canRead(const QString &path,QString *why) const { return allowed(path,false,why); }
bool Policy::canWrite(const QString &path,QString *why) const { return allowed(path,true,why); }
bool Policy::requiresConfirmation(const QString &kind) const { return kind=="overwrite" || kind=="over_budget" || kind=="attach"; }
namespace {
QMutex scanLock; StorageScanStats scanStats;
}
qint64 projectUsage(const QString &root)
{
    QElapsedTimer clock; clock.start(); qint64 used=0,files=0;
    QDirIterator entries(root,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(entries.hasNext()) { entries.next(); used+=entries.fileInfo().size(); ++files; }
    const double ms=clock.nsecsElapsed()/1e6;
    { QMutexLocker lock(&scanLock); ++scanStats.scans; scanStats.files+=files; scanStats.bytes+=used; scanStats.ms+=ms; scanStats.lastRoot=root; }
    if(qEnvironmentVariableIsSet("EVOLVER_MCP_STORAGE_TRACE"))
        std::fprintf(stderr,"storage-scan root=%s files=%lld bytes=%lld ms=%.2f\n",qPrintable(QDir::toNativeSeparators(root)),qlonglong(files),qlonglong(used),ms);
    return used;
}
StorageScanStats storageScanStats() { QMutexLocker lock(&scanLock); return scanStats; }
void resetStorageScanStats() { QMutexLocker lock(&scanLock); scanStats={}; }
}
