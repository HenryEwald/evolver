#pragma once
#include <QHash>
#include <QString>
class Engine;
class Shell;

class VerificationRoutes {
public:
    bool parse(const QString &option,const QString &directory);
    bool usesStartupPreference() const;
    void schedule(Shell &shell,Engine &engine) const;
private:
    QHash<QString,QString> directories;
};
