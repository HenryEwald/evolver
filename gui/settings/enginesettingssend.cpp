// D-275 Task 12: the GUI half of EngineSettings. Kept apart from
// enginesettings.cpp so the unit suite does not link the Shell.
#include "settings/enginesettings.h"
#include "shell.h"
#include "engine.h"

namespace Settings {
namespace EngineSettings {

bool send(Shell &shell,const Spec &spec,const QVariant &value,QString *note)
{
    auto refuse=[note](const QString &why) { if(note) *note=why; return false; };
    if(spec.scope!=Scope::Engine) return refuse(spec.title+" is not an engine setting.");
    auto *engine=shell.engine;
    if(!engine || !engine->ready || engine->busy() || !engine->inputContext().isEmpty() || !shell.promptPlan.isEmpty())
        return refuse("The engine is busy or waiting at a prompt; no command sent.");
    const auto prepared=prepare(spec,value,shell.publishedValues(),shell.haveEngineState());
    if(!prepared.capability.usable())
        return refuse(prepared.capability.explanation.isEmpty()?
                      spec.title+" is not available now.":prepared.capability.explanation);
    if(prepared.command.isEmpty()) return refuse(prepared.error);
    if(!shell.dispatch(prepared.command,QStringLiteral("Settings")))
        return refuse("The engine did not accept "+prepared.command+".");
    if(note) *note=prepared.command;
    return true;
}

} // namespace EngineSettings
} // namespace Settings
