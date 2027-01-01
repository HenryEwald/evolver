// 21m gate: extra attribute declarations and initial values.
//
// D-238 Task 34 (ide-port-attributes): the Declarations and Author dock
// gestures became the same text typed in the Editor. Through the Editor,
// the active engine and the plain CLI (engine-adjacent evolver.exe -p1):
//   1. what `define <element> attribute NAME TYPE[n]...` and an element
//      line's initializer do is measured live on the CLI (datatypes, element
//      types and their spellings, names, sizes, scalar and array values in
//      every form the reader takes or refuses), and the author document
//      accepts exactly what the reader takes and reads the same values; each
//      accepted probe's canonical emission prints the same values;
//   2. a vertex, an edge, a facet and a body attribute are declared and
//      given values by typing in the Editor on a plain cube; the text equals
//      the handwritten file, which with its canonical emission prints the
//      same values (also after refining); value, clear, type and remove
//      edits are byte patches undone exactly; Apply loads it in the session,
//      which prints the same values;
//   3. fe/mylarcube.fe, fe/relaxed.fe, fe/knotty.fe and fe/addload_example.fe
//      import with every declaration typed and no data.attributes region;
//      fe/mylarcube.fe's five declarations typed back in the Editor on a
//      copy without them print the same values and energies in the CLI;
//      fe/relaxed.fe's ref_coord values typed back read as the handwritten
//      ones, including all six components measured on the 5D model.
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"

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

