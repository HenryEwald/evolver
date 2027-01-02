#include "verificationroutes.h"
#include "about.h"
#include "github.h"
int verifyUpdates(Shell &,Engine &,const QString &);
#include "engine.h"
#include "shell.h"
#include "verify_learnwalk.h"
#include <QCoreApplication>
#include <QPointer>
#include <QTimer>

int verifyManualBrowser(Shell &,Engine &,const QString &);
int verifyQuickWheel(Shell &,Engine &,const QString &);
int verifyBootScreen(Shell &,Engine &,const QString &);
int verifyEntrance(Shell &,Engine &,const QString &);
int verifyPageMotion(Shell &,Engine &,const QString &);

namespace {
enum Scheduling { Parallel, Serial };
enum Fixture { Cube, NoModel };
enum Workspace { Verify, Preference };
struct Route {
    const char *name;
    int (*run)(Shell &,Engine &,const QString &);
    Scheduling scheduling;
    Fixture fixture;
    Workspace workspace;
};
constexpr Route routes[] = {
#include "verificationroutes.inc"
};
}

bool VerificationRoutes::parse(const QString &option,const QString &directory)
{
    for(const auto &route:routes) {
        if(option != QStringLiteral("--verify-")+route.name) continue;
        directories.insert(route.name,directory);
        return true;
    }
    return false;
}

bool VerificationRoutes::usesStartupPreference() const
{
    for(const auto &route:routes)
        if(route.workspace==Preference && !directories.value(route.name).isEmpty())
            return true;
    return false;
}

// B2: the handler runs on the engine the window holds when the timer fires,
// not a reference taken at scheduling. A route whose setup replaced the
// engine still gets the live one; a window with no engine fails the route
// instead of dereferencing a destroyed object.
Engine *VerificationRoutes::currentEngine(Shell &shell,const QPointer<Engine> &scheduled)
{
    Engine *current=shell.engine;
    if(resolveRouteEngine(current,scheduled)==RouteEngine::Replaced)
        qWarning("verification route: engine replaced before the route started; using the current engine");
    return current;
}

void VerificationRoutes::schedule(Shell &shell,Engine &engine) const
{
    for(const auto &route:routes) {
        const auto directory=directories.value(route.name);
        if(directory.isEmpty()) continue;
        QTimer::singleShot(1000,&shell,[&shell,scheduled=QPointer<Engine>(&engine),directory,
                                        name=QString::fromLatin1(route.name),run=route.run] {
            Engine *current=currentEngine(shell,scheduled);
            if(!current) {
                qWarning("verification route %s: the window holds no engine", qPrintable(name));
                QCoreApplication::exit(1);
                return;
            }
            QCoreApplication::exit(run(shell,*current,directory));
        });
    }
}
