// gui/settings/settingsstore.cpp: D-275 settings store (plan Task 4).
#include "settings/settingsstore.h"
#include "settings/enginesettings.h"
#include "appsettings.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <algorithm>
#include <cmath>

using namespace Settings;

SettingsStore::SettingsStore(QObject *parent,const QString &ini,bool verification)
    : QObject(parent),iniPath(ini),verifying(verification)
{
    if(!verifying) migrate();
}

SettingsStore::~SettingsStore()=default;

namespace {
// Runs f on the store: appSettings(), or the test INI file.
template<class F> auto withSettings(const QString &iniPath,F f)
{
    if(!iniPath.isEmpty()) { QSettings s(iniPath,QSettings::IniFormat);return f(s); }
    auto s=appSettings();return f(s);
}
} // namespace

bool SettingsStore::storedInMemory(const Spec &spec) const
{
    return verifying || spec.scope==Scope::Window;
}

QVariant SettingsStore::validated(const Spec &spec,const QVariant &v)
{
    if(!v.isValid()) return {};
    const bool textual=spec.type==Type::Text || spec.type==Type::Secret || spec.type==Type::Path;
    if(v.isNull() && !(textual && v.typeId()==QMetaType::QString)) return {};
    const auto text=v.toString();
    switch(spec.type) {
    case Type::Bool:
        if(v.typeId()==QMetaType::Bool) return v.toBool();
        if(text=="true" || text=="false") return text=="true";
        return {};
    case Type::Choice:
        for(const auto &c : spec.choices) if(c.value==text) return text;
        return {};
    case Type::Int: {
        bool ok=false;const qlonglong n=text.toLongLong(&ok);
        if(!ok || (spec.maximum>spec.minimum && (n<spec.minimum || n>spec.maximum))) return {};
        return n;
    }
    case Type::Real: {
        bool ok=false;const double x=text.toDouble(&ok);
        if(!ok || !std::isfinite(x) || (spec.maximum>spec.minimum && (x<spec.minimum || x>spec.maximum))) return {};
        return x;
    }
    case Type::Text: case Type::Secret: case Type::Path:
        if(v.typeId()!=QMetaType::QString && v.typeId()!=QMetaType::QByteArray) return {};
        return text;
    case Type::Action:
        return {};
    }
    return {};
}

namespace {
bool sameValue(const Spec &spec,const QVariant &a,const QVariant &b)
{
    if(spec.type==Type::Real) return a.toDouble()==b.toDouble();
    if(spec.type==Type::Int) return a.toLongLong()==b.toLongLong();
    if(spec.type==Type::Bool) return a.toBool()==b.toBool();
    return a.toString()==b.toString();
}

// Engine values compare as the engine published them: a bool, or the exact
// text (the Evolution panel's "No change" rule).
bool sameEngine(const Spec &spec,const QVariant &a,const QVariant &b)
{
    if(a.isValid()!=b.isValid()) return false;
    if(spec.type==Type::Bool) return a.toBool()==b.toBool();
    return a.toString()==b.toString();
}
} // namespace

QVariant SettingsStore::value(const QString &key) const
{
    ++reads;
    const auto *spec=find(key);
    if(!spec) return {};
    if(spec->scope==Scope::Engine && engineLast.contains(key)) return engineLast.value(key);
    if(storedInMemory(*spec)) return memory.value(key,spec->defaultValue);
    if(spec->scope==Scope::Engine || spec->type==Type::Action) return spec->defaultValue;
    const auto stored=validated(*spec,withSettings(iniPath,[&](QSettings &s) { return s.value(key); }));
    return stored.isValid()?stored:spec->defaultValue;
}

void SettingsStore::setValue(const QString &key,const QVariant &v,const QString &named)
{
    const QString source=named==QLatin1String("you") && !actor.isEmpty() ? actor : named;
    const auto *spec=find(key);
    if(!spec) return;
    if(spec->scope==Scope::Engine) { sendEngine(*spec,v,source); return; }
    QVariant before;
    if(!write(*spec,v,&before)) return;
    record(*spec,before,value(key),source);
}

