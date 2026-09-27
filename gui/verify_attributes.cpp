// 21m gate: extra attribute declarations and initial values.
//
// Through the real Declarations and Author docks, the active engine and the
// plain CLI (bin/evolver.exe -p1):
//   1. what `define <element> attribute NAME TYPE[n]...` and an element
//      line's initializer do is measured live on the CLI (datatypes, element
//      types and their spellings, names, sizes, scalar and array values in
//      every form the reader takes or refuses), and the author document
//      accepts exactly what the reader takes and reads the same values; each
//      accepted probe's canonical emission prints the same values;
//   2. a vertex, an edge, a facet and a body attribute are declared with the
//      Declarations dock and given values with the Author dock's value grid
//      on a plain cube; the kept text, its canonical emission and the
//      handwritten file print the same values (also after refining), a value
//      on the wrong element type or a name the reader refuses is refused, the
//      grid reads each value back, kept text takes value, clear, type and
//      remove edits as byte patches, and Apply loads it;
//   3. fe/mylarcube.fe, fe/relaxed.fe, fe/knotty.fe and fe/addload_example.fe
//      import with every declaration typed and no data.attributes region;
//      fe/mylarcube.fe's five declarations made again with the form on a
//      copy without them print the same values and energies in the CLI;
//      fe/relaxed.fe's ref_coord values set again with the grid read back as
//      the handwritten ones (the CLI is built with MAXCOORD 4 and refuses the
//      5-dimensional file, ERROR 1061);
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

#include <tuple>

using namespace Authoring;

