// D-275 Task 12: published values and commands for the registry's Engine rows.
#include "settings/enginesettings.h"
#include <QJsonValue>

namespace Settings {
namespace EngineSettings {

namespace {

QString shown(const Spec &spec,const QVariant &value)
{
    if(spec.type==Type::Bool) return value.toBool()?QStringLiteral("on"):QStringLiteral("off");
    return value.toString();
}

Actions::Preparation refused(const Actions::Status &capability,const QString &error)
{
    Actions::Preparation p;
    p.capability=capability;p.error=error;
    return p;
}

} // namespace

QVariant published(const Spec &spec,const QJsonObject &state)
{
    if(spec.statePath.isEmpty()) return QVariant();
    const auto parts=spec.statePath.split('.');
    QJsonValue value=state;
    for(const auto &part : parts) {
        if(!value.isObject()) return QVariant();
        value=value.toObject().value(part);
    }
    if(spec.type==Type::Bool) return value.isBool()?QVariant(value.toBool()):QVariant();
    if(value.isString()) return value.toString();
    if(value.isDouble()) return QString::number(value.toDouble(),'g',17);
    return QVariant();
}

bool samePublished(const QString &text,const QString &published)
{
    return !published.isEmpty() && text==published;
}

QString valueText(const Spec &spec,const QVariant &value)
{
    return shown(spec,value);
}

Actions::Preparation prepare(const Spec &spec,const QVariant &value,const QJsonObject &state,bool haveState)
{
    const auto *action=Actions::find(spec.actionId);
    if(!action) {
        Actions::Status none;none.explanation="No registered action "+spec.actionId;
        return refused(none,none.explanation);
    }
    const auto capability=Actions::availability(*action,state,haveState);
    const QString title=spec.title.isEmpty()?action->title:spec.title;
    const auto current=published(spec,state);
    const QString text=shown(spec,value);
    const bool same=spec.type==Type::Bool?
        (current.isValid() && current.toBool()==value.toBool()):
        samePublished(text,current.toString());
    if(same)
        return refused(capability,"No change: "+title+" is already "+shown(spec,current)+
                       " at published precision; no command sent");
    if(action->parameters.isEmpty()) {
        // show_trans keys flip their flag: only a known published value that
        // differs from the request says a flip reaches it.
        if(action->commandTemplate.startsWith("show_trans")) {
            if(!current.isValid())
                return refused(capability,title+" flips the setting and its published value is unknown; no command sent");
        } else {
            const auto words=action->commandTemplate.split(' ',Qt::SkipEmptyParts);
            const QString fixed=words.isEmpty()?QString():words.last();
            if(spec.type==Type::Bool && (fixed=="on" || fixed=="off") && fixed!=text)
                return refused(capability,title+" can only switch it "+fixed+"; no command sent");
        }
        return Actions::prepare(*action,{},state,haveState);
    }
    return Actions::prepare(*action,{{action->parameters.first().id,text}},state,haveState);
}

QString command(const Spec &spec,const QVariant &value,const QJsonObject &state)
{
    const auto *action=Actions::find(spec.actionId);
    if(!action) return QString();
    const QString text=shown(spec,value);
    QString error;
    if(action->parameters.isEmpty()) {
        if(action->commandTemplate.startsWith("show_trans")) {
            const auto current=published(spec,state);
            if(!current.isValid() || current.toBool()==value.toBool()) return QString();
        } else {
            const auto words=action->commandTemplate.split(' ',Qt::SkipEmptyParts);
            const QString fixed=words.isEmpty()?QString():words.last();
            if(spec.type==Type::Bool && (fixed=="on" || fixed=="off") && fixed!=text) return QString();
        }
        const auto c=Actions::preview(*action,{},&error);
        return error.isEmpty()?c:QString();
    }
    const auto c=Actions::preview(*action,{{action->parameters.first().id,text}},&error);
    return error.isEmpty()?c:QString();
}

} // namespace EngineSettings
} // namespace Settings
