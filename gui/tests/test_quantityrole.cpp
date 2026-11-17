#include "unit.h"
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
using namespace Authoring;

// Task 52a: `set QUANTITY role` (src/command.yac SET_ QUANTITY_NAME_ ENERGY_ |
// FIXED_ | CONSERVED_ | INFO_ONLY_) is a typed block, not source-only text.
UNIT_SUITE(quantityRole)
{
    // fe/ellipse-tube-sweep.cmd's form, inside a command body, plus fixed and
    // conserved and a bound element that must stay an attribute set.
    const QByteArray source=
        "stab := { gap_constant := 0; set gap_quant info_only; g 5; set gap_quant energy; gap_constant := 1 }\n"
        "set qq fixed\n"
        "set qq conserved\n"
        "foreach facet ff do { set ff fixed }\n"
        "set facet fixed where id == 1\n";
    const auto imported=importProgramText(source);
    u.check(imported.valid,"set quantity role source imports");
    if(!imported.valid) return;
    QStringList roles; int opaque=0,attributes=0;
    std::function<void(const QVector<Statement> &)> visit=[&](const QVector<Statement> &list) {
        for(const auto &s: list) {
            if(s.kind==Statement::Kind::FixNamed && s.verb=="set") roles<<s.callee+" "+s.spelling;
            opaque+=s.kind==Statement::Kind::Opaque;
            attributes+=s.kind==Statement::Kind::SetAttribute;
            visit(s.body); visit(s.elseBody);
        }
    };
    visit(imported.program.statements);
    u.check(roles==QStringList({"gap_quant info_only","gap_quant energy","qq fixed","qq conserved"}),
            "four typed role blocks: "+roles.join(", "));
    u.check(opaque==0,"no block is kept as source-only text");
    u.check(attributes==2,"set ff fixed and set facet fixed stay element attribute sets");
    const auto emitted=imported.program.emitCommandFile().source;
    u.check(emitted.contains("set gap_quant info_only;") && emitted.contains("set qq conserved"),
            "the role blocks emit the engine form");
    const auto again=importProgramText(emitted);
    QString difference;
    u.check(again.valid && sameProgram(imported.program,again.program,&difference),
            "emitted text reimports to the same program: "+difference);
    QList<Diagnostic> jsonDiagnostics;
    const auto json=ProgramDocument::deserialize(imported.program.serialize(),&jsonDiagnostics);
    u.check(json && sameProgram(imported.program,*json,&difference),"JSON round trip keeps the role: "+difference);
    // A bad role is reported, not emitted.
    auto bad=imported.program;
    std::function<void(QVector<Statement> &)> spoil=[&](QVector<Statement> &list) {
        for(auto &s: list) { if(s.kind==Statement::Kind::FixNamed) s.spelling="pressure"; spoil(s.body); }
    };
    spoil(bad.statements);
    bool reported=false;
    for(const auto &d: bad.validate({},{},"soapfilm")) reported|=d.code=="quantity_role";
    u.check(reported,"an unknown role is a quantity_role diagnostic");
}
