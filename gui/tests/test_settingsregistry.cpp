// gui/tests/test_settingsregistry.cpp: D-275 setting catalogue checks (plan Task 3).
#include "unit.h"
#include "settings/settingspec.h"
#include "actions.h"
#include "theme.h"
#include <QFile>
#include <QSet>
#include <QTextStream>

namespace {

// Keys that hold data rather than a preference. They stay out of the registry.
bool isDataKey(const QString &key)
{
    static const QStringList exact={"ide/recent","ide/layout","layout/design","workspace/evolve/drawer",
                                    "workspace/evolve/panel","viewport/presentation","tutorials/reduceMotion"};
    static const QStringList prefixes={"ide/bookmarks/","tutorials/progress/","learn/","layout/"};
    if(exact.contains(key)) return true;
    for(const auto &p : prefixes) if(key.startsWith(p)) return true;
    return false;
}

bool covered(const QString &key)
{
    if(Settings::find(key)) return true;
    for(const auto &s : Settings::all())
        if(s.key.endsWith("/*") && key.startsWith(s.key.chopped(1))) return true;
    for(const auto &s : Settings::all()) if(s.legacyKeys.contains(key)) return true;
    return false;
}

} // namespace

UNIT_SUITE(settingsRegistry)
{
    using namespace Settings;
    QSet<QString> categoryIds;
    for(const auto &c : categories()) categoryIds.insert(c.id);
    u.check(categories().size()==15 && categories().first().id=="appearance" && categories().last().id=="startup",
            "fourteen categories in plan order");

    QSet<QString> keys;
    bool unique=true,categoriesKnown=true,choicesValid=true,actionsResolve=true,texts=true,ranges=true;
    for(const auto &s : all()) {
        if(keys.contains(s.key)) { unique=false;u.check(false,"duplicate key "+s.key); }
        keys.insert(s.key);
        if(!categoryIds.contains(s.category)) { categoriesKnown=false;u.check(false,"unknown category for "+s.key); }
        if(s.title.isEmpty() || s.summary.isEmpty()) { texts=false;u.check(false,"title and summary for "+s.key); }
        if(s.type==Type::Choice) {
            bool hasDefault=false;
            for(const auto &c : s.choices) hasDefault|=c.value==s.defaultValue.toString();
            if(s.choices.size()<2 || !hasDefault) { choicesValid=false;u.check(false,"choices and default for "+s.key); }
        }
        if((s.type==Type::Int || s.type==Type::Real) && s.scope!=Scope::Engine &&
           (s.maximum<=s.minimum || s.defaultValue.toDouble()<s.minimum || s.defaultValue.toDouble()>s.maximum)) {
            ranges=false;u.check(false,"range holds the default for "+s.key);
        }
        if(s.scope==Scope::Engine) {
            if(s.actionId.isEmpty() || !Actions::find(s.actionId)) { actionsResolve=false;u.check(false,"action for "+s.key); }
            else if(Actions::find(s.actionId)->summary!=s.summary) { texts=false;u.check(false,"engine summary copied for "+s.key); }
            if(!s.key.startsWith("engine/")) { unique=false;u.check(false,"engine key prefix for "+s.key); }
        }
    }
    u.check(unique,"every key is unique");
    u.check(categoriesKnown,"every category id exists");
    u.check(choicesValid,"every Choice row has two or more choices and a default among them");
    u.check(actionsResolve,"every Engine row's action resolves through Actions::find");
    u.check(texts,"every row has a title and summary; engine summaries match their action");
    u.check(ranges,"every numeric range contains its default");

    // Every Application key the Task 1 census found has a row, except data keys.
    QFile census(QStringLiteral(EVOLVER_SOURCE_ROOT "/planning/gui/validation/settings-baseline/census.csv"));
    u.check(census.open(QIODevice::ReadOnly|QIODevice::Text),"census.csv opens");
    QTextStream in(&census);
    in.readLine();
    int applicationKeys=0;
    while(!in.atEnd()) {
        const auto fields=in.readLine().split(',');
        if(fields.size()<2) continue;
        const QString key=fields[0].trimmed(),scope=fields[1].trimmed();
        if(key.startsWith('(') || key.contains(' ') || !(scope.startsWith("Application") || scope=="Window")) continue;
        QString normal=key;
        if(normal.contains('<')) normal=normal.left(normal.indexOf('<'));
        ++applicationKeys;
        if(isDataKey(normal)) continue;
        u.check(covered(normal),"census key has a registry row: "+key);
    }
    u.check(applicationKeys>=30,"census lists the stored keys");
    for(const auto &key : {"ide/recent","ide/bookmarks/","tutorials/progress/","learn/skills","layout/design",
                           "workspace/evolve/drawer","workspace/evolve/panel","viewport/presentation","ide/layout"})
        u.check(!find(key),QString("data key stays out of the registry: ")+key);

    const auto *gemini=find("console/geminiKey");
    u.check(gemini && gemini->type==Type::Secret && !gemini->exportable,"Gemini key is a secret and not exportable");
    const auto *motion=find("appearance/motion");
    u.check(motion && motion->legacyKeys.contains("tutorials/reduceMotion"),"reduceMotion migrates into appearance/motion");
    u.check(scopeBadge(Scope::Window)=="This window" && scopeIcon(Scope::Engine)=="cpu","scope badge and icon");
    u.check(!inCategory("solver").isEmpty() && !onPage(QStringLiteral("Evolve › Display")).isEmpty(),
            "category and page lookups find rows");

    // Task 19: every icon named by a category, a row, a choice or a scope renders.
    QSet<QString> icons={scopeIcon(Scope::Application),scopeIcon(Scope::Window),scopeIcon(Scope::Engine),scopeIcon(Scope::EngineStartup)};
    for(const auto &c : categories()) icons.insert(c.icon);
    for(const auto &s : all()) {
        if(!s.icon.isEmpty()) icons.insert(s.icon);
        for(const auto &choice : s.choices) if(!choice.icon.isEmpty()) icons.insert(choice.icon);
    }
    for(const auto &name : icons) u.check(!name.isEmpty() && !Theme::icon(name).isNull(),"settings icon renders: "+name);

    // Task 30: Automation, Secret and Action rows are never agent-writable.
    u.check(find("theme") && agentWritable(*find("theme")),"theme is open to the agent");
    for(const auto &s : all())
        if(s.category=="automation" || s.type==Type::Secret || s.type==Type::Action)
            u.check(!agentWritable(s),"not agent-writable: "+s.key);
    u.check(scopeId(Scope::EngineStartup)=="engine_startup" && scopeId(Scope::Application)=="application","scope ids");
}
