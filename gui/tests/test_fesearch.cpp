// Editor workspace Task 20: grammar-scoped find and replace (D-238, card G).
#include "unit.h"
#include "ide/fesearch.h"
#include "ide/documentstate.h"

#include <QFile>

using namespace Ide;

namespace {
QByteArray readBytes(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
QList<int> lineNumbers(const QVector<SearchMatch> &m)
{
    QList<int> out; for(const auto &x:m) out<<x.line+1; return out;
}
QString joined(const QList<int> &l) { QStringList s; for(int i:l) s<<QString::number(i); return s.join(','); }
}

UNIT_SUITE(fesearch)
{
    const QString mound=DocumentState::fromBytes(readBytes("mound.fe"),"mound.fe").text();
    SearchOptions all;
    {   // Card G: `angle` everywhere, then without comments.
        const auto every=searchText(mound,false,"angle",all);
        u.check(lineNumbers(every).contains(3) && lineNumbers(every).contains(68),"with comments: the comment lines 3 and 68 match: "+joined(lineNumbers(every)));
        SearchOptions noComments; noComments.comments=false;
        const auto code=searchText(mound,false,"angle",noComments);
        u.check(lineNumbers(code)==QList<int>({5,9,69,72,75,78}),"without comments: lines 5, 9, 69, 72, 75, 78: "+joined(lineNumbers(code)));
        bool scopes=true;
        for(const auto &m:code) scopes&=(m.line<60?m.scope==SearchScope::Declarations:m.scope==SearchScope::Read);
        u.check(scopes,"header matches are declarations and read matches are read commands");
        int commentsOnLine5=0; for(const auto &m:every) if(m.line==4 && m.scope==SearchScope::Comments) ++commentsOnLine5;
        u.check(commentsOnLine5==1,"line 5 has one match in code and one in its comment");
        SearchOptions onlyRead; onlyRead.declarations=onlyRead.elements=onlyRead.comments=false;
        u.check(lineNumbers(searchText(mound,false,"angle",onlyRead))==QList<int>({69,72,75,78}),"the read scope alone");
        SearchOptions onlyElements; onlyElements.declarations=onlyElements.read=onlyElements.comments=false;
        const auto fixed=searchText(mound,false,"fixed",onlyElements);
        bool rows=!fixed.isEmpty(); for(const auto &m:fixed) rows&=m.line>=18 && m.line<60;
        u.check(rows,"fixed in element rows only");
    }
    {   // Case and whole word.
        SearchOptions cs; cs.caseSensitive=true;
        u.check(searchText(mound,false,"PARAMETER",cs).size()==1 && searchText(mound,false,"parameter",cs).isEmpty(),"case-sensitive");
        SearchOptions word; word.wholeWord=true;
        u.check(searchText(mound,false,"gogo",word).size()==1,"whole word gogo is only the procedure gogo");
        u.check(searchText(mound,false,"gogo",all).size()==5,"gogo as text is in all five procedure names");
    }
    {   // A regex group replace.
        SearchOptions re; re.regex=true;
        const QString with=QStringLiteral("run_\\1");
        const auto m=searchText(mound,false,"gogo(\\d)",re,&with);
        u.check(m.size()==4 && m[0].replacement=="run_2" && m[3].replacement=="run_5","gogo(\\d) -> run_\\1 gives run_2..run_5");
        const QString dollar=QStringLiteral("$1x");
        u.check(searchText(mound,false,"gogo(\\d)",re,&dollar).value(0).replacement=="2x","$1 inserts the group too");
        const QString text=applyEdits(mound,replaceEdits(m));
        u.check(text.contains("run_2 := {") && !text.contains("gogo2"),"the edits replace every match");
        QString error;
        u.check(searchText(mound,false,"gogo(",re,nullptr,&error).isEmpty() && !error.isEmpty(),"an invalid pattern reports its error");
        u.check(expandReplacement("a\\\\b\\1",{"all","G"})=="a\\bG","\\\\ is a backslash");
    }
    {   // A CRLF file is rewritten only at its matches.
        const QByteArray crlf="PARAMETER angle = 90\r\n// angle here\r\nread\r\ngo := { angle := 45 }\r\n";
        const QString text=DocumentState::fromBytes(crlf,"crlf.fe").text();
        const QString theta=QStringLiteral("theta");
        SearchOptions noComments; noComments.comments=false;
        const auto m=searchText(text,false,"angle",noComments,&theta);
        bool ok=false;
        const QByteArray out=replaceInBytes(crlf,"crlf.fe",m,&ok);
        u.check(ok && m.size()==2,"two code matches in the CRLF file");
        u.check(out=="PARAMETER theta = 90\r\n// angle here\r\nread\r\ngo := { theta := 45 }\r\n","CRLF kept, the comment untouched: "+QString::fromLatin1(out.toPercentEncoding()));
        const QByteArray mixed="a angle\nb angle\r\n";
        const auto mm=searchText(DocumentState::fromBytes(mixed,"m.fe").text(),false,"angle",all,&theta);
        u.check(replaceInBytes(mixed,"m.fe",mm)=="a theta\nb theta\r\n","mixed newlines stay per line");
        // F3 (FIX-085): a replacement the legacy encoding cannot store leaves the bytes alone.
        const QByteArray legacy="// caf\xE9\nPARAMETER angle = 90\n";
        const QString wide=QString::fromUtf8("\xC4\x80ngle");
        const auto lm=searchText(DocumentState::fromBytes(legacy,"l.fe").text(),false,"angle",noComments,&wide);
        bool legacyOk=true; QString failure;
        const QByteArray kept=replaceInBytes(legacy,"l.fe",lm,&legacyOk,&failure);
        u.check(lm.size()==1 && !legacyOk && kept==legacy && failure.contains("U+0100"),
                "an unstorable replacement is refused and the file kept: "+failure);
    }
    {   // Several files.
        const QVector<SearchFile> files{{"a.fe","x angle\n",false},{"b.cmd","print angle\n",true},{"c.fe","none\n",false}};
        const auto r=search(files,"angle",all);
        u.check(r.size()==2 && r[0].path=="a.fe" && r[1].path=="b.cmd","files with matches only, in order");
        u.check(r.size()==2 && r[1].matches.value(0).scope==SearchScope::Read,"a .cmd file is read commands");
    }
}
