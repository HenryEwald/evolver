// gui/tests/test_viewportsettings.cpp: D-275 Task 10 viewport presentation keys.
#include "unit.h"
#include "settings/settingsstore.h"
#include "settings/viewportsettings.h"
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>

UNIT_SUITE(viewportSettings)
{
    QTemporaryDir directory;
    const QString ini=directory.filePath("settings.ini");
    {
        // A legacy presentation blob migrates into the default keys.
        auto legacy=ViewPresentation::legacy();legacy.style=ViewPresentation::Style::Wireframe;legacy.grid=true;
        legacy.shrink=0.1;legacy.preset=ViewPresentation::NavPreset::Fusion;
        QSettings seed(ini,QSettings::IniFormat);
        seed.setValue("viewport/presentation",QJsonDocument(legacy.toJson()).toJson(QJsonDocument::Compact));
        seed.sync();
    }
    SettingsStore store(nullptr,ini);
    QSettings disk(ini,QSettings::IniFormat);
    disk.sync();
    u.check(!disk.contains("viewport/presentation"),"legacy blob removed");
    u.check(store.value("viewport/defaultStyle").toString()=="wireframe" && store.value("viewport/defaultLighting").toString()=="legacy"
            && store.value("viewport/defaultFlags").toString()=="grid" && qAbs(store.value("viewport/defaultShrink").toDouble()-0.1)<1e-9
            && store.value("viewport/mousePreset").toString()=="fusion","blob fields become default keys");

    // A new window starts from the remembered values.
    Settings::loadRemembered(store);
    const auto p=Settings::fromStore(store,ViewPresentation::studio());
    u.check(p.style==ViewPresentation::Style::Wireframe && p.lighting==ViewPresentation::Lighting::Legacy && p.grid
            && !p.gradientBackground && p.preset==ViewPresentation::NavPreset::Fusion,"fromStore after loadRemembered");
    u.check(store.history().isEmpty(),"loading remembered values adds no history");

    // Field mapping round trip for every mirrored key.
    bool roundTrip=true;
    auto q=ViewPresentation::studio();
    for(const auto &key : Settings::mirroredKeys()) {
        auto copy=q;
        const auto v=Settings::presentationValue(p,key);
        Settings::applyPresentationValue(copy,key,v);
        if(Settings::presentationValue(copy,key)!=v) roundTrip=false;
    }
    u.check(roundTrip,"presentationValue and applyPresentationValue agree");
    u.check(!Settings::presentationValue(q,"theme").isValid() && Settings::rememberKey("viewport/mousePreset").isEmpty(),
            "other keys are not presentation keys");

    // remember keeps flags in row order and drops the off ones.
    Settings::remember(store,"viewport/xray",true);
    Settings::remember(store,"viewport/gradientBackground",true);
    Settings::remember(store,"viewport/grid",false);
    u.check(store.value("viewport/defaultFlags").toString()=="gradientBackground,xray","flag list order");
    u.check(Settings::rememberedValue(store,"viewport/xray").toBool() && !Settings::rememberedValue(store,"viewport/grid").toBool(),
            "rememberedValue reads the flag list");

    // sync writes without history and only on a change.
    QStringList changed;
    QObject::connect(&store,&SettingsStore::changed,[&](const QString &key,const QVariant &) { changed<<key; });
    Settings::syncFromPresentation(store,p);
    u.check(changed.isEmpty(),"sync of equal values emits nothing");
    auto r=p;r.xray=true;
    Settings::syncFromPresentation(store,r);
    u.check(changed==QStringList{"viewport/xray"} && store.value("viewport/xray").toBool() && store.history().isEmpty(),
            "sync emits one change and records no history");
}
