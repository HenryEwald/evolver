#pragma once
#include <QHash>
#include <QPointer>
#include <QString>
class Engine;
class Shell;

// B2: which engine a delayed route gets when its timer fires. The scheduled
// engine is held by QPointer, so one destroyed and replaced by a new engine at
// the same address still counts as replaced. Templated so the unit suite can
// check it with plain QObjects, without an engine process.
enum class RouteEngine { Scheduled, Replaced, Missing };
template<class E>
RouteEngine resolveRouteEngine(E *current,const QPointer<E> &scheduled)
{
    if(!current) return RouteEngine::Missing;
    return scheduled && scheduled.data()==current ? RouteEngine::Scheduled : RouteEngine::Replaced;
}

class VerificationRoutes {
public:
    bool parse(const QString &option,const QString &directory);
    bool usesStartupPreference() const;
    void schedule(Shell &shell,Engine &engine) const;
    // The engine a route started now should use; null when the window has none.
    static Engine *currentEngine(Shell &shell,const QPointer<Engine> &scheduled);
private:
    QHash<QString,QString> directories;
};
