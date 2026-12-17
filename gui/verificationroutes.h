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
    // The engine a route started now should use; null when the window has none.
    static Engine *currentEngine(Shell &shell,Engine *scheduled);
private:
    QHash<QString,QString> directories;
};
