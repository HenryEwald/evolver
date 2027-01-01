// gui/tests/test_enginesettings.cpp: D-275 engine settings adapter (plan Task 12).
// The fixture is the stateValues the engine published after loading cube.fe.
#include "unit.h"
#include "settings/enginesettings.h"
#include "settings/settingspec.h"
#include "actions.h"
#include "settings/settingsstore.h"
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QJsonObject cubeState()
{
    QFile file(QStringLiteral(EVOLVER_SOURCE_ROOT "/gui/tests/data/cube-state.json"));
    if(!file.open(QIODevice::ReadOnly)) return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

// What the page control sends for this row and value: the Evolution panel's
// check boxes send state on/off, its value rows send the typed text under the
// action's parameter, the Display panel's periodic controls send mode or depth,
// and its show_trans buttons send the action with no values (evolution.cpp
// toggleRow/extraRow/valueRow, display.cpp runDisplayAction).
QString panelCommand(const Settings::Spec &spec,const QString &text,const QJsonObject &state)
{
    const auto *action=Actions::find(spec.actionId);
    if(!action) return QString();
    QMap<QString,QString> values;
    if(!action->parameters.isEmpty()) {
        const auto id=action->parameters.first().id;
        values.insert(id,text);
    }
    return Actions::prepare(*action,values,state,true).command;
}

QVariant otherValue(const Settings::Spec &spec,const QVariant &published)
{
    using Settings::Type;
    if(spec.type==Type::Bool) return published.isValid()?!published.toBool():true;
    if(spec.type==Type::Int) return published.toString()=="2"?QStringLiteral("3"):QStringLiteral("2");
    if(spec.type==Type::Choice) {
        for(const auto &c : spec.choices) if(c.value!=published.toString()) return c.value;
        return QVariant();
    }
    return published.toString()=="0.25"?QStringLiteral("0.5"):QStringLiteral("0.25");
}

} // namespace

