#include "unit.h"
#include "../commandhistory.h"
#include "historypolicy.h"
#include <QJsonArray>

UNIT_SUITE(historyPolicy) {
    using namespace HistoryPolicy;
    CommandHistory::Record record;
    record.id=record.group=1;
    record.outcome="ok";
    QJsonObject state{{"redefined_letters",QJsonArray{"r"}}};
    auto mode=[&](QString command,bool single=true,bool live=true) {
        record.command=command;
        return decide(record,single,live,state,state).mode;
    };
    u.check(mode("print 123")==Ignore && mode("list vertices")==Ignore,"simple reports");
    u.check(mode("print 123; scale_limit := 0.123")==Save && mode("list vertices; g")==Save,"compound reports");
    u.check(mode(R"(printf "energy %.17g\n",total_energy)")==Ignore &&
            mode(R"(printf "energy %.17g\n",total_energy; r)")==Save,"standalone energy report");
    u.check(mode("list vertex where id < 4")==Ignore &&
            mode("list vertex where id < callback()")==Save,"literal ID filter");
    u.check(mode(R"(print view_matrix >>> "view.txt")")==Ignore &&
            mode(R"(print view_matrix >>> "view.txt"; r)")==Save,"literal view export");
    u.check(mode("probe_value := 2")==Save && mode("scale_limit := 0.123")==Replay,"assignments");
    u.check(mode("r")==Save && mode("'r'")==Replay && mode("g 2")==Replay,"redefined letter");
    u.check(mode("solve")==Save,"solve of an engine that does not report its name");
    state.insert("second_order",QJsonObject{{"solve_name_taken",false}});
    u.check(mode("solve")==Replay && mode("solve 5")==Replay && mode("solve n")==Save && mode("solve; r")==Save,"solve");
    state.insert("second_order",QJsonObject{{"solve_name_taken",true}});
    u.check(mode("solve")==Save,"a user name solve");
    u.check(mode("g",false)==Save && mode("g",true,false)==Boundary,"prompt and dead engine");
    record.group=0;
    u.check(mode("g")==Save,"wrong group");
    record.group=record.id;
    record.endGeneration=2;
    u.check(mode("g")==Save,"changed generation");
    record.endGeneration=record.generation;
    record.origin="Checkpoint";
    u.check(mode(R"(dump "cube.dmp")")==Ignore && mode(R"(dump "cube.dmp"; r)")==Save,
            "only complete maintenance commands");
    record.origin="Console";
    u.check(mode(R"(dump "cube.dmp")")==Save,"ordinary dump");
    record.stopRequested=true;
    u.check(mode("g")==Save,"Stop");
    record.stopRequested=false;
    record.outcome="error";
    u.check(mode("g")==Save,"failure");
    record.outcome="ok";
    state.insert("detail_truncated",true);
    u.check(mode("g")==Save && mode("print 123")==Save,"truncated detail");
    u.check(!matches(QJsonObject{{"type","string"},{"text","1"}},QJsonObject{{"type","string"},{"text","01"}}) &&
            !matches("1","01","ordinal"),"exact strings and identifiers");
    u.check(matches("1","1.0000000001","volume") && !matches("1","1.00001","volume"),"dump tolerance");
    // FIX-083: Results stay current only over a settled compatible command.
    CommandHistory::Record r;
    r.id=r.group=4;r.outcome="ok";
    auto neutral=[&](QString command,CommandHistory::Kind kind=CommandHistory::Kind::Console,QString origin="Console") {
        r.command=command;r.kind=kind;r.origin=origin;
        return resultsNeutral(r,true);
    };
    u.check(neutral("print 123") && neutral("list vertices") &&
            neutral(R"(dump "s.dmp")",CommandHistory::Kind::SavedState,"History state") &&
            neutral(R"(dump "a.dmp")",CommandHistory::Kind::Action,"Autosave") &&
            neutral("autodisplay on",CommandHistory::Kind::Display,"System"),"compatible transitions");
    u.check(!neutral("g 1") && !neutral(R"(dump "a.dmp")") && !neutral("recalc") &&
            !neutral("print 1; quantity_modulus := 2; recalc") &&
            !neutral(R"(dump "s.dmp"; r)",CommandHistory::Kind::SavedState,"History state") &&
            !neutral("autodisplay off",CommandHistory::Kind::Display,"System"),"unclassified commands");
    r.dependency=CommandHistory::Dependency::Results;
    u.check(neutral("{ fluid_report(); } >>> \"x.txt\"",CommandHistory::Kind::Action,"Fluid Results"),"Results' own read");
    r.outcome="error";u.check(!neutral("print 123"),"failed read");
    r.outcome="ok";r.stopRequested=true;u.check(!neutral("print 123"),"stopped read");
    r.stopRequested=false;r.endGeneration=1;u.check(!neutral("print 123"),"changed generation");
    r.endGeneration=0;r.group=3;u.check(!neutral("print 123"),"grouped input");
    r.group=4;u.check(!resultsNeutral(r,false),"multiple rows");
}
