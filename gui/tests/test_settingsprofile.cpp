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

    // Task 26: built-in profiles, user profiles, apply as one history group.
    const auto builtIn=builtInProfiles();
    QStringList names;for(const auto &p : builtIn) names<<p.name;
    u.check(names==QStringList({"Default","Projector","Teaching","Large meshes"}),"four built-in profiles load in menu order");
    bool clean=true;
    for(const auto &p : builtIn) for(const auto &c : diff(other,p)) if(c.status!=ProfileChange::Change) clean=false;
    u.check(clean,"every built-in entry is a valid registry row");
    SettingsStore fresh(nullptr,directory.filePath("c.ini"));
    Profile projector;
    u.check(findProfile(fresh,"Projector",&projector),"findProfile finds a built-in");
    QStringList projectorKeys;
    QList<SettingsStore::Change> projectorChanges;
    for(const auto &c : diff(fresh,projector)) { projectorKeys<<c.key;projectorChanges<<SettingsStore::Change{c.key,c.before,c.after}; }
    projectorKeys.sort();
    u.check(projectorKeys==QStringList({"display/significantDigits","theme","viewport/gradientBackground"}),
            "Projector diff lists only the keys that change");
    fresh.applyProfile("Projector",projectorChanges);
    u.check(fresh.value("theme").toString()=="light" && fresh.value("display/significantDigits").toString()=="6"
            && !fresh.value("viewport/gradientBackground").toBool(),"applying Projector sets its values");
    u.check(fresh.history().size()==1 && fresh.history().last().source=="profile:Projector"
            && fresh.history().last().changes.size()==3,"apply is one history entry with source profile:Projector");
    u.check(fresh.activeProfile()=="Projector","the applied profile is active");
    fresh.undo();
    u.check(!fresh.isModified("theme") && !fresh.isModified("display/significantDigits")
            && fresh.value("viewport/gradientBackground").toBool() && fresh.activeProfile()=="Default",
            "undo restores every value and the active profile");
    fresh.redo();
    u.check(fresh.activeProfile()=="Projector" && fresh.value("theme").toString()=="light","redo applies the profile again");
    Profile defaults;
    u.check(findProfile(fresh,"Default",&defaults) && defaults.defaults,"Default resets every row");
    QStringList defaultKeys;for(const auto &c : diff(fresh,defaults)) defaultKeys<<c.key;
    defaultKeys.sort();
    u.check(defaultKeys==projectorKeys,"Default diff lists exactly the modified rows");
    u.check(fresh.saveUserProfile("Mine",QJsonDocument(exportProfile(fresh,"Mine",true)).toJson())
            && fresh.userProfileNames()==QStringList({"Mine"}),"a user profile is saved by name");
    u.check(!fresh.saveUserProfile("a/b","{}") && !fresh.saveUserProfile(" ","{}"),"a bad profile name is refused");
    Profile mine;
    u.check(findProfile(fresh,"Mine",&mine) && mine.values.contains("theme") && !mine.values.contains("console/geminiKey"),
            "a user profile reads back without secrets");
    fresh.setActiveProfile("Mine");
    fresh.removeUserProfile("Mine");
    u.check(fresh.userProfileNames().isEmpty() && fresh.activeProfile()=="Default","removing the active profile makes Default active");
    SettingsStore verifying(nullptr,directory.filePath("d.ini"),true);
    verifying.saveUserProfile("Temp","{}");
    verifying.setActiveProfile("Temp");
    SettingsStore reread(nullptr,directory.filePath("d.ini"));
    u.check(reread.userProfileNames().isEmpty() && reread.activeProfile()=="Default","verification keeps profiles in memory");
}
