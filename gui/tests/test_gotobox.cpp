#include <QTemporaryDir>
// Editor workspace Task 19: Go to anything queries and ranking (D-238,
// mockup card H).
#include "unit.h"
#include "ide/projectindex.h"

#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()).remove(u'\r'):QString();
}
QStringList labels(const QVector<GoToCandidate> &rows)
{
    QStringList out; for(const auto &r:rows) out<<r.label; return out;
}
}

UNIT_SUITE(gotobox)
{
    {
        QTemporaryDir root;
        u.check(root.isValid(),"temporary project");
        if(root.isValid()) {
            for(int i=0;i<501;++i) {
                QFile f(root.filePath(QString::number(i)+".fe"));
                if(!f.open(QIODevice::WriteOnly)) break;
            }
            u.check(ProjectIndex::paths(root.path()).size()==500,"bounded project membership");
        }
        ProjectIndex cache;
        const ProjectIndex::Stamp stamp{QDateTime::currentDateTimeUtc(),12};
        ProjectIndex::Sources files{{"a",stamp},{"b",stamp},{"c",stamp}};
        cache.begin("A",files);
        const auto old=cache.current;
        u.check(!cache.begin("A",files),"duplicate scan coalesced");
        cache.begin("B",files);
        const auto latest=cache.current;
        auto live=files;
        live.remove("b");
        live["c"].second++;
        ProjectIndex::Results results{{"a",{}},{"b",{}},{"c",{}}};
        u.check(cache.finish(latest,results,live) && cache.entries.size()==1 &&
                cache.entries.contains("a"),"deleted and modified sources rejected");
        u.check(!cache.finish(old,results,files) && cache.entries.size()==1,"late root rejected");
        cache.begin("B",live);
        const auto stale=cache.current;
        cache.begin("B",files);
        u.check(!cache.finish(stale,results,live) && cache.pending,"old completion cannot clear pending");
    }
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    GoToSources src;
    src.currentPath="mound.fe"; src.lineCount=int(mound.count(u'\n'))+1;
    src.symbols=symbolCandidates(ix,"mound.fe");
    src.elements=elementCandidates(ix,"mound.fe",mound.split(u'\n'));
    for(const QString &f:{"mound.fe","mound_gravity.cmd","cube.fe","moundtest.fe"}) { GoToCandidate c; c.kind="file"; c.label=f; c.path=f; src.files<<c; }

    {   // Card H.
        const auto rows=goToResults("face 7",src);
        u.check(labels(rows)==QStringList({"face 7","edge 7","vertex 7"}),"face 7 first, then edge 7 and vertex 7: "+labels(rows).join(", "));
        if(rows.size()==3) {
            u.check(rows[0].line==55 && rows[0].detail.startsWith("mound.fe:56"),"face 7 is line 56: "+rows[0].detail);
            u.check(rows[0].detail.contains("13 14 15 16") && rows[0].detail.contains("fixed"),"face 7 shows its edges and fixed");
            u.check(rows[1].detail.contains(QString::fromUtf8("7 → 8")),"edge 7 runs 7 → 8: "+rows[1].detail);
            u.check(rows[2].detail.contains("(1.0, 1.0, 1.0)"),"vertex 7 shows its coordinates as written: "+rows[2].detail);
        }
        u.check(labels(goToResults("f7",src)).value(0)=="face 7","f7 is face 7");
        u.check(labels(goToResults("e 13",src)).value(0)=="edge 13","e 13 is edge 13");
        u.check(labels(goToResults("v 7",src))==QStringList({"vertex 7","edge 7","face 7"}),"v 7 puts vertex 7 first");
    }
    {   // @gogo: the five procedures, gogo first.
        const auto rows=goToResults("@gogo",src);
        u.check(labels(rows)==QStringList({"gogo","gogo2","gogo3","gogo4","gogo5"}),"@gogo finds the 5 procedures: "+labels(rows).join(", "));
        bool procedures=true; for(const auto &r:rows) procedures&=r.kind=="procedure";
        u.check(procedures,"all of them are procedures");
        u.check(labels(goToResults("@WALLT",src)).value(0)=="WALLT" && goToResults("@WALLT",src).value(0).kind=="macro","@WALLT is the macro");
        u.check(labels(goToResults("@",src)).size()==src.symbols.size(),"@ alone lists every symbol of the file");
    }
    {   // Lines, files.
        const auto line=goToResults(":45",src);
        u.check(line.size()==1 && line[0].line==44 && line[0].kind=="line",":45 goes to line 45");
        u.check(goToResults(":9999",src).value(0).line==src.lineCount-1,"a line past the end goes to the last line");
        u.check(labels(goToResults("mnd",src)).value(0)=="mound.fe","plain text ranks file names: "+labels(goToResults("mnd",src)).join(", "));
        u.check(labels(goToResults("mound",src)).mid(0,1)==QStringList({"mound.fe"}),"mound.fe before mound_gravity.cmd and moundtest.fe");
    }
    {   // Ranking: deterministic, and ties keep their order.
        const auto a=goToResults("@go",src), b=goToResults("@go",src);
        u.check(labels(a)==labels(b),"the ranking is stable across runs");
        QVector<GoToCandidate> tie; for(const QString &s:{"abc1","abc2","abc3"}) { GoToCandidate c; c.label=s; tie<<c; }
        const auto r=rankMatches("abc",tie);
        u.check(r.size()==3 && r[0].candidate==0 && r[1].candidate==1 && r[2].candidate==2,"equal scores keep the input order");
        u.check(fuzzyScore(u"fc7",u"face 7")>0 && fuzzyScore(u"xyz",u"face 7")<0,"subsequence match, no match");
        u.check(fuzzyScore(u"face",u"face_tension")>fuzzyScore(u"face",u"surface"),"a word start beats a match inside a word");
        u.check(fuzzyScore(u"FACE",u"face")==fuzzyScore(u"face",u"face"),"matching ignores case");
    }
}
