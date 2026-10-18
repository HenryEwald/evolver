// 21d gate: datafile spelling aliases.
//
// Through the real Author, Declarations and Model settings docks and the plain
// CLI:
//   1. every datafile_keywords[] token of src/datafile.lex spelled more than
//      one way is listed with the canonical keyword and coverage row the
//      importer gives each spelling (lexer-aliases.csv); the colon spellings
//      of the section keywords and the manual's synonyms (doc/datafile.htm)
//      are listed too, the ones the engine refuses (EQUATION, sqgauss) with
//      its error;
//   2. one fixture per alias family (sections, declarations, integrands,
//      legacy energies) plus fe/sphere.fe and fe/knotty.fe import with no
//      source-only region of the three alias rows; each alias spelling is
//      recorded with its canonical keyword; the same file respelled
//      canonically imports as the same model, and the plain CLI (-p1) loads
//      both with the same element counts and energy;
//   3. visual edits of each fixture keep every alias spelling (the kept text
//      equals the previous text with exactly that change; a new vertex goes
//      into the `Vertex:` section, not a new one) and the patched file loads
//      in the CLI with the changed values and the same energy;
//   4. the Author dock names each alias spelling with its canonical meaning,
//      and its Datafile manual button opens doc/datafile.htm, which documents
//      the synonyms;
//   5. the 25 sample datafiles are imported again: none keeps a source-only
//      region of the three rows (corpus-aliases.csv).
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

#include <algorithm>
#include <functional>

using namespace Authoring;

namespace {

// The `21d ` lines a CLI session printed, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21d ")) lines<<line;
    }
    return lines;
}

bool aliasRow(const QString &row)
{
    return row=="data.aliases" || row=="data.integrand_aliases" || row=="data.legacy_energy_aliases";
}

// The text with every alias spelling replaced by its canonical keyword.
QByteArray respelled(const SourceDocument &imported)
{
    auto bytes=imported.sourceBytes();
    auto aliases=imported.aliasSpellings();
    std::sort(aliases.begin(),aliases.end(),[](const AliasSpelling &a,const AliasSpelling &b) {
        return a.source.byteBegin>b.source.byteBegin;
    });
    for(const auto &alias:aliases)
        bytes.replace(alias.source.byteBegin,alias.source.byteEnd-alias.source.byteBegin,alias.canonical.toLatin1());
    return bytes;
}

QStringList spellings(const QVector<AliasSpelling> &aliases)
{
    QStringList result;
    for(const auto &alias:aliases) result<<alias.spelling+"="+alias.canonical;
    return result;
}

}

