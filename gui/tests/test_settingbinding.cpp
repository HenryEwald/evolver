// gui/tests/test_settingbinding.cpp: D-275 setting bindings (plan Task 8).
#include "unit.h"
#include "settings/settingbinding.h"
#include "settings/settingsstore.h"
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>

UNIT_SUITE(settingBinding)
{
    QTemporaryDir directory;
    const QString ini=directory.filePath("b.ini");
    {
        QSettings seed(ini,QSettings::IniFormat);
        seed.setValue("ide/math","sideways");      // not a choice
        seed.sync();
    }
    SettingsStore store(nullptr,ini);

    QCheckBox a,b;
    u.check(Settings::bind(&a,"ide/minimap",store) && Settings::bind(&b,"ide/minimap",store),"checkboxes bind");
    u.check(a.isChecked() && b.isChecked(),"a checkbox shows the store's value");
    u.check(a.property("settingKey").toString()=="ide/minimap","binding sets settingKey");
    a.setChecked(false);
    u.check(!b.isChecked() && !store.value("ide/minimap").toBool(),"two checkboxes stay equal one way");
    b.setChecked(true);
    u.check(a.isChecked() && store.value("ide/minimap").toBool(),"and the other way");
    store.setValue("ide/minimap",false);
    u.check(!a.isChecked() && !b.isChecked(),"a store change reaches both");
    u.check(store.history().last().source=="you" && store.history().at(store.history().size()-2).source=="page",
            "control writes carry source page");

    QComboBox math;
    math.addItems({"Off","Preview","Edit"});
    u.check(Settings::bind(&math,"ide/math",store),"a combo binds");
    u.check(math.currentIndex()==1,"a combo with an invalid stored value shows the default");
    math.setCurrentIndex(2);
    u.check(store.value("ide/math").toString()=="edit","a combo without item data writes the choice at its index");
    QComboBox digits;
    digits.addItem("Full","0");digits.addItem("Six","6");digits.addItem("Ten","10");
    Settings::bind(&digits,"display/significantDigits",store);
    u.check(digits.currentIndex()==2,"a combo matches item data");
    digits.setCurrentIndex(1);
    u.check(store.value("display/significantDigits").toString()=="6","a combo writes item data");

    QDoubleSpinBox shrink;shrink.setRange(0,0.3);shrink.setSingleStep(0.05);
    Settings::bind(&shrink,"viewport/shrink",store);
    shrink.setValue(0.15);
    u.check(store.value("viewport/shrink").toDouble()==0.15,"a double spin box writes");
    QSpinBox threads;threads.setRange(0,256);
    Settings::bind(&threads,"engineStartup/threads",store);
    threads.setValue(4);
    u.check(store.value("engineStartup/threads").toInt()==4,"a spin box writes");
    store.setValue("engineStartup/threads",2);
    u.check(threads.value()==2,"a spin box follows the store");

    QAction rail;rail.setCheckable(true);
    Settings::bind(&rail,"workspace/evolve/rail",store);
    rail.setChecked(true);
    u.check(store.value("workspace/evolve/rail").toBool(),"a checkable action writes");

    QActionGroup group(nullptr);
    for(const auto &v : {"0","6","10"}) { auto *x=group.addAction(v);x->setCheckable(true);x->setData(QString(v)); }
    Settings::bind(&group,"display/significantDigits",store);
    u.check(group.checkedAction() && group.checkedAction()->data().toString()=="6","an action group checks the stored choice");
    group.actions().at(2)->trigger();
    u.check(store.value("display/significantDigits").toString()=="10" && digits.currentIndex()==2,
            "an action group writes and other controls follow");
    u.check(group.actions().at(0)->property("settingKey").toString()=="display/significantDigits","group actions carry settingKey");

    QLineEdit path;
    Settings::bind(&path,"engineStartup/commandFile",store);
    path.setText("C:/run.cmd");emit path.editingFinished();
    u.check(store.value("engineStartup/commandFile").toString()=="C:/run.cmd","a line edit writes on editing finished");
    path.clear();emit path.editingFinished();
    u.check(!store.isModified("engineStartup/commandFile"),"clearing a path line edit returns it to the default");
    QLineEdit secret;
    u.check(!Settings::bind(&secret,"console/geminiKey",store),"a secret never binds to a line edit");
    QCheckBox stray;
    u.check(!Settings::bind(&stray,"no/such/key",store),"an unknown key binds nothing");

    {
        QCheckBox temporary;
        Settings::bind(&temporary,"ide/minimap",store);
    }
    store.setValue("ide/minimap",true);
    u.check(a.isChecked(),"a destroyed control unbinds without harm");
}