UNIT_SUITE(engineSettings)
{
    using namespace Settings;
    namespace ES=Settings::EngineSettings;
    const auto state=cubeState();
    u.check(!state.isEmpty() && state.value("model_present").toBool(),"cube.fe state fixture loads");

    auto row=[](const QString &actionId) -> const Spec * {
        for(const auto &s : all()) if(s.scope==Scope::Engine && s.actionId==actionId) return &s;
        return nullptr;
    };

    // Published values read from the recorded state.
    const struct { const char *action; QVariant value; } expected[]={
        {"evolve.conjugate_gradient",false},{"evolve.ribiere",true},{"evolve.kraynikpopvertex",true},
        {"evolve.optimize",QStringLiteral("1")},{"evolve.jiggle_temperature",QStringLiteral("0.050000000000000003")},
        {"display.edges",true},{"display.wall_facets",false},{"display.torus_mode",QStringLiteral("default")},
        {"display.transform_depth",QStringLiteral("0")},{"numeric.approx_curv",false}};
    for(const auto &e : expected) {
        const auto *spec=row(e.action);
        const auto got=spec?ES::published(*spec,state):QVariant();
        u.check(spec && got.isValid() && got==e.value,QString("published %1 = %2").arg(e.action,e.value.toString()));
    }
    u.check(row("evolve.gravity") && !ES::published(*row("evolve.gravity"),state).isValid(),
            "gravity constant has no state path: published is null");
    u.check(!ES::published(*row("evolve.conjugate_gradient"),QJsonObject()).isValid(),"no state: published is null");

    // Equal value sends nothing.
    for(const auto &pair : QList<QPair<QString,QVariant>>{{"evolve.conjugate_gradient",false},{"evolve.ribiere",true},
            {"evolve.optimize",QStringLiteral("1")},{"display.edges",true},{"display.transform_depth",QStringLiteral("0")}}) {
        const auto p=ES::prepare(*row(pair.first),pair.second,state,true);
        u.check(p.command.isEmpty() && p.error.startsWith("No change: "),"equal value sends nothing: "+pair.first+" ("+p.error+")");
    }
    // FIX-486: `optimize` also sets the scale mode, so a fixed scale needs it at the same bound.
    {
        auto fixed=state;auto solver=fixed["solver"].toObject();
        solver["scale_mode"]="fixed";fixed["solver"]=solver;
        u.check(ES::prepare(*row("evolve.optimize"),QStringLiteral("1"),fixed,true).command=="optimize 1",
                "a fixed scale: optimize is sent with the bound unchanged");
        u.check(ES::alreadySet("evolve.scale_limit","1","1",fixed) && !ES::alreadySet("evolve.optimize","1","1",QJsonObject()),
                "the bound alone ignores the mode; an unknown mode is not already set");
    }
    // Published precision: a different spelling of the same number is sent, as the panel does.
    u.check(!ES::prepare(*row("evolve.jiggle_temperature"),QStringLiteral("0.05"),state,true).command.isEmpty(),
            "0.05 differs from the published text 0.050000000000000003 and is sent");
    u.check(ES::samePublished("1","1") && !ES::samePublished("1","") && !ES::samePublished("1.0","1"),
            "samePublished compares exact text and never matches an unknown value");

    // A show_trans flip needs a known published value.
    {
        auto bare=state;bare.remove("display");
        const auto p=ES::prepare(*row("display.edges"),false,bare,true);
        u.check(p.command.isEmpty() && p.error.contains("unknown"),"flip with no published value sends nothing");
    }
    // approx_curv can only be switched off.
    {
        const auto p=ES::prepare(*row("numeric.approx_curv"),true,state,true);
        u.check(p.command.isEmpty() && p.error.contains("only switch it off"),"approx_curv on is refused");
        auto on=state;auto numeric=on.value("numeric_settings").toObject();numeric.insert("approx_curv",true);
        on.insert("numeric_settings",numeric);
        u.check(ES::prepare(*row("numeric.approx_curv"),false,on,true).command=="approx_curv off",
                "approx_curv off is sent when published on");
    }
    // Availability is reported with the preparation.
    u.check(!ES::prepare(*row("display.torus_mode"),QStringLiteral("raw_cells"),state,true).capability.usable(),
            "torus mode is unavailable on a non-periodic model");
    u.check(ES::prepare(*row("evolve.conjugate_gradient"),true,state,true).capability.usable(),
            "conjugate gradient is available on cube.fe");

    // Each Engine row prepares the same command as the page control.
    int rows=0;
    for(const auto &spec : all()) {
        if(spec.scope!=Scope::Engine) continue;
        ++rows;
        const auto current=ES::published(spec,state);
        const auto value=otherValue(spec,current);
        if(spec.actionId=="numeric.approx_curv") continue;   // checked above
        const auto mine=ES::prepare(spec,value,state,true);
        const auto panel=panelCommand(spec,ES::valueText(spec,value),state);
        u.check(!mine.command.isEmpty() && mine.command==panel,
                QString("%1 prepares the panel command (%2 vs %3)").arg(spec.key,mine.command,panel));
        u.check(ES::command(spec,value,state)==mine.command,
                QString("%1 command chip equals the prepared command (%2)").arg(spec.key,ES::command(spec,value,state)));
    }
    u.check(rows>=40,QString("engine rows checked: %1").arg(rows));
    // Task 17: the command chip ignores "No change" and availability.
    u.check(ES::command(*row("evolve.conjugate_gradient"),false,state)==
            panelCommand(*row("evolve.conjugate_gradient"),"off",state),
            "chip shows the command for the published value: "+ES::command(*row("evolve.conjugate_gradient"),false,state));
    u.check(ES::command(*row("display.edges"),true,state).isEmpty(),"chip is empty for a flip already at the value");
    u.check(ES::command(*row("numeric.approx_curv"),true,state).isEmpty(),"chip is empty for approx_curv on");
    u.check(!ES::command(*row("display.torus_mode"),QStringLiteral("raw_cells"),state).isEmpty(),
            "chip shows an unavailable action's command");
}