namespace {

// A unit cube; probes append words to vertex 1, edge 1, facet 1 and body 1.
const char *cubeBody=
    "vertices\n"
    "1  0.0 0.0 0.0%1\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2%2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9%3\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n6  -4 -3 -2  -1\n"
    "bodies\n"
    "1   1 2 3 4 5 6 volume 1%4\n";

struct Probe {
    QString name;
    QString header;                    // define lines (after `parameter pp = 2`)
    QString vertex,edge,facet,body;    // words appended to element 1's line
    bool accept=false;                 // the author document takes it
    bool loads=false;                  // the engine loads it
    QStringList reads;                 // expressions printed after the load
    QStringList values;                // their values (%.17g)
    QStringList output;                // substrings of the CLI output
    QString refusal;                   // substring of the author's first refusal
    QString note;
};

// Lines `21m <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    // A marked value is a number; after a read section that leaves the
    // prompt at `more>` (fe/mylarcube.fe) the engine prints the next prompt
    // on the same line, so values are found anywhere in the output.
    QMap<QString,QString> values;
    static const QRegularExpression mark(
        "21m (\\w+) ([-+]?(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][-+]?[0-9]+)?|-?nan|-?inf)");
    for(auto it=mark.globalMatch(QString::fromUtf8(bytes));it.hasNext();) {
        const auto m=it.next();
        values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

QStringList readScript(const QStringList &reads)
{
    QStringList script;
    for(int i=0;i<reads.size();++i)
        script<<QString("printf \"21m r%1 %.17g\\n\", %2").arg(i+1).arg(reads[i]);
    script<<"printf \"21m energy %.17g\\n\", total_energy";
    return script;
}

}

int verifyAttributes(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    for(const auto &sub: {"cli","probes"}) {
        QDir(evidence(sub)).removeRecursively();
        QDir().mkpath(evidence(sub));
    }
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",datafile});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        const auto out=process.readAll();
        writePath(evidence("cli/"+name+".txt"),out+"\n[exit code "+QByteArray::number(process.exitCode())+"]\n");
        return out;
    };
    auto attributeRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) if(r.coverageId=="data.attributes")
            found<<QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
        return found;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21l-element-flags/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21l gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the reader's rules, measured live, against the author document --------------------
    auto d=[](const QString &line) { return "define "+line+"\n"; };
    const QString s32="abcdefghijabcdefghijabcdefghijabc";   // 33 characters
    const QVector<Probe> probes={
        {"base","","","","","",true,true,{},{},{},{},"the reference: energy 6"},
        {"t_real",d("vertex attribute aa real"),"aa 2.5","","","",true,true,{"vertex[1].aa"},{"2.5"},{},{},""},
        {"t_integer",d("vertex attribute ii integer"),"ii 2.7","","","",true,true,{"vertex[1].ii"},{"2"},{},{},
         "stored converted: 2.7 is 2"},
        {"t_ulong_int",d("vertex attribute ul ulong_int"),"ul 7","","","",true,true,{"vertex[1].ul"},{"7"},{},{},""},
        {"t_uchar",d("vertex attribute uc uchar"),"uc 65","","","",true,true,{"vertex[1].uc"},{"65"},{},{},""},
        {"t_ushort_int",d("vertex attribute us ushort_int"),"us 9","","","",true,true,{"vertex[1].us"},{"9"},{},{},""},
        {"t_uint",d("vertex attribute ui uint"),"","","","",true,true,{"vertex[1].ui"},{"0"},{},{},"declared only"},
        {"t_uint_value",d("vertex attribute ui uint"),"ui 11","","","",false,true,{"vertex[1].ui"},{"0"},{"2105"},
         "does not read uint","read_single_value() has no uint case: the value is skipped with warning 2105"},
        {"t_long_int",d("vertex attribute li long_int"),"","","","",true,true,{"vertex[1].li"},{"0"},{},{},"declared only"},
        {"t_long_int_value",d("vertex attribute li long_int"),"li 5","","","",false,true,{"vertex[1].li"},{"0"},{"2105"},
         "does not read long_int","no long_int case either"},
        {"t_char",d("vertex attribute ch char"),"ch 3","","","",true,true,{"vertex[1].ch"},{"3"},{},{},""},
        {"t_short_int",d("vertex attribute sh short_int"),"sh -4","","","",true,true,{"vertex[1].sh"},{"-4"},{},{},""},
        {"t_string",d("vertex attribute st string"),"","","","",false,false,{},{},{"1068"},"1068",""},
        {"t_procedure",d("vertex attribute pr procedure"),"","","","",false,false,{},{},{"1068"},"1068",""},
        {"t_element_id",d("vertex attribute ei element_id"),"","","","",false,true,{},{},{},"not a numeric datatype",
         "the engine loads it but cannot print it (ERROR 3667); not offered"},
        {"e_vertices",d("vertices attribute aa real"),"aa 1","","","",true,true,{"vertex[1].aa"},{"1"},{},{},
         "section spelling of the element type"},
        {"e_faces",d("faces attribute fa real"),"","","fa 3","",true,true,{"facet[1].fa"},{"3"},{},{},""},
        {"e_edge",d("edge attribute ee real"),"","ee 4","","",true,true,{"edge[1].ee"},{"4"},{},{},""},
        {"e_body",d("body attribute bb real[2]"),"","","","bb {3,4}",true,true,{"body[1].bb[1]","body[1].bb[2]"},
         {"3","4"},{},{},""},
        {"e_facetedge",d("facetedge attribute fe real"),"","","","",true,true,{"facetedge[1].fe"},{"0"},{},{},
         "declared only: facet-edges have no datafile lines"},
        {"n_single",d("vertex attribute q real"),"","","","",false,true,{},{},{"2329"},"single-letter",
         "the engine warns 2329"},
        {"n_parameter",d("vertex attribute pp real"),"","","","",false,false,{},{},{"1067"},"1067",""},
        {"n_datafile_keyword",d("vertex attribute density real"),"","","","",false,false,{},{},{"1067"},"1067",""},
        {"n_command_keyword",d("vertex attribute refine real"),"","","","",false,true,{},{},{"2328"},"2328",
         "the engine warns 2328 and cannot read it back"},
        {"n_builtin",d("vertex attribute vertexnormal real"),"","","","",false,false,{},{},{"1067"},"1067",""},
        {"n_duplicate",d("vertex attribute aa real")+d("edge attribute aa real"),"","","","",false,false,{},{},
         {"1067"},"1067","one name across every element type"},
        {"n_long",d("vertex attribute "+s32+" real"),"","","","",false,true,{},{},{},"31 characters",
         "the engine cuts the name to 31 characters"},
        {"s_zero",d("vertex attribute vz real[0]"),"","","","",true,true,{},{},{},{},"an empty array"},
        {"s_eight",d("vertex attribute a8 real[1][1][1][1][1][1][1][2]"),"a8 {{{{{{{{1,2}}}}}}}}","","","",true,true,
         {"vertex[1].a8[1][1][1][1][1][1][1][2]"},{"2"},{},{},"eight dimensions"},
        {"s_nine",d("vertex attribute a9 real[1][1][1][1][1][1][1][1][1]"),"","","","",false,false,{},{},{"2566"},
         "2566",""},
        {"s_negative",d("vertex attribute vn real[-1]"),"","","","",false,false,{},{},{"1069"},"1069",""},
        {"s_fraction",d("vertex attribute vf real[2.5]"),"","","","",false,false,{},{},{"1069"},"1069",""},
        {"s_expression",d("vertex attribute vx real[1+2]"),"","","","",false,false,{},{},{"1106"},"1069",""},
        {"s_space",d("vertex attribute vs real [3]"),"vs {1,2,3}","","","",true,true,{"vertex[1].vs[3]"},{"3"},{},{},
         "a space before [3]"},
        {"v_expression",d("vertex attribute aa real"),"aa 2*pi","","","",true,true,{"vertex[1].aa"},
         {"6.2831853071795862"},{},{},""},
        {"v_parameter",d("vertex attribute aa real"),"aa pp+1 fixed","","","",true,true,{"vertex[1].aa","vertex[1].fixed"},
         {"3","1"},{},{},""},
        {"v_flat",d("vertex attribute vv real[3]"),"vv 1 2 3","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"1","2","3"},{},{},"no braces"},
        {"v_flat_commas",d("vertex attribute vv real[3]"),"vv 1,2,3","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"1","2","3"},{},{},""},
        {"v_braces",d("vertex attribute vv real[3]"),"vv {1, 2, 3}","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"1","2","3"},{},{},""},
        {"v_braces_spaces",d("vertex attribute vv real[3]"),"vv {1 2 3}","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"1","2","3"},{},{},""},
        {"v_negatives",d("vertex attribute vv real[3]"),"vv -1 -2 -3","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"-1","-2","-3"},{},{},"a sign after a space starts a value"},
        {"v_subtraction",d("vertex attribute vv real[3]"),"vv 1 - 2 3","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"-1","3","0"},{},{},"`1 - 2` is one value"},
        {"v_few",d("vertex attribute vv real[3]"),"vv 1 2","","","",true,true,
         {"vertex[1].vv[1]","vertex[1].vv[2]","vertex[1].vv[3]"},{"1","2","0"},{},{},"missing entries are 0"},
        {"v_many",d("vertex attribute vv real[3]"),"vv 1 2 3 4","","","",false,false,{},{},{"2511"},"2511",""},
        {"v_matrix",d("vertex attribute mm real[2][2]"),"mm {{1,2},{3,4}}","","","",true,true,
         {"vertex[1].mm[1][1]","vertex[1].mm[1][2]","vertex[1].mm[2][1]","vertex[1].mm[2][2]"},{"1","2","3","4"},{},{},""},
        {"v_matrix_partial",d("vertex attribute mm real[2][2]"),"mm {{1},{3,4}}","","","",true,true,
         {"vertex[1].mm[1][1]","vertex[1].mm[1][2]","vertex[1].mm[2][1]","vertex[1].mm[2][2]"},{"1","0","3","4"},{},{},""},
        {"v_matrix_flat",d("vertex attribute mm real[2][2]"),"mm 1 2 3 4","","","",false,true,
         {"vertex[1].mm[1][1]"},{"0"},{"2105"},"nested braces","the reader ignores the values with warnings"},
        {"v_matrix_rows",d("vertex attribute mm real[2][2]"),"mm {1,2},{3,4}","","","",false,false,{},{},{"2134"},
         "2134",""},
        {"v_matrix_rows_many",d("vertex attribute mm real[2][2]"),"mm {{1,2},{3,4},{5,6}}","","","",false,false,{},{},
         {"2133"},"2133",""},
        {"v_scalar_braces",d("vertex attribute aa real"),"aa {3}","","","",false,false,{},{},{"2587"},"2587",""},
        {"v_missing",d("vertex attribute aa real"),"aa fixed","","","",false,false,{},{},{"2587"},"2587",""},
        {"v_vertex_on_edge",d("vertex attribute aa real"),"","aa 5","","",false,true,{"vertex[1].aa"},{"0"},{"2110"},
         "misreads","the edge reader ignores the value with warning 2110"},
        {"v_edge_on_vertex",d("edge attribute ee real"),"ee 5","","","",false,false,{},{},{"2511"},"misreads",""},
        {"v_twice",d("vertex attribute aa real"),"aa 1 aa 2","","","",false,true,{"vertex[1].aa"},{"2"},{},"twice",
         "the reader keeps the last"},
        {"f_function",d("vertex attribute fz real function {self.fz := 7;}"),"","","","",false,false,{},{},{"2099"},
         "2099",""},
        {"all",d("vertex attribute ref_coord real[3]")+d("vertex attribute old_vid integer")+
               d("edge attribute hooke_size real")+d("facet attribute form_factors real[2][2]")+d("body attribute bb real"),
         "ref_coord {0.5, 2*pi, -3}","hooke_size 0.25","form_factors {{1, 2}, {3, 4}}","bb 2.5",true,true,
         {"vertex[1].ref_coord[1]","vertex[1].ref_coord[2]","vertex[1].ref_coord[3]","edge[1].hooke_size",
          "facet[1].form_factors[1][2]","facet[1].form_factors[2][1]","body[1].bb"},
         {"0.5","6.2831853071795862","-3","0.25","2","3","2.5"},{},{},"every element type"},
    };
    int probeAgree=0,emitted=0,emittedSame=0;
    QStringList probeTable,probeDiffer,emitDiffer;
    for(const auto &p: probes) {
        auto word=[](const QString &w) { return w.isEmpty()?QString():" "+w; };
        const auto text="parameter pp = 2\n"+p.header+
            QString::fromLatin1(cubeBody).arg(word(p.vertex),word(p.edge),word(p.facet),word(p.body));
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto out=cliOn("probe-"+p.name,path,readScript(p.reads));
        const auto values=marked(out);
        const auto outText=QString::fromUtf8(out);
        bool engineOk=p.loads?values.value("energy")=="6":values.value("energy").isEmpty();
        if(p.loads) for(int i=0;i<p.reads.size();++i) engineOk&=values.value("r"+QString::number(i+1))==p.values.value(i);
        for(const auto &s: p.output) engineOk&=outText.contains(s);
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &x: imported.diagnostics()) errors<<x.message;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Error) errors<<x.message;
        const bool opaque=!imported.opaqueRegions().isEmpty();
        const bool accepted=imported.currentTextValid() && errors.isEmpty() && !opaque;
        const bool refusalOk=p.accept || errors.join(" | ").contains(p.refusal);
        const bool ok=engineOk && accepted==p.accept && refusalOk;
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto again=marked(cliOn("probe-"+p.name+"-canonical",emittedPath,readScript(p.reads)));
            const bool same=again==values && !values.isEmpty();
            emittedSame+=same;
            if(!same) emitDiffer<<p.name;
            emitNote=same?"canonical emission prints the same values":"canonical emission DIFFERS";
        }
        probeAgree+=ok;
        QStringList read;
        for(int i=0;i<p.reads.size();++i) read<<p.reads[i]+"="+values.value("r"+QString::number(i+1));
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\t"+(values.value("energy").isEmpty()?QString("not loaded"):"energy "+values.value("energy"))+
                    "\t"+read.join(" ")+"\t"+p.note+"\t"+emitNote+"\t"+
                    (errors.isEmpty()?(opaque?QString("source-only region"):QString()):errors.first().left(200));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tload\tvalues read\tnote\temission\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the declarations and initial values the datafile reader takes "
                  "(datatypes, element types and spellings, names, sizes, scalar and array initializers) and holds "
                  "the values it reads: %1/%2 probes, measured live on the CLI (probes.txt, cli/probe-*.txt)%3")
              .arg(probeAgree).arg(probes.size()).arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission prints the same values in the CLI: %1/%2%3")
              .arg(emittedSame).arg(emitted).arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));
    // The value parser against the engine's own shapes (no engine involved).
    {
        const auto a=parseAttributeInitializer("{{1},{3,4}}",{2,2});
        const auto b=parseAttributeInitializer("1 -2 3",{3});
        const auto c=parseAttributeInitializer("2 * pp",{});
        const auto text=attributeInitializerText({2,2},{"1","","3","4"});
        check(a.error.isEmpty() && a.entries==QVector<QString>({"1","","3","4"}) && b.entries==QVector<QString>({"1","-2","3"}) &&
              c.entries==QVector<QString>({"2 * pp"}) && text=="{{1, 0}, {3, 4}}",
              "the initializer reader splits values as the engine does ({{1},{3,4}} -> 1,_,3,4; `1 -2 3` three values; "
              "`2 * pp` one) and the value editor writes nested braces with 0 for an empty cell ("+text+")");
    }

    // ---- 2. attributes declared and valued with the widgets on a plain cube ---------------------
    shell.setAuthorMode(true);
    auto &document=*shell.authorDocument;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *declStatus=shell.findChild<QLabel *>("declStatus");
    auto *element=shell.findChild<QComboBox *>("declAttributeElement");
    auto *name=shell.findChild<QLineEdit *>("declAttributeName");
    auto *type=shell.findChild<QComboBox *>("declAttributeType");
    auto *sizes=shell.findChild<QLineEdit *>("declAttributeSizes");
    auto *declare=shell.findChild<QPushButton *>("declAddAttribute");
    auto *update=shell.findChild<QPushButton *>("declUpdateAttribute");
    auto *remove=shell.findChild<QPushButton *>("declRemoveAttribute");
    auto *attributeTable=shell.findChild<QTableWidget *>("declAttributeTable");
    auto *declManual=shell.findChild<QPushButton *>("declAttributeManual");
    auto *choice=shell.findChild<QComboBox *>("authorAttribute");
    auto *grid=shell.findChild<QTableWidget *>("authorAttributeEntries");
    auto *setValue=shell.findChild<QPushButton *>("authorSetAttribute");
    auto *clearValue=shell.findChild<QPushButton *>("authorClearAttribute");
    auto *authorManual=shell.findChild<QPushButton *>("authorAttributeManual");
    check(status && declStatus && element && name && type && sizes && declare && update && remove && attributeTable &&
          declManual && choice && grid && setValue && clearValue && authorManual && element->count()==5 &&
          type->count()==9 && choice->accessibleName()=="Extra attribute" &&
          grid->accessibleName()=="Extra attribute value entries",
          "the Declarations dock has the extra attribute form (5 element types, 9 numeric datatypes, sizes, Declare, "
          "Update, Remove, Manual) and the Author dock the value row (attribute, entry grid, Set, Clear, Manual; "
          "accessible names)");
    const auto plain=("parameter pp = 2\n"+QString::fromLatin1(cubeBody).arg("","","","")).toUtf8();
    const auto plainPath=evidence("cube-plain.fe");
    writePath(plainPath,plain);
    QString why;
    const bool opened=document.openSource(plain,plainPath,&why);
    shell.renderAuthor();
    auto tables={shell.authorVertexTable,shell.authorEdgeTable,shell.authorFacetTable,shell.authorBodyTable};
    auto selectRows=[&](QTableWidget *table,const QList<int> &rows) {
        for(auto *t: tables) t->clearSelection();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    int entries=0;
    auto entry=[&](auto gesture) {
        const int size=document.historySize(),cursor=document.historyCursor();
        gesture();
        const bool added=document.historyCursor()!=cursor || document.historySize()!=size;
        entries+=added;
        return added;
    };
    auto declareWith=[&](const QString &e,const QString &n,const QString &t,const QString &s) {
        shell.declarationDock->raise();
        element->setCurrentText(e); name->setText(n); type->setCurrentText(t); sizes->setText(s);
        return entry([&] { click(declare); });
    };
    auto chooseAttribute=[&](const QString &attribute) {
        for(int i=0;i<choice->count();++i)
            if(choice->itemText(i).startsWith(attribute+" (")) { choice->setCurrentIndex(i); break; }
        shell.renderAuthor();
    };
    auto setCells=[&](QTableWidget *table,int row,const QString &attribute,const QStringList &cells) {
        shell.authorDock->raise();
        selectRows(table,{row});
        chooseAttribute(attribute);
        int k=0;
        for(int r=0;r<grid->rowCount();++r) for(int c=0;c<grid->columnCount();++c)
            if(auto *cell=grid->item(r,c)) cell->setText(cells.value(k++));
        const bool added=entry([&] { click(setValue); });
        if(!added) log<<"set "<<attribute<<" on row "<<row<<" not added: "<<status->text()<<'\n';
        return added;
    };
    auto gridText=[&] {
        QStringList cells;
        for(int r=0;r<grid->rowCount();++r) for(int c=0;c<grid->columnCount();++c)
            cells<<(grid->item(r,c)?grid->item(r,c)->text():QString());
        return cells;
    };
    bool gestures=opened;
    gestures&=declareWith("vertex","ref_coord","real","3");
    gestures&=declareWith("vertex","old_vid","integer","");
    gestures&=declareWith("edge","hooke_size","real","");
    gestures&=declareWith("facet","form_factors","real","2 2");
    gestures&=declareWith("body","bb","real","");
    // Names and shapes the reader refuses: no Author entry.
    QStringList declRefusals;
    bool declRefused=true;
    for(const auto &[n,s,code]: std::initializer_list<std::tuple<const char *,const char *,const char *>>{
            {"density","","1067"},{"refine","","2328"},{"q","","2329"},{"ref_coord","","1067"},
            {"a9","1 1 1 1 1 1 1 1 1","2566"},{"neg","-1","1069"}}) {
        const bool added=declareWith("vertex",n,"real",s);
        declRefusals<<QString(n)+": "+declStatus->text();
        declRefused&=!added && declStatus->text().contains(code);
    }
    shell.authorDock->raise();
    gestures&=setCells(shell.authorVertexTable,0,"ref_coord",{"0.5","2*pi","-3"});
    gestures&=setCells(shell.authorVertexTable,1,"old_vid",{"7"});
    gestures&=setCells(shell.authorEdgeTable,0,"hooke_size",{"0.25"});
    gestures&=setCells(shell.authorFacetTable,0,"form_factors",{"1","2","3","4"});
    gestures&=setCells(shell.authorBodyTable,0,"bb",{"2.5"});
    // The grid reads the value back from the selected element.
    selectRows(shell.authorFacetTable,{0});
    chooseAttribute("form_factors");
    const auto readBack=gridText();
    const bool gridShape=grid->rowCount()==2 && grid->columnCount()==2 &&
                         grid->verticalHeaderItem(1) && grid->verticalHeaderItem(1)->text()=="form_factors[2]";
    // A value on the wrong element type is refused with the reader's behavior.
    const bool wrong=!setCells(shell.authorEdgeTable,0,"ref_coord",{"1","2","3"});
    const auto wrongText=status->text();
    const auto &model=document.model();
    const bool typed=model.attributes.size()==5 && model.vertices.value(0).properties.extras.size()==1 &&
                     model.vertices.value(0).properties.extras.value(0).value=="{0.5, 2*pi, -3}" &&
                     model.edges.value(0).properties.extras.value(0).value=="0.25" &&
                     model.facets.value(0).properties.extras.value(0).value=="{{1, 2}, {3, 4}}" &&
                     model.bodies.value(0).extras.value(0).value=="2.5";
    const auto built=document.source();
    const auto builtPath=evidence("cube-widgets.fe");
    writePath(builtPath,built);
    const auto builtText=QString::fromUtf8(built);
    const bool spelled=builtText.contains("define vertex attribute ref_coord real[3]\n") &&
                       builtText.contains("define facet attribute form_factors real[2][2]\n") &&
                       builtText.contains("1  0.0 0.0 0.0 ref_coord {0.5, 2*pi, -3}\n") &&
                       builtText.contains("2  1.0 0.0 0.0 old_vid 7\n") &&
                       builtText.contains("1   1 2 hooke_size 0.25\n") &&
                       builtText.contains("1   1 10 -5  -9 form_factors {{1, 2}, {3, 4}}\n") &&
                       builtText.contains("volume 1 bb 2.5\n");
    log<<"declaration refusals:\n";
    for(const auto &line: declRefusals) log<<"  "<<line<<'\n';
    log<<"wrong element type: "<<wrongText<<'\n';
    log<<"widgets: opened "<<opened<<" ("<<why<<"), gestures "<<gestures<<", typed "<<typed<<", entries "<<entries
       <<", grid read back "<<readBack.join(",")<<"; text:\n"<<builtText<<'\n';
    check(gestures && typed && spelled && entries==10,
          QString("five attributes declared with the Declarations form (vertex ref_coord real[3], vertex old_vid "
                  "integer, edge hooke_size, facet form_factors real[2][2], body bb) and five values set with the "
                  "entry grid on their elements: %1 Author entries, typed in the model and written as declarations "
                  "and initializers (cube-widgets.fe)").arg(entries));
    check(declRefused,"a name or shape the reader refuses is refused by the Declarations form with the engine's "
                      "number and adds no Author entry (density 1067, refine 2328, q 2329, a second ref_coord 1067, "
                      "nine dimensions 2566, size -1 1069)");
    check(wrong && wrongText.contains("is a vertex attribute") && gridShape &&
          readBack==QStringList({"1","2","3","4"}),
          "a vertex attribute's value on an edge is refused (the edge reader misreads it) and the grid reads a "
          "facet's 2 x 2 value back from the selection with its index headers");
    // The widget-built text, its canonical emission and the handwritten file.
    const QStringList cubeReads={"vertex[1].ref_coord[1]","vertex[1].ref_coord[2]","vertex[1].ref_coord[3]",
        "vertex[1].old_vid","vertex[2].old_vid","edge[1].hooke_size","edge[2].hooke_size","facet[1].form_factors[1][1]",
        "facet[1].form_factors[1][2]","facet[1].form_factors[2][1]","facet[1].form_factors[2][2]","body[1].bb"};
    auto cubeScript=readScript(cubeReads);
    cubeScript<<"r"<<"printf \"21m rvertices %d\\n\", sum(vertex,1)"
              <<"printf \"21m rhooke %.17g\\n\", sum(edge,hooke_size)"
              <<"printf \"21m rref %.17g\\n\", sum(vertex,ref_coord[2])"
              <<"printf \"21m rform %.17g\\n\", sum(facet,form_factors[2][2])"
              <<"g 5"<<"printf \"21m g5 %.17g\\n\", total_energy";
    auto hand=QString("parameter pp = 2\n")+probes.last().header+
        QString::fromLatin1(cubeBody).arg(" ref_coord {0.5, 2*pi, -3}"," hooke_size 0.25"," form_factors {{1, 2}, {3, 4}}",
                                          " bb 2.5");
    hand.replace("2  1.0 0.0 0.0\n","2  1.0 0.0 0.0 old_vid 7\n");
    const auto handPath=evidence("cube-handwritten.fe");
    writePath(handPath,hand.toUtf8());
    const auto canonicalPath=evidence("cube-widgets-canonical.fe");
    writePath(canonicalPath,model.emitCanonical().source);
    const auto handValues=marked(cliOn("cube-handwritten",handPath,cubeScript));
    const auto widgetValues=marked(cliOn("cube-widgets",builtPath,cubeScript));
    const auto canonicalValues=marked(cliOn("cube-widgets-canonical",canonicalPath,cubeScript));
    QStringList rows{"value\twidgets\tcanonical\thandwritten"};
    int identical=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto key=it.key();
        const int index=key.startsWith('r') && key.mid(1).toInt()>0?key.mid(1).toInt()-1:-1;
        rows<<(index>=0?cubeReads.value(index):key)+"\t"+widgetValues.value(key)+"\t"+canonicalValues.value(key)+"\t"+it.value();
        identical+=widgetValues.value(key)==it.value() && canonicalValues.value(key)==it.value();
    }
    writePath(evidence("cube-values.txt"),(rows.join('\n')+"\n").toUtf8());
    check(handValues.size()==cubeReads.size()+6 && identical==handValues.size() && handValues.value("r2")=="6.2831853071795862" &&
          handValues.value("r5")=="7" && handValues.value("r4")=="0",
          QString("the widget-built cube, its canonical emission and the handwritten file print the same 12 attribute "
                  "values, energy, and after r the vertex count and the sums of the inherited values, and the energy "
                  "after g 5: %1/%2 identical (cube-values.txt)").arg(identical).arg(handValues.size()));
    // Kept text: value, clear, type and remove edits are byte patches.
    {
        const auto before=document.source();
        const bool changed=setCells(shell.authorVertexTable,0,"ref_coord",{"0.5","pi","-3"});
        auto expected=before; expected.replace("ref_coord {0.5, 2*pi, -3}","ref_coord {0.5, pi, -3}");
        const bool exactValue=changed && document.source()==expected;
        selectRows(shell.authorEdgeTable,{0});
        chooseAttribute("hooke_size");
        const bool cleared=entry([&] { click(clearValue); });
        auto expectedClear=expected; expectedClear.replace("1   1 2 hooke_size 0.25\n","1   1 2\n");
        const bool exactClear=cleared && document.source()==expectedClear;
        // Change bb's datatype with the Update button: only the type word changes.
        shell.declarationDock->raise();
        attributeTable->clearSelection();
        attributeTable->selectRow(4);
        QTest::qWait(10);
        const bool loaded=name->text()=="bb";
        type->setCurrentText("integer");
        const bool retyped=entry([&] { click(update); });
        auto expectedType=expectedClear;
        expectedType.replace("define body attribute bb real\n","define body attribute bb integer\n");
        const bool exactType=retyped && document.source()==expectedType;
        // Remove old_vid: refused while vertex 2 holds a value, then removed.
        attributeTable->clearSelection();
        attributeTable->selectRow(1);
        QTest::qWait(10);
        const bool removeRefused=!entry([&] { click(remove); }) && declStatus->text().contains("still has a value");
        shell.authorDock->raise();
        selectRows(shell.authorVertexTable,{1});
        chooseAttribute("old_vid");
        entry([&] { click(clearValue); });
        shell.declarationDock->raise();
        attributeTable->clearSelection();
        attributeTable->selectRow(1);
        QTest::qWait(10);
        const bool removed=entry([&] { click(remove); });
        const auto afterRemove=QString::fromUtf8(document.source());
        const bool exactRemove=removed && !afterRemove.contains("old_vid") &&
                               afterRemove.contains("define vertex attribute ref_coord real[3]\n");
        auto *undo=shell.findChild<QPushButton *>("authorUndo");
        log<<"kept text: value "<<exactValue<<" clear "<<exactClear<<" loaded "<<loaded<<" type "<<exactType
           <<" remove refused "<<removeRefused<<" ("<<declStatus->text()<<") removed "<<exactRemove<<'\n';
        if(!exactType) log<<"after type:\n"<<document.source()<<'\n';
        for(int k=0;k<5;++k) click(undo);
        check(exactValue && exactClear && loaded && exactType && removeRefused && exactRemove && document.source()==before,
              "kept text: a changed grid cell rewrites only its bytes (2*pi -> pi), Clear removes exactly ' hooke_size "
              "0.25', Update changes only bb's type word, Remove is refused while a vertex holds old_vid and then "
              "takes its define line, and five Undos restore the text byte for byte");
    }

    // Apply: the active engine prints the handwritten file's values.
    const auto generation=active.stateGeneration;
    shell.authorDock->raise();
    click(shell.findChild<QPushButton *>("authorApply"));
    const bool applied=wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                         active.ready && active.haveState; },120000) && document.appliedMatchesDocument();
    const auto start=active.stdoutBytes.size();
    const auto readCommands=readScript(cubeReads);
    int sent=0;
    for(const auto &command: readCommands) {
        if(!shell.dispatch(command,"21m extra attributes")) break;
        ++sent;
        QTest::qWait(1);
        if(!wait([&] { return (active.ready && !active.busy()) || active.failed || active.finished; })) break;
    }
    wait([&] { return marked(active.stdoutBytes.mid(start)).size()>=readCommands.size(); },20000);
    const auto activeValues=marked(active.stdoutBytes.mid(start));
    int activeSame=0;
    for(auto it=activeValues.cbegin();it!=activeValues.cend();++it) activeSame+=handValues.value(it.key())==it.value();
    check(applied && sent==readCommands.size() && activeValues.size()==readCommands.size() &&
          activeSame==activeValues.size(),
          QString("Apply loads the widget-built cube into the active simulation, and the active engine prints the "
                  "handwritten file's attribute values and energy: %1/%2 identical").arg(activeSame).arg(readCommands.size()));

    // ---- 3. the sample datafiles -------------------------------------------------------------
    {
        QStringList remaining,details;
        int declarations=0,values=0;
        bool valid=true;
        for(const auto &file: {"mylarcube.fe","relaxed.fe","knotty.fe","addload_example.fe"}) {
            const auto bytes=readPath(QString("fe/")+file);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath(QString("fe/")+file));
            const auto regions=attributeRegions(imported,bytes);
            remaining<<regions;
            const auto &m=imported.document();
            int fileValues=0;
            for(const auto &v: m.vertices) fileValues+=v.properties.extras.size();
            for(const auto &e: m.edges) fileValues+=e.properties.extras.size();
            for(const auto &f: m.facets) fileValues+=f.properties.extras.size();
            QStringList names;
            for(const auto &a: m.attributes) names<<a.element+" "+a.name+" "+a.type+attributeSizesText(a.sizes);
            declarations+=m.attributes.size(); values+=fileValues;
            valid&=imported.currentTextValid() && !ModelDocument::hasErrors(m.validate());
            details<<QString("%1: valid %2, %3 (%4 value(s)), %5 row regions").arg(file)
                         .arg(imported.currentTextValid()).arg(names.join("; ")).arg(fileValues).arg(regions.size());
        }
        check(remaining.isEmpty() && valid && declarations==9 && values==3,
              "fe/mylarcube.fe, fe/relaxed.fe, fe/knotty.fe and fe/addload_example.fe import with no data.attributes "
              "source-only region: 9 typed declarations and relaxed.fe's 3 ref_coord values: "+details.join("; ")+
              (remaining.isEmpty()?QString():" - remaining: "+remaining.join(" | ")));
    }
    {
        // fe/mylarcube.fe without its five define lines: the Declarations
        // form declares them again; the read section then runs on them.
        // 21p: the copy without them is refused on open, since its
        // relaxed_elastic_A quantities need poisson_ratio and form_factors
        // (engine error 2165, measured by 21p); so the copy opened here also
        // lacks those three quantities, which are declared again after the
        // attributes.
        const auto mylar=readPath("fe/mylarcube.fe");
        auto without=QString::fromUtf8(mylar);
        without.replace(QRegularExpression("(?m)^define [^\n]*\n"),QString());
        const auto withoutPath=evidence("mylarcube-nodefines.fe");
        writePath(withoutPath,without.toUtf8());
        QString refusedWhy;
        const bool refusedOpen=!document.openSource(without.toUtf8(),withoutPath,&refusedWhy) &&
                               refusedWhy.contains("poisson_ratio");
        auto withoutElastic=without;
        withoutElastic.replace(QRegularExpression("(?m)^quantity stretch[12]? [^\n]*\n"),QString());
        const auto withoutElasticPath=evidence("mylarcube-noelastic.fe");
        writePath(withoutElasticPath,withoutElastic.toUtf8());
        const bool openedMylar=document.openSource(withoutElastic.toUtf8(),withoutElasticPath,&why);
        shell.renderAuthor();
        const int before=entries;
        bool declared=openedMylar && refusedOpen;
        declared&=declareWith("facet","poisson_ratio","real","");
        declared&=declareWith("facet","form_factors","real","3");
        declared&=declareWith("vertex","ref_coord","real","3");
        declared&=declareWith("vertex","old_vid","integer","");
        declared&=declareWith("edge","old_eid","integer","");
        for(const auto &[quantity,role,modulus,method]: std::initializer_list<std::tuple<QString,QString,QString,QString>>{
                {"stretch","energy","10","relaxed_elastic_A"},{"stretch1","info_only","","relaxed_elastic1_A"},
                {"stretch2","info_only","","relaxed_elastic2_A"}}) {
            Quantity item; item.name=quantity; item.role=role; item.modulus=modulus;
            QuantityMethod use; use.instance.method=method; use.instance.global=true;
            item.methods<<use;
            QString quantityWhy;
            declared&=!document.declareQuantity(item,&quantityWhy).isEmpty();
            if(!quantityWhy.isEmpty()) log<<"mylarcube quantity "<<quantity<<": "<<quantityWhy<<'\n';
        }
        log<<"mylarcube: the copy without its define lines is refused on open: "<<refusedWhy<<'\n';
        const auto builtMylar=evidence("mylarcube-widgets.fe");
        writePath(builtMylar,document.source());
        const QStringList script={"printf \"21m load %.17g\n\", total_energy",
            "printf \"21m form %.17g\n\", sum(facet,form_factors[1])",
            "printf \"21m ref %.17g\n\", sum(vertex,ref_coord[1])",
            "printf \"21m poisson %.17g\n\", sum(facet,poisson_ratio)","r",
            "printf \"21m rvertices %d\n\", sum(vertex,1)","printf \"21m oldeid %d\n\", max(edge,old_eid)",
            "printf \"21m rform %.17g\n\", sum(facet,form_factors[2])","g 5",
            "printf \"21m g5 %.17g\n\", total_energy"};
        const auto handValues=marked(cliOn("mylarcube-handwritten","fe/mylarcube.fe",script));
        const auto widgetValues=marked(cliOn("mylarcube-widgets",builtMylar,script));
        const auto plainValues=marked(cliOn("mylarcube-nodefines",withoutPath,script));
        QStringList mylarRows{"value\twidgets\tfe/mylarcube.fe\twithout the define lines"};
        int same=0;
        for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
            mylarRows<<it.key()+"\t"+widgetValues.value(it.key())+"\t"+it.value()+"\t"+plainValues.value(it.key());
            same+=widgetValues.value(it.key())==it.value();
        }
        writePath(evidence("mylarcube-values.txt"),(mylarRows.join('\n')+"\n").toUtf8());
        const auto builtText=QString::fromUtf8(document.source());
        const bool placed=builtText.indexOf("define edge attribute old_eid integer")<builtText.indexOf("quantity stretch ");
        check(declared && entries-before==5 && placed && handValues.size()==8 && same==8 && plainValues.size()<8,
              QString("fe/mylarcube.fe without its five define lines, opened in the Author document: the Declarations "
                      "form declares them again (five Author entries, written above the quantities that read them; 21p: "
                      "the copy without them is refused on open, as its relaxed_elastic_A quantities need poisson_ratio "
                      "and form_factors, so those three quantities are declared again after the attributes); "
                      "the CLI prints the same energy, attribute sums, refined counts and energy after r, g 5 as "
                      "fe/mylarcube.fe (%1/%2 identical), and the copy without them does not run (mylarcube-values.txt)")
                  .arg(same).arg(handValues.size()));
    }
    {
        // fe/relaxed.fe is space_dimension 5, which this CLI (MAXCOORD 4)
        // refuses (ERROR 1061); its values are checked in the author model:
        // set again with the grid on a copy without them, the text imports as
        // the same values as the handwritten file.
        const auto relaxed=readPath("fe/relaxed.fe");
        auto without=QString::fromUtf8(relaxed);
        without.replace(QRegularExpression(" ref_coord [01] [01]"),QString());
        const auto withoutPath=evidence("relaxed-novalues.fe");
        writePath(withoutPath,without.toUtf8());
        const bool openedRelaxed=document.openSource(without.toUtf8(),withoutPath,&why);
        shell.renderAuthor();
        const QVector<QStringList> refs={{"0","0"},{"1","0"},{"0","1"}};
        bool set=openedRelaxed;
        for(int k=0;k<3;++k) set&=setCells(shell.authorVertexTable,k,"ref_coord",refs[k]);
        writePath(evidence("relaxed-widgets.fe"),document.source());
        const auto hand=SourceDocument::importRoot(relaxed,root.filePath("fe/relaxed.fe")).document();
        const auto again=SourceDocument::importRoot(document.source(),evidence("relaxed-widgets.fe")).document();
        QStringList rows;
        bool equal=hand.vertices.size()==3 && again.vertices.size()==3;
        for(int k=0;equal && k<3;++k) {
            const auto a=hand.vertices[k].properties.extras.value(0),b=again.vertices[k].properties.extras.value(0);
            const auto &sizes=hand.attributes.value(1).sizes;
            const auto x=parseAttributeInitializer(a.value,sizes).entries,y=parseAttributeInitializer(b.value,sizes).entries;
            rows<<QString("vertex %1: fe/relaxed.fe '%2' -> %3; widgets '%4' -> %5").arg(k+1).arg(a.value,x.toList().join(","),
                                                                                     b.value,y.toList().join(","));
            equal&=x==y && !x.isEmpty();
        }
        const bool cli=QString::fromUtf8(cliOn("relaxed-handwritten","fe/relaxed.fe",{})).contains("1061");
        check(set && equal && cli,
              "fe/relaxed.fe without its ref_coord values: the grid sets them on its three vertices and the text reads "
              "back the same entries as the handwritten file ("+rows.join("; ")+"); this CLI is built with MAXCOORD 4 "
              "and refuses the 5-dimensional file (ERROR 1061), so no engine run compares it");
    }

    // ---- 4. the manual, JSON and the corpus ----------------------------------------------------
    {
        const QUrl declUrl(declManual->property("manualUrl").toString());
        const QUrl authorUrl(authorManual->property("manualUrl").toString());
        const bool declOk=declUrl.isLocalFile() && QFileInfo(declUrl.toLocalFile()).fileName()=="datafile.htm" &&
            declUrl.fragment()=="extra decl" &&
            QString::fromLatin1(readPath("doc/datafile.htm")).contains("<a name=\"extra decl\">");
        const bool authorOk=authorUrl.isLocalFile() && QFileInfo(authorUrl.toLocalFile()).fileName()=="elements.htm" &&
            authorUrl.fragment()=="extra attributes" &&
            QString::fromLatin1(readPath("doc/elements.htm")).contains("<a name=\"extra attributes\">");
        check(declOk && authorOk,"the Extra attribute manual buttons reach doc/datafile.htm#extra decl (declarations) "
                                 "and doc/elements.htm#extra attributes (values)");
    }
    {
        const auto json=SourceDocument::importRoot(readPath(handPath),handPath).document();
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->emitCanonical().source==json.emitCanonical().source &&
              back->attributes.size()==5 && back->attributes[3].sizes==QVector<int>({2,2}) &&
              back->bodies.value(0).extras.value(0).value=="2.5",
              "the author JSON keeps the declarations (element, name, type, sizes) and every element's value "
              "(additive fields)");
    }
    {
        QStringList rows{"file,valid,attributes,values,attribute_regions"};
        int files=0,declared=0,regions=0;
        QStringList remainder;
        for(const auto &file: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+file);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+file));
            const auto &m=imported.document();
            int fileValues=0;
            for(const auto &v: m.vertices) fileValues+=v.properties.extras.size();
            for(const auto &e: m.edges) fileValues+=e.properties.extras.size();
            for(const auto &f: m.facets) fileValues+=f.properties.extras.size();
            for(const auto &b: m.bodies) fileValues+=b.extras.size();
            const auto found=attributeRegions(imported,bytes);
            for(const auto &r: found) remainder<<file+": "+r;
            declared+=m.attributes.size(); regions+=found.size(); ++files;
            rows<<QString("%1,%2,%3,%4,%5").arg(file).arg(imported.currentTextValid()).arg(m.attributes.size())
                      .arg(fileValues).arg(found.size());
        }
        writePath(evidence("corpus-attributes.csv"),(rows.join('\n')+"\n").toUtf8());
        check(regions==0 && declared>=9,
              QString("the %1 sample datafiles hold no data.attributes source-only region (%2 typed declarations; "
                      "corpus-attributes.csv)%3").arg(files).arg(declared)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    shell.declarationDock->raise();
    QTest::qWait(100);
    check(shell.declarationDock->grab().save(evidence("21m-declarations.png")),"Declarations dock screenshot saved");
    shell.authorDock->raise();
    QTest::qWait(100);
    check(shell.authorDock->grab().save(evidence("21m-author.png")),"Author dock screenshot saved");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
