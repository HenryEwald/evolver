// 21t2 gate: direct view_transforms with per-matrix color and swap_colors,
// view_transform_generators with swap_colors, and the manual's
// double_axial_point spelling.
//
// Two fixtures are written here by hand on fe/cube.fe: three direct matrices
// (color red, swap_colors, none) and two generators (swap_colors, none).  Each
// imports with no source-only region and is re-emitted.  The direct fixture
// is opened in the Author and edited only through the Model settings dock's
// matrix table: a color value, a swap dropped, a swap added and a matrix
// value change in place, byte for byte against an independently edited copy;
// a fourth matrix with its own color replaces the declaration's lines.  The
// generated and handwritten files run in the native CLI, whose dump prints
// every matrix and its color, and in the real engine, which publishes the
// transform counts; energies print at %.17g.  double_axial_point is probed on
// the CLI (doc/model.htm names it; src/datafile.lex does not).
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "modelsettings.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyViewTransforms(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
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
    auto readFile=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(evidence(name));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto symmetryRegions=[&](const SourceDocument &source) {
        int n=0;
        for(const auto &region:source.opaqueRegions()) n+=region.coverageId=="data.symmetry";
        return n;
    };
    // The native CLI: stdout and a dump of the loaded model.
    struct Native { QByteArray out,dump; };
    auto native=[&](const QString &name,const QByteArray &source,const QByteArray &commands) {
        Native result;
        const auto input=evidence(name+".fe"),dump=evidence(name+".dmp");
        if(!save(name+".fe",source)) return result;
        QFile::remove(dump);
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",input});
        process.write(commands+"dump \""+QDir::fromNativeSeparators(dump).toUtf8()+"\"\nq\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(30000)) { process.kill(); process.waitForFinished(5000); }
        result.out=process.readAll();
        save(name+"-stdout.txt",result.out);
        result.dump=readFile(dump);
        return result;
    };
    // The dump's transform declaration: its keyword line, color lines and
    // matrix rows, whitespace normalized.
    auto transformBlock=[&](const QByteArray &dump) {
        QStringList lines;
        bool inside=false;
        for(auto line:QString::fromUtf8(dump).split('\n')) {
            line=line.simplified();
            if(line.startsWith("VIEW_TRANSFORM")) { inside=true; lines<<line; continue; }
            if(!inside || line.isEmpty()) continue;
            static const QRegularExpression row("^[-+0-9.eE ]+$");
            if(line=="swap_colors" || line.startsWith("color ") || row.match(line).hasMatch()) lines<<line;
            else break;
        }
        return lines;
    };
    auto printed=[&](const QByteArray &out,const QString &tag) {
        const QRegularExpression line(QRegularExpression::escape(tag)+" ([^\\n%]*) END");
        const auto match=line.match(QString::fromUtf8(out));
        return match.hasMatch()?match.captured(1).trimmed():QString();
    };
    const QByteArray probe="printf \"V21T2 %d %.17g END\\n\", transform_count, total_energy\n"
                           "g 5\nprintf \"V21T2G %.17g END\\n\", total_energy\n";

    check(readFile("planning/gui/validation/21t-periodic/checks.txt").contains("RESULT PASS"),
          "21t prerequisite gate recorded RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    const auto cube=readFile("fe/cube.fe");
    const QByteArray eol=cube.contains("\r\n")?"\r\n":"\n";   // the worktree may check out CRLF
    auto lines=[&](const QStringList &text) { return text.join(QString::fromLatin1(eol)).toUtf8()+eol; };
    const auto direct=lines({"// 21t2: direct view transforms with per-matrix color and swap_colors",
        "view_transforms 3","color red","-1 0 0 0","0 1 0 0","0 0 1 0","0 0 0 1",
        "swap_colors","1 0 0 0","0 -1 0 0","0 0 1 0","0 0 0 1",
        "1 0 0 2","0 1 0 0","0 0 1 0","0 0 0 1",""})+cube;
    const auto generators=lines({"// 21t2: view transform generators, the first with swap_colors",
        "view_transform_generators 2","swap_colors","-1 0 0 0","0 1 0 0","0 0 1 0","0 0 0 1",
        "1 0 0 0","0 -1 0 0","0 0 1 0","0 0 0 1",""})+cube;
    const QString directPath=evidence("direct-handwritten.fe");

    // ---- 1. import and re-emit both fixtures ----------------------------------------
    const auto directImport=SourceDocument::importRoot(direct,directPath);
    const auto &dd=directImport.document().settings;
    check(directImport.currentTextValid() && directImport.opaqueRegions().isEmpty() &&
          dd.viewTransformKind=="view_transforms" && dd.viewTransforms.size()==3 &&
          dd.viewTransformColors==QVector<QString>({"red","",""}) &&
          dd.viewSwapColors==QVector<bool>({false,true,false}) && dd.viewTransforms[2][0][3]=="2" &&
          dd.viewTransforms[1][1][1]=="-1",
          "the direct fixture imports its three matrices, color red on the first and swap_colors on the second, with "
          "no source-only region");
    const auto generatorImport=SourceDocument::importRoot(generators,evidence("generators-handwritten.fe"));
    const auto &gs=generatorImport.document().settings;
    check(generatorImport.currentTextValid() && generatorImport.opaqueRegions().isEmpty() &&
          gs.viewTransformKind=="view_transform_generators" && gs.viewTransforms.size()==2 &&
          gs.viewSwapColors==QVector<bool>({true,false}),
          "the generator fixture imports two generators, swap_colors on the first, with no source-only region");
    const auto directCanonical=directImport.document().emitCanonical().source;
    const auto generatorCanonical=generatorImport.document().emitCanonical().source;
    const auto directAgain=SourceDocument::importRoot(directCanonical,"direct-canonical.fe");
    const auto generatorAgain=SourceDocument::importRoot(generatorCanonical,"generators-canonical.fe");
    auto sameTransforms=[](const ModelSettings &a,const ModelSettings &b) {
        return a.viewTransformKind==b.viewTransformKind && a.viewTransforms==b.viewTransforms &&
               a.viewSwapColors==b.viewSwapColors && a.viewTransformColors==b.viewTransformColors;
    };
    check(directAgain.currentTextValid() && symmetryRegions(directAgain)==0 &&
          sameTransforms(directAgain.document().settings,dd) &&
          generatorAgain.currentTextValid() && symmetryRegions(generatorAgain)==0 &&
          sameTransforms(generatorAgain.document().settings,gs),
          "both re-emissions import to the same kind, matrices, colors and swaps");

    // ---- 2. native CLI and real engine: handwritten against generated ----------------
    struct Run { QStringList block; QString counts,energyG; };
    auto nativeRun=[&](const QString &name,const QByteArray &source) {
        const auto n=native(name,source,probe);
        Run run{transformBlock(n.dump),printed(n.out,"V21T2"),printed(n.out,"V21T2G")};
        log<<name<<" transform_count/energy "<<run.counts<<" g5 "<<run.energyG<<'\n';
        for(const auto &line:run.block) log<<"  "<<line<<'\n';
        return run;
    };
    auto sameRun=[&](const Run &a,const Run &b) {
        return !a.block.isEmpty() && a.block==b.block && !a.counts.isEmpty() && a.counts==b.counts &&
               !a.energyG.isEmpty() && a.energyG==b.energyG;
    };
    const auto directHand=nativeRun("direct-handwritten",direct);
    const auto directGen=nativeRun("direct-canonical",directCanonical);
    check(sameRun(directHand,directGen) && directHand.block.value(0)=="VIEW_TRANSFORMS 3" &&
          directHand.block.value(1)=="color red" && directHand.block.contains("swap_colors") &&
          directHand.counts.startsWith("4 "),
          "direct: handwritten and generated files dump the same three matrices, color red and swap_colors, "
          "transform_count 4 and identical load and g 5 energies (%.17g)");
    const auto generatorHand=nativeRun("generators-handwritten",generators);
    const auto generatorGen=nativeRun("generators-canonical",generatorCanonical);
    check(sameRun(generatorHand,generatorGen) && generatorHand.block.value(0)=="VIEW_TRANSFORM_GENERATORS 2" &&
          generatorHand.block.value(1)=="swap_colors",
          "generators: handwritten and generated files dump the same two generators with swap_colors on the first, "
          "the same transform_count and identical energies");
    auto engineState=[&](const QString &path) {
        Engine engine(nullptr);
        engine.options={"-p1"};
        engine.launch(engineExecutable,path,root.absolutePath());
        QString seen;
        if(wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
           engine.ready && !engine.failed) {
            const auto d=engine.stateValues.value("display").toObject();
            seen=QString("transforms %1 transform_count %2 generators %3 swap_colors %4")
                .arg(d.value("transforms").toBool()).arg(d.value("transform_count").toString())
                .arg(d.value("transform_generator_count").toString()).arg(d.value("transform_swap_colors").toBool());
        }
        engine.stop(); wait([&] { return engine.finished; },10000);
        log<<"engine "<<QFileInfo(path).fileName()<<" "<<seen<<'\n';
        return seen;
    };
    const auto directState=engineState(evidence("direct-handwritten.fe"));
    check(!directState.isEmpty() && directState==engineState(evidence("direct-canonical.fe")) &&
          directState.contains("transform_count 4") && directState.contains("swap_colors 1"),
          "direct: both files publish the same real-engine display state: 4 transforms (identity + 3), colors on");
    const auto generatorState=engineState(evidence("generators-handwritten.fe"));
    check(!generatorState.isEmpty() && generatorState==engineState(evidence("generators-canonical.fe")) &&
          generatorState.contains("generators 2"),
          "generators: both files publish the same real-engine state with 2 generators");

    // Measured: the color shares its slot with the markers (src/extern.h
    // SAME_COLOR 0, SWAP_COLORS 1), so color black is no color and color
    // blue is swap_colors.  The author warns with the engine's reading.
    {
        QByteArray markers=direct;
        markers.replace("color red"+eol,"color blue"+eol);
        markers.replace("swap_colors"+eol+"1 0 0 0"+eol+"0 -1","color black"+eol+"1 0 0 0"+eol+"0 -1");
        const auto run=nativeRun("color-markers-handwritten",markers);
        check(run.block.value(1)=="swap_colors" && !run.block.contains("color black") &&
              run.block.count("swap_colors")==1,
              "measured: the engine reads color blue (1) as swap_colors and color black (0) as no color");
        const auto imported=SourceDocument::importRoot(markers,"color-markers.fe");
        int warnings=0;
        for(const auto &d:imported.document().validate())
            warnings+=d.code=="view_transform_color" && d.severity==Diagnostic::Warning &&
                      (d.message.contains("SWAP_COLORS") || d.message.contains("SAME_COLOR"));
        check(imported.currentTextValid() && imported.opaqueRegions().isEmpty() && warnings==2,
              "the author imports both and warns with the engine's reading of each");
    }

    // ---- 3. visual edits of the imported matrices ----------------------------------
    shell.setAuthorMode(true);
    auto *panel=shell.settingsPanel;
    auto &document=*shell.authorDocument;
    shell.confirmDiscard=[](const QString &) { return true; };
    QString why;
    check(document.openSource(direct,directPath,&why) && document.textPreserved(),
          "the direct fixture opens in the Author with its text kept");
    shell.renderAuthor();
    shell.settingsDock->raise();
    const int side=4;
    auto *table=panel->viewTransformTable;
    auto mode=[&](int k) { return qobject_cast<QComboBox *>(table->cellWidget(k*side,0)); };
    check(panel->viewTransformKind->currentData().toString()=="view_transforms" &&
          panel->viewTransformCount->value()==3 && table->rowCount()==12 && mode(0) && mode(1) && mode(2) &&
          mode(0)->currentData().toString()=="color" && table->item(0,1)->text()=="red" &&
          mode(1)->currentData().toString()=="swap" && mode(2)->currentData().toString().isEmpty() &&
          table->item(2*side,5)->text()=="2",
          "the dock's matrix table shows the three imported matrices with their color, swap and values");
    table->item(0,1)->setText("magenta");
    mode(1)->setCurrentIndex(mode(1)->findData(""));
    mode(2)->setCurrentIndex(mode(2)->findData("swap"));
    table->item(2*side,5)->setText("3");
    const int cursor=document.historyCursor();
    click(panel->applyPeriodic);
    // The same edits made by hand to the fixture's text.
    QByteArray handEdited=direct;
    handEdited.replace("color red"+eol,"color magenta"+eol);
    handEdited.replace("swap_colors"+eol+"1 0 0 0"+eol+"0 -1","1 0 0 0"+eol+"0 -1");
    handEdited.replace(eol+"1 0 0 2"+eol,eol+"swap_colors"+eol+"1 0 0 3"+eol);
    const auto edited=document.source();
    log<<"edit status: "<<panel->status->text()<<'\n';
    check(document.historyCursor()==cursor+1 && edited==handEdited,
          "a color value, a dropped swap, an added swap and a matrix value set in the dock are one Author entry; the "
          "kept text equals the fixture edited by hand, byte for byte");
    const auto editedImport=SourceDocument::importRoot(edited,directPath);
    check(editedImport.currentTextValid() && editedImport.opaqueRegions().isEmpty() &&
          editedImport.document().settings.viewTransformColors==QVector<QString>({"magenta","",""}) &&
          editedImport.document().settings.viewSwapColors==QVector<bool>({false,false,true}),
          "the edited text imports with magenta, no swap, swap and no source-only region");
    save("direct-edited-generated.fe",edited);
    const auto editedGen=nativeRun("direct-edited-generated",edited);
    const auto editedHand=nativeRun("direct-edited-handwritten",handEdited);
    check(sameRun(editedGen,editedHand) && editedGen.block.value(1)=="color magenta" &&
          editedGen.block.count("swap_colors")==1,
          "the edited generated and handwritten files dump the same matrices and colors with identical energies");

    // A fourth matrix: the declaration's lines are replaced.
    panel->viewTransformCount->setValue(4);
    check(table->rowCount()==16 && mode(3),"a fourth matrix adds four identity rows to the table");
    mode(3)->setCurrentIndex(mode(3)->findData("color"));
    table->item(3*side,1)->setText("green");
    table->item(3*side+1,5)->setText("2");
    click(panel->applyPeriodic);
    const auto grown=document.source();
    log<<"grow status: "<<panel->status->text()<<'\n';
    const auto grownImport=SourceDocument::importRoot(grown,directPath);
    const auto &gg=grownImport.document().settings;
    check(grownImport.currentTextValid() && grownImport.opaqueRegions().isEmpty() && gg.viewTransforms.size()==4 &&
          gg.viewTransformColors.value(3)=="green" && gg.viewTransforms[3][1][3]=="2" &&
          grown.startsWith(direct.left(direct.indexOf("view_transforms"))) &&
          grown.endsWith(cube),
          "a fourth matrix with color green regenerates only the declaration; the comment above and the cube below "
          "are kept");
    QByteArray grownHand=handEdited;
    grownHand.replace("view_transforms 3","view_transforms 4");
    grownHand.replace(eol+"1 0 0 3"+eol+"0 1 0 0"+eol+"0 0 1 0"+eol+"0 0 0 1"+eol,
                      eol+"1 0 0 3"+eol+"0 1 0 0"+eol+"0 0 1 0"+eol+"0 0 0 1"+eol+
                      "color green"+eol+"1 0 0 0"+eol+"0 1 0 2"+eol+"0 0 1 0"+eol+"0 0 0 1"+eol);
    const auto grownGen=nativeRun("direct-grown-generated",grown);
    const auto grownHandRun=nativeRun("direct-grown-handwritten",grownHand);
    check(sameRun(grownGen,grownHandRun) && grownGen.block.value(0)=="VIEW_TRANSFORMS 4" &&
          grownGen.counts.startsWith("5 ") && grownGen.block.contains("color green"),
          "the four-matrix generated and handwritten files dump the same matrices and colors, transform_count 5 and "
          "identical energies");
    const auto grownState=engineState(evidence("direct-grown-generated.fe"));
    check(!grownState.isEmpty() && grownState==engineState(evidence("direct-grown-handwritten.fe")) &&
          grownState.contains("transform_count 5"),
          "both four-matrix files publish transform_count 5 in the real engine");
    // Refusals before any engine.
    {
        auto s=document.model().settings;
        s.viewTransformColors[3]=" ";
        why.clear();
        const bool emptyColor=!document.setModelSettings(s,&why) && why.contains("Choose a color");
        auto t=document.model().settings;
        t.viewTransformKind="view_transform_generators";
        why.clear();
        const bool generatorColor=!document.setModelSettings(t,&why) && why.contains("only accept SWAP_COLORS");
        check(emptyColor && generatorColor && document.source()==grown,
              "a color mode with no color and a color on a generator are refused; the text is unchanged");
    }
    const auto *manual=panel->findChild<QPushButton *>("settingsViewTransformManual");
    const QUrl manualUrl(manual?manual->property("manualUrl").toString():QString());
    const auto datafile=readFile(manualUrl.toLocalFile());
    check(manual && manual->isEnabled() && manualUrl.fileName()=="datafile.htm" &&
          datafile.contains("<a name=\"view_transforms\"></a>") && datafile.contains("<a name=\"swap_colors\"></a>") &&
          datafile.contains("view_transform_generators"),
          "the view transform manual link opens the local doc/datafile.htm, which documents view_transforms, "
          "swap_colors and the generators");

    // ---- 4. double_axial_point ----------------------------------------------------------
    const auto twointor=readFile("fe/twointor.fe");
    const QByteArray axialProbe="printf \"V21T2A %d %d END\\n\", vertex[1].axial_point, vertex[2].axial_point\n";
    QByteArray dap=twointor,ap=twointor;
    dap.replace("1  0.50 0.00 0.75","1  0.50 0.00 0.75 double_axial_point fixed");
    ap.replace("1  0.50 0.00 0.75","1  0.50 0.00 0.75 axial_point fixed");
    const auto dapRun=native("double-axial-point",dap,axialProbe);
    const auto apRun=native("axial-point",ap,axialProbe);
    log<<"double_axial_point: "<<(dapRun.out.contains("WARNING 2105: Unexpected token: double_axial_point")?
                                  "WARNING 2105: Unexpected token: double_axial_point":"no 2105")
       <<"; vertex[1].axial_point vertex[2].axial_point = "<<printed(dapRun.out,"V21T2A")<<'\n'
       <<"axial_point: vertex[1].axial_point vertex[2].axial_point = "<<printed(apRun.out,"V21T2A")<<'\n';
    const auto lex=QString::fromLatin1(readFile("src/datafile.lex"));
    check(!lex.contains("double_axial_point") && lex.contains("{\"axial_point\",AXIAL_POINT_}") &&
          readFile("doc/model.htm").contains("double_axial_point"),
          "doc/model.htm names double_axial_point; src/datafile.lex has only axial_point");
    check(dapRun.out.contains("WARNING 2105: Unexpected token: double_axial_point") &&
          printed(dapRun.out,"V21T2A")=="0 0" && printed(apRun.out,"V21T2A")=="1 0" &&
          !apRun.out.contains("WARNING 2105"),
          "measured: the engine skips double_axial_point with warning 2105 and the vertex has no axial flag; "
          "axial_point loads with the flag set");
    const auto dapImport=SourceDocument::importRoot(dap,"double-axial-point.fe");
    const auto &dv=dapImport.document().vertices.value(0);
    bool guided=false;
    for(const auto &region:dapImport.opaqueRegions())
        guided|=region.coverageId=="data.symmetry" && region.label.contains("warning 2105") &&
                region.label.contains("Use axial_point") &&
                dap.mid(region.source.byteBegin,region.source.byteEnd-region.source.byteBegin)=="double_axial_point";
    check(dapImport.currentTextValid() && dapImport.opaqueRegions().size()==1 && guided &&
          !dv.properties.axialPoint && dv.properties.fixed,
          "the importer reads double_axial_point as the engine does: the word alone is kept source with the 2105 "
          "guidance to use axial_point, and the rest of the line (fixed) is read");
    {
        EditorDocument vertexDoc;
        vertexDoc.openSource(twointor,"twointor.fe",nullptr);
        vertexDoc.setSelection({{vertexDoc.model().vertices.value(0).authorId},{},{},{}});
        why.clear();
        const bool refused=!vertexDoc.setElementFlag("double_axial_point",true,&why) &&
            why.contains("warning 2105") && why.contains("Use axial_point");
        log<<"double_axial_point flag refusal: "<<why<<'\n';
        why.clear();
        const bool accepted=vertexDoc.setElementFlag("axial_point",true,&why) &&
            vertexDoc.model().vertices.value(0).properties.axialPoint;
        check(refused && accepted,
              "the element flag editor refuses double_axial_point with the same guidance and sets axial_point");
    }

    shell.confirmDiscard=nullptr;
    shell.settingsDock->raise();
    QTest::qWait(150);
    check(shell.settingsDock->grab().save(evidence("view-transforms-settings.png")),
          "Model settings dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
