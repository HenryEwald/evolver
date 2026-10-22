#include "shell.h"
#include <QString>
class Engine;
int verifyAutomation(Shell &,Engine &,const QString &);
int verifyAgentDock(Shell &shell,Engine &engine,const QString &directory)
{
    shell.setProperty("verifyAgentDock",true);
    return verifyAutomation(shell,engine,directory);
}
