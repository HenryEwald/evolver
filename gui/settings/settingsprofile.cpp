// gui/settings/settingsprofile.cpp: D-275 profile format (plan Task 6).
#include "settings/settingsprofile.h"
#include "settings/settingsstore.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>

namespace Settings {

namespace {
const QString formatName=QStringLiteral("evolver-settings");
constexpr int formatVersion=1;

// A row a profile may carry: exportable, not Engine, holds a value, not secret.
bool profileRow(const Spec &spec)
{
    return spec.exportable && spec.scope!=Scope::Engine && spec.type!=Type::Action && spec.type!=Type::Secret;
}

bool same(const Spec &spec,const QVariant &a,const QVariant &b)
{
    if(spec.type==Type::Real) return a.toDouble()==b.toDouble();
    if(spec.type==Type::Int) return a.toLongLong()==b.toLongLong();
    if(spec.type==Type::Bool) return a.toBool()==b.toBool();
    return a.toString()==b.toString();
}
} // namespace

QJsonObject exportProfile(const SettingsStore &store,const QString &name,bool modifiedOnly)
{
    QJsonObject values;
    for(const auto &spec : all()) {
        if(!profileRow(spec)) continue;
        if(modifiedOnly && !store.isModified(spec.key)) continue;
        values.insert(spec.key,QJsonValue::fromVariant(store.value(spec.key)));
    }
    return QJsonObject{{"format",formatName},{"version",formatVersion},{"name",name},{"values",values}};
}

bool readProfile(const QByteArray &bytes,Profile *profile,QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why;return false; };
    QJsonParseError parse;
    const auto document=QJsonDocument::fromJson(bytes,&parse);
    if(parse.error!=QJsonParseError::NoError) return fail(QStringLiteral("Not valid JSON: %1").arg(parse.errorString()));
    if(!document.isObject()) return fail(QStringLiteral("A profile is a JSON object."));
    const auto root=document.object();
    if(root.value("format").toString()!=formatName) return fail(QStringLiteral("Not an Evolver settings profile."));
    const int version=root.value("version").toInt(0);
    if(version<1 || version>formatVersion) return fail(QStringLiteral("Profile version %1 is not supported.").arg(root.value("version").toVariant().toString()));
    if(!root.value("values").isObject()) return fail(QStringLiteral("The profile has no values."));
    if(profile) {
        profile->name=root.value("name").toString();
        profile->values=root.value("values").toObject();
        profile->defaults=root.value("defaults").toBool(false);
    }
    if(error) error->clear();
    return true;
}

QList<ProfileChange> diff(const SettingsStore &store,const Profile &profile)
{
    QList<ProfileChange> changes,skipped;
    QJsonObject values=profile.values;
    if(profile.defaults)
        for(const auto &spec : all())
            if(profileRow(spec) && spec.defaultValue.isValid() && !values.contains(spec.key))
                values.insert(spec.key,QJsonValue::fromVariant(spec.defaultValue));
    for(auto it=values.begin();it!=values.end();++it) {
        const auto *spec=find(it.key());
        if(!spec || !profileRow(*spec)) {
            skipped<<ProfileChange{it.key(),ProfileChange::Unknown,{},{},QStringLiteral("not recognised, skipped")};
            continue;
        }
        const auto value=SettingsStore::validated(*spec,it.value().toVariant());
        if(!value.isValid()) {
            skipped<<ProfileChange{it.key(),ProfileChange::Invalid,{},{},QStringLiteral("invalid, skipped")};
            continue;
        }
        const auto current=store.value(spec->key);
        if(!same(*spec,current,value)) changes<<ProfileChange{spec->key,ProfileChange::Change,current,value,{}};
    }
    return changes+skipped;
}


QList<Profile> builtInProfiles()
{
    QList<Profile> list;
    for(const char *file : {"default","projector","teaching","large-meshes"}) {
        QFile f(QStringLiteral(":/settings/profiles/%1.json").arg(QLatin1String(file)));
        Profile p;
        if(f.open(QIODevice::ReadOnly) && readProfile(f.readAll(),&p,nullptr)) list<<p;
    }
    return list;
}

bool isBuiltIn(const QString &name)
{
    for(const auto &p : builtInProfiles()) if(p.name==name) return true;
    return false;
}

bool findProfile(const SettingsStore &store,const QString &name,Profile *profile)
{
    for(const auto &p : builtInProfiles())
        if(p.name==name) { if(profile) *profile=p;return true; }
    if(!store.userProfileNames().contains(name)) return false;
    Profile p;
    if(!readProfile(store.userProfile(name),&p,nullptr)) return false;
    p.name=name;
    if(profile) *profile=p;
    return true;
}
} // namespace Settings
