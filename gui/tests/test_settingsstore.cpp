// gui/tests/test_settingsstore.cpp: D-275 settings store (plan Task 4).
#include "unit.h"
#include "settings/settingsstore.h"
#include <QSettings>
#include <QTemporaryDir>

UNIT_SUITE(settingsStore)
{
    QTemporaryDir directory;
    const QString ini=directory.filePath("settings.ini");
    {
        QSettings seed(ini,QSettings::IniFormat);
        seed.setValue("tutorials/reduceMotion",true);
        seed.sync();
    }
    SettingsStore store(nullptr,ini);
    QSettings disk(ini,QSettings::IniFormat);
    disk.sync();
    u.check(disk.value("appearance/motion").toString()=="reduced" && !disk.contains("tutorials/reduceMotion"),
            "reduceMotion=true migrates to appearance/motion=reduced and is removed");
    {
        QSettings seed(ini,QSettings::IniFormat);
        seed.setValue("tutorials/reduceMotion",true);seed.setValue("appearance/motion","off");seed.sync();
    }
    SettingsStore again(nullptr,ini);
    disk.sync();
    u.check(disk.value("appearance/motion").toString()=="off" && !disk.contains("tutorials/reduceMotion"),
            "migration keeps an existing appearance/motion");

    u.check(store.value("theme").toString()=="system" && !store.isModified("theme"),"default read");
    QStringList signals_;
    QObject::connect(&store,&SettingsStore::changed,[&](const QString &key,const QVariant &) { signals_<<key; });
    store.setValue("theme","dark");
    disk.sync();
    u.check(store.value("theme").toString()=="dark" && disk.value("theme").toString()=="dark" && store.isModified("theme"),
            "round trip writes the store");
    u.check(signals_==QStringList{"theme"},"changed is emitted once, synchronously");

    store.setValue("theme","purple");
    store.setValue("viewport/shrink",0.9);
    store.setValue("display/significantDigits",7);
    store.setValue("ide/minimap","maybe");
    store.setValue("console/history",QStringList{"g 10"});
    store.setValue("engine/solver.jiggle",true);
    u.check(store.value("theme").toString()=="dark" && signals_.size()==1,"bad choice, range, type and Engine writes are refused");

    store.setValue("display/significantDigits","6");
    disk.sync();
    u.check(store.value("display/significantDigits").toString()=="6" && disk.contains("display/significantDigits"),"valid choice saves");
    store.setValue("display/significantDigits","10");
    disk.sync();
    u.check(!disk.contains("display/significantDigits") && !store.isModified("display/significantDigits"),
            "writing the default removes the stored key");
    store.reset("theme");
    disk.sync();
    u.check(!disk.contains("theme") && store.value("theme").toString()=="system","reset removes the key");

    store.setValue("viewport/style","wireframe");
    disk.sync();
    u.check(store.value("viewport/style").toString()=="wireframe" && !disk.contains("viewport/style"),
            "Window rows are held in memory");

    store.setVerification(true);
    store.setValue("ide/minimap",false);
    disk.sync();
    u.check(!store.value("ide/minimap").toBool() && !disk.contains("ide/minimap"),"verification keeps writes in memory");
    u.check(store.value("appearance/motion").toString()=="system","verification serves defaults");
    store.setVerification(false);
    u.check(store.value("ide/minimap").toBool(),"leaving verification drops the in-memory writes");

    {
        QSettings seed(ini,QSettings::IniFormat);seed.setValue("tutorials/reduceMotion",true);seed.sync();
    }
    SettingsStore verifying(nullptr,ini,true);
    disk.sync();
    u.check(disk.contains("tutorials/reduceMotion"),"a verifying store does not migrate the user's store");

    store.setValue("console/geminiKey",QString("secret-key-123"));
    disk.sync();
    int holders=0;
    for(const auto &key : disk.allKeys()) if(disk.value(key).toString().contains("secret-key-123")) ++holders;
    u.check(holders==1 && disk.value("console/geminiKey").toString()=="secret-key-123","the secret is stored under its key only");
    u.check(SettingsStore::validated(*Settings::find("viewport/shrink"),"0.15").toDouble()==0.15,"text numbers validate");

    // Task 5: change history.
    {
        QTemporaryDir historyDir;
        const QString hini=historyDir.filePath("history.ini");
        SettingsStore h(nullptr,hini);
        QSettings hdisk(hini,QSettings::IniFormat);
        u.check(!h.canUndo() && !h.canRedo() && h.history().isEmpty(),"a new store has no history");
        h.setValue("theme","dark");
        h.setValue("theme","dark");
        u.check(h.history().size()==1 && h.history().last().key=="theme" && h.history().last().before.toString()=="system"
                && h.history().last().after.toString()=="dark" && h.history().last().source=="you",
                "a change records time, key, before, after and source; an unchanged write records nothing");

        h.beginGroup("Projector");
        h.setValue("theme","light","profile:Projector");
        h.setValue("display/significantDigits","6","profile:Projector");
        h.setValue("viewport/style","wireframe","profile:Projector");
        h.endGroup();
        u.check(h.history().size()==2 && h.history().last().changes.size()==3 && h.history().last().label=="Projector"
                && h.history().last().source=="profile:Projector","a group is one entry");
        h.undo();
        hdisk.sync();
        u.check(h.value("theme").toString()=="dark" && !h.isModified("display/significantDigits")
                && h.value("viewport/style").toString()=="engine" && !hdisk.contains("display/significantDigits"),
                "group undo restores every key");
        u.check(h.canRedo(),"undo makes redo available");
        h.redo();
        u.check(h.value("theme").toString()=="light" && h.value("display/significantDigits").toString()=="6"
                && h.value("viewport/style").toString()=="wireframe" && !h.canRedo(),"redo reapplies the group");
        const int before=h.history().size();
        h.undo();
        u.check(h.history().size()==before-1,"undo does not add history");

        h.reset("theme");
        u.check(h.history().last().source=="reset" && h.value("theme").toString()=="system","reset records source reset");
        h.undo();
        hdisk.sync();
        u.check(h.value("theme").toString()=="dark" && hdisk.value("theme").toString()=="dark","undo after reset restores the stored value");
        u.check(h.canRedo(),"redo is available after undo");
        h.setValue("ide/minimap",false);
        u.check(!h.canRedo(),"redo after a new change is cleared");

        h.setValue("console/geminiKey",QString("secret-key-456"));
        bool leaked=false;
        for(const auto &entry : h.history())
            for(const auto &change : entry.changes)
                if(change.before.toString().contains("secret-key-456") || change.after.toString().contains("secret-key-456")) leaked=true;
        u.check(!leaked && h.history().last().before.toString()==SettingsStore::secretMask
                && h.history().last().after.toString()==SettingsStore::secretMask,"secret changes record the mask only");

        for(int i=0;i<SettingsStore::historyLimit+20;++i) h.setValue("display/significantDigits",i%2?"6":"0");
        u.check(h.history().size()==SettingsStore::historyLimit,"history is bounded");
    }
}
