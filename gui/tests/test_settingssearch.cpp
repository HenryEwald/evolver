// gui/tests/test_settingssearch.cpp: D-275 settings search (plan Task 7).
#include "unit.h"
#include "settings/settingssearch.h"
#include "settings/settingsstore.h"
#include <QTemporaryDir>

using namespace Settings;

UNIT_SUITE(settingsSearch)
{
    QTemporaryDir directory;
    SettingsStore store(nullptr,directory.filePath("s.ini"));

    const auto dark=search("dark",store,{});
    u.check(!dark.isEmpty() && dark.first().spec->key=="theme","\"dark\" finds Theme first");

    const auto color=search("color",store,{});
    bool writtenColour=false;
    for(const auto &m : color)
        if(m.spec->title.contains("colour",Qt::CaseInsensitive) || m.spec->summary.contains("colour",Qt::CaseInsensitive)) writtenColour=true;
    u.check(writtenColour,"\"color\" finds rows written \"colour\"");

    u.check(search("@modified",store,{}).isEmpty(),"@modified on a fresh store lists nothing");
    store.setValue("theme","dark");
    store.setValue("display/significantDigits","6");
    const auto modified=search("@modified",store,{});
    QStringList keys;for(const auto &m : modified) keys<<m.spec->key;
    u.check(keys==QStringList({"theme","display/significantDigits"}) || keys==QStringList({"display/significantDigits","theme"}),
            "@modified alone lists only modified rows");
    u.check(search("@modified theme",store,{}).size()==1,"filters combine with words");

    const auto theme=search("theme",store,{});
    u.check(!theme.isEmpty() && theme.first().spec->key=="theme" && theme.first().score==100
            && theme.first().titleSpans.value(0)==qMakePair(0,5),"a title prefix scores 100 and its span covers the word");
    bool spansOk=!theme.isEmpty();
    for(const auto &m : theme) {
        for(const auto &s : m.titleSpans)
            if(!m.spec->title.mid(s.first,s.second).startsWith("theme",Qt::CaseInsensitive)
               && !m.spec->title.mid(s.first,s.second).startsWith("dark",Qt::CaseInsensitive)
               && !m.spec->title.mid(s.first,s.second).startsWith("light",Qt::CaseInsensitive)) spansOk=false;
        for(const auto &s : m.summarySpans)
            if(s.first<0 || s.first+s.second>m.spec->summary.size()) spansOk=false;
    }
    u.check(spansOk,"spans point at the matched text");

    u.check(search("theme zzzqqq",store,{}).isEmpty(),"every word must match");
    bool engineOnly=true;const auto engine=search("@engine",store,{});
    for(const auto &m : engine) if(m.spec->scope!=Scope::Engine) engineOnly=false;
    u.check(engineOnly && !engine.isEmpty(),"@engine lists Engine rows only");
    bool restartOnly=true;
    for(const auto &m : search("@restart",store,{})) if(m.spec->scope!=Scope::EngineStartup) restartOnly=false;
    u.check(restartOnly,"@restart lists startup rows only");

    const auto ties=search("",store,{});
    bool ordered=ties.size()==all().size();
    for(int i=0;ordered && i<ties.size();++i) if(ties.at(i).spec!=&all().at(i)) ordered=false;
    u.check(ordered,"ties keep registry order");
}
