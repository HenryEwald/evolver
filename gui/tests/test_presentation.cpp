#include "unit.h"
#include "presentation.h"

UNIT_SUITE(navigationPresentation)
{
    const auto legacy=ViewPresentation::legacy();
    u.check(!legacy.showCube && !legacy.showTriad, "Legacy keeps the pre-overlay pixel baseline");
    auto p=ViewPresentation::studio();
    p.preset=ViewPresentation::NavPreset::Ansys;p.animate=false;
    p.home=NamedView{"Home",4,{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}};
    p.views.append(*p.home);
    QStringList warnings;
    u.check(ViewPresentation::fromJson(p.toJson(),&warnings)==p && warnings.isEmpty(), "navigation preferences and named views round trip exactly");
}

UNIT_SUITE(presentationJson)
{
    ViewPresentation p = ViewPresentation::studio();
    p.style = ViewPresentation::Style::HiddenLine; p.shrink = 0.15; p.grid = true;
    p.home = NamedView{"Home", 4, {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
    p.views.append(NamedView{"Side", 4, {0.1,0.2,0.30000000000000004,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}});
    QStringList warnings;
    const ViewPresentation back = ViewPresentation::fromJson(p.toJson(), &warnings);
    u.check(back == p, "round trip is exact");
    u.check(warnings.isEmpty(), "no warnings on a clean round trip");
    u.check(p.toJson().value("views").toArray().at(0).toObject().value("view").toArray().at(2).toString()
            == "0.30000000000000004", "views keep 17 significant digits");

    u.check(ViewPresentation::fromJson(QJsonObject{}, &warnings) == ViewPresentation::studio(),
            "fromJson tolerates a missing object: defaults");
    warnings.clear();
    const auto odd = ViewPresentation::fromJson(QJsonObject{{"style", "toon"}, {"future_key", 3}}, &warnings);
    u.check(odd.style == ViewPresentation::Style::Engine && warnings.size() == 2,
            "fromJson tolerates unknown values and keys with warnings");
    const auto legacy = ViewPresentation::legacy();
    u.check(legacy.lighting == ViewPresentation::Lighting::Legacy && !legacy.gradientBackground &&
            legacy.style == ViewPresentation::Style::Engine, "legacy preset");
    u.check(ViewPresentation::fromJson(QJsonObject{{"shrink", 0.9}}, &warnings).shrink == 0.3,
            "shrink clamps to 0.3");
}
