#pragma once
#include <QString>
#include <QVector>
namespace Mcp {
struct Budget { int engines=4; double jobHours=6; double diskGb=2; int sweepPoints=200; };
Budget defaultBudget();
bool applyBudgetOption(Budget &,const QString &name,const QString &value,QString *error);
class Policy {
public:
    void addRoot(const QString &directory,bool writable);
    bool canRead(const QString &path,QString *why) const;
    bool canWrite(const QString &path,QString *why) const;
    QString resolve(const QString &path,const QString &base) const;
    bool requiresConfirmation(const QString &kind) const;
    Budget budget=defaultBudget(); bool sandbox=true;
private:
    struct Root { QString canonical; bool writable; };
    QVector<Root> roots;
    bool allowed(const QString &path,bool write,QString *why) const;
};
}