int verifyIdePortAttributes(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
        process.setProgram(QFileInfo(engineExecutable).dir().filePath("evolver.exe"));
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
        {"t_uint_value",d("vertex attribute ui uint"),"ui 11","","","",false,false,{},{},{"DATAFILE ERROR 2105","ERROR 1325"},
         "does not read uint","read_single_value() has no uint case: the vertex line fails with 2105"},
        {"t_long_int",d("vertex attribute li long_int"),"","","","",true,true,{"vertex[1].li"},{"0"},{},{},"declared only"},
        {"t_long_int_value",d("vertex attribute li long_int"),"li 5","","","",false,false,{},{},{"DATAFILE ERROR 2105","ERROR 1325"},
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
        {"n_single",d("vertex attribute q real"),"","","","",false,false,{},{},{"DATAFILE ERROR 1067","ERROR 1325"},"single-letter",
         "q is reserved"},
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
        {"s_negative",d("vertex attribute vn real[-1]"),"","","","",false,false,{},{},{"DATAFILE ERROR 1070"},"1070",""},
        {"s_fraction",d("vertex attribute vf real[2.5]"),"vf {6,7}","","","",true,true,
         {"sizeof(vf)","vertex[1].vf[2]"},{"2","7"},{},{},"truncation toward zero"},
        {"s_expression",d("vertex attribute vx real[1+2]"),"vx {4,5,6}","","","",true,true,
         {"sizeof(vx)","vertex[1].vx[3]"},{"3","6"},{},{},"constant expression"},
        {"s_parameter",d("vertex attribute vp real[pp+1]"),"vp {4,5,6}","","","",true,true,
         {"sizeof(vp)","vertex[1].vp[3]"},{"3","6"},{},{},"previous parameter"},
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
        {"v_matrix_flat",d("vertex attribute mm real[2][2]"),"mm 1 2 3 4","","","",false,false,
         {},{},{"DATAFILE ERROR 2105","ERROR 1325"},"nested braces","flat matrix fails to load"},
        {"v_matrix_rows",d("vertex attribute mm real[2][2]"),"mm {1,2},{3,4}","","","",false,false,{},{},{"2134"},
         "2134",""},
        {"v_matrix_rows_many",d("vertex attribute mm real[2][2]"),"mm {{1,2},{3,4},{5,6}}","","","",false,false,{},{},
         {"2133"},"2133",""},
        {"v_scalar_braces",d("vertex attribute aa real"),"aa {3}","","","",false,false,{},{},{"2587"},"2587",""},
        {"v_missing",d("vertex attribute aa real"),"aa fixed","","","",false,false,{},{},{"2587"},"2587",""},
        {"v_vertex_on_edge",d("vertex attribute aa real"),"","aa 5","","",false,false,{},{},
         {"DATAFILE ERROR 4320","WARNING 2110","ERROR 1325"},"4320","wrong element"},
        {"v_edge_on_vertex",d("edge attribute ee real"),"ee 5","","","",false,false,{},{},{"2511"},"2511",""},
        {"v_twice",d("vertex attribute aa real"),"aa 1 aa 2","","","",false,true,{"vertex[1].aa"},{"2"},{},"twice",
         "the reader keeps the last"},
        {"f_multiline",d("vertex attribute fz real function {\n self.fz := 8;\n}"),"","","","",true,true,{"vertex[1].fz"},{"8"},{},
         "","multiline function preserved on canonical emission"},
        {"f_function",d("vertex attribute fz real function {self.fz := 7;}"),"","","","",true,true,{"vertex[1].fz"},{"7"},{},
         "","function preserved on canonical emission (FIX-747)"},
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
            if(p.name=="f_function" || p.name=="f_multiline") {
                QList<Diagnostic> diagnostics;
                const auto back=ModelDocument::deserialize(imported.document().serialize(),&diagnostics);
                check(back && back->emitCanonical().source==canonical,p.name+": function survives document save and reload");
            }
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

    // ---- 2. attributes declared and valued in the Editor on a plain cube ---------------------
    // D-238 Task 34: the Declarations and Author dock gestures became the
    // same declarations and initializers typed in the Editor.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    const auto plain=("parameter pp = 2\n"+QString::fromLatin1(cubeBody).arg("","","","")).toUtf8();
    const auto editorPath=evidence("cube-editor.fe");
    writePath(evidence("cube-plain.fe"),plain);
    writePath(editorPath,plain);
    QString why;
    const int doc=IdePort::open(shell,editorPath,&why);
    Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
    auto bytes=[&] { return ed?ws->stateAt(doc)->toBytes(ed->text()):QByteArray(); };
    auto patch=[&](const QString &from,const QString &to) {
        const QString text=ed->text();
        const qsizetype at=text.indexOf(from);
        return at>=0 && text.indexOf(from,at+1)<0 && ed->applyTextEdits({Ide::TextEdit{at,at+from.size(),to}});
    };
    check(ed && bytes()==plain,"the Editor opens the plain cube with its exact bytes "+why);
    if(!ed) { log<<"checks "<<count<<'\n'<<"RESULT FAIL\n"; return 1; }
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
    // The declarations go after the parameter line, each value onto its row.
    bool typed=patch("parameter pp = 2\n","parameter pp = 2\n"+probes.last().header);
    for(const auto &[row,value]: std::initializer_list<std::pair<QString,QString>>{
            {"1  0.0 0.0 0.0\n"," ref_coord {0.5, 2*pi, -3}"},{"2  1.0 0.0 0.0\n"," old_vid 7"},
            {"1   1 2\n"," hooke_size 0.25"},{"1   1 10 -5  -9\n"," form_factors {{1, 2}, {3, 4}}"},{"volume 1\n"," bb 2.5"}}) {
        QString to=row; to.insert(row.size()-1,value);
        typed&=patch(row,to);
    }
    check(typed && ws->save(doc,&why) && readPath(editorPath)==hand.toUtf8(),
          "five declarations and five values typed in the Editor give exactly the handwritten file "+why);
    const auto imported=SourceDocument::importRoot(hand.toUtf8(),handPath).document();
    const auto canonicalPath=evidence("cube-canonical.fe");
    writePath(canonicalPath,imported.emitCanonical().source);
    const auto handValues=marked(cliOn("cube-handwritten",handPath,cubeScript));
    const auto editorValues=marked(cliOn("cube-editor",editorPath,cubeScript));
    const auto canonicalValues=marked(cliOn("cube-canonical",canonicalPath,cubeScript));
    QStringList rows{"value\teditor\tcanonical\thandwritten"};
    int identical=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto key=it.key();
        const int index=key.startsWith('r') && key.mid(1).toInt()>0?key.mid(1).toInt()-1:-1;
        rows<<(index>=0?cubeReads.value(index):key)+"\t"+editorValues.value(key)+"\t"+canonicalValues.value(key)+"\t"+it.value();
        identical+=editorValues.value(key)==it.value() && canonicalValues.value(key)==it.value();
    }
    writePath(evidence("cube-values.txt"),(rows.join('\n')+"\n").toUtf8());
    check(handValues.size()==cubeReads.size()+6 && identical==handValues.size() && handValues.value("r2")=="6.2831853071795862" &&
          handValues.value("r5")=="7" && handValues.value("r4")=="0",
          QString("the Editor's cube, its canonical emission and the handwritten file print the same 12 attribute "
                  "values, energy, and after r the vertex count and the sums of the inherited values, and the energy "
                  "after g 5: %1/%2 identical (cube-values.txt)").arg(identical).arg(handValues.size()));
    // Text edits: value, clear, type and remove are byte patches; Undo restores.
    {
        const auto before=bytes();
        auto expected=before; expected.replace("ref_coord {0.5, 2*pi, -3}","ref_coord {0.5, pi, -3}");
        const bool exactValue=patch("ref_coord {0.5, 2*pi, -3}","ref_coord {0.5, pi, -3}") && bytes()==expected;
        auto expectedClear=expected; expectedClear.replace("1   1 2 hooke_size 0.25\n","1   1 2\n");
        const bool exactClear=patch("1   1 2 hooke_size 0.25\n","1   1 2\n") && bytes()==expectedClear;
        auto expectedType=expectedClear;
        expectedType.replace("define body attribute bb real\n","define body attribute bb integer\n");
        const bool exactType=patch("define body attribute bb real\n","define body attribute bb integer\n") &&
                             bytes()==expectedType;
        // old_vid: its value and its define line, in one edit.
        const QString text=ed->text();
        const qsizetype value=text.indexOf(" old_vid 7"),define=text.indexOf("define vertex attribute old_vid integer\n");
        const bool removed=value>=0 && define>=0 &&
            ed->applyTextEdits({Ide::TextEdit{value,value+10,QString()},Ide::TextEdit{define,define+40,QString()}});
        const auto afterRemove=QString::fromUtf8(bytes());
        const bool exactRemove=removed && !afterRemove.contains("old_vid") &&
                               afterRemove.contains("define vertex attribute ref_coord real[3]\n");
        log<<"text edits: value "<<exactValue<<" clear "<<exactClear<<" type "<<exactType<<" removed "<<exactRemove<<'\n';
        for(int k=0;k<4;++k) ed->undo();
        check(exactValue && exactClear && exactType && exactRemove && bytes()==before,
              "text edits: a changed value rewrites only its bytes (2*pi -> pi), removing ' hooke_size 0.25' takes "
              "exactly those bytes, bb's type word changes alone, old_vid's value and define line go in one edit, "
              "and four Undos restore the text byte for byte");
        ed->setModified(false);
    }

    // Apply: the active engine prints the handwritten file's values.
    {
        const auto readCommands=readScript(cubeReads);
        QString printed;
        const bool applied=IdePort::apply(shell,editorPath,120000,&why);
        const bool ran=applied && IdePort::runText(shell,readCommands.join('\n')+"\n",120000,&printed,&why);
        const auto activeValues=marked(printed.toUtf8());
        int activeSame=0;
        for(auto it=activeValues.cbegin();it!=activeValues.cend();++it) activeSame+=handValues.value(it.key())==it.value();
        check(ran && activeValues.size()==readCommands.size() && activeSame==activeValues.size(),
              QString("Apply loads the Editor's cube into the active simulation, and the active engine prints the "
                      "handwritten file's attribute values and energy: %1/%2 identical %3").arg(activeSame)
                  .arg(readCommands.size()).arg(why));
    }

    // ---- 3. the sample datafiles -------------------------------------------------------------
    {
        QStringList remaining,details;
        int declarations=0,values=0;
        bool valid=true;
        for(const auto &file: {"mylarcube.fe","relaxed.fe","knotty.fe","addload_example.fe"}) {
            const auto fileBytes=readPath(QString("fe/")+file);
            const auto importedFile=SourceDocument::importRoot(fileBytes,root.filePath(QString("fe/")+file));
            const auto regions=attributeRegions(importedFile,fileBytes);
            remaining<<regions;
            const auto &m=importedFile.document();
            int fileValues=0;
            for(const auto &v: m.vertices) fileValues+=v.properties.extras.size();
            for(const auto &e: m.edges) fileValues+=e.properties.extras.size();
            for(const auto &f: m.facets) fileValues+=f.properties.extras.size();
            QStringList names;
            for(const auto &a: m.attributes) names<<a.element+" "+a.name+" "+a.type+attributeSizesText(a.sizes);
            declarations+=m.attributes.size(); values+=fileValues;
            valid&=importedFile.currentTextValid() && !ModelDocument::hasErrors(m.validate());
            details<<QString("%1: valid %2, %3 (%4 value(s)), %5 row regions").arg(file)
                         .arg(importedFile.currentTextValid()).arg(names.join("; ")).arg(fileValues).arg(regions.size());
        }
        check(remaining.isEmpty() && valid && declarations==9 && values==3,
              "fe/mylarcube.fe, fe/relaxed.fe, fe/knotty.fe and fe/addload_example.fe import with no data.attributes "
              "source-only region: 9 typed declarations and relaxed.fe's 3 ref_coord values: "+details.join("; ")+
              (remaining.isEmpty()?QString():" - remaining: "+remaining.join(" | ")));
    }
    // Lines `pattern` matches in `original` (LF text) are typed back into the
    // Editor document opened from the copy without them, as one edit.
    auto typeBack=[&](const QString &original,const QRegularExpression &pattern,const QString &path) {
        QString without=original; without.replace(pattern,QString());
        writePath(path,without.toUtf8());
        const int index=IdePort::open(shell,path,&why);
        Ide::FeEditor *editor=ws->editorAt(index);
        if(!editor || editor->text()!=without) return QString();
        QVector<Ide::TextEdit> edits; qsizetype removed=0;
        for(auto it=pattern.globalMatch(original);it.hasNext();) {
            const auto m=it.next();
            edits.append({m.capturedStart()-removed,m.capturedStart()-removed,m.captured()});
            removed+=m.capturedLength();
        }
        if(!editor->applyTextEdits(edits) || !ws->save(index,&why)) return QString();
        return QString::fromUtf8(readPath(path)).replace("\r\n","\n");
    };
    {
        // fe/mylarcube.fe without its five define lines: typed back in the
        // Editor, the read section runs on them again.
        const auto mylar=QString::fromUtf8(readPath("fe/mylarcube.fe")).replace("\r\n","\n");
        const QRegularExpression defines("(?m)^define [^\n]*\n");
        auto withoutText=mylar; withoutText.replace(defines,QString());
        const auto withoutPath=evidence("mylarcube-nodefines.fe");
        writePath(withoutPath,withoutText.toUtf8());
        const auto editorMylar=evidence("mylarcube-editor.fe");
        const auto typedBack=typeBack(mylar,defines,editorMylar);
        const QStringList script={"printf \"21m load %.17g\n\", total_energy",
            "printf \"21m form %.17g\n\", sum(facet,form_factors[1])",
            "printf \"21m ref %.17g\n\", sum(vertex,ref_coord[1])",
            "printf \"21m poisson %.17g\n\", sum(facet,poisson_ratio)","r",
            "printf \"21m rvertices %d\n\", sum(vertex,1)","printf \"21m oldeid %d\n\", max(edge,old_eid)",
            "printf \"21m rform %.17g\n\", sum(facet,form_factors[2])","g 5",
            "printf \"21m g5 %.17g\n\", total_energy"};
        const auto handMylar=marked(cliOn("mylarcube-handwritten","fe/mylarcube.fe",script));
        const auto editorValues=marked(cliOn("mylarcube-editor",editorMylar,script));
        const auto plainValues=marked(cliOn("mylarcube-nodefines",withoutPath,script));
        QStringList mylarRows{"value\teditor\tfe/mylarcube.fe\twithout the define lines"};
        int same=0;
        for(auto it=handMylar.cbegin();it!=handMylar.cend();++it) {
            mylarRows<<it.key()+"\t"+editorValues.value(it.key())+"\t"+it.value()+"\t"+plainValues.value(it.key());
            same+=editorValues.value(it.key())==it.value();
        }
        writePath(evidence("mylarcube-values.txt"),(mylarRows.join('\n')+"\n").toUtf8());
        check(typedBack==mylar && handMylar.size()==8 && same==8 && plainValues.size()<8,
              QString("fe/mylarcube.fe without its five define lines, opened in the Editor: typed back, the text is "
                      "fe/mylarcube.fe again, the CLI prints the same energy, attribute sums, refined counts and energy "
                      "after r, g 5 (%1/%2 identical), and the copy without them does not run (mylarcube-values.txt)")
                  .arg(same).arg(handMylar.size()));
    }
    {
        // Compare imported entries and both live 5D datafiles.
        const auto relaxedBytes=readPath("fe/relaxed.fe");
        const auto relaxed=QString::fromUtf8(relaxedBytes).replace("\r\n","\n");
        const auto typedBack=typeBack(relaxed,QRegularExpression(" ref_coord [01] [01]"),evidence("relaxed-editor.fe"));
        const auto handModel=SourceDocument::importRoot(relaxedBytes,root.filePath("fe/relaxed.fe")).document();
        const auto again=SourceDocument::importRoot(typedBack.toUtf8(),evidence("relaxed-editor.fe")).document();
        QStringList relaxedRows;
        bool equal=!typedBack.isEmpty() && handModel.vertices.size()==3 && again.vertices.size()==3;
        for(int k=0;equal && k<3;++k) {
            const auto a=handModel.vertices[k].properties.extras.value(0),b=again.vertices[k].properties.extras.value(0);
            const auto &sizes=handModel.attributes.value(1).sizes;
            const auto x=parseAttributeInitializer(a.value,sizes).entries,y=parseAttributeInitializer(b.value,sizes).entries;
            relaxedRows<<QString("vertex %1: fe/relaxed.fe '%2' -> %3; Editor '%4' -> %5").arg(k+1).arg(a.value,x.toList().join(","),
                                                                                         b.value,y.toList().join(","));
            equal&=x==y && !x.isEmpty();
        }
        QStringList reads={"space_dimension"};
        for(int v=1;v<=3;++v) for(int i=1;i<=2;++i)
            reads<<QString("vertex[%1].ref_coord[%2]").arg(v).arg(i);
        const auto script=readScript(reads);
        const auto original=marked(cliOn("relaxed-handwritten","fe/relaxed.fe",script));
        const auto rebuilt=marked(cliOn("relaxed-editor",evidence("relaxed-editor.fe"),script));
        const QMap<QString,QString> expected={{"r1","5"},{"r2","0"},{"r3","0"},{"r4","1"},
                                              {"r5","0"},{"r6","0"},{"r7","1"},{"energy","0"}};
        check(typedBack==relaxed && equal && original==expected && rebuilt==expected,
              "fe/relaxed.fe typed back in the Editor matches the handwritten text and imported entries ("+
              relaxedRows.join("; ")+"). Both CLI runs report dimension 5, all six reference values and zero energy");
    }

    // ---- 4. the manual, JSON and the corpus ----------------------------------------------------
    check(QString::fromLatin1(readPath("doc/datafile.htm")).contains("<a name=\"extra decl\">") &&
          QString::fromLatin1(readPath("doc/elements.htm")).contains("<a name=\"extra attributes\">") &&
          ws->manualIndex().size()>0,
          "the manual the Editor's index reads has doc/datafile.htm#extra decl (declarations) and "
          "doc/elements.htm#extra attributes (values)");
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
        QStringList corpusRows{"file,valid,attributes,values,attribute_regions"};
        int files=0,declared=0,regions=0;
        QStringList remainder;
        for(const auto &file: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto fileBytes=readPath("fe/"+file);
            const auto importedFile=SourceDocument::importRoot(fileBytes,root.filePath("fe/"+file));
            const auto &m=importedFile.document();
            int fileValues=0;
            for(const auto &v: m.vertices) fileValues+=v.properties.extras.size();
            for(const auto &e: m.edges) fileValues+=e.properties.extras.size();
            for(const auto &f: m.facets) fileValues+=f.properties.extras.size();
            for(const auto &b: m.bodies) fileValues+=b.extras.size();
            const auto found=attributeRegions(importedFile,fileBytes);
            for(const auto &r: found) remainder<<file+": "+r;
            declared+=m.attributes.size(); regions+=found.size(); ++files;
            corpusRows<<QString("%1,%2,%3,%4,%5").arg(file).arg(importedFile.currentTextValid()).arg(m.attributes.size())
                      .arg(fileValues).arg(found.size());
        }
        writePath(evidence("corpus-attributes.csv"),(corpusRows.join('\n')+"\n").toUtf8());
        check(regions==0 && declared>=9,
              QString("the %1 sample datafiles hold no data.attributes source-only region (%2 typed declarations; "
                      "corpus-attributes.csv)%3").arg(files).arg(declared)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    ws->setCurrent(doc);
    QTest::qWait(100);
    check(shell.grab().save(evidence("21m-editor.png")),"Editor screenshot saved");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