bool SettingsStore::write(const Spec &spec,const QVariant &v,QVariant *before)
{
    const auto value=validated(spec,v);
    if(!value.isValid()) return false;
    if(before) *before=this->value(spec.key);
    if(previewing==spec.key) previewing.clear();
    const bool isDefault=spec.defaultValue.isValid() && sameValue(spec,value,spec.defaultValue);
    if(storedInMemory(spec)) {
        if(isDefault) memory.remove(spec.key); else memory.insert(spec.key,value);
    } else {
        withSettings(iniPath,[&](QSettings &s) { if(isDefault) s.remove(spec.key); else s.setValue(spec.key,value); s.sync(); });
    }
    emit changed(spec.key,isDefault?spec.defaultValue:value);
    return true;
}

bool SettingsStore::sync(const QString &key,const QVariant &v)
{
    const auto *spec=find(key);
    if(!spec || spec->scope==Scope::Engine || spec->type==Type::Action || spec->type==Type::Secret) return false;
    if(previewing==key) return false;   // Task 22: the window shows a hover preview, not a new value
    const auto next=validated(*spec,v);
    if(!next.isValid() || sameValue(*spec,next,value(key))) return false;
    return write(*spec,next,nullptr);
}

bool SettingsStore::preview(const QString &key,const QVariant &v)
{
    const auto *spec=find(key);
    if(!spec || !spec->hoverPreview || spec->scope==Scope::Engine) return false;
    const auto candidate=validated(*spec,v);
    if(!candidate.isValid()) return false;
    if(!previewing.isEmpty() && previewing!=key) endPreview();
    previewing=key;
    emit previewed(key,candidate);
    return true;
}

void SettingsStore::endPreview()
{
    if(previewing.isEmpty()) return;
    const auto key=previewing;
    previewing.clear();
    emit previewed(key,value(key));
}

bool SettingsStore::isModified(const QString &key) const
{
    const auto *spec=find(key);
    if(!spec || spec->type==Type::Action) return false;
    if(spec->scope==Scope::Engine)
        return baseline.contains(key) && engineLast.contains(key) && !sameEngine(*spec,baseline.value(key),engineLast.value(key));
    if(storedInMemory(*spec)) return memory.contains(key);
    return withSettings(iniPath,[&](QSettings &s) { return s.contains(key); });
}

void SettingsStore::reset(const QString &key,const QString &named)
{
    const QString source=named==QLatin1String("you") && !actor.isEmpty() ? actor : named;
    const auto *spec=find(key);
    if(spec && previewing==key && !isModified(key)) endPreview();
    if(!spec || !isModified(key)) return;
    if(previewing==key) previewing.clear();
    if(spec->scope==Scope::Engine) {
        sendEngine(*spec,baseline.value(key),source=="you"?QStringLiteral("reset"):source);
        return;
    }
    const auto before=value(key);
    if(storedInMemory(*spec)) memory.remove(key);
    else withSettings(iniPath,[&](QSettings &s) { s.remove(key);s.sync(); });
    emit changed(key,spec->defaultValue);
    record(*spec,before,spec->defaultValue,source=="you"?QStringLiteral("reset"):source);
}

const QString SettingsStore::secretMask=QStringLiteral("•••");

void SettingsStore::record(const Spec &spec,const QVariant &before,const QVariant &after,const QString &source)
{
    if(sameValue(spec,before,after) && before.isValid()==after.isValid()) return;
    const bool secret=spec.type==Type::Secret;
    Change change{spec.key,secret?QVariant(secretMask):before,secret?QVariant(secretMask):after};
    if(groupDepth>0) {
        if(group.changes.isEmpty()) group.source=source;
        group.changes<<change;
        return;
    }
    HistoryEntry entry;
    entry.time=QDateTime::currentDateTime();
    entry.source=source;
    entry.changes<<change;
    push(entry);
}

