// Editor workspace Task 20: grammar-scoped find and replace (D-238, card G).
#include "unit.h"
#include "ide/fesearch.h"
#include "ide/documentstate.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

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
    {   // FIX-239: a match that reaches into an unchecked scope is not a match.
        SearchOptions code; code.comments=false; SearchOptions notes; notes.declarations=notes.elements=notes.read=false;
        SearchOptions codeRe=code; codeRe.regex=true;
        const QString text="read\nprint angle // note\n// angle\nx /* c */ + angle\n/* open\nin */ angle\n";
        u.check(searchText(text,false,"angle // note",code).isEmpty(),"code into a // comment is excluded without comments");
        u.check(searchText(text,false,"angle // note",all).size()==1,"and found with every scope on");
        u.check(searchText(text,false,"angle // note",notes).isEmpty(),"and excluded with comments alone");
        u.check(searchText(text,false,"x.*angle",codeRe).isEmpty(),"a match around a /* */ comment is excluded without comments");
        u.check(searchText(text,false,"c */ + angle",notes).isEmpty(),"comment into code is excluded with comments alone");
        u.check(searchText(text,false,"in */ angle",notes).isEmpty() && searchText(text,false,"in */ angle",code).isEmpty(),
                "the end of an open comment into code is excluded by either scope");
        u.check(lineNumbers(searchText(text,false,"angle",code))==QList<int>({2,4,6}),"matches entirely in code stay");
        u.check(lineNumbers(searchText(text,false,"angle",notes))==QList<int>({3}),"a match entirely in a comment stays with comments alone");
        const QByteArray bytes="read\r\nprint angle // note\r\nprint angle\r\n"; const QString with=QStringLiteral("theta");
        const auto m=searchText(DocumentState::fromBytes(bytes,"c.fe").text(),false,"angle( // note)?",codeRe,&with);
        u.check(replaceInBytes(bytes,"c.fe",m)=="read\r\nprint angle // note\r\nprint theta\r\n","Replace leaves the excluded comment's bytes alone");
    }
    {   // Several files.
        const QVector<SearchFile> files{{"a.fe","x angle\n",false},{"b.cmd","print angle\n",true},{"c.fe","none\n",false}};
        const auto r=search(files,"angle",all);
        u.check(r.size()==2 && r[0].path=="a.fe" && r[1].path=="b.cmd","files with matches only, in order");
        u.check(r.size()==2 && r[1].matches.value(0).scope==SearchScope::Read,"a .cmd file is read commands");
    }
    {   // F2 (FIX-082): each file's matches carry the digest of the text searched.
        const QVector<SearchFile> files{{"a.fe","x angle\n",false,true},{"b.fe","y angle\n",false}};
        const auto r=search(files,"angle",all);
        u.check(r.size()==2 && r[0].digest==textDigest("x angle\n") && r[0].open && !r[1].open &&
                r[1].digest!=r[0].digest && textDigest("x angle\n")!=textDigest("x angel\n"),
                "matches record the searched text's digest and open state");
    }
    {   // FIX-095: the path manifest counts distinct files, so no pattern hides another.
        QTemporaryDir dir; const QString root=dir.path();
        QDir(root).mkpath("fe"); QDir(root).mkpath("deep/er");
        auto touch=[&](const QString &rel) { QFile f(QDir(root).filePath(rel)); return f.open(QIODevice::WriteOnly) && f.write("x angle\n")==8; };
        bool made=true;
        for(int i=0;i<2000;++i) made=touch(QString("fe/m%1.fe").arg(i,4,10,QChar(u'0'))) && made;
        made=touch("deep/er/sweep.cmd") && made;
        SearchManifest m;
        const QStringList paths=searchPaths(root,QString(),kProjectSearchFileLimit,&m);
        u.check(made && m.complete && m.files==2001 && paths.size()==2001 && paths.last().endsWith("fe/m1999.fe") &&
                paths.filter("sweep.cmd").size()==1,
                QString("2,000 .fe files and one .cmd: every file once, complete (%1 files)").arg(paths.size()));
        const QStringList overlap=searchPaths(root,"*.cmd deep/er/*.cmd fe/m000*.fe *.cmd",kProjectSearchFileLimit,&m);
        u.check(m.complete && overlap.size()==11 && overlap.filter("sweep.cmd").size()==1,
                QString("overlapping filters list each file once (%1)").arg(overlap.size()));
        const QStringList capped=searchPaths(root,"*.cmd *.fe",10,&m);
        u.check(!m.complete && capped.size()==10 && capped.filter("sweep.cmd").size()==1 && m.skipped.value(0).contains("more than 10 files"),
                "a limit marks the manifest incomplete and names itself: "+m.skipped.join("; "));
        SearchManifest dirOnly;
        u.check(searchPaths(root,"fe/*.fe",5,&dirOnly).size()==5 && !dirOnly.complete,"an explicit folder pattern has the same limit");
        for(int i=0;i<2001;++i) made=touch(QString("deep/s%1.cmd").arg(i,4,10,QChar(u'0'))) && made;
        const QStringList scripts=searchPaths(root,"*.cmd",kProjectSearchFileLimit,&m);
        u.check(made && m.complete && scripts.size()==2002,QString("2,001 closed scripts and one more are all listed (%1)").arg(scripts.size()));
    }
}
