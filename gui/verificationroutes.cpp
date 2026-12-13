#include "verificationroutes.h"
#include "shell.h"
#include <QCoreApplication>
#include <QTimer>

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

void VerificationRoutes::schedule(Shell &shell,Engine &engine) const
{
    for(const auto &route:routes) {
        const auto directory=directories.value(route.name);
        if(directory.isEmpty()) continue;
        QTimer::singleShot(1000,&shell,[&shell,&engine,directory,run=route.run] {
            QCoreApplication::exit(run(shell,engine,directory));
        });
    }
}