void SettingsStore::push(HistoryEntry entry)
{
    const auto &first=entry.changes.first();
    entry.key=first.key;entry.before=first.before;entry.after=first.after;
    redoStack.clear();
    undoStack<<entry;
    while(undoStack.size()>historyLimit) undoStack.removeFirst();
    emit historyChanged();
}

void SettingsStore::beginGroup(const QString &label)
{
    if(groupDepth++>0) return;
    group=HistoryEntry{};
    group.time=QDateTime::currentDateTime();
    group.label=label;
}

void SettingsStore::endGroup()
{
    if(groupDepth==0 || --groupDepth>0) return;
    if(!group.changes.isEmpty()) push(group);
    group=HistoryEntry{};
}


QStringList SettingsStore::userProfileNames() const
{
    QStringList names;
    if(verifying) names=memoryProfiles.keys();
    else names=withSettings(iniPath,[](QSettings &s) { s.beginGroup("profiles");const auto keys=s.childKeys();s.endGroup();return keys; });
    names.sort(Qt::CaseInsensitive);
    return names;
}

QByteArray SettingsStore::userProfile(const QString &name) const
{
    if(verifying) return memoryProfiles.value(name);
    return withSettings(iniPath,[&](QSettings &s) { return s.value("profiles/"+name).toString().toUtf8(); });
}

bool SettingsStore::saveUserProfile(const QString &name,const QByteArray &json)
{
    if(name.trimmed().isEmpty() || name.contains('/') || name.contains('\\')) return false;
    if(verifying) memoryProfiles.insert(name,json);
    else withSettings(iniPath,[&](QSettings &s) { s.setValue("profiles/"+name,QString::fromUtf8(json));s.sync(); });
    return true;
}

void SettingsStore::removeUserProfile(const QString &name)
{
    if(name.isEmpty()) return;
    if(verifying) memoryProfiles.remove(name);
    else withSettings(iniPath,[&](QSettings &s) { s.remove("profiles/"+name);s.sync(); });
    if(activeProfile()==name) setActiveProfile(QStringLiteral("Default"));
}

QString SettingsStore::activeProfile() const
{
    const QString name=verifying?memoryActiveProfile
        :withSettings(iniPath,[](QSettings &s) { return s.value("settings/activeProfile").toString(); });
    return name.isEmpty()?QStringLiteral("Default"):name;
}

void SettingsStore::setActiveProfile(const QString &name)
{
    const QString next=name.isEmpty()?QStringLiteral("Default"):name;
    if(next==activeProfile()) return;
    const QString stored=next==QLatin1String("Default")?QString():next;
    if(verifying) memoryActiveProfile=stored;
    else withSettings(iniPath,[&](QSettings &s) {
        if(stored.isEmpty()) s.remove("settings/activeProfile"); else s.setValue("settings/activeProfile",stored);
        s.sync();
    });
    emit activeProfileChanged(next);
}

void SettingsStore::applyProfile(const QString &name,const QList<Change> &changes)
{
    const QString before=activeProfile();
    const QString source="profile:"+name;
    beginGroup("Profile: "+name);
    if(groupDepth==1) group.profileBefore=before;
    for(const auto &change : changes) {
        const auto *spec=find(change.key);
        if(!spec || spec->scope==Scope::Engine || spec->type==Type::Secret || spec->type==Type::Action) continue;
        setValue(change.key,change.after,source);
    }
    endGroup();
    setActiveProfile(name);
}
// Applies an entry's values without recording them: after values going
// forward (redo), before values in reverse order going back (undo).
// An Engine change is sent through the engine sender; a refused send stops
// the replay and returns false (Engine entries hold one change each).
bool SettingsStore::replay(const HistoryEntry &entry,bool forward)
{
    const int n=entry.changes.size();
    for(int i=0;i<n;++i) {
        const auto &change=entry.changes.at(forward?i:n-1-i);
        const auto *spec=find(change.key);
        if(!spec || spec->type==Type::Secret) continue;
        const auto target=forward?change.after:change.before;
        if(spec->scope==Scope::Engine) {
            if(!sendEngine(*spec,target,QStringLiteral("replay"))) return false;
            continue;
        }
        if(!write(*spec,target,nullptr) && isModified(change.key)) {
            // The default itself (an empty text, say) may not validate: remove the key.
            if(storedInMemory(*spec)) memory.remove(change.key);
            else withSettings(iniPath,[&](QSettings &s) { s.remove(change.key);s.sync(); });
            emit changed(change.key,spec->defaultValue);
        }
    }
    return true;
}