int verifyAliases(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto cli=[&](const QString &file,const QStringList &commands,QByteArray *all=nullptr) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                         QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(environment);
        process.setWorkingDirectory(QFileInfo(file).absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",QFileInfo(file).fileName()});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        process.waitForFinished(180000);
        const auto out=process.readAllStandardOutput()+process.readAllStandardError();
        if(all) *all=out;
        writePath(evidence("cli/"+QFileInfo(file).completeBaseName()+".txt"),out);
        return markedLines(out);
    };
    const auto countsLine=QStringLiteral("printf \"21d counts %g %g %g %g %.15g\\n\", vertex_count, edge_count, "
                                         "facet_count, body_count, total_energy");

    check(readPath("planning/gui/validation/21c-lexical/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21c gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    shell.confirmDiscard=[&](const QString &) { return true; };
    for(const auto &sub: {"in","out","cli"}) { QDir(evidence(sub)).removeRecursively(); QDir().mkpath(evidence(sub)); }
    shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(1);
    auto *author=shell.authorDocument;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *textState=shell.findChild<QLabel *>("authorTextState");
    auto *pane=shell.findChild<QPlainTextEdit *>("authorSource");
    auto *vertexTable=shell.findChild<QTableWidget *>("authorVertexTable");
    auto *edgeTable=shell.findChild<QTableWidget *>("authorEdgeTable");
    auto *facetTable=shell.findChild<QTableWidget *>("authorFacetTable");
    auto *bodyTable=shell.findChild<QTableWidget *>("authorBodyTable");
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    auto *placeVertex=shell.findChild<QPushButton *>("authorPlaceVertex");
    auto *volume=shell.findChild<QLineEdit *>("authorBodyVolume");
    auto *parameterName=shell.findChild<QLineEdit *>("declParameterName");
    auto *parameterValue=shell.findChild<QLineEdit *>("declParameterValue");
    auto *setParameter=shell.findChild<QPushButton *>("declSetParameter");
    auto *fix=shell.findChild<QPushButton *>("declFix");
    auto *integralOrder2D=shell.findChild<QLineEdit *>("settingsIntegralOrder2D");
    auto *applySettings=shell.findChild<QPushButton *>("settingsApply");
    auto *manual=shell.findChild<QPushButton *>("authorManual");
    check(author && status && textState && pane && vertexTable && edgeTable && facetTable && bodyTable &&
          coordinates && placeVertex && volume && parameterName && parameterValue && setParameter && fix &&
          integralOrder2D && applySettings && manual,
          "the Author, Declarations and Model settings docks have every control this gate uses");

    // ---- 1. the lexer's alias table -------------------------------------------------------
    {
        const auto lexer=QString::fromLatin1(readPath("src/datafile.lex"));
        const auto begin=lexer.indexOf("datafile_keywords[] =");
        const auto end=lexer.indexOf("};",begin);
        QMap<QString,QStringList> byToken;
        static const QRegularExpression entry("\\{\\s*\"([^\"]+)\"\\s*,\\s*([^}\\s]+)\\s*\\}");
        auto it=entry.globalMatch(lexer.mid(begin,end-begin));
        int entries=0;
        while(it.hasNext()) {
            const auto m=it.next(); ++entries;
            if(!byToken[m.captured(2)].contains(m.captured(1))) byToken[m.captured(2)]<<m.captured(1);
        }
        QFile csv(evidence("lexer-aliases.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"spelling,lexer_token,canonical,coverage_row,source\n";
        QHash<QString,QString> rowOf;
        for(const auto &alias:datafileKeywordAliases()) rowOf.insert(alias.canonical,alias.coverageId);
        QStringList wrong; int aliased=0,spelled=0;
        for(auto group=byToken.cbegin();group!=byToken.cend();++group) {
            if(group.value().size()<2) continue;
            ++aliased;
            QSet<QString> canonical;
            for(const auto &spelling:group.value()) {
                const auto c=QString::fromLatin1(canonicalKeyword(spelling.toLatin1()));
                canonical.insert(c); ++spelled;
                out<<spelling<<','<<group.key()<<','<<c<<','<<rowOf.value(c,"(none)")<<",datafile_keywords\n";
                if(!rowOf.contains(c)) wrong<<spelling+" -> "+c+" (no table row)";
            }
            if(canonical.size()!=1) wrong<<group.value().join('/')+" read as "+QStringList(canonical.values()).join('/');
        }
        // Every table spelling is one the lexer knows, as its canonical's token
        // (gap_constant/spring_constant: two tokens, one case of lexinit.c).
        QHash<QString,QString> tokenOf;
        for(auto group=byToken.cbegin();group!=byToken.cend();++group)
            for(const auto &spelling:group.value()) tokenOf.insert(spelling,group.key());
        for(const auto &alias:datafileKeywordAliases()) {
            if(!tokenOf.contains(alias.canonical)) wrong<<alias.canonical+" is not in datafile_keywords";
            for(const auto &spelling:alias.spellings) {
                if(!tokenOf.contains(spelling)) wrong<<spelling+" is not in datafile_keywords";
                else if(tokenOf.value(spelling)!=tokenOf.value(alias.canonical) && alias.canonical!="gap_constant")
                    wrong<<spelling+" is not "+alias.canonical+"'s token";
            }
            if(alias.canonical=="gap_constant")
                out<<"spring_constant,"<<tokenOf.value("spring_constant")<<",gap_constant,data.aliases,"
                     "src/lexinit.c case SPRING_CONSTANT_/GAP_CONSTANT_; doc/datafile.htm synonym\n";
        }
        // Colon spellings: a colon is whitespace to the lexer.
        QStringList colon;
        for(const auto &section: {"vertices","vertex","edges","edge","faces","face","facets","facet","bodies","body"}) {
            const auto spelling=QByteArray(section)+":";
            const auto c=QString::fromLatin1(canonicalKeyword(spelling));
            out<<spelling<<",(colon is whitespace),"<<c<<",data.aliases,datafile.lex whitespace\n";
            colon<<QString::fromLatin1(spelling)+" -> "+c;
            if(c.endsWith(':') || !QStringList{"vertices","edges","faces","bodies"}.contains(c)) wrong<<colon.last();
        }
        for(const auto &[spelling,canonical]: std::initializer_list<std::pair<const char *,const char *>>{
                {"function:","formula:"},{"formula:","formula:"},{"scalar_integrand:","scalar_integrand:"}}) {
            const auto c=canonicalKeyword(spelling);
            out<<spelling<<",(colon kept before a value),"<<c<<','<<rowOf.value(QString(canonical).remove(':'))
               <<",datafile.lex whitespace\n";
            if(c!=canonical) wrong<<QString(spelling)+" -> "+QString::fromLatin1(c);
        }
        // The three rows' named keywords are all in the table.
        QStringList rows;
        for(const auto &line: QString::fromUtf8(readPath("gui/authoring/coverage.csv")).split('\n')) {
            const auto id=line.section(',',0,0);
            if(id!="data.integrand_aliases" && id!="data.legacy_energy_aliases") continue;
            for(const auto &word: line.section(',',2,2).split(';')) {
                const auto c=QString::fromLatin1(canonicalKeyword(word.toLatin1()));
                rows<<word+"->"+c;
                if(!rowOf.contains(c)) wrong<<word+" (row "+id+") has no table entry";
            }
        }
        log<<"lexer: "<<entries<<" entries, "<<aliased<<" tokens spelled more than one way, "<<spelled<<" spellings; "
           <<"colon: "<<colon.join(", ")<<"; row keywords: "<<rows.join(", ")<<'\n';
        check(entries>150 && aliased>=15 && wrong.isEmpty(),
              QString("lexer: every one of the %1 datafile_keywords tokens spelled more than one way (%2 spellings) "
                      "reads as one canonical keyword with a coverage row; every table spelling is the lexer's; colon "
                      "section spellings read as the section; every keyword the two classification rows name is in "
                      "the table (lexer-aliases.csv)%3").arg(aliased).arg(spelled)
                  .arg(wrong.isEmpty()?QString():": "+wrong.join("; ")));
    }

    // ---- manual-only synonyms the engine refuses ---------------------------------------------
    const auto cube=readPath("fe/cube.fe");
    const QByteArray nl=cube.contains("\r\n")?"\r\n":"\n";
    auto lines=[&](QByteArray text) { return text.replace("\n",nl); };
    auto replaced=[&](QByteArray text,const QByteArray &from,const QByteArray &to) {
        const auto a=lines(from),b=lines(to);
        return text.count(a)==1?text.replace(a,b):QByteArray();
    };
    {
        const auto equation=replaced(replaced(cube,"vertices\n","constraint 1\nequation: x3 = 0\n\nvertices\n"),
                                     "1  0.0 0.0 0.0 \n","1  0.0 0.0 0.0 constraint 1\n");
        writePath(evidence("in/equation.fe"),equation);
        const auto sqgauss=replaced(cube,"vertices\n","sqgauss 0.5\n\nvertices\n");
        writePath(evidence("in/sqgauss.fe"),sqgauss);
        QByteArray a,b;
        cli(evidence("in/equation.fe"),{countsLine},&a);
        cli(evidence("in/sqgauss.fe"),{countsLine},&b);
        const auto importA=SourceDocument::importRoot(equation,evidence("in/equation.fe"));
        const auto importB=SourceDocument::importRoot(sqgauss,evidence("in/sqgauss.fe"));
        log<<"manual-only: EQUATION importer "<<importA.diagnostics().value(0).message<<"; sqgauss importer "
           <<importB.diagnostics().value(0).message<<'\n';
        check(!importA.currentTextValid() && a.contains("ERROR 1691") && !importB.currentTextValid() &&
              importB.diagnostics().value(0).code=="unknown_keyword" && b.contains("ERROR 1106"),
              "manual: doc/datafile.htm calls EQUATION a synonym of FORMULA and sqgauss one of "
              "squared_gaussian_curvature, but the datafile lexer knows neither (CLI: DATAFILE ERROR 1691 Expected "
              "function definition; SYNTAX ERROR 1106 Illegal token); the importer refuses both too");
    }

    // ---- 2. fixtures, canonical respelling, CLI equivalence -----------------------------------
    struct Fixture {
        QString name; QByteArray bytes;
        QStringList expected;   // alias spelling=canonical, in file order
        bool exact=true;        // a sample file: `expected` must be among its spellings
    };
    QVector<Fixture> fixtures;
    {
        auto sections=cube;
        sections=replaced(sections,"vertices\n","Vertex:\n");
        sections=replaced(sections,"edges  /* given by endpoints and attribute */\n",
                          "edge:  /* given by endpoints and attribute */\n");
        sections=replaced(sections,"faces  /* given by oriented edge loop */\n","FACET  /* given by oriented edge loop */\n");
        sections=replaced(sections,"bodies  /* one body, defined by its oriented faces */\n",
                          "body:  /* one body, defined by its oriented faces */\n");
        fixtures.append({"sections",sections,{"Vertex:=vertices","edge:=edges","FACET=faces","body:=bodies"}});

        auto declarations=cube;
        declarations=replaced(declarations,"vertices\n",
            "parameters hh = 1\noptimising_parameter tilt = 0 pdelta = 0.001\nspring_constant 2\n"
            "constraints 1 nonnegative\nfunction x3 + 0*tilt = 0\n"
            "boundaries 1 parameter 1\nx1: p1\nx2: -1\nx3: hh\n\nvertices\n");
        declarations=replaced(declarations,"1  0.0 0.0 0.0 \n","1  0.0 0.0 0.0 constraints 1\n");
        declarations=replaced(declarations,"8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  0.5  boundaries 1\n");
        declarations=replaced(declarations,"6  -4 -3 -2  -1\n","6  -4 -3 -2  -1 nodisplay\n");
        fixtures.append({"declarations",declarations,{"parameters=parameter","optimising_parameter=optimizing_parameter",
            "spring_constant=gap_constant","constraints=constraint","function=formula","boundaries=boundary",
            "constraints=constraint","boundaries=boundary","nodisplay=no_display"}});

        auto integrands=cube;
        integrands=replaced(integrands,"vertices\n",
            "integration_order_2d 4\n"
            "quantity zq info_only method facet_scalar_integral global\nscalar_integrand z\n"
            "quantity zr info_only method facet_scalar_integral global\nscalar_integrand: z\n\nvertices\n");
        integrands=replaced(integrands,"5   5  6  7   8\n","5   5  6  7   8 tension 2\n");
        integrands=replaced(integrands,"  volume 1\n","  volume 1 tension 0\n");
        fixtures.append({"integrands",integrands,{"integration_order_2d=integral_order_2d","tension=density",
                                                  "tension=density"}});

        auto legacy=cube;
        legacy=replaced(legacy,"vertices\n",
            "squared_curvature 0.5\nsquared_gaussian_curvature 0.25\napprox_curvature\n\nvertices\n");
        fixtures.append({"legacy",legacy,{"squared_curvature=square_curvature",
            "squared_gaussian_curvature=square_gaussian_curvature","approx_curvature=approximate_curvature"}});
        fixtures.append({"sphere",readPath("fe/sphere.fe"),{"vertices:=vertices","edges:=edges","faces:=faces",
                                                            "bodies:=bodies"},false});
        // `boundary 1 parameter 1`: `parameter` is the canonical spelling of
        // the PARAMETERS_ token, so the file has no alias of this form.
        fixtures.append({"knotty",readPath("fe/knotty.fe"),{},false});
    }
    for(const auto &fixture:fixtures) {
        const QString tag=fixture.name+": ";
        const auto file=evidence("in/"+fixture.name+".fe");
        writePath(file,fixture.bytes);
        const auto imported=SourceDocument::importRoot(fixture.bytes,file);
        QStringList aliasOpaque,rows;
        for(const auto &region:imported.opaqueRegions()) {
            if(aliasRow(region.coverageId)) aliasOpaque<<region.label;
            if(!rows.contains(region.coverageId)) rows<<region.coverageId;
        }
        const auto got=spellings(imported.aliasSpellings());
        log<<tag<<"valid "<<imported.currentTextValid()<<", aliases "<<got.join(", ")<<", source-only rows "
           <<rows.join(", ")<<'\n';
        for(const auto &d:imported.diagnostics()) log<<tag<<"diagnostic "<<d.code<<" line "<<d.line<<": "<<d.message<<'\n';
        const auto &d=imported.document();
        bool recorded=fixture.exact?got==fixture.expected:true;
        for(const auto &want:fixture.expected) recorded&=got.contains(want);
        check(!fixture.bytes.isEmpty() && imported.currentTextValid() && aliasOpaque.isEmpty() && recorded,
              tag+QString("imports as valid text (%1 vertices, %2 edges, %3 facets, %4 bodies, %5 parameters, %6 "
                          "constraints, %7 boundaries, %8 quantities) with no source-only region of the alias rows; "
                          "alias spellings recorded: %9")
                  .arg(d.vertices.size()).arg(d.edges.size()).arg(d.facets.size()).arg(d.bodies.size())
                  .arg(d.parameters.size()).arg(d.constraints.size()).arg(d.boundaries.size())
                  .arg(d.quantities.size()).arg(got.join(", ")));
        const auto canonicalBytes=respelled(imported);
        const auto canonicalFile=evidence("in/"+fixture.name+"-canonical.fe");
        writePath(canonicalFile,canonicalBytes);
        const auto canonical=SourceDocument::importRoot(canonicalBytes,canonicalFile,&imported.document());
        check(canonical.currentTextValid() && canonical.aliasSpellings().isEmpty() &&
              canonical.document().toJson()==imported.document().toJson(),
              tag+"respelled with each canonical keyword (in/"+fixture.name+"-canonical.fe) it imports as the "
                  "same model and has no alias spelling");
        const auto a=cli(file,{countsLine}),b=cli(canonicalFile,{countsLine});
        log<<tag<<"CLI alias "<<a.join(" | ")<<"; canonical "<<b.join(" | ")<<'\n';
        check(a.size()==1 && a==b,
              tag+"the plain CLI (-p1) loads the alias and the canonical spelling with the same counts and energy: "+
                  a.value(0));
    }

    // ---- 3./4. visual edits keep the spellings; the editor names them -------------------------
    auto selectOnly=[&](QTableWidget *table,const QList<int> &rows) {
        for(auto *other: {vertexTable,edgeTable,facetTable,bodyTable}) other->clearSelection();
        QTest::qWait(10);
        for(const int row:rows) table->selectionModel()->select(table->model()->index(row,0),
            QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(20);
    };
    auto fixEdge1=[&]() { selectOnly(edgeTable,{0}); click(fix); return true; };
    auto bodyVolume=[&](const QString &value) {
        return [&,value]() {
            selectOnly(bodyTable,{0}); volume->setText(value); volume->setFocus();
            QTest::keyClick(volume,Qt::Key_Return); QTest::qWait(20); return true;
        };
    };
    struct Step { QString name; std::function<bool()> act; QByteArray from,to; };
    struct Journey { QString fixture; QVector<Step> steps; QString changed,expected; };
    QVector<Journey> journeys;
    journeys.append({"sections",{
        {"Place vertex (2, 2, 2) inserts vertex 9 into the Vertex: section",[&] {
            coordinates->setText("2, 2, 2"); click(placeVertex); return true; },
         "8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  2  2  2\n"},
        {"Fix on edge 1 adds one word to its line",fixEdge1,"1   1 2   \n","1   1 2 fixed   \n"},
        {"body 1 volume 1.25 rewrites its value",bodyVolume("1.25"),"  volume 1\n","  volume 1.25\n"}},
        "printf \"21d changed %g %g %g\\n\", vertex[9].x, edge[1].fixed, body[1].target","21d changed 2 1 1.25"});
    journeys.append({"declarations",{
        {"Declarations: parameter hh = 2 rewrites its value on the `parameters` line",[&] {
            parameterName->setText("hh"); parameterValue->setText("2"); click(setParameter); return true; },
         "parameters hh = 1\n","parameters hh = 2\n"},
        {"Fix on edge 1 adds one word to its line",fixEdge1,"1   1 2   \n","1   1 2 fixed   \n"}},
        "printf \"21d changed %g %g %g\\n\", hh, edge[1].fixed, vertex[9].z","21d changed 2 1 2"});
    journeys.append({"integrands",{
        {"Model settings: integral_order_2d 6 rewrites the value on the integration_order_2d line",[&] {
            integralOrder2D->setText("6"); click(applySettings); return true; },
         "integration_order_2d 4\n","integration_order_2d 6\n"},
        {"body 1 volume 2 rewrites its value; `tension 0` stays",bodyVolume("2"),
         "  volume 1 tension 0\n","  volume 2 tension 0\n"}},
        "printf \"21d changed %g %g\\n\", integral_order_2d, body[1].target","21d changed 6 2"});
    journeys.append({"legacy",{
        {"Fix on edge 1 adds one word to its line",fixEdge1,"1   1 2   \n","1   1 2 fixed   \n"}},
        "printf \"21d changed %g\\n\", edge[1].fixed","21d changed 1"});
    journeys.append({"sphere",{
        // Not a Fix: fixing edge 1 (on constraint 1, with an energy integrand)
        // changes the energy at load (measured 2.94280904158206 ->
        // 2.70710678118655), so the energy comparison would not hold.
        {"body 1 volume 2 rewrites its value in the bodies: section",bodyVolume("2"),
         "1    1    volume 2*pi*rad^3/3  volconst","1    1    volume 2  volconst"}},
        "printf \"21d changed %g\\n\", body[1].target","21d changed 2"});
    for(const auto &journey:journeys) {
        const QString tag=journey.fixture+" (Author dock): ";
        const auto input=evidence("in/"+journey.fixture+".fe");
        const auto original=readPath(input);
        QString why;
        author->newEmpty();
        const bool opened=shell.openAuthorModel(input,&why);
        shell.renderAuthor();
        QTest::qWait(20);
        const auto openedAliases=spellings(author->aliasSpellings());
        const auto shown=textState->property("aliasSpellings").toStringList();
        QStringList expectedShown;
        for(const auto &alias:author->aliasSpellings()) {
            const auto entry=QString("%1 = %2 (%3)").arg(alias.spelling,alias.canonical,alias.meaning);
            if(!expectedShown.contains(entry)) expectedShown<<entry;
        }
        log<<tag<<"shown: "<<textState->text()<<'\n';
        check(opened && author->source()==original && !openedAliases.isEmpty() && shown==expectedShown &&
              textState->text().contains("Keyword spellings kept as written") &&
              textState->text().contains(shown.value(0)),
              tag+"Open keeps the exact bytes and the dock names each alias spelling with its canonical meaning ("+
                  shown.join("; ")+") "+why);
        int step=0;
        for(const auto &item:journey.steps) {
            ++step;
            const auto before=author->source();
            const int entries=author->historySize();
            const bool acted=item.act();
            QTest::qWait(20);
            const auto after=author->source();
            QByteArray expected=before;
            const auto from=lines(item.from),to=lines(item.to);
            const bool unique=expected.count(from)==1;
            expected.replace(from,to);
            const bool exact=unique && after==expected;
            if(!exact) {
                writePath(evidence("out/"+journey.fixture+"-step"+QString::number(step)+"-got.fe"),after);
                writePath(evidence("out/"+journey.fixture+"-step"+QString::number(step)+"-expected.fe"),expected);
            }
            log<<tag<<"step "<<step<<" status: "<<status->text()<<'\n';
            check(acted && exact && author->textPreserved() && author->historySize()==entries+1 &&
                  spellings(author->aliasSpellings())==openedAliases &&
                  pane->toPlainText()==QString::fromUtf8(after).replace("\r\n","\n"),
                  tag+item.name+": the kept text equals the previous text with exactly that change and keeps every "
                      "alias spelling ("+QString::number(openedAliases.size())+")");
        }
        const auto savedPath=evidence("out/"+journey.fixture+".fe");
        check(shell.saveAuthorModel(savedPath,&why) && readPath(savedPath)==author->source(),
              tag+"Save model .fe writes the patched text with its original spellings "+why);
        const QStringList commands{countsLine,journey.changed};
        const auto patched=cli(savedPath,commands),opened0=cli(input,{countsLine});
        log<<tag<<"CLI original "<<opened0.join(" | ")<<"; patched "<<patched.join(" | ")<<'\n';
        const bool sameEnergy=patched.size()==2 && opened0.size()==1 &&
            patched[0].section(' ',-1)==opened0[0].section(' ',-1);
        check(sameEnergy && patched.value(1)==journey.expected,
              tag+"the plain CLI loads the patched file with the changed values ("+patched.value(1)+") and the same "
                  "energy at load as the original ("+opened0.value(0)+")");
        while(author->canUndo()) author->undo();
        shell.renderAuthor();
        check(author->source()==original,tag+"Author Undo back to Open restores the opened bytes");
    }
    {
        const auto url=manual->property("manualUrl").toString();
        const auto page=readPath(QUrl(url).toLocalFile());
        check(manual->isEnabled() && url.endsWith("/datafile.htm") && page.contains("Optimising_parameter\" is a synonym") &&
              page.contains("name=\"squared_curvature\"") && page.contains("(synonym: <tt>DENSITY</tt>)") &&
              page.contains("synonyms for <tt>FORMULA</tt>"),
              "help: the Author dock's Datafile manual button opens the local doc/datafile.htm ("+url+"), which names "
              "the optimising_parameter, squared_curvature, tension/density and function/formula synonyms");
    }

    // ---- 5. the sample corpus ------------------------------------------------------------------
    {
        QFile csv(evidence("corpus-aliases.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"file,text_valid,alias_spellings,alias_row_source_only,first_diagnostic\n";
        int files=0,valid=0,spelled=0,opaqueAlias=0;
        QStringList invalid;
        for(const auto &name:QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto imported=SourceDocument::importRoot(readPath("fe/"+name),root.filePath("fe/"+name));
            ++files; if(imported.currentTextValid()) ++valid; else invalid<<name;
            int opaque=0;
            for(const auto &region:imported.opaqueRegions()) if(aliasRow(region.coverageId)) ++opaque;
            opaqueAlias+=opaque; spelled+=imported.aliasSpellings().size();
            out<<name<<','<<imported.currentTextValid()<<",\""<<spellings(imported.aliasSpellings()).join(' ')<<"\","
               <<opaque<<','<<(imported.diagnostics().isEmpty()?QString():imported.diagnostics().first().code)<<'\n';
        }
        log<<"corpus: "<<valid<<'/'<<files<<" valid, "<<spelled<<" alias spellings, "<<opaqueAlias
           <<" alias-row source-only regions; not valid: "<<invalid.join(' ')<<'\n';
        check(files>=25 && valid==files && opaqueAlias==0 && spelled>0,
              QString("corpus: %1 of %2 sample datafiles import as valid text (21c: 24; fe/knotty.fe's `boundary 1 "
                      "parameter 1` now imports), %3 alias spellings recorded, no source-only region of the three alias "
                      "rows (corpus-aliases.csv)%4").arg(valid).arg(files).arg(spelled)
                  .arg(invalid.isEmpty()?QString():"; not valid: "+invalid.join(", ")));
    }

    author->newEmpty();
    shell.renderAuthor();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}
