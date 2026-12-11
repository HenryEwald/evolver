// 21u gate: the background metric and the header's view and display defaults.
//
// fe/metric.fe (a metric grid of macro formulas) and fe/quadm.fe (a metric
// grid with a comment between its keyword and rows) import with the metric as
// typed formula cells and no source-only region.  Generated text and the
// handwritten files give the same energies in the native CLI.  Through the
// Editor (D-238 Task 34, ide-port-metric-view; the Model settings dock is
// removed) a metric cell edit, a new metric grid, a switch to a conformal
// factor and every view and display default are typed as one Editor edit
// each; the text equals a hand-edited copy byte for byte and Undo restores
// it.  The view values read back unchanged from the native CLI (print, dump,
// the zoom prompt), from a real engine (state and geometry snapshots) and
// from the session after the Editor applies the text.  high_boundary and
// high_constraint are refused as the engine refuses them.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyIdePortMetricView(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    static const QStringList rows={"data.metric","data.view","data.display_defaults"};
    auto regions=[&](const SourceDocument &source,bool opaqueToo=false) {
        int n=0;
        for(const auto &region:source.opaqueRegions())
            if(rows.contains(region.coverageId) || (opaqueToo && region.coverageId=="roundtrip.opaque")) ++n;
        return n;
    };
    // The native CLI: a model file, a command script; the printed lines.
    auto native=[&](const QString &name,const QByteArray &source,const QByteArray &commands) {
        const auto input=evidence(name+".fe");
        if(!save(name+".fe",source)) return QString();
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",input});
        process.write(commands+"q\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(60000)) { process.kill(); process.waitForFinished(5000); }
        const auto output=process.readAll();
        save(name+"-stdout.txt",output);
        return QString::fromUtf8(output);
    };
    // The "21u ..." lines a script printed, in order.
    auto printed=[](const QString &output) {
        QStringList lines;
        static const QRegularExpression line("21u [^\\r\\n]*");
        auto it=line.globalMatch(output);
        while(it.hasNext()) lines<<it.next().captured(0).trimmed();
        return lines;
    };
    // A dump's METRIC / CONFORMAL_METRIC / KLEIN_METRIC / VIEW_MATRIX block.
    auto block=[](const QString &output,const QString &keyword) {
        const int at=output.indexOf("\n"+keyword);
        if(at<0) return QString();
        const int end=output.indexOf(QRegularExpression("\\n\\s*\\n"),at+1);
        return output.mid(at+1,end<0?-1:end-at-1).trimmed().replace("\r","");
    };
    auto numbers=[](const QStringList &lines) {
        QVector<double> values;
        for(const auto &line:lines)
            for(const auto &word:line.split(' ',Qt::SkipEmptyParts)) {
                bool ok=false; const double v=word.toDouble(&ok);
                if(ok) values<<v;
            }
        return values;
    };
    auto hasErrors=[](const QList<Diagnostic> &diagnostics) {
        for(const auto &d:diagnostics) if(d.severity==Diagnostic::Error) return true;
        return false;
    };

    check(readFile("planning/gui/validation/21t2-transforms/checks.txt").contains("RESULT PASS"),
          "21t2 prerequisite gate recorded RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the engine's words ------------------------------------------------------------
    const auto lexinit=QString::fromLatin1(readFile("src/lexinit.c"));
    const auto lexyy=QString::fromLatin1(readFile("src/lexyy.c"));
    check(lexinit.contains("case METRIC_TOK:") && lexinit.contains("case CONFORMAL_TOK:") &&
          lexinit.contains("case KLEIN_METRIC_TOK:") && lexinit.contains("case VIEW_MATRIX_TOK:") &&
          lexinit.contains("case DISPLAY_ORIGIN_TOK:") && lexinit.contains("case CLIP_COEFF_TOK:") &&
          lexinit.contains("case SLICE_COEFF_TOK:") && lexinit.contains("case INTERP_BDRY_PARAM_TOK:") &&
          lexinit.contains("case ZOOM_VERTEX_TOK:") && lexinit.contains("case ZOOM_RADIUS_TOK:"),
          "src/lexinit.c reads metric, conformal_metric, klein_metric, view_matrix, display_origin, clip_coeff, "
          "slice_coeff, interp_bdry_param, zoom_vertex and zoom_radius in the datafile header");
    check(lexyy.contains("{\"high_boundary\",V_HIGH_BOUNDARY}") && !lexinit.contains("V_HIGH_BOUNDARY") &&
          !lexinit.contains("V_HIGH_CONSTRAINT"),
          "high_boundary and high_constraint are datafile keyword-table words with no header reader");

    // ---- 2. the V14 corpus: metric.fe and quadm.fe --------------------------------------
    const QString metricPath=root.filePath("fe/metric.fe"),quadmPath=root.filePath("fe/quadm.fe");
    const auto metricText=readFile("fe/metric.fe"),quadmText=readFile("fe/quadm.fe");
    const QByteArray eol=metricText.contains("\r\n")?"\r\n":"\n";   // the worktree may check out CRLF
    const auto metricImport=SourceDocument::importRoot(metricText,metricPath);
    const auto &metricModel=metricImport.document().settings.metricView;
    check(metricImport.currentTextValid() && regions(metricImport,true)==0 && metricModel.metricKind=="metric" &&
          metricModel.metric==QVector<QVector<QString>>{{"G11","0"},{"0","G11"}},
          "fe/metric.fe imports its METRIC as a typed 2 x 2 formula grid (G11 0 / 0 G11) with no source-only or "
          "opaque region (V14: 1 data.metric region and 2 roundtrip.opaque lines)");
    const auto quadmImport=SourceDocument::importRoot(quadmText,quadmPath);
    const auto &quadmModel=quadmImport.document().settings.metricView;
    check(quadmImport.currentTextValid() && regions(quadmImport)==0 && quadmModel.metricKind=="metric" &&
          quadmModel.metric==QVector<QVector<QString>>{{"1","0","0"},{"0","1","0"},{"0","0","1"}},
          "fe/quadm.fe imports its METRIC (rows after a /* */ comment) as a typed 3 x 3 grid with no source-only "
          "region (V14: 4 data.metric regions)");
    bool linked=true;
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) {
        int n=0;
        for(const auto &link:quadmImport.links(quadmImport.document().authorId))
            if(link.role=="metric:"+QString::number(i)+":"+QString::number(j) &&
               quadmText.mid(link.byteBegin,link.byteEnd-link.byteBegin)==(i==j?"1":"0")) ++n;
        linked&=n==1;
    }
    check(linked,"each quadm metric cell links to its own bytes of the text");

    // quadm: canonical emission against the handwritten file.
    const QByteArray quadmScript=
        "printf \"21u load %.17g\\n\", total_energy\n"
        "r; g 12; r; g 12\nprintf \"21u evolved %.17g\\n\", total_energy\n"
        "list topinfo\n";
    const auto quadmCanonical=quadmImport.document().emitCanonical().source;
    const auto quadmGenerated=native("quadm-generated",quadmCanonical,quadmScript);
    const auto quadmHandwritten=native("quadm-handwritten",quadmText,quadmScript);
    log<<"quadm generated "<<printed(quadmGenerated).join(" | ")<<"; handwritten "
       <<printed(quadmHandwritten).join(" | ")<<'\n';
    check(printed(quadmGenerated).size()==2 && printed(quadmGenerated)==printed(quadmHandwritten) &&
          block(quadmGenerated,"METRIC")==block(quadmHandwritten,"METRIC") &&
          !block(quadmGenerated,"METRIC").isEmpty(),
          "quadm: the canonical emission and fe/quadm.fe print identical %.17g energies at load and after "
          "r; g 12; r; g 12, and dump the same METRIC block");

    // metric.fe: the grid with the macro written out, from the model.
    {
        auto model=metricImport.document();
        const QString body="(1 + 1/(x^2 + y^2))^2";
        model.settings.metricView.metric={{body,"0"},{"0",body}};
        const auto generated=model.emitCanonical().source;
        const QByteArray script="printf \"21u load %.17g\\n\", total_energy\n"
                                "g 5; r; g 5; r; g 5\nprintf \"21u evolved %.17g\\n\", total_energy\nlist topinfo\n";
        const auto a=native("metric-generated",generated,script),b=native("metric-handwritten",metricText,script);
        log<<"metric generated "<<printed(a).join(" | ")<<"; handwritten "<<printed(b).join(" | ")<<'\n';
        check(!hasErrors(model.validate()) &&printed(a).size()==2 && printed(a)==printed(b) &&
              block(a,"METRIC")==block(b,"METRIC") && !block(a,"METRIC").isEmpty(),
              "metric.fe: generated text whose cells hold the G11 formula prints the same %.17g energies at load "
              "and after g 5; r; g 5; r; g 5 as the handwritten macro file, and dumps the same METRIC block");
    }

    // ---- 3. the Editor: kept-text edits of the metric -------------------------------------
    // D-238 Task 34: the Model settings dock is removed; each dock gesture is
    // its text change typed in the Editor as one edit (one undo step).
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    {
        static const QStringList words={"metric","conformal_metric","klein_metric","view_matrix","display_origin",
                                        "clip_coeff","slice_coeff","interp_bdry_param","zoom_vertex","zoom_radius"};
        QStringList missing,pages;
        for(const auto &word:words) {
            const auto *topic=ws?ws->manualIndex().find(word):nullptr;
            if(topic) pages<<topic->file+"#"+topic->anchor; else missing<<word;
        }
        log<<"manual topics "<<pages.join(", ")<<'\n';
        check(ws && missing.isEmpty(),"each metric, view and display keyword has a topic in the Editor's manual index "
              "(missing: "+missing.join(", ")+")");
    }
    const auto cubeText=readFile("fe/cube.fe");
    const QString cubePath=root.filePath("fe/cube.fe");
    QString why;
    // Copies of the samples, so Save never writes fe/.
    const auto metricCopy=evidence("metric.fe"),quadmCopy=evidence("quadm.fe"),cubeCopy=evidence("cube.fe");
    save("metric.fe",metricText); save("quadm.fe",quadmText); save("cube.fe",cubeText);
    // One Editor edit: the text afterwards, and one Undo gives back `before` (then Redo).
    auto oneStep=[&](int doc,const QByteArray &before) {
        Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
        if(!ed) return false;
        const auto after=IdePort::bytes(shell,doc);
        ed->undo(); const bool back=IdePort::bytes(shell,doc)==before;
        ed->redo(); return back && IdePort::bytes(shell,doc)==after;
    };
    auto metricOf=[&](const QByteArray &text,const QString &path) {
        return SourceDocument::importRoot(text,path).document().settings.metricView;
    };
    // (a) metric.fe: one cell of its grid.
    const int metricDoc=IdePort::open(shell,metricCopy,&why);
    check(metricDoc>=0 && IdePort::bytes(shell,metricDoc)==metricText,
          "metric.fe opens in the Editor with its exact bytes "+why);
    {
        const bool typed=IdePort::patch(shell,metricDoc,"0   G11","0   2*G11");
        const auto text=IdePort::bytes(shell,metricDoc);
        const auto expected=QByteArray(metricText).replace("0   G11","0   2*G11");
        const auto metric=metricOf(text,metricPath).metric;
        check(typed && oneStep(metricDoc,metricText) && metric.value(1).value(1)=="2*G11" && text==expected,
              "a metric cell edit is one Editor edit that changes only that cell's bytes; the macro and the rest "
              "of metric.fe are byte-identical to the hand-edited copy");
        save("metric-edited-generated.fe",text);
        const QByteArray script="printf \"21u load %.17g\\n\", total_energy\n"
                                "g 5; r; g 5\nprintf \"21u evolved %.17g\\n\", total_energy\n";
        const auto a=native("metric-edited-generated",text,script);
        const auto b=native("metric-edited-handwritten",expected,script);
        log<<"metric edited generated "<<printed(a).join(" | ")<<"; handwritten "<<printed(b).join(" | ")<<'\n';
        check(printed(a).size()==2 && printed(a)==printed(b),"the edited metric.fe loads and evolves with the same "
              "%.17g energies as the hand-edited file");
    }
    // (b) quadm: the paraboloid metric its comment names, in the grid.
    const int quadmDoc=IdePort::open(shell,quadmCopy,&why);
    check(quadmDoc>=0 && IdePort::bytes(shell,quadmDoc)==quadmText,"quadm.fe opens in the Editor with its exact bytes "+why);
    const QVector<QVector<QString>> paraboloid={{"1+4*x1^2","4*x1*x2","2*x1"},{"4*x1*x2","1+4*x2^2","2*x2"},
                                                {"2*x1","2*x2","1"}};
    QByteArray paraboloidText;
    {
        const bool typed=IdePort::patch(shell,quadmDoc,"*/\n1 0 0\n0 1 0\n0 0 1\n",
                                        "*/\n1+4*x1^2 4*x1*x2 2*x1\n4*x1*x2 1+4*x2^2 2*x2\n2*x1 2*x2 1\n");
        const QByteArray rowsBefore="1 0 0"+eol+"0 1 0"+eol+"0 0 1"+eol;
        const QByteArray rowsAfter="1+4*x1^2 4*x1*x2 2*x1"+eol+"4*x1*x2 1+4*x2^2 2*x2"+eol+"2*x1 2*x2 1"+eol;
        const auto at=quadmText.indexOf("*/"+eol+rowsBefore);
        auto expected=quadmText;
        if(at>=0) expected.replace(at+2+eol.size(),rowsBefore.size(),rowsAfter);
        paraboloidText=expected;
        const auto text=IdePort::bytes(shell,quadmDoc);
        check(at>0 && typed && oneStep(quadmDoc,quadmText) && metricOf(text,quadmPath).metric==paraboloid &&
              text==expected,
              "the nine cells typed as one Editor edit: each identity entry becomes its paraboloid formula in place "
              "and the comment above the rows stays: the text equals the hand-edited quadm byte for byte");
        const QByteArray script="printf \"21u load %.17g\\n\", total_energy\n"
                                "r; g 12\nprintf \"21u evolved %.17g\\n\", total_energy\nlist topinfo\n";
        const auto a=native("quadm-paraboloid-generated",text,script);
        const auto b=native("quadm-paraboloid-handwritten",expected,script);
        log<<"quadm paraboloid generated "<<printed(a).join(" | ")<<"; handwritten "<<printed(b).join(" | ")<<'\n';
        check(printed(a).size()==2 && printed(a)==printed(b) && block(a,"METRIC")==block(b,"METRIC") &&
              printed(a)!=printed(quadmHandwritten),
              "the paraboloid quadm gives the same %.17g energies and METRIC dump as the hand-edited file, and "
              "differs from the Euclidean run");
    }
    // (c) quadm: a conformal factor replaces the grid block.
    {
        const auto begin=paraboloidText.indexOf("METRIC"+eol);
        const auto end=paraboloidText.indexOf("2*x1 2*x2 1"+eol);
        auto expected=paraboloidText;
        if(begin>=0 && end>begin) expected.replace(begin,end+QByteArray("2*x1 2*x2 1").size()+eol.size()-begin,
                                                   "conformal_metric 1+x1^2"+eol);
        const QString lf=ws?ws->editorAt(quadmDoc)->text():QString();
        const auto from=lf.indexOf("METRIC\n"),to=lf.indexOf("2*x1 2*x2 1\n");
        const bool typed=from>=0 && to>from &&
            IdePort::patch(shell,quadmDoc,lf.mid(from,to+12-from),"conformal_metric 1+x1^2\n");
        const auto text=IdePort::bytes(shell,quadmDoc);
        check(begin>0 && typed && oneStep(quadmDoc,paraboloidText) &&
              metricOf(text,quadmPath).metricKind=="conformal_metric" && text==expected,
              "the conformal metric typed in place of the METRIC block (keyword through last row) is one "
              "conformal_metric line; the rest of quadm is unchanged");
        const QByteArray script="printf \"21u load %.17g\\n\", total_energy\n"
                                "r; g 12\nprintf \"21u evolved %.17g\\n\", total_energy\nlist topinfo\n";
        const auto a=native("quadm-conformal-generated",text,script);
        const auto b=native("quadm-conformal-handwritten",expected,script);
        log<<"quadm conformal generated "<<printed(a).join(" | ")<<"; handwritten "<<printed(b).join(" | ")<<'\n';
        check(printed(a).size()==2 && printed(a)==printed(b) &&
              block(a,"CONFORMAL_METRIC")==block(b,"CONFORMAL_METRIC") && !block(a,"CONFORMAL_METRIC").isEmpty(),
              "the conformal quadm gives the same %.17g energies and CONFORMAL_METRIC dump as the hand-edited file");
        const auto again=SourceDocument::importRoot(text,quadmPath);
        check(again.currentTextValid() && regions(again)==0 &&
              again.document().settings.metricView.conformalMetric=="1+x1^2",
              "the conformal text imports back as the typed conformal factor");
        Ide::FeEditor *ed=ws?ws->editorAt(quadmDoc):nullptr;
        if(ed) { ed->undo(); ed->undo(); }
        const auto restored=IdePort::bytes(shell,quadmDoc);
        check(restored==quadmText && metricOf(restored,quadmPath)==quadmModel,
              "two Undo steps restore quadm's bytes and its identity metric");
    }
    // Refusals the engine makes too.
    {
        auto model=quadmImport.document();
        model.settings.metricView.kleinMetric=true;
        const auto klein=model.validate();
        auto conflict=false;
        for(const auto &d:klein) conflict|=d.code=="metric_conflict";
        auto conformalGrid=quadmImport.document();
        conformalGrid.settings.metricView.metric[2].removeLast();
        auto arity=false;
        for(const auto &d:conformalGrid.validate()) arity|=d.code=="metric_arity";
        check(conflict && arity,"klein_metric with a metric grid (the engine ignores the grid) and a short metric "
              "row (engine error 1072) are refused");
    }

    // ---- 4. klein_metric: a string in the unit disk -----------------------------------------
    {
        const QByteArray klein="space_dimension 2\nstring\nklein_metric\n\nvertices\n1 0.5 0\n2 0 0.5\n3 -0.5 0\n"
                               "4 0 -0.5\n\nedges\n1 1 2\n2 2 3\n3 3 4\n4 4 1\n";
        const auto imported=SourceDocument::importRoot(klein,"klein.fe");
        check(imported.currentTextValid() && regions(imported)==0 && imported.document().settings.metricView.kleinMetric,
              "a handwritten klein_metric string imports the switch with no source-only region");
        const QByteArray script="printf \"21u load %.17g\\n\", total_energy\n"
                                "g 5\nprintf \"21u evolved %.17g\\n\", total_energy\nlist topinfo\n";
        const auto a=native("klein-generated",imported.document().emitCanonical().source,script);
        const auto b=native("klein-handwritten",klein,script);
        log<<"klein generated "<<printed(a).join(" | ")<<"; handwritten "<<printed(b).join(" | ")<<'\n';
        check(printed(a).size()==2 && printed(a)==printed(b) && a.contains("KLEIN_METRIC") && b.contains("KLEIN_METRIC"),
              "generated and handwritten klein strings print the same %.17g energies and dump KLEIN_METRIC");
        auto outside=imported.document(); outside.vertices[0].coordinates={"1.5","0"};
        bool refused=false;
        for(const auto &d:outside.validate()) refused|=d.code=="klein_disk";
        const auto c=native("klein-outside",outside.emitCanonical().source,script);
        check(refused && c.contains("ERROR 2087"),
              "a Klein vertex outside the unit disk is refused, as the engine refuses it (error 2087)");
    }

    // ---- 5. view and display defaults, typed in the Editor on cube.fe ----------------------
    const QByteArray viewHeader=
        "view_matrix"+eol+"0.5 0 0 0.25"+eol+"0 0.5 0 -0.125"+eol+"0 0 0.5 0"+eol+"0 0 0 1"+eol+
        "display_origin 0.1 0.2 0.3"+eol+
        "clip_coeff = {{1,0,0,0.75},{0,1,0,0.5}}"+eol+
        "slice_coeff = {0,0,1,0.5}"+eol+
        "interp_bdry_param"+eol+"zoom_vertex 3"+eol+"zoom_radius 2.5"+eol;
    const auto handwritten=viewHeader+cubeText;
    {
        const auto imported=SourceDocument::importRoot(handwritten,cubePath);
        const auto &mv=imported.document().settings.metricView;
        check(imported.currentTextValid() && regions(imported)==0 && mv.viewMatrix.size()==4 &&
              mv.viewMatrix[1][3]=="-0.125" && mv.displayOrigin==QVector<QString>{"0.1","0.2","0.3"} &&
              mv.clipCoeff==QVector<QVector<QString>>{{"1","0","0","0.75"},{"0","1","0","0.5"}} &&
              mv.sliceCoeff==QVector<QString>{"0","0","1","0.5"} && mv.interpBdryParam && mv.zoomVertex=="3" &&
              mv.zoomRadius=="2.5",
              "a handwritten cube with every view and display default imports each as typed values with no "
              "source-only region");
    }
    const int cubeDoc=IdePort::open(shell,cubeCopy,&why);
    check(cubeDoc>=0 && IdePort::bytes(shell,cubeDoc)==cubeText,"cube.fe opens in the Editor with its exact bytes "+why);
    QByteArray cubeView;
    {
        Ide::FeEditor *ed=ws?ws->editorAt(cubeDoc):nullptr;
        const QString header=QString::fromLatin1(viewHeader).replace("\r\n","\n");
        const bool typed=ed && ed->applyTextEdits({Ide::TextEdit{0,0,header}});
        const auto text=IdePort::bytes(shell,cubeDoc);
        cubeView=text;
        const auto again=SourceDocument::importRoot(text,cubePath);
        check(typed && oneStep(cubeDoc,cubeText) && again.currentTextValid() && regions(again)==0 &&
              again.document().settings.metricView==SourceDocument::importRoot(handwritten,cubePath).document().settings.metricView,
              "every view and display default typed above the cube's elements is one Editor edit; the text imports "
              "back as the handwritten file's values");
        check(text==handwritten && text.endsWith(cubeText.mid(cubeText.indexOf("vertices"))),
              "the kept cube text gains the header lines, equals the handwritten file byte for byte and keeps its "
              "elements and read program");
        save("cube-view-generated.fe",text);
        save("cube-view-handwritten.fe",handwritten);
        const QByteArray script=
            "printf \"21u energy %.17g\\n\", total_energy\n"
            "printf \"21u origin %.17g %.17g %.17g\\n\", display_origin[1], display_origin[2], display_origin[3]\n"
            "printf \"21u clip1 %.17g %.17g %.17g %.17g\\n\", clip_coeff[1][1], clip_coeff[1][2], clip_coeff[1][3], "
            "clip_coeff[1][4]\n"
            "printf \"21u clip2 %.17g %.17g %.17g %.17g\\n\", clip_coeff[2][1], clip_coeff[2][2], clip_coeff[2][3], "
            "clip_coeff[2][4]\n"
            "printf \"21u slice %.17g %.17g %.17g %.17g\\n\", slice_coeff[1], slice_coeff[2], slice_coeff[3], "
            "slice_coeff[4]\n"
            "printf \"21u interp %g\\n\", interp_bdry_param\n"
            "list topinfo\nZ\n\n\n";
        const auto a=native("cube-view-generated",text,script),b=native("cube-view-handwritten",handwritten,script);
        const auto zoom=[](const QString &output) {
            static const QRegularExpression prompt("Enter zoom vertex number \\((\\d+)\\).*Enter cut-off radius "
                                                   "\\(([-0-9.]+)\\)",QRegularExpression::DotMatchesEverythingOption);
            const auto m=prompt.match(output);
            return m.hasMatch()?m.captured(1)+" "+m.captured(2):QString();
        };
        log<<"cube view generated "<<printed(a).join(" | ")<<" | zoom "<<zoom(a)<<"\n  VIEW_MATRIX "
           <<block(a,"VIEW_MATRIX").replace('\n',"; ")<<"\ncube view handwritten "<<printed(b).join(" | ")
           <<" | zoom "<<zoom(b)<<"\n  VIEW_MATRIX "<<block(b,"VIEW_MATRIX").replace('\n',"; ")<<'\n';
        const QStringList expected={"21u energy 6","21u origin 0.10000000000000001 0.20000000000000001 "
            "0.29999999999999999","21u clip1 1 0 0 0.75","21u clip2 0 1 0 0.5","21u slice 0 0 1 0.5","21u interp 1"};
        check(printed(a)==expected && printed(b)==expected,
              "the native CLI prints the entered display origin, both clip planes, the slice plane and "
              "interp_bdry_param back unchanged from generated and handwritten text (energy 6 in both)");
        const auto viewValues=numbers(block(a,"VIEW_MATRIX").split('\n').mid(1,4));
        check(viewValues==QVector<double>{0.5,0,0,0.25,0,0.5,0,-0.125,0,0,0.5,0,0,0,0,1} &&
              block(a,"VIEW_MATRIX")==block(b,"VIEW_MATRIX"),
              "both dumps write the entered view matrix back unchanged");
        check(zoom(a)=="3 2.500000" && zoom(b)=="3 2.500000",
              "the zoom command offers vertex 3 and radius 2.5 as its defaults in both runs");
    }
    // A real engine: the state and geometry snapshots.
    {
        struct Observed { QString clip,slice,view; };
        auto run=[&](const QString &name,const QString &path) {
            Observed seen;
            Engine engine(nullptr);
            engine.options={"-p1"};
            engine.launch(engineExecutable,path,root.absolutePath());
            const bool loaded=wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
                engine.ready && !engine.failed;
            if(!loaded) { log<<name<<" did not load\n"; return seen; }
            auto join=[](const QJsonArray &values) {
                QStringList out;
                for(const auto &value:values) {
                    if(value.isArray()) {
                        QStringList row;
                        for(const auto &item:value.toArray()) row<<item.toVariant().toString();
                        out<<"{"+row.join(",")+"}";
                    } else out<<value.toVariant().toString();
                }
                return out.join(",");
            };
            const auto display=engine.stateValues.value("display").toObject();
            seen.clip=join(display.value("clip_coeff").toArray());
            seen.slice=join(display.value("slice_coeff").toArray());
            const auto before=engine.geometrySnapshot;
            engine.submit("showq");
            wait([&] { return engine.geometrySnapshot>before; },15000);
            seen.view=join(engine.geometryManifest.value("view_matrix").toArray());
            engine.stop(); wait([&] { return engine.finished; },10000);
            log<<name<<" clip_coeff "<<seen.clip<<"\n  slice_coeff "<<seen.slice<<"\n  view_matrix "<<seen.view<<'\n';
            return seen;
        };
        const auto a=run("real engine generated",evidence("cube-view-generated.fe"));
        const auto b=run("real engine handwritten",evidence("cube-view-handwritten.fe"));
        check(a.clip.startsWith("{1,0,0,0.75") && a.clip.contains("{0,1,0,0.5") && a.slice.startsWith("0,0,1,0.5") &&
              a.clip==b.clip && a.slice==b.slice,
              "a real engine publishes the entered clip and slice planes unchanged in the state snapshot, the same "
              "for generated and handwritten text");
        check(a.view=="{0.5,0,0,0.25},{0,0.5,0,-0.125},{0,0,0.5,0},{0,0,0,1}" && a.view==b.view,
              "a real engine publishes the entered view matrix unchanged in its geometry snapshot, the same for "
              "generated and handwritten text");
        // The session: the Editor saves and applies its cube text (F5).
        const bool applied=ws && ws->save(cubeDoc,&why) && IdePort::apply(shell,cubeCopy,120000,&why);
        Observed session;
        if(applied && shell.engine) {
            const auto display=shell.engine->stateValues.value("display").toObject();
            auto flat=[](const QJsonArray &values) {
                QStringList out;
                for(const auto &value:values) {
                    if(value.isArray()) {
                        QStringList row;
                        for(const auto &item:value.toArray()) row<<item.toVariant().toString();
                        out<<"{"+row.join(",")+"}";
                    } else out<<value.toVariant().toString();
                }
                return out.join(",");
            };
            session.clip=flat(display.value("clip_coeff").toArray());
            session.slice=flat(display.value("slice_coeff").toArray());
        }
        log<<"session clip_coeff "<<session.clip<<"\n  slice_coeff "<<session.slice<<'\n';
        check(applied && session.clip==a.clip && session.slice==a.slice,
              "the Editor applies its cube text in the session, which publishes the same clip and slice planes "+why);
    }
    // The canonical emission and Author JSON of the Editor text.
    const auto cubeModel=SourceDocument::importRoot(cubeView,cubePath).document();
    {
        const auto canonical=cubeModel.emitCanonical().source;
        const auto imported=SourceDocument::importRoot(canonical,"canonical.fe");
        const auto json=ModelDocument::deserialize(cubeModel.serialize(),nullptr);
        check(imported.currentTextValid() && imported.document().settings.metricView==cubeModel.settings.metricView &&
              json && json->settings.metricView==cubeModel.settings.metricView,
              "the canonical emission and Author JSON of the Editor text keep every metric, view and display value");
    }
    // A zoom vertex that names no vertex is a warning, as the engine only warns at its zoom command.
    {
        auto model=cubeModel; model.settings.metricView.zoomVertex="99";
        bool warned=false,error=false;
        for(const auto &d:model.validate())
            if(d.code=="zoom_vertex") { warned|=d.severity==Diagnostic::Warning; error|=d.severity==Diagnostic::Error; }
        const auto c=native("cube-zoom99",model.emitCanonical().source,"Z\n\n\n");
        check(warned && !error && c.contains("WARNING 1640"),
              "zoom_vertex 99 on the cube warns: the engine loads it and its zoom command reports warning 1640");
    }

    // ---- 6. high_boundary and high_constraint ---------------------------------------------
    for(const QByteArray &word:{QByteArray("high_boundary"),QByteArray("high_constraint")}) {
        const auto source=word+eol+cubeText;
        const auto imported=SourceDocument::importRoot(source,cubePath);
        bool diagnosed=false;
        for(const auto &d:imported.diagnostics()) diagnosed|=d.code=="unsupported_display_default";
        const auto output=native("cli-"+QString::fromLatin1(word),source,"printf \"21u energy %g\\n\", total_energy\n");
        check(!imported.currentTextValid() && diagnosed && output.contains("SYNTAX ERROR 1106") &&
              output.contains("Illegal token '"+QString::fromLatin1(word)+"'"),
              QString::fromLatin1(word)+" in a datafile header is refused with guidance, as the engine refuses it "
              "(SYNTAX ERROR 1106)");
    }

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
