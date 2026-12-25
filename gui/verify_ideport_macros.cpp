// 21e gate: datafile macros and startup file references.
//
// Through the Editor (D-238 Task 34, ide-port-macros; formerly the Author,
// Declarations and Model settings docks), its preview engine and the plain
// CLI (bin/evolver.exe -p1):
//   1. the lexer rules the importer follows are measured on a fixture
//      (redefinition, nested macros rescanned at the use, a backslash
//      continuation, comments, case): every use's expansion is what the CLI
//      reads, shown by the text with each use replaced by its expansion
//      (and the #define lines removed) loading with the same values; the
//      spellings the lexer refuses (#DEFINE, `# define`: error 3681) and a
//      macro that expands to itself (the CLI never finishes) are refused;
//   2. fe/mound.fe, fe/sphere.fe and fe/tankex.fe: the Editor's index lists
//      every macro; their expanded text loads in the CLI with the same counts
//      and energy, at load and after `g 5`; a formula that uses a macro says
//      which one;
//   3. a replacement typed on a #define line in the Editor changes only its
//      bytes; the edited file and its expansion load in the CLI with the
//      same energy (a changed one), and Undo restores the opened bytes;
//   4. keep_macros and keep_originals are settings (one header line each;
//      CLI: keep_originals keeps vertex 11 as the datafile's, keep_macros
//      keeps a macro for commands); deleting either line is one edit;
//   5. load_library is a setting whose file is named and resolved; the
//      Editor's preview engine refuses it (error 5904), this engine reporting
//      no dynamic_libraries capability; parameter_file resolves its file or
//      names why not (CLI: loads, or error 1356), and the preview engine,
//      run in the document's folder, accepts or refuses it the same way;
//   6. help: the Editor's manual index has the macro, load_library and
//      parameter_file sections;
//   7. the 25 sample datafiles are imported again: no source-only region
//      of data.macros or data.startup_program; each file with macros loads
//      expanded in the CLI with the same counts and energy.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feindex.h"
#include "ide/manualindex.h"
#include "ide/problemsmodel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

#include <algorithm>
#include <functional>

using namespace Authoring;

namespace {

// The `21e ` lines a CLI session printed, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21e ")) lines<<line;
    }
    return lines;
}

// The text as the lexer reads it: each use replaced by a space and its
// expansion, each #define line by a comment.
QByteArray expanded(const SourceDocument &imported)
{
    struct Cut { qsizetype begin,end; QByteArray text; };
    QVector<Cut> cuts;
    for(const auto &macro:imported.macros()) {
        cuts.append({macro.source.byteBegin,macro.source.byteEnd,"// macro "+macro.name.toUtf8()+" expanded"});
        for(const auto &use:macro.uses)
            if(!use.inMacro) cuts.append({use.source.byteBegin,use.source.byteEnd," "+use.expansion.toUtf8()});
    }
    std::sort(cuts.begin(),cuts.end(),[](const Cut &a,const Cut &b) { return a.begin>b.begin; });
    auto bytes=imported.sourceBytes();
    for(const auto &cut:cuts) bytes.replace(cut.begin,cut.end-cut.begin,cut.text);
    return bytes;
}

// `after` is `before` with one run of bytes inserted; that run, or nothing.
std::optional<QByteArray> insertion(const QByteArray &before,const QByteArray &after)
{
    if(after.size()<=before.size()) return std::nullopt;
    qsizetype prefix=0;
    while(prefix<before.size() && before[prefix]==after[prefix]) ++prefix;
    const qsizetype extra=after.size()-before.size();
    if(after.mid(prefix+extra)!=before.mid(prefix)) return std::nullopt;
    return after.mid(prefix,extra);
}

bool macroRow(const QString &row) { return row=="data.macros" || row=="data.startup_program"; }

}

