// gui/settings/viewportsettings.cpp: D-275 Task 10 viewport presentation keys.
#include "settings/viewportsettings.h"
#include "settings/settingsstore.h"

namespace Settings {

namespace {

using Flag=bool ViewPresentation::*;

const QList<QPair<QString,Flag>> &flags()
{
    static const QList<QPair<QString,Flag>> list={
        {"gradientBackground",&ViewPresentation::gradientBackground},{"edgeClasses",&ViewPresentation::edgeClasses},
        {"vertexMarkers",&ViewPresentation::vertexMarkers},{"orientationTint",&ViewPresentation::orientationTint},
        {"xray",&ViewPresentation::xray},{"grid",&ViewPresentation::grid}};
    return list;
}

const QStringList lights={"studio","legacy"};
const QStringList presets={"evolver","fusion","ansys"};

Flag flagFor(const QString &key)
{
    for(const auto &f : flags()) if(key=="viewport/"+f.first) return f.second;
    return nullptr;
}

} // namespace

QStringList presentationKeys()
{
    QStringList keys={"viewport/style","viewport/lighting"};
    for(const auto &f : flags()) keys<<"viewport/"+f.first;
    keys<<"viewport/shrink";
    return keys;
}

QStringList mirroredKeys()
{
    return presentationKeys()<<"viewport/mousePreset"<<"viewport/animateViews";
}

QVariant presentationValue(const ViewPresentation &p,const QString &key)
{
    if(key=="viewport/style") return styleName(p.style);
    if(key=="viewport/lighting") return lights.value(int(p.lighting));
    if(key=="viewport/shrink") return p.shrink;
    if(key=="viewport/mousePreset") return presets.value(int(p.preset));
    if(key=="viewport/animateViews") return p.animate;
    if(const auto field=flagFor(key)) return p.*field;
    return {};
}

bool applyPresentationValue(ViewPresentation &p,const QString &key,const QVariant &value)
{
    const auto before=p;
    if(key=="viewport/style") { if(const auto s=styleFromName(value.toString())) p.style=*s; }
    else if(key=="viewport/lighting") { const int i=lights.indexOf(value.toString());if(i>=0) p.lighting=ViewPresentation::Lighting(i); }
    else if(key=="viewport/shrink") p.shrink=qBound(0.0,value.toDouble(),0.3);
    else if(key=="viewport/mousePreset") { const int i=presets.indexOf(value.toString());if(i>=0) p.preset=ViewPresentation::NavPreset(i); }
    else if(key=="viewport/animateViews") p.animate=value.toBool();
    else if(const auto field=flagFor(key)) p.*field=value.toBool();
    return !(p==before);
}

QString rememberKey(const QString &windowKey)
{
    if(windowKey=="viewport/style") return QStringLiteral("viewport/defaultStyle");
    if(windowKey=="viewport/lighting") return QStringLiteral("viewport/defaultLighting");
    if(windowKey=="viewport/shrink") return QStringLiteral("viewport/defaultShrink");
    if(flagFor(windowKey)) return QStringLiteral("viewport/defaultFlags");
    return {};
}

QVariant rememberedValue(const SettingsStore &store,const QString &windowKey)
{
    const auto key=rememberKey(windowKey);
    if(key.isEmpty()) return {};
    if(key!="viewport/defaultFlags") return store.value(key);
    const auto on=store.value(key).toString().split(',',Qt::SkipEmptyParts);
    return on.contains(windowKey.mid(QStringLiteral("viewport/").size()));
}

void remember(SettingsStore &store,const QString &windowKey,const QVariant &value)
{
    const auto key=rememberKey(windowKey);
    if(key.isEmpty()) return;
    if(key!="viewport/defaultFlags") { store.sync(key,value);return; }
    auto on=store.value(key).toString().split(',',Qt::SkipEmptyParts);
    const auto name=windowKey.mid(QStringLiteral("viewport/").size());
    on.removeAll(name);
    if(value.toBool()) on<<name;
    // Keep the list in the rows' order so equal sets compare equal.
    QStringList ordered;
    for(const auto &f : flags()) if(on.contains(f.first)) ordered<<f.first;
    store.sync(key,ordered.join(','));
}

ViewPresentation fromStore(const SettingsStore &store,ViewPresentation base)
{
    for(const auto &key : mirroredKeys()) applyPresentationValue(base,key,store.value(key));
    return base;
}

void syncFromPresentation(SettingsStore &store,const ViewPresentation &p)
{
    for(const auto &key : mirroredKeys()) store.sync(key,presentationValue(p,key));
}

void loadRemembered(SettingsStore &store)
{
    if(!store.value("viewport/remember").toBool()) return;
    for(const auto &key : presentationKeys()) store.sync(key,rememberedValue(store,key));
}

} // namespace Settings
