#pragma once
#include <QString>
#include <QVector>
namespace Mcp {
struct Budget { int engines=4; double jobHours=6; double diskGb=2; int sweepPoints=200; };
Budget defaultBudget();
int defaultEngines(int cores);
bool applyBudgetOption(Budget &,const QString &name,const QString &value,QString *error);
class Policy {
public:
    void addRoot(const QString &directory,bool writable);
    bool canRead(const QString &path,QString *why) const;
    bool canWrite(const QString &path,QString *why) const;
    QString resolve(const QString &path,const QString &base) const;
    bool requiresConfirmation(const QString &kind) const;
    Budget budget=defaultBudget(); bool sandbox=true;
    int engineThreads=0;   // --engine-threads for interactive sessions; 0: kDefaultEngineThreads
    bool dataOnly=false;   // a loaded file gives its surface only; its read section never runs (--data-only)
private:
    struct Root { QString canonical; bool writable; };
    QVector<Root> roots;
    bool allowed(const QString &path,bool write,QString *why) const;
};
// T5: one enumeration of the bytes the disk budget counts under root. Every
// call is counted so callers and tests can prove one scan per write group.
struct StorageScanStats { int scans=0; qint64 files=0,bytes=0; double ms=0; QString lastRoot; };
qint64 projectUsage(const QString &root);
StorageScanStats storageScanStats();
void resetStorageScanStats();
}
