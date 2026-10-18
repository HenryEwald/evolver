// 21e gate: datafile macros and startup file references.
//
// Through the real Author, Declarations and Model settings docks and the plain
// CLI (bin/evolver.exe -p1):
//   1. the lexer rules the importer follows are measured on a fixture
//      (redefinition, nested macros rescanned at the use, a backslash
//      continuation, comments, case): every use's expansion is what the CLI
//      reads, shown by the text with each use replaced by its expansion
//      (and the #define lines removed) loading with the same values; the
//      spellings the lexer refuses (#DEFINE, `# define`: error 3681) and a
//      macro that expands to itself (the CLI never finishes) are refused;
//   2. fe/mound.fe, fe/sphere.fe and fe/tankex.fe: every macro is listed in
//      the Author dock with its replacement, uses and expansion; their
//      expanded text loads in the CLI with the same counts and energy, at
//      load and after `g 5`; a formula that uses a macro says which one;
//   3. Author dock macro edits rewrite only the replacement's bytes; the
//      edited file and its expansion load in the CLI with the same energy
//      (a changed one), and Undo restores the opened bytes; Format is off
//      while the text has macros;
//   4. keep_macros and keep_originals are Model settings (patched as one
//      header line each; CLI: keep_originals keeps vertex 11 as the
//      datafile's, keep_macros keeps a macro for commands);
//   5. load_library is a Model setting whose file is named and resolved,
//      and a model with one is refused before any engine runs because this
//      engine reports no dynamic_libraries capability (CLI: error 2204);
//      parameter_file is a Declarations field: a fixture resolves its file
//      or names why not (CLI: loads, or error 1356), and Preview refuses a
//      file the engine would not find;
//   6. help: the macro, load_library and parameter_file manual buttons open
//      their local doc/*.htm anchors;
//   7. the 25 sample datafiles are imported again: no source-only region
//      of data.macros or data.startup_program; each file with macros loads
//      expanded in the CLI with the same counts and energy.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "shell.h"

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

