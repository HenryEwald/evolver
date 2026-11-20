// Editor workspace Task 24: the Problems merge, sort and filter (D-238, plan 5.7).
#include "unit.h"
#include "ide/problemsmodel.h"

using namespace Ide;

UNIT_SUITE(problemsmodel)
{
    const QString text="line one\r\nline two\r\nthird line here\r\n";
    QVector<LintIssue> lint;
    lint.append({LintInfo,"IDE-L08","Face labels skip 6.",Range{2,0,2,1},{}});
    lint.append({LintError,"IDE-L01","Unknown edge attribute no_refne.",Range{1,5,1,8},{{"Replace with no_refine",{TextEdit{15,18,"x"}}}}});
    QVector<IndexDiagnostic> imported{{0,"21c-x","importer says no",Range{1,5,1,8}}};
    PreviewOutcome preview; preview.ran=true; preview.accepted=false; preview.seconds=0.42;
    preview.messages.append({"warning","2110","WARNING 2110: Unexpected token: no_refne\n",2});
    preview.messages.append({"error","1132","DATAFILE ERROR 1132: Edge 12: vertex 99 is not defined.",3});
    QVector<EngineMessage> session{{"error","1106","SYNTAX ERROR 1106: Illegal token.",0}};

    const auto all=mergeProblems(text,lint,imported,preview,session);
    u.check(all.size()==6,QString("six problems (%1)").arg(all.size()));
    // Sorted by line, then column, then severity, then source; no place last.
    u.check(all.value(0).range.line==1 && all.value(0).range.column==0 && all.value(0).source==SourceEngine,
            "the engine warning on line 2 (whole line, column 0) comes first");
    u.check(all.value(1).code=="IDE-L01" && all.value(2).code=="21c-x","then the local error before the importer's at the same place");
    u.check(all.value(2).origin==QString::fromUtf8("local · importer"),"the importer's origin");
    u.check(all.value(1).origin==QString::fromUtf8("local · datafile keyword table"),"IDE-L01's origin follows the mockup");
    u.check(all.value(3).severity==LintError && all.value(3).range.line==2 && all.value(3).source==SourceEngine &&
            all.value(3).message=="Preview engine rejected the file at line 3 (engine message shown verbatim in Engine output).",
            "the rejection row follows the mockup: "+all.value(3).message);
    u.check(all.value(3).range.endColumn==15,"an engine row covers its whole line, without the CR");
    u.check(all.value(3).origin==QString::fromUtf8("evolver-engine preview · 0.4 s"),"the preview origin with its time");
    u.check(all.value(3).fixes.size()==1 && all.value(3).fixes[0].first=="Show engine text" && all.value(3).fixes[0].second.isEmpty(),
            "an engine row offers Show engine text");
    u.check(all.value(4).code=="IDE-L08" && all.value(4).severity==LintInfo,"the info on line 3 after the error there");
    u.check(all.value(5).source==SourceSession && all.value(5).range.line==-1,"a session message without a line comes last");
    u.check(all.value(0).message=="Preview engine warning: WARNING 2110: Unexpected token: no_refne","a warning quotes the engine text");

    // Filters by severity and source; session follows the engine toggle.
    const unsigned every=(1u<<LintError)|(1u<<LintWarning)|(1u<<LintInfo);
    u.check(filterProblems(all,1u<<LintError,SourceLocal|SourceEngine).size()==4,"errors only: 4");
    u.check(filterProblems(all,every,SourceLocal).size()==3,"local only: 3");
    u.check(filterProblems(all,every,SourceEngine).size()==3,"engine only (with session): 3");
    u.check(filterProblems(all,1u<<LintInfo,SourceEngine).isEmpty(),"no engine info");

    const auto c=countProblems(all);
    u.check(c.errors==4 && c.warnings==1 && c.infos==1,"counts 4, 1, 1");
    u.check(countsText(c)==QString::fromUtf8("✖ 4  ⚠ 1  ⓘ 1"),"the status text");
    u.check(rejectedLine(preview)==3,"rejected at line 3");

    // Duplicates collapse; an accepted preview lists only its warnings.
    PreviewOutcome ok; ok.ran=true; ok.accepted=true; ok.seconds=0.3;
    ok.messages.append({"warning","2110","WARNING 2110: Unexpected token: no_refne",2});
    const auto twice=mergeProblems(text,lint+lint,{},ok,{});
    u.check(twice.size()==3,QString("a repeated issue appears once (%1)").arg(twice.size()));
    u.check(rejectedLine(ok)==0,"an accepted preview has no rejected line");
    PreviewOutcome died; died.ran=true; died.failure="The disposable engine exited before accepting the candidate";
    const auto lost=mergeProblems(text,{},{},died,{});
    u.check(lost.size()==1 && lost[0].range.line==-1 && lost[0].message.endsWith(died.failure),"a preview that dies says why");
    u.check(mergeProblems(text,{},{},PreviewOutcome{},{}).isEmpty(),"a preview that has not run adds nothing");
}