// Plan Task 13: the load-time baseline and Engine history in SettingsStore,
// with a fake sender in place of EngineSettings::send.
UNIT_SUITE(engineBaseline)
{
    QTemporaryDir directory;
    SettingsStore store(nullptr,directory.filePath("settings.ini"));
    const QString key=QStringLiteral("engine/solver.conjugate_gradient");
    const auto loaded=cubeState();
    auto withCg=[&](bool on) {
        auto state=loaded;
        auto solver=state.value("solver").toObject();
        solver.insert("conjugate_gradient",on);
        state.insert("solver",solver);
        return state;
    };
    bool accept=true;
    QList<QVariant> sent;
    store.setEngineSender([&](const Settings::Spec &spec,const QVariant &value,QString *note) {
        if(!accept) { *note=QStringLiteral("busy");return false; }
        if(spec.key==key) sent<<value;
        *note=QStringLiteral("sent");
        return true;
    });

    QJsonObject empty;
    empty.insert("model_present",false);
    store.observeEngineState(empty,"s/0");
    u.check(!store.haveEngineBaseline(),"no baseline before a model is present");
    store.observeEngineState(loaded,"s/1");
    u.check(store.haveEngineBaseline() && store.engineBaseline(key)==QVariant(false) && !store.isModified(key),
            "first complete state takes the baseline");
    u.check(store.value(key)==QVariant(false),"value() serves the published value");

    store.observeEngineState(withCg(true),"s/1");
    u.check(store.isModified(key) && store.history().size()==1 && store.history().last().source=="page"
            && store.history().last().before==QVariant(false) && store.history().last().after==QVariant(true),
            "a panel change is modified and recorded with source page");

    store.reset(key);
    u.check(sent==QList<QVariant>{false},"reset sends the baseline value");
    store.observeEngineState(withCg(false),"s/1");
    u.check(!store.isModified(key) && store.history().size()==2 && store.history().last().source=="reset",
            "the published reset clears modified and is recorded as reset");

    store.undo();
    u.check(sent.size()==2 && sent.last()==QVariant(true) && store.canRedo(),"undo sends the reverse change");
    store.observeEngineState(withCg(true),"s/1");
    u.check(store.history().size()==1 && store.isModified(key),"the undone change adds no entry");
    store.redo();
    store.observeEngineState(withCg(false),"s/1");
    u.check(sent.size()==3 && sent.last()==QVariant(false) && store.history().size()==2 && !store.canRedo(),
            "redo sends the change again without a new entry");

    store.setValue(key,true,"agent");
    store.observeEngineState(withCg(true),"s/1");
    u.check(store.history().size()==3 && store.history().last().source=="agent","setValue names the entry source");

    accept=false;
    store.undo();
    u.check(store.history().size()==3 && !store.canRedo() && store.lastNote()=="busy",
            "a refused send leaves the entry and says why");
    accept=true;

    store.setValue("theme","dark");
    const int before=store.history().size();
    store.observeEngineState(withCg(true),"s/2");
    u.check(store.history().size()==before-3 && store.history().last().key=="theme"
            && store.historyNote()==SettingsStore::engineHistoryEnds,
            "a model load drops Engine entries with a note and keeps the others");
    u.check(store.engineBaseline(key)==QVariant(true) && !store.isModified(key),"a model load takes a new baseline");

    // Task 28: modified rows as commands, and the script text.
    u.check(store.engineChangeCommands(withCg(true)).isEmpty(),"no modified row gives no commands");
    store.observeEngineState(withCg(false),"s/2");
    const auto commands=store.engineChangeCommands(withCg(false));
    u.check(commands==QStringList{"conj_grad off"},"a modified row gives the command that sets its published value: "+commands.join(','));
    const auto *spec=Settings::find(key);
    u.check(spec && Settings::EngineSettings::changeCommand(*spec,true,false,withCg(false))=="conj_grad off"
            && Settings::EngineSettings::changeCommand(*spec,true,true,withCg(true)).isEmpty(),
            "changeCommand prepares against the baseline and gives nothing for no change");
    const auto *clip=Settings::find("engine/display.clip_view");
    QJsonObject flipped=loaded;
    auto display=flipped.value("display").toObject();
    display.insert("clip_view",true);
    flipped.insert("display",display);
    u.check(clip && !Settings::EngineSettings::changeCommand(*clip,false,true,flipped).isEmpty(),
            "a show_trans flip is built from the baseline, not the published value");
    const auto text=Settings::EngineSettings::changeScript({"a 1","b 2"},"cube.fe",QDateTime(QDate(2026,12,14),QTime(9,30)));
    u.check(text=="// Engine settings changed since cube.fe loaded, 2026-12-14 09:30\na 1\nb 2\n","change script text");
    u.check(Settings::EngineSettings::changeScript({},QString(),QDateTime(QDate(2026,1,2),QTime(3,4))).startsWith(
                "// Engine settings changed since the model loaded, 2026-01-02 03:04"),"change script without a model name");
}