// A refused Engine send leaves the entry where it was; lastNote says why.
void SettingsStore::undo()
{
    if(undoStack.isEmpty() || groupDepth>0) return;
    if(!replay(undoStack.last(),false)) return;
    redoStack<<undoStack.takeLast();
    if(redoStack.last().source.startsWith("profile:")) setActiveProfile(redoStack.last().profileBefore);
    emit historyChanged();
}

void SettingsStore::redo()
{
    if(redoStack.isEmpty() || groupDepth>0) return;
    if(!replay(redoStack.last(),true)) return;
    undoStack<<redoStack.takeLast();
    if(undoStack.last().source.startsWith("profile:")) setActiveProfile(undoStack.last().source.mid(8));
    emit historyChanged();
}


bool SettingsStore::revert(const HistoryEntry &entry,const QString &source)
{
    QList<Change> todo;
    for(int i=entry.changes.size()-1;i>=0;--i) {
        const auto &change=entry.changes.at(i);
        const auto *spec=find(change.key);
        if(!spec || spec->type==Type::Secret || spec->type==Type::Action) continue;
        todo<<change;
    }
    if(todo.isEmpty()) return false;
    int pushed=0;
    const auto counter=connect(this,&SettingsStore::historyChanged,this,[&pushed] { ++pushed; });
    const bool grouped=todo.size()>1;
    if(grouped) beginGroup("Revert: "+(entry.label.isEmpty()?entry.key:entry.label));
    for(const auto &change : todo) setValue(change.key,change.before,source);
    if(grouped) endGroup();
    disconnect(counter);
    return pushed>0;
}

const QString SettingsStore::engineHistoryEnds=QStringLiteral("Engine history ends at model load");

bool SettingsStore::sendEngine(const Spec &spec,const QVariant &value,const QString &source)
{
    if(!engineSender) { note=QStringLiteral("No engine is connected; no command sent.");refused=true;return false; }
    QString why;
    const bool sent=engineSender(spec,value,&why);
    note=why;
    refused=!sent;
    if(sent) pending.insert(spec.key,Pending{source,value});
    return sent;
}

void SettingsStore::observeEngineState(const QJsonObject &state,const QString &model)
{
    if(model!=engineModel) {
        engineModel=model;
        baseline.clear();engineLast.clear();pending.clear();
        auto isEngine=[](const HistoryEntry &entry) {
            for(const auto &change : entry.changes) {
                const auto *spec=find(change.key);
                if(spec && spec->scope==Scope::Engine) return true;
            }
            return false;
        };
        const auto before=undoStack.size()+redoStack.size();
        undoStack.erase(std::remove_if(undoStack.begin(),undoStack.end(),isEngine),undoStack.end());
        redoStack.erase(std::remove_if(redoStack.begin(),redoStack.end(),isEngine),redoStack.end());
        if(undoStack.size()+redoStack.size()!=before) {
            engineHistoryNote=engineHistoryEnds;
            emit historyChanged();
        }
    }
    if(!state.value("model_present").toBool()) return;
    QHash<QString,QVariant> now;
    for(const auto &spec : all()) {
        if(spec.scope!=Scope::Engine) continue;
        const auto v=EngineSettings::published(spec,state);
        if(v.isValid()) now.insert(spec.key,v);
    }
    if(baseline.isEmpty()) { baseline=now;engineLast=now;baselineTime=QDateTime::currentDateTime();return; }   // first complete state after the load
    const auto last=engineLast;
    engineLast=now;
    for(auto it=now.cbegin();it!=now.cend();++it) {
        const auto *spec=find(it.key());
        const auto previous=last.value(it.key());
        if(!spec || !previous.isValid() || sameEngine(*spec,previous,it.value())) continue;
        QString source=QStringLiteral("page");
        const auto expected=pending.constFind(it.key());
        if(expected!=pending.cend() && sameEngine(*spec,expected->value,it.value())) source=pending.take(it.key()).source;
        if(source!="replay") record(*spec,previous,it.value(),source);
        emit changed(it.key(),it.value());
    }
}