int verifyIdePortMacros(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    // The CLI runs in the file's directory with EVOLVERPATH = fe;doc.  A run
    // that does not finish in `limit` ms is killed (a macro that expands to
    // itself); its first 4 KB are kept.
    auto cli=[&](const QString &file,const QStringList &commands,QByteArray *all=nullptr,int limit=180000,
                 bool *finished=nullptr) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setWorkingDirectory(QFileInfo(file).absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",QFileInfo(file).fileName()});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        QByteArray out;
        QElapsedTimer elapsed; elapsed.start();
        bool done=false;
        while(!(done=process.waitForFinished(100)) && elapsed.elapsed()<limit) {
            out+=process.readAllStandardOutput()+process.readAllStandardError();
            if(out.size()>(1<<20)) out=out.left(1<<20);
        }
        if(!done) { process.kill(); process.waitForFinished(5000); }
        out+=process.readAllStandardOutput()+process.readAllStandardError();
        if(finished) *finished=done;
        if(all) *all=out;
        writePath(evidence("cli/"+QFileInfo(file).completeBaseName()+".txt"),done?out:out.left(4096));
        return markedLines(out);
    };
    const auto countsLine=QStringLiteral("printf \"21e counts %g %g %g %g %.15g\\n\", vertex_count, edge_count, "
                                         "facet_count, body_count, total_energy");
    const auto energyLine=QStringLiteral("printf \"21e energy %.15g\\n\", total_energy");

    check(readPath("planning/gui/validation/21d-aliases/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21d gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    shell.confirmDiscard=[&](const QString &) { return true; };
    for(const auto &sub: {"in","out","cli"}) { QDir(evidence(sub)).removeRecursively(); QDir().mkpath(evidence(sub)); }
    // D-238 Task 34: the Author, Declarations and Model settings docks are
    // removed; their edits are text typed in the Editor, and Preview is the
    // Editor's preview engine.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    auto previewOf=[&](int doc) {
        ws->validateNow(doc);
        wait([&] { return !ws->previewRunning(doc); },60000);
        return ws->previewOutcome(doc);
    };
    auto codes=[](const Ide::PreviewOutcome &o) {
        QStringList out; for(const auto &m: o.messages) out<<m.code; return out.join(",")+" "+o.failure;
    };

    const auto cube=readPath("fe/cube.fe");
    const QByteArray nl=cube.contains("\r\n")?"\r\n":"\n";
    auto lines=[&](QByteArray text) { return text.replace("\n",nl); };
    auto replaced=[&](QByteArray text,const QByteArray &from,const QByteArray &to) {
        const auto a=lines(from),b=lines(to);
        return text.count(a)==1?text.replace(a,b):QByteArray();
    };

    // ---- 1. the lexer rules -----------------------------------------------------------------
    {
        auto rules=replaced(cube,"vertices\n",
            "// 21e rules: redefinition, nesting, continuation, comments, case\n"
            "#define SIDE 2\n"
            "#define HALF (SIDE/2) // a comment is not part of the replacement\n"
            "#define VOL SIDE*HALF\n"
            "#define side 5\n"
            "parameter pp = HALF\n"
            "#define SIDE (2 /* two */ + \\\n"
            "   1)\n\nvertices\n");
        for(const auto &z: {"5  0.0 0.0 1.0\n","6  1.0 0.0 1.0\n","7  1.0 1.0 1.0\n","8  0.0 1.0 1.0\n"}) {
            const QByteArray from(z);
            QByteArray to=from; to.replace("1.0\n","SIDE\n");
            rules=replaced(rules,from,to);
        }
        rules=replaced(rules,"  volume 1\n","  volume VOL\n");
        const auto file=evidence("in/rules.fe");
        writePath(file,rules);
        const auto imported=SourceDocument::importRoot(rules,file);
        QStringList listed;
        for(const auto &macro:imported.macros()) {
            QStringList uses;
            for(const auto &use:macro.uses) uses<<QString::number(use.source.byteBegin)+(use.inMacro?"(in macro)":"")+
                                                   "="+use.expansion;
            listed<<macro.name+" := "+macro.body+" uses "+uses.join(", ");
        }
        log<<"rules: valid "<<imported.currentTextValid()<<"; "<<listed.join("; ")<<'\n';
        auto useOf=[&](const QString &name,int index) {
            QStringList all;
            for(const auto &macro:imported.macros()) if(macro.name==name)
                for(const auto &use:macro.uses) if(!use.inMacro) all<<use.expansion;
            return all.value(index);
        };
        const auto &macros=imported.macros();
        check(!rules.isEmpty() && imported.currentTextValid() && macros.size()==5 && imported.opaqueRegions().isEmpty() &&
              macros[4].name=="SIDE" && macros[4].redefines==0 && macros[4].body=="(2 + 1)" &&
              macros[1].body=="(SIDE/2)" && useOf("HALF",0)=="( 2/2)" && useOf("SIDE",0)=="(2 + 1)" &&
              useOf("VOL",0)=="(2 + 1)* ( (2 + 1)/2)" && macros[3].uses.isEmpty(),
              "rules: the fixture imports with 5 macro records and no source-only region; the replacement drops the // "
              "comment and joins the continuation (SIDE := (2 + 1)); `side` is another macro (case-sensitive, unused); "
              "a use reads the latest earlier definition, rescanned there (pp = HALF reads ( 2/2), the body's VOL "
              "reads (2 + 1)* ( (2 + 1)/2)): "+listed.join("; "));
        const auto plain=expanded(imported);
        const auto plainFile=evidence("in/rules-expanded.fe");
        writePath(plainFile,plain);
        const QString values="printf \"21e rules %g %g %g\\n\", pp, vertex[5].z, body[1].target";
        const auto a=cli(file,{countsLine,values}),b=cli(plainFile,{countsLine,values});
        log<<"rules CLI macros "<<a.join(" | ")<<"; expanded "<<b.join(" | ")<<'\n';
        check(a.size()==2 && a==b && a.value(1)=="21e rules 1 3 4.5",
              "rules: the CLI reads pp = 1, vertex 5 z = 3 and volume 4.5, and the text with each use replaced by the "
              "importer's expansion (in/rules-expanded.fe, no #define) loads with the same counts, energy and values: "+
                  a.join(" | "));
        // The lexer's refusals.
        const auto upper=replaced(cube,"vertices\n","#DEFINE SIDE 2\n\nvertices\n");
        const auto spaced=replaced(cube,"vertices\n","# define SIDE 2\n\nvertices\n");
        writePath(evidence("in/upper.fe"),upper); writePath(evidence("in/spaced.fe"),spaced);
        QByteArray outUpper,outSpaced;
        cli(evidence("in/upper.fe"),{countsLine},&outUpper); cli(evidence("in/spaced.fe"),{countsLine},&outSpaced);
        const auto importUpper=SourceDocument::importRoot(upper),importSpaced=SourceDocument::importRoot(spaced);
        check(!importUpper.currentTextValid() && importUpper.diagnostics().value(0).code=="illegal_directive" &&
              !importSpaced.currentTextValid() && importSpaced.diagnostics().value(0).code=="illegal_directive" &&
              outUpper.contains("ERROR 3681") && outSpaced.contains("ERROR 3681"),
              "rules: #DEFINE (the manual's spelling) and `# define` are refused by the CLI (ERROR 3681: Illegal # "
              "directive) and by the importer ("+importUpper.diagnostics().value(0).message+")");
        auto endless=replaced(cube,"vertices\n","#define SIDE (SIDE+1)\n\nvertices\n");
        endless=replaced(endless,"5  0.0 0.0 1.0\n","5  0.0 0.0 SIDE\n");
        writePath(evidence("in/endless.fe"),endless);
        QByteArray outEndless; bool finished=true;
        cli(evidence("in/endless.fe"),{countsLine},&outEndless,5000,&finished);
        const auto importEndless=SourceDocument::importRoot(endless);
        log<<"endless: CLI finished "<<finished<<", "<<outEndless.count("DATAFILE ERROR 2105")<<" errors 2105 in the kept output\n";
        check(finished && outEndless.contains("DATAFILE ERROR 2105") &&
              outEndless.contains("Too many errors in datafile. Aborting.") &&
              !importEndless.currentTextValid() &&
              importEndless.diagnostics().value(0).code=="macro_recursive",
              "rules: the 2.70a CLI rejects the recursive datafile macro and stops at its error limit, "
              "and the importer refuses it: "+
                  importEndless.diagnostics().value(0).message);
    }

    // ---- 2./3. the three sample files --------------------------------------------------------
    struct Sample { QString file; QString macro; QString body; QString replacement; };
    const QVector<Sample> samples={
        {"fe/mound.fe","WALLT","(-cos(angle*pi/180))","(-cos(60*pi/180))"},
        {"fe/sphere.fe","WALLT","cos(angle*pi/180)","cos(30*pi/180)"},
        {"fe/tankex.fe","RHO","1.00","2.00"}};
    for(const auto &sample:samples) {
        const QString tag=QFileInfo(sample.file).fileName()+": ";
        const auto original=readPath(sample.file);
        const auto input=evidence("in/"+QFileInfo(sample.file).fileName());
        writePath(input,original);
        const auto imported=SourceDocument::importRoot(original,input);
        QStringList rows,unused;
        for(const auto &region:imported.opaqueRegions()) if(macroRow(region.coverageId)) rows<<region.label;
        for(const auto &macro:imported.macros()) if(macro.uses.isEmpty()) unused<<macro.name;
        QString why;
        const auto editedFile=evidence("out/"+QFileInfo(sample.file).fileName());
        writePath(editedFile,original);
        const int doc=IdePort::open(shell,editedFile,&why);
        Ide::FeEditor *ed=ws->editorAt(doc);
        // The Editor's index (its Outline) lists every macro.
        QElapsedTimer indexed; indexed.start();
        while(!ws->indexAt(doc) && indexed.elapsed()<10000) QTest::qWait(20);
        QStringList listed;
        if(const auto *ix=ws->indexAt(doc))
            for(const auto &symbol: ix->symbols) if(symbol.kind==Ide::SymbolKind::Macro && !listed.contains(symbol.name)) listed<<symbol.name;
        QStringList names; for(const auto &macro:imported.macros()) if(!names.contains(macro.name)) names<<macro.name;
        log<<tag<<"Editor macros "<<listed.join(", ")<<'\n';
        check(ed && imported.currentTextValid() && rows.isEmpty() && unused.isEmpty() && listed==names,
              tag+QString("imports with %1 macro(s), none source-only, each used; the Editor's index lists every macro "
                          "(%2)").arg(imported.macros().size()).arg(listed.join(", ")));
        if(!ed) continue;
        const auto plain=expanded(imported);
        const auto plainFile=evidence("in/"+QFileInfo(sample.file).completeBaseName()+"-expanded.fe");
        writePath(plainFile,plain);
        const QStringList commands{countsLine,"g 5",energyLine};
        const auto a=cli(input,commands),b=cli(plainFile,commands);
        log<<tag<<"CLI macros "<<a.join(" | ")<<"; expanded "<<b.join(" | ")<<'\n';
        check(a.size()==2 && a==b,tag+"the CLI loads the file and its expansion (no #define) with the same counts and "
                                      "energy, at load and after g 5: "+a.join(" | "));
        // 3. the replacement edit, typed on the #define line.
        int index=-1;
        for(int row=0;row<imported.macros().size();++row) if(imported.macros()[row].name==sample.macro) index=row;
        const auto macro=imported.macros().value(index);
        auto expected=original;
        expected.replace(macro.bodySource.byteBegin,macro.bodySource.byteEnd-macro.bodySource.byteBegin,
                         sample.replacement.toUtf8());
        bool edited=false;
        {
            const QString text=ed->text();
            const qsizetype define=text.indexOf(QRegularExpression("(?m)^#define\\s+"+QRegularExpression::escape(sample.macro)+"\\b"));
            const qsizetype lineEnd=text.indexOf('\n',define);
            const qsizetype body=define<0?-1:text.indexOf(sample.body,define);
            edited=body>0 && body<lineEnd &&
                   ed->applyTextEdits({Ide::TextEdit{body,body+sample.body.size(),sample.replacement}});
        }
        const auto after=IdePort::bytes(shell,doc);
        if(after!=expected) {
            writePath(evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-got.fe"),after);
            writePath(evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-expected.fe"),expected);
        }
        check(index>=0 && edited && after==expected &&
              SourceDocument::importRoot(after,editedFile).macros().value(index).body==sample.replacement,
              tag+sample.macro+"'s replacement "+sample.body+" typed as "+sample.replacement+
                  " on its #define line changes only those bytes (one Editor edit)");
        check(ws->save(doc,&why) && readPath(editedFile)==after,tag+"Save writes the edited text "+why);
        const auto editedImport=SourceDocument::importRoot(after,editedFile);
        const auto editedPlainFile=evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-expanded.fe");
        writePath(editedPlainFile,expanded(editedImport));
        const auto c=cli(editedFile,commands),d=cli(editedPlainFile,commands);
        log<<tag<<"CLI edited "<<c.join(" | ")<<"; edited expanded "<<d.join(" | ")<<'\n';
        check(c.size()==2 && c==d && a.size()==2 && c[1]!=a[1],
              tag+"the CLI loads the edited file and its expansion with the same counts and energy, at load and "
                  "after g 5 ("+c.join(" | ")+"); the edit changed the evolved energy (was "+a.value(1)+")");
        while(ed->isUndoAvailable()) ed->undo();
        check(IdePort::bytes(shell,doc)==original,tag+"Undo back to Open restores the opened bytes");
        ed->setModified(false);
        // The binding: a declaration field that uses a macro says so.
        if(sample.file.endsWith("tankex.fe")) {
            EditorDocument document;
            document.openSource(original,input,&why);
            const Constraint *wall=nullptr;
            for(const auto &item:document.model().constraints) if(item.sourceLabel=="2") wall=&item;
            QString said;
            // 21j: the integrands are fields too, so their macros (wstuff,
            // vstuff, gstuff) are bindings of the constraint as well; the
            // formula's is the one on the `formula` field.
            if(wall) for(const auto &dg:document.report().diagnostics)
                if(dg.authorId==wall->authorId && dg.code=="macro_binding" && dg.field=="formula") said=dg.message;
            const auto bindings=wall?document.macroBindings(wall->authorId):QVector<EditorDocument::MacroBinding>();
            QStringList bound;
            for(const auto &bd:bindings) if(!bound.contains(bd.name)) bound<<bd.name;
            log<<tag<<"binding: "<<said<<"; constraint 2 uses "<<bound.join(", ")<<'\n';
            check(wall && wall->formula.contains("TR") && bound.contains("TR") && bound.contains("wstuff") &&
                  said.contains("'TR' is datafile macro TR = 1.00 (line 25)") && said.contains("read as 1.00"),
                  tag+"constraint 2's formula "+(wall?wall->formula:QString())+" says what TR is: "+said);
        }
    }

    // ---- 4. keep_macros and keep_originals -----------------------------------------------------
    {
        QByteArray body=cube;
        body=replaced(body,"vertices\n","keep_macros\nkeep_originals\n#define TOP 1.0\n\nvertices\n");
        // Vertices 11..18: without keep_originals the engine renumbers them.
        for(int v=8;v>=1;--v) {
            const auto from=QByteArray::number(v)+"  ";
            const auto at=body.indexOf(lines("\n")+from,body.indexOf("vertices"));
            if(at>=0) body.replace(at+nl.size(),from.size(),QByteArray::number(v+10)+"  ");
        }
        const auto edges=body.indexOf("edges"),faces=body.indexOf("faces");
        auto edgeText=body.mid(edges,faces-edges);
        static const QRegularExpression pair("^(\\d+\\s+)(\\d+)(\\s+)(\\d+)",QRegularExpression::MultilineOption);
        QString edgeString=QString::fromUtf8(edgeText);
        QString rewritten; qsizetype last=0;
        auto it=pair.globalMatch(edgeString);
        while(it.hasNext()) {
            const auto m=it.next();
            rewritten+=edgeString.mid(last,m.capturedStart()-last)+m.captured(1)+QString::number(m.captured(2).toInt()+10)+
                       m.captured(3)+QString::number(m.captured(4).toInt()+10);
            last=m.capturedEnd();
        }
        rewritten+=edgeString.mid(last);
        body.replace(edges,faces-edges,rewritten.toUtf8());
        body=replaced(body,"15  0.0 0.0 1.0\n","15  0.0 0.0 TOP\n");
        const auto file=evidence("in/settings.fe");
        writePath(file,body);
        const auto imported=SourceDocument::importRoot(body,file);
        const auto &settings=imported.document().settings;
        const QString values="printf \"21e settings %g %g\\n\", vertex[11].x, TOP";
        const auto a=cli(file,{countsLine,values});
        log<<"settings: valid "<<imported.currentTextValid()<<" keep_macros "<<settings.keepMacros<<" keep_originals "
           <<settings.keepOriginals<<"; CLI "<<a.join(" | ")<<'\n';
        check(imported.currentTextValid() && settings.keepMacros && settings.keepOriginals &&
              imported.opaqueRegions().isEmpty() && a.value(1)=="21e settings 0 1",
              "settings: keep_macros and keep_originals import as Model settings with no source-only region; the CLI "
              "keeps datafile vertex 11 as vertex 11 (x = 0) and TOP usable in a command (1): "+a.join(" | "));
        QString why;
        const auto copy=evidence("out/settings-editor.fe");
        writePath(copy,body);
        const int doc=IdePort::open(shell,copy,&why);
        Ide::FeEditor *ed=ws->editorAt(doc);
        check(ed && IdePort::bytes(shell,doc)==body,"settings: the Editor opens the fixture with its exact bytes "+why);
        const bool cleared=ed && IdePort::patch(shell,doc,"keep_originals\n",QString());
        const auto without=IdePort::bytes(shell,doc);
        auto expected=body; expected.replace(lines("keep_originals\n"),"");
        const auto withoutFile=evidence("out/settings-no-originals.fe");
        writePath(withoutFile,without);
        const auto b=cli(withoutFile,{countsLine,values});
        log<<"settings: CLI "<<b.join(" | ")<<'\n';
        check(cleared && without==expected && !SourceDocument::importRoot(without,withoutFile).document().settings.keepOriginals &&
              b.value(1)=="21e settings 0.5 1" && b.value(0)==a.value(0),
              "settings: deleting the keep_originals line removes only it; the CLI then renumbers (vertex 11 is a "
              "facet centre, x = 0.5) with the same counts and energy: "+b.join(" | "));
        if(ed) ed->undo();
        check(IdePort::bytes(shell,doc)==body,"settings: Undo writes the line back where it was");
        const bool noKeep=ed && IdePort::patch(shell,doc,"keep_macros\n",QString());
        auto noMacros=body; noMacros.replace(lines("keep_macros\n"),"");
        const auto noMacrosFile=evidence("out/settings-no-keep-macros.fe");
        writePath(noMacrosFile,IdePort::bytes(shell,doc));
        QByteArray out;
        cli(noMacrosFile,{"printf \"21e top %g\\n\", TOP"},&out);
        check(noKeep && IdePort::bytes(shell,doc)==noMacros && out.contains("ERROR 2381"),
              "settings: deleting the keep_macros line removes only it; the CLI then refuses TOP in a command "
              "(ERROR 2381)");
        if(ed) { while(ed->isUndoAvailable()) ed->undo(); ed->setModified(false); }
    }

    // ---- 5. load_library and parameter_file --------------------------------------------------
    {
        const auto library=replaced(cube,"vertices\n","load_library \"nolib.dll\"\n\nvertices\n");
        const auto file=evidence("in/library.fe");
        writePath(file,library);
        const auto imported=SourceDocument::importRoot(library,file);
        QByteArray out;
        cli(file,{countsLine},&out);
        const auto found=resolveEngineFile("nolib.dll","load_library",evidence("in"),evolverPath);
        check(imported.currentTextValid() && imported.opaqueRegions().isEmpty() &&
              imported.document().settings.loadLibraries==QStringList{"nolib.dll"} &&
              imported.startupFiles().size()==1 && imported.startupFiles()[0].kind=="load_library" &&
              found.path.isEmpty() && found.why.contains("nolib.dll") && out.contains("ERROR 2204"),
              "load_library: imports as a Model setting and a startup file record with no source-only region; the file "
              "is not found ("+found.why+"); the CLI stops with DATAFILE ERROR 2204 (not compiled for dynamic load "
              "libraries)");
        QString why;
        const auto refusal=shell.dynamicLibraryRefusal();
        const int doc=IdePort::open(shell,file,&why);
        const auto outcome=doc>=0?previewOf(doc):Ide::PreviewOutcome{};
        log<<"load_library: Editor preview accepted "<<outcome.accepted<<" ("<<codes(outcome)<<")\n";
        check(!refusal.isEmpty() && outcome.ran && !outcome.accepted && codes(outcome).contains("5904"),
              "load_library: the session engine reports no dynamic_libraries capability ("+refusal+"), and the "
              "Editor's preview engine refuses the file with error 5904 (--data-only loads no library) before the session sees it");
        auto expected=library; expected.replace(lines("load_library \"nolib.dll\"\n"),"");
        check(IdePort::patch(shell,doc,"load_library \"nolib.dll\"\n",QString()) && IdePort::bytes(shell,doc)==expected &&
              SourceDocument::importRoot(expected,file).document().settings.loadLibraries.isEmpty(),
              "load_library: deleting the library line removes only it");
        if(auto *ed=ws->editorAt(doc)) { ed->undo(); ed->setModified(false); }

        // parameter_file
        writePath(evidence("in/pvals.txt"),"1 0.5\n2 0.75\n");
        const auto present=replaced(cube,"vertices\n","parameter pv parameter_file \"pvals.txt\"\n\nvertices\n");
        const auto missing=replaced(cube,"vertices\n","parameter pv parameter_file \"missing.txt\"\n\nvertices\n");
        const auto presentFile=evidence("in/pfile.fe"),missingFile=evidence("in/pfile-missing.fe");
        writePath(presentFile,present); writePath(missingFile,missing);
        const auto a=SourceDocument::importRoot(present,presentFile),b=SourceDocument::importRoot(missing,missingFile);
        const auto here=resolveEngineFile("pvals.txt","parameter_file",evidence("in"),evolverPath);
        const auto gone=resolveEngineFile("missing.txt","parameter_file",evidence("in"),evolverPath);
        QByteArray outA,outB;
        const auto loaded=cli(presentFile,{countsLine,"printf \"21e pv %g\\n\", pv"},&outA);
        cli(missingFile,{countsLine},&outB);
        const auto cubeCounts=cli(root.filePath("fe/cube.fe"),{countsLine});
        log<<"parameter_file: found "<<here.path<<"; missing why "<<gone.why<<" tried "<<gone.tried.join(" ; ")
           <<"; CLI present "<<loaded.join(" | ")<<'\n';
        check(a.currentTextValid() && a.opaqueRegions().isEmpty() && a.document().parameters.size()==1 &&
              a.document().parameters[0].valueFile=="pvals.txt" && a.document().parameters[0].value.isEmpty() &&
              a.startupFiles().size()==1 && a.startupFiles()[0].kind=="parameter_file" &&
              QFileInfo(here.path)==QFileInfo(evidence("in/pvals.txt")) && loaded.value(0)==cubeCounts.value(0),
              "parameter_file: `parameter pv parameter_file \"pvals.txt\"` imports as parameter pv with its values file "
              "and no source-only region; the file resolves beside the fixture ("+QDir::toNativeSeparators(here.path)+
              ") and the CLI loads it ("+loaded.join(" | ")+")");
        check(b.currentTextValid() && gone.path.isEmpty() && gone.why.contains("missing.txt") &&
              gone.why.contains("EVOLVERPATH") && gone.tried.size()==6 && outB.contains("ERROR 1356"),
              "parameter_file: a missing file is named with why (\""+gone.why+"\"; "+QString::number(gone.tried.size())+
              " candidates: as given and on EVOLVERPATH, then with .fe) and the CLI stops with DATAFILE ERROR 1356 "
              "(Cannot open parameter file)");
        // The Editor's preview engine runs in the document's folder (Task 24),
        // so a values file beside the datafile resolves and a missing one is
        // the engine's 1356.
        {
            const int present=IdePort::open(shell,presentFile,&why);
            const auto ok=present>=0?previewOf(present):Ide::PreviewOutcome{};
            const int absent=IdePort::open(shell,missingFile,&why);
            const auto refused=absent>=0?previewOf(absent):Ide::PreviewOutcome{};
            log<<"parameter_file: Editor preview present "<<ok.accepted<<" ("<<codes(ok)<<"); missing "<<refused.accepted
               <<" ("<<codes(refused)<<")\n";
            check(ok.ran && ok.accepted && refused.ran && !refused.accepted && codes(refused).contains("1356"),
                  "parameter_file: the Editor's preview engine accepts the fixture with pvals.txt beside it and refuses "
                  "the one whose file is missing with error 1356");
        }
        // A parameter read from a file, typed in the Editor.
        const auto plainCube=evidence("in/cube.fe");
        writePath(plainCube,cube);
        const auto savedFile=evidence("out/cube-pfile.fe");
        writePath(savedFile,cube);
        const int pfileDoc=IdePort::open(shell,savedFile,&why);
        const bool typed=pfileDoc>=0 && IdePort::patch(shell,pfileDoc,"\nvertices\n","\nparameter pw parameter_file \"pvals.txt\"\nvertices\n") &&
                         ws->save(pfileDoc,&why);
        const auto declared=readPath(savedFile);
        const auto line=insertion(cube,declared);
        writePath(evidence("out/pvals.txt"),"1 0.5\n2 0.75\n");
        const auto c=cli(savedFile,{countsLine,"printf \"21e pw %g\\n\", pw"});
        const auto declaredModel=SourceDocument::importRoot(declared,savedFile).document();
        log<<"parameter_file: declared "<<QString::fromUtf8(line.value_or("")).trimmed()<<"; CLI "<<c.join(" | ")<<'\n';
        check(typed && line && line->trimmed()=="parameter pw parameter_file \"pvals.txt\"" &&
              declaredModel.parameters.size()==1 && declaredModel.parameters[0].valueFile=="pvals.txt" &&
              c.value(0)==cubeCounts.value(0) && c.value(1)=="21e pw 0",
              "parameter_file: the declaration typed in the Editor is one new line; the saved file loads in the CLI "
              "with the file beside it: "+c.join(" | "));
    }

    // ---- 6. help ---------------------------------------------------------------------------
    {
        // The Editor's hover and F1 read these topics (plan 5.5).
        const auto &manual=ws->manualIndex();
        const auto datafile=readPath("doc/datafile.htm");
        check(manual.topic("datafile.htm","macros") && manual.topic("datafile.htm","load_library") &&
              manual.topic("misc.htm","parameter_file") && datafile.contains("name=\"keep_macros\"") &&
              datafile.contains("name=\"keep_originals\""),
              "help: the Editor's manual index has doc/datafile.htm#macros and #load_library and "
              "doc/misc.htm#parameter_file; datafile.htm documents keep_macros and keep_originals");
    }

    // ---- 7. the sample corpus ----------------------------------------------------------------
    {
        QFile csv(evidence("corpus-macros.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"file,text_valid,macros,uses,read_section,startup_files,macro_rows_source_only,cli_macros,cli_expanded\n";
        int files=0,valid=0,macros=0,uses=0,reads=0,opaque=0,withMacros=0,same=0;
        QStringList differ;
        for(const auto &name:QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            ++files; if(imported.currentTextValid()) ++valid;
            int rows=0,used=0;
            for(const auto &region:imported.opaqueRegions()) if(macroRow(region.coverageId)) ++rows;
            for(const auto &macro:imported.macros()) used+=macro.uses.size();
            opaque+=rows; macros+=imported.macros().size(); uses+=used; reads+=imported.readSection().has_value();
            QString a,b;
            if(!imported.macros().isEmpty()) {
                ++withMacros;
                const auto input=evidence("in/corpus-"+name);
                const auto plain=evidence("in/corpus-"+QFileInfo(name).completeBaseName()+"-expanded.fe");
                writePath(input,bytes); writePath(plain,expanded(imported));
                a=cli(input,{countsLine}).join(" | "); b=cli(plain,{countsLine}).join(" | ");
                if(!a.isEmpty() && a==b) ++same; else differ<<name;
            }
            out<<name<<','<<imported.currentTextValid()<<','<<imported.macros().size()<<','<<used<<','
               <<imported.readSection().has_value()<<','<<imported.startupFiles().size()<<','<<rows<<",\""<<a<<"\",\""
               <<b<<"\"\n";
        }
        log<<"corpus: "<<valid<<'/'<<files<<" valid, "<<macros<<" macros ("<<uses<<" uses) in "<<withMacros<<" files, "
           <<reads<<" read sections, "<<opaque<<" source-only regions of the two rows; CLI expansion equal in "<<same
           <<'/'<<withMacros<<(differ.isEmpty()?QString():" (differ: "+differ.join(' ')+")")<<'\n';
        check(files>=25 && valid==files && macros>=23 && withMacros>=8 && opaque==0 && same==withMacros,
              QString("corpus: %1/%2 sample datafiles import; %3 macros in %4 files (V14: 23 #define lines in 8 files) "
                      "and %5 read sections, with no source-only region of data.macros or data.startup_program; each "
                      "file with macros loads expanded in the CLI with the same counts and energy (%6/%4) "
                      "(corpus-macros.csv)").arg(valid).arg(files).arg(macros).arg(withMacros).arg(reads).arg(same));
    }

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}