int verifyMacros(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(1);
    auto *author=shell.authorDocument;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *macroTable=shell.findChild<QTableWidget *>("authorMacroTable");
    auto *macroBody=shell.findChild<QLineEdit *>("authorMacroBody");
    auto *setMacro=shell.findChild<QPushButton *>("authorSetMacro");
    auto *macroManual=shell.findChild<QPushButton *>("authorMacroManual");
    auto *libraryManual=shell.findChild<QPushButton *>("authorLibraryManual");
    auto *startupState=shell.findChild<QLabel *>("authorStartupFiles");
    auto *format=shell.findChild<QPushButton *>("authorFormat");
    auto *preview=shell.findChild<QPushButton *>("authorPreview");
    auto *pane=shell.findChild<QPlainTextEdit *>("authorSource");
    auto *keepMacros=shell.findChild<QCheckBox *>("settingsKeepMacros");
    auto *keepOriginals=shell.findChild<QCheckBox *>("settingsKeepOriginals");
    auto *loadLibraries=shell.findChild<QLineEdit *>("settingsLoadLibraries");
    auto *libraryState=shell.findChild<QLabel *>("settingsLoadLibraryState");
    auto *applySettings=shell.findChild<QPushButton *>("settingsApply");
    auto *parameterName=shell.findChild<QLineEdit *>("declParameterName");
    auto *parameterFile=shell.findChild<QLineEdit *>("declParameterFile");
    auto *setParameterFile=shell.findChild<QPushButton *>("declSetParameterFile");
    auto *parameterFileManual=shell.findChild<QPushButton *>("declParameterFileManual");
    auto *parameterFileState=shell.findChild<QLabel *>("declParameterFileState");
    check(author && status && macroTable && macroBody && setMacro && macroManual && libraryManual && startupState &&
          format && preview && pane && keepMacros && keepOriginals && loadLibraries && libraryState && applySettings &&
          parameterName && parameterFile && setParameterFile && parameterFileManual && parameterFileState,
          "the Author, Declarations and Model settings docks have every control this gate uses");
    for(auto *widget: std::initializer_list<QWidget *>{macroTable,macroBody,loadLibraries,parameterFile})
        if(widget) log<<"accessible name "<<widget->objectName()<<": "<<widget->accessibleName()<<'\n';
    check(macroTable->accessibleName()=="Datafile macros" && macroBody->accessibleName()=="Macro replacement" &&
          loadLibraries->accessibleName()=="Dynamic libraries" && parameterFile->accessibleName()=="Parameter values file",
          "keyboard/screen reader: the macro table, replacement, library and values-file fields have accessible names");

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
        log<<"endless: CLI finished "<<finished<<", "<<outEndless.count("WARNING 2105")<<" warnings 2105 in the kept output\n";
        check(!finished && outEndless.contains("WARNING 2105") && !importEndless.currentTextValid() &&
              importEndless.diagnostics().value(0).code=="macro_recursive",
              "rules: a macro that expands to itself (#define SIDE (SIDE+1)) never finishes in the CLI (killed after 5 s, "
              "repeating WARNING 2105; cli/endless.txt keeps 4 KB) and the importer refuses it: "+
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
        author->newEmpty();
        const bool opened=shell.openAuthorModel(input,&why);
        shell.renderAuthor(); QTest::qWait(20);
        QStringList table;
        bool listed=opened && macroTable->rowCount()==imported.macros().size();
        for(int row=0;row<macroTable->rowCount();++row) {
            QStringList cells;
            for(int column=0;column<macroTable->columnCount();++column)
                cells<<(macroTable->item(row,column)?macroTable->item(row,column)->text():QString());
            table<<cells.join(" | ");
            const auto &macro=imported.macros().value(row);
            listed&=cells.value(0).startsWith(macro.name) && cells.value(1)==macro.body &&
                    cells.value(3)!="none" && cells.value(3).startsWith("line ") && !cells.value(4).isEmpty() &&
                    cells.value(4)!="(not used)";
        }
        for(const auto &line:table) log<<tag<<"table "<<line<<'\n';
        log<<tag<<"startup: "<<startupState->text()<<'\n';
        check(imported.currentTextValid() && rows.isEmpty() && unused.isEmpty() && listed,
              tag+QString("imports with %1 macro(s), none source-only, each used; the Author dock lists every macro with "
                          "its replacement, the lines and owners of its uses and what a use reads as")
                  .arg(imported.macros().size()));
        const auto plain=expanded(imported);
        const auto plainFile=evidence("in/"+QFileInfo(sample.file).completeBaseName()+"-expanded.fe");
        writePath(plainFile,plain);
        const QStringList commands{countsLine,"g 5",energyLine};
        const auto a=cli(input,commands),b=cli(plainFile,commands);
        log<<tag<<"CLI macros "<<a.join(" | ")<<"; expanded "<<b.join(" | ")<<'\n';
        check(a.size()==2 && a==b,tag+"the CLI loads the file and its expansion (no #define) with the same counts and "
                                      "energy, at load and after g 5: "+a.join(" | "));
        check(!format->isEnabled() && author->keptSource().join(", ").contains("macro definition") &&
              [&] { QString no; return !author->formatText(&no); }(),
              tag+"Format is off while the text has macros (the generated text would drop "+
                  author->keptSource().join(", ")+")");
        // 3. the replacement edit.
        int index=-1;
        for(int row=0;row<imported.macros().size();++row) if(imported.macros()[row].name==sample.macro) index=row;
        const auto macro=imported.macros().value(index);
        macroTable->setFocus();
        macroTable->clearSelection();
        macroTable->selectRow(index);
        QTest::qWait(20);
        const bool shown=macroBody->text()==sample.body;
        macroBody->setText(sample.replacement);
        const int entries=author->historySize();
        click(setMacro);
        auto expected=original;
        expected.replace(macro.bodySource.byteBegin,macro.bodySource.byteEnd-macro.bodySource.byteBegin,
                         sample.replacement.toUtf8());
        const auto after=author->source();
        if(after!=expected) {
            writePath(evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-got.fe"),after);
            writePath(evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-expected.fe"),expected);
        }
        log<<tag<<"edit status: "<<status->text()<<'\n';
        check(index>=0 && shown && after==expected && author->historySize()==entries+1 &&
              author->macros().value(index).body==sample.replacement &&
              pane->toPlainText()==QString::fromUtf8(after).replace("\r\n","\n"),
              tag+"selecting "+sample.macro+" shows its replacement "+sample.body+"; Set replacement "+sample.replacement+
                  " rewrites only those bytes (one Author entry)");
        const auto editedFile=evidence("out/"+QFileInfo(sample.file).fileName());
        check(shell.saveAuthorModel(editedFile,&why) && readPath(editedFile)==after,
              tag+"Save model .fe writes the edited text "+why);
        const auto editedImport=SourceDocument::importRoot(after,editedFile);
        const auto editedPlainFile=evidence("out/"+QFileInfo(sample.file).completeBaseName()+"-expanded.fe");
        writePath(editedPlainFile,expanded(editedImport));
        const auto c=cli(editedFile,commands),d=cli(editedPlainFile,commands);
        log<<tag<<"CLI edited "<<c.join(" | ")<<"; edited expanded "<<d.join(" | ")<<'\n';
        check(c.size()==2 && c==d && a.size()==2 && c[1]!=a[1],
              tag+"the CLI loads the edited file and its expansion with the same counts and energy, at load and "
                  "after g 5 ("+c.join(" | ")+"); the edit changed the evolved energy (was "+a.value(1)+")");
        while(author->canUndo()) author->undo();
        shell.renderAuthor();
        check(author->source()==original,tag+"Author Undo back to Open restores the opened bytes");
        // The binding: a declaration field that uses a macro says so.
        if(sample.file.endsWith("tankex.fe")) {
            const Constraint *wall=nullptr;
            for(const auto &item:author->model().constraints) if(item.sourceLabel=="2") wall=&item;
            QString said;
            // 21j: the integrands are fields too, so their macros (wstuff,
            // vstuff, gstuff) are bindings of the constraint as well; the
            // formula's is the one on the `formula` field.
            if(wall) for(const auto &d:author->report().diagnostics)
                if(d.authorId==wall->authorId && d.code=="macro_binding" && d.field=="formula") said=d.message;
            const auto bindings=wall?author->macroBindings(wall->authorId):QVector<EditorDocument::MacroBinding>();
            QStringList bound;
            for(const auto &b:bindings) if(!bound.contains(b.name)) bound<<b.name;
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
        author->newEmpty();
        check(shell.openAuthorModel(file,&why),"settings: Open the fixture in the Author dock "+why);
        shell.renderAuthor(); QTest::qWait(20);
        check(keepMacros->isChecked() && keepOriginals->isChecked(),
              "settings: the Model settings dock shows keep_macros and keep_originals ticked");
        keepOriginals->setChecked(false); click(applySettings);
        const auto without=author->source();
        auto expected=body; expected.replace(lines("keep_originals\n"),"");
        const auto withoutFile=evidence("out/settings-no-originals.fe");
        writePath(withoutFile,without);
        const auto b=cli(withoutFile,{countsLine,values});
        log<<"settings: status "<<shell.findChild<QLabel *>("settingsStatus")->text()<<"; CLI "<<b.join(" | ")<<'\n';
        check(without==expected && !author->model().settings.keepOriginals && b.value(1)=="21e settings 0.5 1" &&
              b.value(0)==a.value(0),
              "settings: clearing keep_originals removes only its line; the CLI then renumbers (vertex 11 is a facet "
              "centre, x = 0.5) with the same counts and energy: "+b.join(" | "));
        keepOriginals->setChecked(true); click(applySettings);
        check(author->source()==body,"settings: ticking keep_originals again writes the line back where it was");
        keepMacros->setChecked(false); click(applySettings);
        auto noMacros=body; noMacros.replace(lines("keep_macros\n"),"");
        const auto noMacrosFile=evidence("out/settings-no-keep-macros.fe");
        writePath(noMacrosFile,author->source());
        QByteArray out;
        cli(noMacrosFile,{"printf \"21e top %g\\n\", TOP"},&out);
        check(author->source()==noMacros && out.contains("ERROR 2381"),
              "settings: clearing keep_macros removes only its line; the CLI then refuses TOP in a command (ERROR 2381)");
        while(author->canUndo()) author->undo();
        shell.renderAuthor();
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
        author->newEmpty();
        check(shell.openAuthorModel(file,&why),"load_library: Open the fixture in the Author dock "+why);
        shell.renderAuthor(); QTest::qWait(20);
        const auto refusal=shell.dynamicLibraryRefusal();
        click(preview); QTest::qWait(50);
        log<<"load_library: status "<<status->text()<<"; dock "<<startupState->text()<<"; settings "<<libraryState->text()<<'\n';
        check(!refusal.isEmpty() && status->text().startsWith("Refused: load_library \"nolib.dll\"") &&
              startupState->text().contains("load_library \"nolib.dll\": not found") &&
              libraryState->text().contains("Preview and Apply are refused") && loadLibraries->text()=="nolib.dll",
              "load_library: the Model settings dock shows the library, the Author dock names its file and that it "
              "is not found, and Preview is refused before any engine runs: "+refusal);
        loadLibraries->setText(""); click(applySettings);
        auto expected=library; expected.replace(lines("load_library \"nolib.dll\"\n"),"");
        check(author->source()==expected && author->model().settings.loadLibraries.isEmpty(),
              "load_library: clearing the library removes only its line");
        loadLibraries->setText("other.dll"); click(applySettings);
        const auto inserted=insertion(expected,author->source());
        check(inserted && inserted->trimmed()=="load_library \"other.dll\"" &&
              author->model().settings.loadLibraries==QStringList{"other.dll"},
              "load_library: entering other.dll inserts one line: "+QString::fromUtf8(inserted.value_or("")).trimmed());
        while(author->canUndo()) author->undo();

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
        author->newEmpty();
        check(shell.openAuthorModel(presentFile,&why),"parameter_file: Open the fixture in the Author dock "+why);
        shell.renderAuthor(); QTest::qWait(20);
        click(preview); QTest::qWait(50);
        log<<"parameter_file: preview status "<<status->text()<<"; declarations "<<parameterFileState->text()<<'\n';
        check(status->text().startsWith("Refused: parameter pv parameter_file") && status->text().contains("1356") &&
              parameterFileState->text().contains("pv: not found"),
              "parameter_file: the active engine's working directory has no pvals.txt, so the Declarations dock says "
              "not found and Preview is refused before any engine runs: "+status->text());
        // Declarations: declare a parameter read from a file.
        const auto plainCube=evidence("in/cube.fe");
        writePath(plainCube,cube);
        author->newEmpty();
        check(shell.openAuthorModel(plainCube,&why),"parameter_file: Open fe/cube.fe's copy in the Author dock "+why);
        shell.renderAuthor();
        parameterName->setText("pw"); parameterFile->setText("pvals.txt");
        click(setParameterFile);
        const auto declared=author->source();
        const auto line=insertion(cube,declared);
        const auto savedFile=evidence("out/cube-pfile.fe");
        writePath(evidence("out/pvals.txt"),"1 0.5\n2 0.75\n");
        const bool saved=shell.saveAuthorModel(savedFile,&why);
        const auto c=cli(savedFile,{countsLine,"printf \"21e pw %g\\n\", pw"});
        log<<"parameter_file: declared "<<QString::fromUtf8(line.value_or("")).trimmed()<<"; CLI "<<c.join(" | ")<<'\n';
        check(line && line->trimmed()=="parameter pw parameter_file \"pvals.txt\"" && saved &&
              author->model().parameters.size()==1 && author->model().parameters[0].valueFile=="pvals.txt" &&
              c.value(0)==cubeCounts.value(0) && c.value(1)=="21e pw 0",
              "parameter_file: Declarations Read values from file inserts one line (no Evolver syntax typed); the saved "
              "file loads in the CLI with the file beside it: "+c.join(" | "));
        while(author->canUndo()) author->undo();
        shell.renderAuthor();
    }

    // ---- 6. help ---------------------------------------------------------------------------
    {
        auto page=[&](QPushButton *button,const QString &file,const QString &anchor) {
            const auto url=button->property("manualUrl").toString();
            const QUrl parsed(url);
            return button->isEnabled() && parsed.fileName()==file && parsed.fragment()==anchor &&
                   readPath(parsed.toLocalFile()).contains(("name=\""+anchor+"\"").toUtf8());
        };
        const auto datafile=readPath("doc/datafile.htm");
        check(page(macroManual,"datafile.htm","macros") && page(libraryManual,"datafile.htm","load_library") &&
              page(parameterFileManual,"misc.htm","parameter_file") && datafile.contains("name=\"keep_macros\"") &&
              datafile.contains("name=\"keep_originals\""),
              "help: Macro manual opens doc/datafile.htm#macros, load_library manual #load_library, parameter_file "
              "manual doc/misc.htm#parameter_file; datafile.htm documents keep_macros and keep_originals ("+
              macroManual->property("manualUrl").toString()+")");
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

    author->newEmpty();
    shell.renderAuthor();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}