QStringList SettingsStore::engineChangeCommands(const QJsonObject &state) const
{
    QStringList commands;
    for(const auto &spec : all()) {
        if(spec.scope!=Scope::Engine || !isModified(spec.key)) continue;
        const auto c=EngineSettings::changeCommand(spec,baseline.value(spec.key),engineLast.value(spec.key),state);
        if(!c.isEmpty()) commands<<c;
    }
    return commands;
}

void SettingsStore::setVerification(bool on)
{
    if(on==verifying) return;
    verifying=on;
    memory.clear();memoryProfiles.clear();memoryActiveProfile.clear();
}

void SettingsStore::migrate()
{
    withSettings(iniPath,[](QSettings &store) {
    auto *settings=&store;
    bool wrote=false;
    for(const auto &spec : all()) {
        for(const auto &legacy : spec.legacyKeys) {
            if(!settings->contains(legacy)) continue;
            const auto old=settings->value(legacy);
            if(!settings->contains(spec.key)) {
                // tutorials/reduceMotion was a Bool; only "true" carries a choice.
                QVariant moved=old;
                if(legacy=="tutorials/reduceMotion") moved=old.toString()=="true"?QVariant("reduced"):QVariant();
                // D-314: updates/automatic was a Bool; only "false" carries a choice.
                if(legacy=="updates/automatic") moved=old.toString()=="false"?QVariant("off"):QVariant();
                moved=validated(spec,moved);
                if(moved.isValid()) settings->setValue(spec.key,moved);
            }
            settings->remove(legacy);
            wrote=true;
        }
    }
    // Task 10: the viewport's JSON presentation blob becomes the remembered
    // default keys. Keys already set win; the blob is removed.
    if(settings->contains("viewport/presentation")) {
        const auto o=QJsonDocument::fromJson(settings->value("viewport/presentation").toByteArray()).object();
        auto move=[&](const QString &key,const QVariant &v) {
            const auto *spec=find(key);
            if(!spec || settings->contains(key) || !v.isValid()) return;
            const auto checked=validated(*spec,v);
            if(checked.isValid() && !sameValue(*spec,checked,spec->defaultValue)) settings->setValue(key,checked);
        };
        if(o.contains("style")) move("viewport/defaultStyle",o.value("style").toString());
        if(o.contains("lighting")) move("viewport/defaultLighting",o.value("lighting").toString());
        if(o.contains("shrink")) move("viewport/defaultShrink",o.value("shrink").toDouble());
        if(o.contains("preset")) move("viewport/mousePreset",o.value("preset").toString());
        if(o.contains("animate")) move("viewport/animateViews",o.value("animate").toBool());
        const QList<QPair<QString,QString>> flags={{"gradient","gradientBackground"},{"edge_classes","edgeClasses"},
            {"vertex_markers","vertexMarkers"},{"orientation_tint","orientationTint"},{"xray","xray"},{"grid","grid"}};
        QStringList on;
        for(const auto &f : flags) if(o.value(f.first).toBool(f.first=="gradient")) on<<f.second;
        move("viewport/defaultFlags",on.join(','));
        settings->remove("viewport/presentation");
        wrote=true;
    }
    if(wrote) settings->sync();
    });
}
