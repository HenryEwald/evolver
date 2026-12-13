// gui/tests/test_settingsprofile.cpp: D-275 profile format (plan Task 6).
#include "unit.h"
#include "settings/settingsprofile.h"
#include "settings/settingsstore.h"
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace Settings;

UNIT_SUITE(settingsProfile)
{
    QTemporaryDir directory;
    SettingsStore store(nullptr,directory.filePath("a.ini"));
    store.setValue("theme","dark");
    store.setValue("display/significantDigits","6");
    store.setValue("console/geminiKey",QString("secret-key-789"));

    const auto all=exportProfile(store,"Projector",false);
    const auto bytes=QJsonDocument(all).toJson();
    u.check(!bytes.contains("geminiKey") && !bytes.contains("secret-key-789"),"export never contains console/geminiKey");
    u.check(!bytes.contains("\"engine/"),"export skips Engine rows");
    u.check(all.value("format").toString()=="evolver-settings" && all.value("version").toInt()==1
            && all.value("name").toString()=="Projector","export writes format, version and name");
    const auto modified=exportProfile(store,"Mine",true).value("values").toObject();
    u.check(modified.keys()==QStringList({"display/significantDigits","theme"}),"modified-only export lists the modified rows");

    Profile profile;QString error;
    u.check(readProfile(bytes,&profile,&error) && profile.name=="Projector","an exported profile reads back");
    u.check(diff(store,profile).isEmpty(),"round trip: a store's own profile changes nothing");
    SettingsStore other(nullptr,directory.filePath("b.ini"));
    const auto toOther=diff(other,profile);
    QStringList otherKeys;for(const auto &c : toOther) otherKeys<<c.key;
    u.check(otherKeys==QStringList({"display/significantDigits","theme"}),"diff lists exactly the keys that differ");
    for(const auto &c : toOther) if(c.key=="theme")
        u.check(c.before.toString()=="system" && c.after.toString()=="dark","a change carries before and after");

    const QByteArray mixed=R"({"format":"evolver-settings","version":1,"name":"Mixed",
        "values":{"theme":"light","no/such/key":1,"display/significantDigits":7,"console/geminiKey":"x","engine/solver.jiggle":true}})";
    u.check(readProfile(mixed,&profile,&error),"a profile with unknown keys still reads");
    const auto report=diff(store,profile);
    auto statusOf=[&](const QString &key) { for(const auto &c : report) if(c.key==key) return int(c.status);return -1; };
    u.check(statusOf("theme")==ProfileChange::Change,"valid entries are changes");
    u.check(statusOf("no/such/key")==ProfileChange::Unknown && statusOf("console/geminiKey")==ProfileChange::Unknown
            && statusOf("engine/solver.jiggle")==ProfileChange::Unknown,"unknown, secret and Engine keys are not recognised");
    u.check(statusOf("display/significantDigits")==ProfileChange::Invalid,"an invalid value is reported");
    bool notes=true;
    for(const auto &c : report) {
        if(c.status==ProfileChange::Unknown && c.note!="not recognised, skipped") notes=false;
        if(c.status==ProfileChange::Invalid && c.note!="invalid, skipped") notes=false;
    }
    u.check(notes && report.first().status==ProfileChange::Change,"skipped entries are named, after the changes");

    u.check(!readProfile("not json",&profile,&error) && !error.isEmpty(),"bad JSON is refused with a reason");
    u.check(!readProfile(R"({"format":"other","version":1,"values":{}})",&profile,&error),"a foreign format is refused");
    u.check(!readProfile(R"({"format":"evolver-settings","version":2,"values":{}})",&profile,&error),"a newer version is refused");
}
