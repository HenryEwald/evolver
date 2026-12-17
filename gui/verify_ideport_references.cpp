// 21i gate: quantity values and attribute references in expressions.
//
// Through the Editor (D-238 Task 34, ide-port-references; the Expression
// builder and Program dock are removed), the expression validator, the active
// engine, a separate real engine and the plain CLI (adjacent evolver.exe -p1):
//   1. the attribute catalog is the grammar's getattrib rules with their lexer
//      spellings, and the quantity attributes are the grammar's
//      QUANTITY_NAME_ / METHOD_NAME_ / IDENT_ member rules;
//   2. what the engine accepts and refuses is what the builder accepts and
//      refuses, measured live on the CLI: every attribute of every element
//      type, every indexed subelement pair and every quantity, instance and
//      variable attribute, with the engine's error codes;
//   3. every form imports alone, in the spelling written, as typed nodes (no
//      opaque region) and is emitted with the same bytes;
//   4. a program typed in the Editor (quantity values, total, element
//      paths, subelements, attribute indexes) prints the same lines in the active engine, a separate
//      engine and the CLI as a handwritten file in other spellings;
//   5. what the engine refuses is refused before any engine with the
//      engine's error; a quantity value in a datafile value is refused
//      because the CLI ends (measured again here);
//   6. the mapped fixtures: fe/rewrap.cmd imports with no source-only node of
//      the rows and its canonical re-emission runs like the original on
//      fe/twointor.fe; fe/knotty.fe's quantity and instance values read by
//      reads typed in the Editor equal the handwritten reads and the engine's
//      published state;
//   7. the Editor's manual index has a topic for every attribute and
//      quantity value attribute;
//   8. the sample programs have no source-only node or block of the rows.
#include "authoring/expression.h"
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "authoring/sourceimport.h"
#include "actions.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QComboBox>
#include <QDockWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>
#include <functional>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// The measurement model: fe/cube.fe with a named quantity, a method instance,
// an info_only quantity, a parameter and extra attributes.
const char *modelText=
    "// 21i measurement model: fe/cube.fe with a named quantity, a method\n"
    "// instance, an info_only quantity, a parameter and extra attributes.\n"
    "parameter side21 = 3\n"
    "define vertex attribute newx real[3]\n"
    "define edge attribute ebox real[2][2]\n"
    "define facet attribute fmark integer\n"
    "define body attribute bnote real\n"
    "\n"
    "quantity qarea energy modulus 2 method facet_area global\n"
    "method_instance elen method edge_length global\n"
    "quantity qvol info_only method facet_vector_integral global\n"
    "vector_integrand:\n"
    "q1: 0\n"
    "q2: 0\n"
    "q3: z\n"
    "\n"
    "vertices\n"
    "1  0.0 0.0 0.0\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "\n"
    "edges\n"
    "1   1 2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "\n"
    "faces\n"
    "1   1 10 -5  -9\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n6  -4 -3 -2  -1\n"
    "\n"
    "bodies\n"
    "1   1 2 3 4 5 6  volume 1\n";

// Lines that start with `21i `, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21i ")) lines<<line;
    }
    return lines;
}

// Every typed node of the rows in a tree, and every opaque row.
void nodes(const Expr &e,QStringList &typed,QStringList &opaque)
{
    if(e.kind==Kind::QuantityValue) typed<<(e.generator.isEmpty()?"quantity value":"total");
    if(e.kind==Kind::IndexedAttribute) typed<<"indexed attribute";
    if(e.kind==Kind::ElementRef && e.text=="sub") typed<<"subelement";
    if(e.kind==Kind::Attribute) typed<<"attribute";
    if(e.kind==Kind::Opaque) opaque<<e.coverageId;
    for(const auto &c: e.children) nodes(c,typed,opaque);
}

// The engine's reply to one probe: "ok" or the first ERROR code.
QString engineOutcome(const QString &reply)
{
    const auto m=QRegularExpression("ERROR (\\d+)").match(reply);
    return m.hasMatch()?m.captured(1):QString("ok");
}

}

int verifyIdePortReferences(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    QDir().mkpath(evidence("cli"));
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    struct CliRun { QByteArray out; int exitCode=0; bool crashed=false; };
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
        CliRun run;
        run.out=process.readAll();
        run.exitCode=process.exitCode();
        run.crashed=process.exitStatus()==QProcess::CrashExit || process.exitCode()!=0;
        writePath(evidence("cli/"+name+".txt"),run.out+"\n[exit code "+QByteArray::number(run.exitCode)+
                  (process.exitStatus()==QProcess::CrashExit?", crash exit":"")+"]\n");
        return run;
    };
    const auto model=evidence("q21i.fe");
    writePath(model,modelText);
    // Each probe's reply in one CLI session: probes are separated by marker
    // prints and the reply between two markers belongs to the probe before.
    auto probeReplies=[&](const QString &name,const QString &datafile,const QStringList &probes) {
        QStringList commands;
        for(int i=0;i<probes.size();++i) commands<<QString("print \"@@%1\"").arg(i)<<probes[i];
        commands<<"print \"@@end\"";
        const auto out=QString::fromUtf8(cliOn(name,datafile,commands).out).replace("\r\n","\n");
        QStringList replies;
        for(int i=0;i<probes.size();++i) {
            const auto marker=QString("@@%1\n").arg(i);
            const auto next=i+1<probes.size()?QString("@@%1\n").arg(i+1):QString("@@end");
            const int from=out.indexOf(marker);
            const int end=from<0?-1:out.indexOf(next,from);
            replies<<(from<0?QString("no reply"):out.mid(from,(end<0?out.size():end)-from));
        }
        return replies;
    };

    // ---- 0. prerequisite and the active simulation -------------------------------------------
    check(readPath("planning/gui/validation/21h-strings/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21h gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // The builder's view of the measurement model: its quantities, instance,
    // parameter and extra attributes.
    Context known;
    known.quantities={"qarea","qvol"}; known.methodInstances={"elen"}; known.parameters={"side21"};
    known.extraAttributes=extraAttributesIn(QString::fromLatin1(modelText));
    known.spaceDimension=3;
    known.representation="soapfilm";

    // ---- 1. catalogs against the grammar and the lexer -----------------------------------------
    {
        const auto lex=QString::fromLatin1(readPath("src/datafile.lex"));
        // Attribute metadata stores token stems. Strip only the lexer suffix.
        const auto yac=QString::fromLatin1(readPath("src/command.yac"))
                           .replace(QRegularExpression("_TOK\\b"),"_");
        auto spellings=[&](const QString &token) {
            QSet<QString> set;
            for(auto it=QRegularExpression("\\{\\s*\"([a-z_0-9]+)\"\\s*,\\s*"+token+"TOK\\s*\\}").globalMatch(lex);it.hasNext();)
                set.insert(it.next().captured(1));
            return set;
        };
        QSet<QString> grammarTokens;
        for(auto it=QRegularExpression("getattrib\\s*:\\s*([A-Z_]+)").globalMatch(yac);it.hasNext();)
            grammarTokens.insert(it.next().captured(1));
        const QSet<QString> separate={"COORD_","PARAM_","QUANTITY_NAME_","METHOD_NAME_","EXTRA_ATTRIBUTE_"};
        QStringList problems,unreadable;
        QSet<QString> catalogTokens;
        for(const auto &a: attributes()) catalogTokens.insert(a.token);
        for(const auto &token: grammarTokens) {
            if(separate.contains(token)) continue;
            const auto lexed=spellings(token);
            if(lexed.isEmpty()) { unreadable<<token; if(catalogTokens.contains(token)) problems<<token+" in catalog"; continue; }
            QSet<QString> catalog;
            for(const auto &a: attributes()) if(a.token==token) for(const auto &s: a.spellings) catalog.insert(s);
            if(catalog!=lexed) problems<<token+" spellings "+QStringList(catalog.values()).join('/')+" vs lexer "+
                                          QStringList(lexed.values()).join('/');
        }
        for(const auto &a: attributes()) {
            if(a.token=="COORD_") continue;
            if(a.token=="EXTRA_ATTRIBUTE_" || a.token=="VERTEXNORMAL_") {
                // The lexer maps historical spellings to storage names.
                const auto name=a.token=="VERTEXNORMAL_"?QString("__vertex_normal"):a.name;
                const auto alias=QRegularExpression("strcmp\\(lexeme,\""+name+
                    "\"\\) == 0 \\)\\s+strcpy\\(lexeme,\"([a-z_]+)\"\\)").match(lex);
                const auto declaration="add_attribute("+a.elements.value(0).toUpper()+",\""+alias.captured(1)+"\"";
                if(!alias.hasMatch() || !readPath("src/storage.c").contains(declaration.toLatin1()) ||
                   (a.token=="VERTEXNORMAL_" && !spellings(a.token).contains(a.name)))
                    problems<<a.name+" lexer alias or storage declaration";
                continue;
            }
            if(!grammarTokens.contains(a.token)) problems<<a.name+" token "+a.token+" has no getattrib rule";
        }
        check(problems.isEmpty() && unreadable.isEmpty(),
              QString("the attribute catalog is every src/command.yac getattrib rule with its src/datafile.lex "
                      "spellings (%1 attributes, %2 grammar tokens; coordinates, boundary parameters, quantities and "
                      "extra attributes separately)%3")
                  .arg(attributes().size()).arg(grammarTokens.size())
                  .arg(problems.isEmpty() && unreadable.isEmpty()?QString():": "+problems.join("; ")+" unreadable "+unreadable.join(",")));

        QSet<QString> quantityGrammar,methodGrammar;
        for(auto it=QRegularExpression("rexpr\\s*:\\s*QUANTITY_NAME_\\s+'\\.'\\s+([A-Z_]+)").globalMatch(yac);it.hasNext();)
            for(const auto &s: spellings(it.next().captured(1))) quantityGrammar.insert(s);
        for(auto it=QRegularExpression("rexpr\\s*:\\s*METHOD_NAME_\\s+'\\.'\\s+([A-Z_]+)").globalMatch(yac);it.hasNext();)
            for(const auto &s: spellings(it.next().captured(1))) methodGrammar.insert(s);
        QSet<QString> parameterGrammar;
        for(auto it=QRegularExpression("(?:lvalue|rexpr)\\s*:\\s*IDENT_\\s+'\\.'\\s+([A-Z_]+_)").globalMatch(yac);it.hasNext();)
            for(const auto &s: spellings(it.next().captured(1))) parameterGrammar.insert(s);
        QSet<QString> quantityCatalog,methodCatalog,parameterCatalog;
        for(const auto &a: quantityAttributes()) {
            if(a.owners.contains("quantity")) quantityCatalog.insert(a.name);
            if(a.owners.contains("method_instance")) methodCatalog.insert(a.name);
            if(a.owners.contains("parameter")) parameterCatalog.insert(a.name);
        }
        const bool total=yac.contains(QRegularExpression("rexpr\\s*:\\s*TOTAL_\\s+QUANTITY_NAME_")) && spellings("TOTAL_").contains("total");
        check(quantityCatalog==quantityGrammar && methodCatalog==methodGrammar && parameterCatalog==parameterGrammar && total,
              "the quantity attributes are the grammar's QUANTITY_NAME_ '.' rules ("+QStringList(quantityGrammar.values()).join(" ")+
              "), METHOD_NAME_ '.' rules ("+QStringList(methodGrammar.values()).join(" ")+"), the variable members IDENT_ '.' ("+
              QStringList(parameterGrammar.values()).join(" ")+") and TOTAL_ QUANTITY_NAME_");
    }

    // ---- 2. the builder refuses what the engine refuses, measured live ---------------------------
    auto builderOutcome=[&](const QString &text,const Context &context,QString *message=nullptr) {
        const auto parsed=parse(text,context);
        if(!parsed.expr) { if(message) *message=parsed.diagnostics.value(0).message; return QString("parse"); }
        for(const auto &d: validate(*parsed.expr,context))
            if(d.severity==Diagnostic::Error || d.code=="attribute_model") { if(message) *message=d.message; return QString("refused"); }
        return QString("ok");
    };
    auto agree=[&](const QString &builder,const QString &message,const QString &engine) {
        if(engine=="ok") return builder=="ok";
        return builder!="ok" && message.contains(engine);
    };
    {
        const QStringList elements={"vertex","edge","facet","body","facetedge"};
        QStringList probes,texts;
        for(const auto &a: attributes()) for(const auto &e: elements) {
            texts<<e+"[1]."+a.name;
            // An element with no constraints has an empty constraint list, so
            // its [1] is a run-time error (3023); the lists print whole.
            probes<<"print "+e+"[1]."+a.name+(a.dimensions>0 && !a.name.endsWith("constraint_list")?"[1]":"");
        }
        // Keep all five legacy tag probes after its removal from getattrib.
        for(const auto &e: elements) probes<<"print "+e+"[1].tag";
        const auto replies=probeReplies("attributes-by-element",model,probes);
        int agreed=0; QStringList table,disagree;
        for(int i=0;i<probes.size();++i) {
            const auto text=probes[i].mid(6);
            QString message;
            const auto builder=builderOutcome(text,known,&message);
            const auto engine=engineOutcome(replies[i]);
            const bool ok=agree(builder,message,engine);
            agreed+=ok;
            table<<text+" | engine "+engine+" | builder "+builder+(message.isEmpty()?QString():" ("+message.left(90)+")");
            if(!ok) disagree<<text+" engine "+engine+" builder "+builder;
        }
        writePath(evidence("attributes-by-element.txt"),table.join('\n').toUtf8()+"\n");
        check(agreed==probes.size(),
              QString("every attribute of every element type: the builder accepts exactly what the CLI prints and refuses "
                      "the rest with the engine's error code: %1/%2 (attributes-by-element.txt)%3")
                  .arg(agreed).arg(probes.size()).arg(disagree.isEmpty()?QString():"; differ: "+disagree.join(" | ")));

        QStringList subProbes;
        for(const auto &p: elements) for(const auto &c: elements) subProbes<<"print "+p+"[1]."+c+"[1].id";
        subProbes<<"print facet[1].vertex[0].id"<<"print facet[1].body[3].id"<<"print facet[1].body[2].id"
                 <<"print edge[1].vertex[1].edge[2].vertex[2].id";
        const auto subReplies=probeReplies("subelements",model,subProbes);
        int subAgreed=0; QStringList subTable,subDisagree;
        for(int i=0;i<subProbes.size();++i) {
            const auto text=subProbes[i].mid(6);
            QString message;
            const auto builder=builderOutcome(text,known,&message);
            auto engine=engineOutcome(subReplies[i]);
            // A facet's back body is a run-time question (2070 when the facet
            // has none); the builder accepts index 2 like the parser.
            const bool runtime=engine=="2070";
            const bool ok=runtime?builder=="ok":agree(builder,message,engine);
            subAgreed+=ok;
            subTable<<text+" | engine "+engine+" | builder "+builder+(message.isEmpty()?QString():" ("+message.left(90)+")");
            if(!ok) subDisagree<<text+" engine "+engine+" builder "+builder;
        }
        writePath(evidence("subelements.txt"),subTable.join('\n').toUtf8()+"\n");
        check(subAgreed==subProbes.size(),
              QString("every indexed subelement pair (parent.type[1]) and the index rules: the builder agrees with the CLI "
                      "(1418 same type, 1419-1423 unimplemented subtypes, 2229 index 0, 1287 a facet's third body): "
                      "%1/%2 (subelements.txt)%3").arg(subAgreed).arg(subProbes.size())
                  .arg(subDisagree.isEmpty()?QString():"; differ: "+subDisagree.join(" | ")));

        QStringList qProbes;
        const QStringList owners={"qarea","qvol","elen","side21"};
        for(const auto &o: owners) for(const auto &a: quantityAttributes()) qProbes<<"print "+o+"."+a.name;
        qProbes<<"print total qarea"<<"print total elen"<<"print TOTAL QVOL"<<"print qarea.foo"<<"print elen.target"
               <<"print qarea"<<"print newx[1]"<<"print vertex[1].newx + 1"<<"print vertex[1].newx[1][1]"<<"print edge[1].ebox[1]"
               <<"print vertex[1].newx[0]"<<"print vertex[1].x[1][1]"<<"print vertex[1].id[1]"<<"print vertex[1].ebox[1][1]"
               <<"print facet[1].edge[1]"<<"print vertex[1].edges"<<"print ff.vertex[1].x"<<"print vertex[1].sq_mean_curvature"
               <<"print vertex[1].qarea"<<"print facet[1].qarea"<<"print edge[1].elen"<<"print sum(facets, qarea)"
               <<"print sum(vertices, newx[1])"<<"print sum(vertices, x[2])"<<"print vertex[1].__v_constraint_list";
        const auto slice=probeReplies("slice",model,{"set edge ebox[1][1] 7","set edge ebox[1][2] 9",
                                                     "print edge[1].ebox[1]"});
        check(slice.last().contains("{ 7, 9}") && builderOutcome("edge[1].ebox[1]",known)=="ok",
              "a partially indexed extra attribute reads the selected row in order");
        const auto qReplies=probeReplies("quantities",model,qProbes);
        int qAgreed=0; QStringList qTable,qDisagree;
        for(int i=0;i<qProbes.size();++i) {
            const auto text=qProbes[i].mid(6);
            QString message;
            const auto builder=builderOutcome(text,known,&message);
            const auto engine=engineOutcome(qReplies[i]);
            // An indexed extra attribute with no element is read from element
            // 1 without an error; the builder refuses it and says so.
            const bool silent=text=="newx[1]";
            const bool ok=silent?engine=="ok" && builder!="ok" && message.contains("silently reads element 1"):
                                 agree(builder,message,engine);
            qAgreed+=ok;
            qTable<<text+" | engine "+engine+" | builder "+builder+(message.isEmpty()?QString():" ("+message.left(100)+")");
            if(!ok) qDisagree<<text+" engine "+engine+" builder "+builder;
        }
        writePath(evidence("quantities.txt"),qTable.join('\n').toUtf8()+"\n");
        const auto silentRun=markedLines(cliOn("silent-element",model,{"set vertex newx[1] id*10",
            "printf \"21i silent %g %g %g\\n\", newx[1], vertex[1].newx[1], vertex[8].newx[1]"}).out);
        check(qAgreed==qProbes.size() && silentRun==QStringList{"21i silent 10 10 80"},
              QString("every quantity, method instance and variable attribute, total, extra and indexed attribute rule: the "
                      "builder agrees with the CLI and cites its code (3819, 3907, 3817, 2385, 1896, 1922, 1909, 2238, "
                      "2568, 1498, 3678, 3574, 2381, 3458): %1/%2 (quantities.txt); newx[1] with no element is refused "
                      "because the engine silently reads element 1 (%3)%4").arg(qAgreed).arg(qProbes.size())
                  .arg(silentRun.join(" ")).arg(qDisagree.isEmpty()?QString():"; differ: "+qDisagree.join(" | ")));
    }

    // ---- 3. each form imports typed with its bytes kept ---------------------------------------
    {
        struct Form { QString text; QVector<QPair<QString,QString>> scope; };
        const QList<Form> forms={
            {"qarea.value",{}},{"QAREA.VALUE",{}},{"qarea . value",{}},{"total qarea",{}},{"TOTAL  qarea",{}},
            {"elen.modulus",{}},{"elen.value / qarea.modulus",{}},{"qvol.target + qvol.pressure",{}},
            {"qarea.tolerance",{}},{"qvol.info_only",{}},{"side21.pdelta",{}},{"side21.PSCALE",{}},
            {"vertex[1].newx[3]",{}},{"edge[1].ebox[2][1]",{}},{"facet[1].vertex[2].x",{}},
            {"facet[1].edge[1].vertex[2].id",{}},{"EDGE[1].VERTEX[2].ID",{}},{"edges[1].vertices[2].id",{}},
            {"facet[1] . edge [1] . vertex[2] . id",{}},{"body[1].facet[2].area",{}},{"facet[1].body[1].volume",{}},
            {"ff.vertex[1].x",{{"ff","facet"}}},{"ff.edge[2].vertex[1].edge[1].id",{{"ff","facet"}}},
            {"vv.newx[2]",{{"vv","vertex"}}},{"vv.vertexnormal[3]",{{"vv","vertex"}}},{"x[2]",{{"","vertex"}}},
            {"newx[1]",{{"","vertex"}}},{"sum(facets ff, ff.vertex[1].x)",{}},{"max(edges ee, ee.vertex[2].id)",{}},
            {"vertex[edge[1].vertex[1].id].newx[1]",{}},{"ff.qarea",{{"ff","facet"}}},{"edge[1].elen",{}},
            {"sum(edges, elen)",{}},{"vertex[1].__v_constraint_list[1]",{}},
            {"qarea.value > 1 ? qarea.tolerance : elen.modulus",{}},{"-total qarea",{}},
            {"facet[1].vertex[1].x[1]",{}},{"ee.vertex[1].x * (1 - lambda) + ee.vertex[2].x * lambda",{{"ee","edge"}}},
            // The grammar's dotless element paths (singlep without '.').
            {"edge[1] vertex[2] id",{}},{"edge[1]length + 1",{}},{"ff area",{{"ff","facet"}}},
            {"ff vertex[1] id",{{"ff","facet"}}},{"vertex[1] newx[2]",{}}};
        int typed=0; QStringList bad,lines;
        for(const auto &f: forms) {
            Context context=known; context.elements=f.scope; context.parameters<<"lambda";
            Builder builder;
            QList<Diagnostic> found;
            const bool imported=builder.importText(f.text,context,&found);
            QStringList kinds,opaque;
            if(imported) nodes(builder.root(),kinds,opaque);
            const auto diagnostics=imported?validate(builder.root(),context):QList<Diagnostic>{};
            const bool ok=imported && !kinds.isEmpty() && opaque.isEmpty() && builder.preservingSource()==f.text &&
                          !hasErrors(diagnostics) && typeOf(builder.root())==ValueType::Numeric;
            if(ok) ++typed; else bad<<f.text;
            QStringList problems; for(const auto &d: diagnostics) problems<<d.code;
            lines<<f.text+" -> "+(imported?describe(builder.root()).replace('\n'," / ")+" | canonical: "+builder.source()+
                                  (problems.isEmpty()?QString():" | "+problems.join(","))
                                :QString("parse failed: ")+found.value(0).message);
        }
        writePath(evidence("import-forms.txt"),lines.join('\n').toUtf8()+"\n");
        check(typed==forms.size(),
              QString("each form imports as typed nodes with its spelling and spacing kept, no opaque region, the same "
                      "bytes emitted and no error: %1/%2%3 (import-forms.txt)").arg(typed).arg(forms.size())
                  .arg(bad.isEmpty()?QString():"; not typed: "+bad.join(" | ")));
        const auto canonical=parse("EDGE[1] . VERTEX [2]. ID + TOTAL qarea",known);
        const auto dotless=parse("edge[1] vertex[2] id",known);
        check(canonical.expr && emitSource(*canonical.expr)=="EDGE[1].VERTEX[2].ID + TOTAL qarea" &&
              dotless.expr && emitSource(*dotless.expr)=="edge[1].vertex[2].id",
              "canonical emission writes an element path with dots and without spaces and keeps each word's "
              "spelling: "+(canonical.expr?emitSource(*canonical.expr):QString("parse failed"))+"; "+
              (dotless.expr?emitSource(*dotless.expr):QString("parse failed")));
        // The dotless paths read the same values as the dotted ones (CLI).
        const auto dotRun=markedLines(cliOn("dotless",model,{
            "printf \"21i dotless %g %g %g\\n\", edge[1] vertex[2] id, edge[1]length + 1, vertex[1] newx[2]",
            "printf \"21i dotless %g %g %g\\n\", edge[1].vertex[2].id, edge[1].length + 1, vertex[1].newx[2]",
            "foreach facet ff where id == 1 do printf \"21i dotless %g %g\\n\", ff area, ff vertex[1] id",
            "foreach facet ff where id == 1 do printf \"21i dotless %g %g\\n\", ff.area, ff.vertex[1].id"}).out);
        check(dotRun.size()==4 && dotRun[0]==dotRun[1] && dotRun[2]==dotRun[3],
              "the dotless element paths the grammar accepts print what the dotted paths print in the CLI: "+
              dotRun.join(" | "));
    }

    // ---- 4. a program typed in the Editor, three engines ---------------------------------------
    // D-238 Task 34: the Program dock and Expression builder are removed; the
    // program their widgets built is typed in the Editor and run with Run
    // script. The model is applied from the Editor (F5).
    QString why;
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[&](const QString &what) { log<<"consent asked: "<<what<<'\n'; return true; };
    auto *ws=IdePort::enter(shell);
    const auto generation=active.stateGeneration;
    const bool opened=IdePort::apply(shell,model,60000,&why) && active.stateGeneration>generation &&
                      active.stateValues.value("model_present").toBool();
    QStringList stateNames;
    for(const auto &q: active.stateValues.value("quantities").toArray()) {
        QStringList methods; for(const auto &m: q.toObject().value("methods").toArray()) methods<<m.toObject().value("name").toString();
        stateNames<<q.toObject().value("name").toString()+"("+methods.join(",")+")";
    }
    log<<"engine quantities: "<<stateNames.join(" ")<<'\n';
    check(ws && opened,"the measurement model opens in the Editor and Apply loads it in the active engine"+
          (why.isEmpty()?QString():" ("+why+")"));
    const QByteArray generated=
        "s21 := 3\n"
        "printf \"21i q %g %g %g %g %g %g\\n\", total qarea, qarea.value / elen.modulus, qvol.target, s21.pdelta, "
        "s21.pscale, elen.value\n"
        "a21 := facet[1].edge[1].vertex[2].id + edge[1].vertex[2].vertexnormal[1]\n"
        "printf \"21i a %g %g %g %g %g\\n\", a21, facet[1].qarea, edge[1].elen, vertex[1].newx[3], body[1].facet[2].area\n"
        "foreach facet ff where id == 1 do printf \"21i ff %g %g %g\\n\", ff.vertex[2].x, ff.edge[1].vertex[2].id, ff.qarea\n";
    const QString programPath=evidence("21i-program.cmd");
    writePath(programPath,QByteArray());
    const int programDoc=IdePort::open(shell,programPath,&why);
    Ide::FeEditor *programEditor=programDoc>=0?ws->editorAt(programDoc):nullptr;
    const bool typed=programEditor && programEditor->applyTextEdits({Ide::TextEdit{0,0,QString::fromUtf8(generated)}}) &&
                     ws->save(programDoc,&why) && readPath(programPath).replace("\r\n","\n")==generated;
    {
        const auto program=importProgramText(generated);
        int blocks=0;
        std::function<void(const QVector<Statement> &)> count=[&](const QVector<Statement> &list) {
            for(const auto &s: list) { ++blocks; count(s.body); }
        };
        if(program.valid) count(program.program.statements);
        QStringList fields,problems;
        for(const auto &field: program.program.expressionFields()) {
            Context context=known; context.elements=field.elements;
            context.parameters<<"s21"<<"a21";   // the program's own variables
            QString message;
            if(builderOutcome(field.text,context,&message)!="ok") problems<<field.text+": "+message;
            fields<<field.text;
        }
        const auto diagnostics=program.program.validate();
        for(const auto &d: diagnostics) if(d.severity==Diagnostic::Error) problems<<d.code+": "+d.message;
        log<<"program fields: "<<fields.join(" | ")<<'\n';
        check(typed && program.valid && program.opaque.isEmpty() && blocks==6 && problems.isEmpty(),
              "the program typed in the Editor imports as 6 typed blocks (two assignments, two printfs, a foreach and "
              "a printf inside it) whose quantity values, totals, element paths, subelements and attribute indexes "
              "validate with no error"+(problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    }
    const QByteArray handwritten=
        "// 21i handwritten reference\n"
        "s21 := 3\n"
        "printf \"21i q %g %g %g %g %g %g\\n\", TOTAL  qarea, QAREA.VALUE/elen . MODULUS, qvol.Target, s21.PDELTA, s21.pscale, ELEN.value\n"
        "a21 := FACET[1].EDGE[1].VERTEX[2].ID + edges[1].vertices[2].vertexnormal[1]\n"
        "printf \"21i a %g %g %g %g %g\\n\", a21, facet[1].QAREA, edge[1].ELEN, vertex[1].NEWX[3], bodies[1].facets[2].area\n"
        "foreach facets ff where id == 1 do printf \"21i ff %g %g %g\\n\", ff . vertex[2] . x, ff.edge[1].vertex[2].id, ff.qarea\n";
    writePath(evidence("21i-handwritten.cmd"),handwritten);

    const auto runStart=active.stdoutBytes.size();
    const bool ran=IdePort::runScript(shell,programPath,180000,nullptr,&why);
    QTest::qWait(300);
    const auto guiLines=markedLines(active.stdoutBytes.mid(runStart));
    writePath(evidence("gui-run-stdout.txt"),active.stdoutBytes.mid(runStart));
    auto launch=[&](Engine &engine,const QString &file) {
        engine.launch(engineExecutable,file,root.absolutePath());
        return wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
               engine.ready && !engine.failed;
    };
    auto submit=[&](Engine &engine,const QString &command,QByteArray *out) {
        const auto start=engine.stdoutBytes.size();
        const int diagnosticsBefore=engine.diagnostics.size();
        const bool ok=engine.submit(command) &&
            wait([&] { return engine.busy() || engine.stdoutBytes.size()>start || engine.diagnostics.size()>diagnosticsBefore; },
                 10000) &&
            wait([&] { return engine.ready && !engine.busy(); },180000);
        QTest::qWait(300);
        if(out) *out=engine.stdoutBytes.mid(start);
        QStringList codes;
        for(int i=diagnosticsBefore;i<engine.diagnostics.size();++i) codes<<engine.diagnostics[i].code;
        return ok?codes:QStringList{"no-completion"};
    };
    Engine probe(nullptr);
    check(launch(probe,model),"a separate real engine loads the measurement model");
    QByteArray probeOut;
    const auto probeCodes=submit(probe,"read "+Actions::quoteString(evidence("21i-handwritten.cmd")),&probeOut);
    const auto probeLines=markedLines(probeOut);
    const auto cliLines=markedLines(cliOn("generated",model,{"read "+Actions::quoteString(evidence("21i-program.cmd"))}).out);
    const auto cliHand=markedLines(cliOn("handwritten",model,{"read "+Actions::quoteString(evidence("21i-handwritten.cmd"))}).out);
    log<<"gui run:      "<<guiLines.join(" | ")<<"\nprobe (hand): "<<probeLines.join(" | ")<<"\ncli (gen):    "
       <<cliLines.join(" | ")<<"\ncli (hand):   "<<cliHand.join(" | ")<<'\n';
    check(ran && guiLines.size()==3 && guiLines==probeLines && guiLines==cliLines && guiLines==cliHand &&
          probeCodes.isEmpty() && !guiLines.join(' ').contains("nan"),
          "Run script from the Editor in the active engine, the handwritten file (other spellings and spacing) in a "
          "separate engine and both files in the CLI print the same values: "+guiLines.join(" | ")+" "+why);

    // ---- 5. refusals before any engine, confirmed by a real engine --------------------------------
    {
        struct Refusal { QString text,engine; };
        const QList<Refusal> refusals={
            {"qarea.foo","3819"},{"elen.target","3907"},{"side21.value","3817"},{"total elen","2385"},{"qarea","1896"},
            {"vertex[1].newx + 1","1922"},{"vertex[1].newx[1][1]","1909"},
            {"edge[1].ebox[1] + 1","1922"},{"vertex[1].newx[0]","2238"},
            {"facet[1].vertex[0].id","2229"},{"vertex[1].body[1].id","1419"},{"facet[1].facet[1].id","1418"},
            {"vertex[1].x[1][1]","2568"},{"vertex[1].id[1]","1498"},{"vertex[1].ebox[1][1]","3678"},
            {"ff.vertex[1].x","2381"},{"vertex[1].sq_mean_curvature","3458"},{"vertex[1].length","1462"},
            {"facet[1].body[3].id","1287"}};
        // No element names in scope, as at the command prompt.
        int agreed=0; QStringList refusalLog;
        QByteArray out;
        for(const auto &r: refusals) {
            QString message;
            const auto outcome=builderOutcome(r.text,known,&message);
            const auto codes=submit(probe,"print "+r.text,&out);
            const bool ok=outcome!="ok" && message.contains(r.engine) && codes.contains(r.engine);
            agreed+=ok;
            refusalLog<<r.text+": validator \""+message+"\", engine "+codes.join(',');
        }
        log<<"refusals:\n  "<<refusalLog.join("\n  ")<<'\n';
        check(agreed==refusals.size(),
              QString("the expression validator refuses with the engine's error and a real engine gives the same code: "
                      "%1/%2").arg(agreed).arg(refusals.size()));

        // Datafile contexts: `.value` ends the CLI in a parameter value
        // (measured again here); `total` is not a datafile word; a modulus is
        // read.  A constraint formula reading `.value` never finishes (measured
        // once, planning/gui/validation/21i-references/cli/constraint-quantity-value-hang.txt).
        auto variant=[&](const QString &name,const QString &value) {
            auto text=QString::fromLatin1(modelText);
            text.replace("parameter side21 = 3\n","parameter side21 = 3\n");
            text.replace("\nvertices\n","\nparameter pp21 = "+value+"\n\nvertices\n");
            const auto file=evidence("cli/"+name+".fe");
            writePath(file,text.toLatin1());
            return cliOn(name,file,{"printf \"21i pp %g\\n\", pp21"});
        };
        const auto crash=variant("datafile-value",("qarea.value"));
        const auto totalRun=variant("datafile-total","total qarea");
        const auto modulus=variant("datafile-modulus","qarea.modulus");
        Context datafile=known; datafile.where=Context::DatafileValue;
        QString crashMessage,totalMessage,modulusMessage;
        const auto crashBuilder=builderOutcome("qarea.value",datafile,&crashMessage);
        const auto totalBuilder=builderOutcome("total qarea",datafile,&totalMessage);
        const auto modulusBuilder=builderOutcome("qarea.modulus",datafile,&modulusMessage);
        Context formula=known; formula.where=Context::ConstraintFormula;
        const auto formulaBuilder=builderOutcome("qarea.value / 24",formula);
        check(crash.crashed && crashBuilder=="refused" && totalRun.out.contains("2381") && totalBuilder=="refused" &&
              totalMessage.contains("2381") && markedLines(modulus.out)==QStringList{"21i pp 2"} && modulusBuilder=="ok" &&
              formulaBuilder=="refused",
              QString("in a datafile value the builder refuses name.value (the CLI ends: exit code %1) and total (engine "
                      "2381) and accepts name.modulus (the CLI prints 2); a constraint formula reading name.value is "
                      "refused (measured: it never finishes)").arg(crash.exitCode));
    }

    // ---- 6. the mapped fixtures ------------------------------------------------------------------
    auto sourceOnly=[&](const ProgramImport &imported,QStringList *where) {
        int n=0;
        std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
            for(const auto &s: list) {
                if(s.kind==Statement::Kind::Opaque && (s.coverage=="expr.quantity_values" || s.coverage=="expr.attributes")) {
                    ++n; if(where) *where<<s.text.simplified().left(60);
                }
                walk(s.init); walk(s.step); walk(s.body); walk(s.elseBody);
            }
        };
        walk(imported.program.statements);
        const auto strings=imported.program.stringVariables();
        for(const auto &field: imported.program.expressionFields()) {
            Context context; context.allowUnknownSymbols=true; context.elements=field.elements; context.strings=strings;
            const auto parsed=parse(field.text,context);
            if(!parsed.expr) continue;
            QStringList typed,opaque; nodes(*parsed.expr,typed,opaque);
            for(const auto &row: opaque) if(row=="expr.quantity_values" || row=="expr.attributes") {
                ++n; if(where) *where<<field.text.left(60);
            }
        }
        return n;
    };
    {
        // fe/rewrap.cmd: import, then every expression field re-emitted
        // canonically; both run on fe/twointor.fe.
        const auto bytes=readPath("fe/rewrap.cmd");
        auto imported=importProgramText(bytes);
        QStringList where;
        const int rows=sourceOnly(imported,&where);
        int rewritten=0,attributes=0;
        auto program=imported.program;
        std::function<void(QVector<Statement> &,QVector<QPair<QString,QString>>)> canon=
            [&](QVector<Statement> &list,QVector<QPair<QString,QString>> elements) {
            for(auto &s: list) {
                auto inner=elements;
                const bool opens=s.kind==Statement::Kind::Foreach || s.kind==Statement::Kind::SetAttribute ||
                                 s.kind==Statement::Kind::ElementVerb;
                if(opens) inner.append({s.selector.binding,s.selector.element});
                auto rewrite=[&](QString &text,const QVector<QPair<QString,QString>> &scope) {
                    if(text.trimmed().isEmpty()) return;
                    Context context; context.allowUnknownSymbols=true; context.elements=scope;
                    const auto parsed=parse(text,context);
                    if(!parsed.expr) return;
                    QStringList typed,opaque; nodes(*parsed.expr,typed,opaque);
                    attributes+=typed.count("attribute");
                    const auto canonical=emitSource(*parsed.expr);
                    if(canonical!=text) { text=canonical; ++rewritten; }
                };
                rewrite(s.expression,s.kind==Statement::Kind::SetAttribute?inner:elements);
                for(auto &v: s.values) rewrite(v,elements);
                rewrite(s.condition,elements);
                rewrite(s.selector.where,opens?inner:elements);
                canon(s.init,elements); canon(s.step,elements);
                canon(s.body,s.kind==Statement::Kind::Foreach?inner:elements);
                canon(s.elseBody,elements);
            }
        };
        canon(program.statements,{});
        const auto canonical=program.emitCommandFile().source;
        writePath(evidence("rewrap-canonical.cmd"),canonical);
        const QStringList after={"rewrap","printf \"21i rewrap %.12g %.12g %.12g\\n\", sum(vertices, x+2*y+3*z), "
                                 "body[1].volconst, body[2].volconst"};
        const auto original=markedLines(cliOn("rewrap-original","fe/twointor.fe",
                                              QStringList{"read "+Actions::quoteString(root.filePath("fe/rewrap.cmd"))}+after).out);
        const auto regenerated=markedLines(cliOn("rewrap-canonical","fe/twointor.fe",
                                                 QStringList{"read "+Actions::quoteString(evidence("rewrap-canonical.cmd"))}+after).out);
        check(imported.valid && imported.emission.source==bytes && rows==0 && rewritten>0 && attributes>=10 &&
              original.size()==1 && original==regenerated,
              QString("mapped fixture fe/rewrap.cmd imports with its bytes kept and %1 source-only node of the rows; "
                      "%2 attribute nodes; its canonical re-emission (%3 fields rewritten) runs like the original on "
                      "fe/twointor.fe: %4 | %5").arg(rows).arg(attributes).arg(rewritten)
                  .arg(original.join(" ")).arg(regenerated.join(" ")));
    }
    {
        // fe/knotty.fe: its read section, then each quantity's value and
        // modulus read by printf lines typed in the Editor.
        auto knotty=readPath("fe/knotty.fe");
        int line=1; const auto start=readSectionStart(knotty,&line);
        ProgramImportOptions options; options.firstLine=line;
        const auto section=importProgramText(knotty.mid(start),options);
        const int rows=sourceOnly(section,nullptr);
        const auto generationBefore=active.stateGeneration;
        const bool loaded=shell.openModel(root.filePath("fe/knotty.fe")) &&
            wait([&] { return active.ready && !active.busy() && active.haveState && active.stateGeneration>generationBefore &&
                              active.stateValues.value("model_present").toBool(); });
        struct Q { QString name,instance; double value=0,modulus=0,instanceValue=0; };
        QVector<Q> quantities;
        for(const auto &item: active.stateValues.value("quantities").toArray()) {
            const auto o=item.toObject();
            if(o.value("default_quantity").toBool()) continue;
            Q q; q.name=o.value("name").toString();
            q.value=o.value("value").toString().toDouble(); q.modulus=o.value("modulus").toString().toDouble();
            if(o.value("value").isDouble()) q.value=o.value("value").toDouble();
            if(o.value("modulus").isDouble()) q.modulus=o.value("modulus").toDouble();
            const auto methods=o.value("methods").toArray();
            if(!methods.isEmpty()) {
                const auto m=methods.first().toObject();
                q.instance=m.value("name").toString();
                q.instanceValue=m.value("value").isDouble()?m.value("value").toDouble():m.value("value").toString().toDouble();
            }
            quantities.append(q);
        }
        QByteArray typedReads,hand="// 21i knotty handwritten reference\n";
        for(const auto &q: quantities) {
            typedReads+="printf \"21i knot "+q.name.toLatin1()+" %.15g %.15g %.15g\\n\", total "+q.name.toLatin1()+", "+
                        q.name.toLatin1()+".modulus, "+q.instance.toLatin1()+".value\n";
            hand+="printf \"21i knot "+q.name.toLatin1()+" %.15g %.15g %.15g\\n\", "+q.name.toUpper().toLatin1()+".value, "+
                  q.name.toLatin1()+" . MODULUS, "+q.instance.toUpper().toLatin1()+".Value\n";
        }
        const QString knotPath=evidence("knotty-program.cmd");
        writePath(knotPath,QByteArray());
        const int knotDoc=IdePort::open(shell,knotPath,&why);
        Ide::FeEditor *knotEditor=knotDoc>=0?ws->editorAt(knotDoc):nullptr;
        const bool knotTyped=knotEditor && knotEditor->applyTextEdits({Ide::TextEdit{0,0,QString::fromUtf8(typedReads)}}) &&
                             ws->save(knotDoc,&why);
        bool clean=true;
        const auto knotProgram=importProgramText(typedReads);
        for(const auto &field: knotProgram.program.expressionFields()) {
            Context context=Context(); context.allowUnknownSymbols=true;
            const auto parsed=parse(field.text,context);
            QStringList t,o; if(parsed.expr) nodes(*parsed.expr,t,o); else clean=false;
            clean&=o.isEmpty();
        }
        writePath(evidence("knotty-handwritten.cmd"),hand);
        const auto runAt=active.stdoutBytes.size();
        const bool knotRan=knotTyped && IdePort::runScript(shell,knotPath,180000,nullptr,&why);
        QTest::qWait(300);
        const auto knotGui=markedLines(active.stdoutBytes.mid(runAt));
        const auto knotCli=markedLines(cliOn("knotty-handwritten","fe/knotty.fe",
                                             {"read "+Actions::quoteString(evidence("knotty-handwritten.cmd"))}).out);
        int matched=0; QStringList stateLog;
        for(const auto &q: quantities) {
            for(const auto &l: knotGui) {
                const auto parts=l.split(' ',Qt::SkipEmptyParts);
                if(parts.size()!=6 || parts[2]!=q.name) continue;
                auto near=[](double a,double b) { return std::fabs(a-b)<=1e-9*qMax(1.0,std::fabs(b)); };
                if(near(parts[3].toDouble(),q.value) && near(parts[4].toDouble(),q.modulus) &&
                   near(parts[5].toDouble(),q.instanceValue)) ++matched;
                stateLog<<q.name+" state "+QString::number(q.value,'g',15)+" "+QString::number(q.modulus,'g',15)+" "+
                          QString::number(q.instanceValue,'g',15);
            }
        }
        log<<"knotty gui: "<<knotGui.join(" | ")<<"\nknotty cli: "<<knotCli.join(" | ")<<"\nknotty state: "<<stateLog.join(" | ")<<'\n';
        check(section.valid && rows==0 && loaded && quantities.size()>=9 && knotProgram.valid && clean &&
              knotRan && knotGui.size()==quantities.size() && knotGui==knotCli && matched==quantities.size(),
              QString("mapped fixture fe/knotty.fe: its read section has %1 source-only node of the rows; for its %2 "
                      "quantities, reads of total, modulus and the first method instance's value typed in the Editor "
                      "print in the active engine what the handwritten reads print in the CLI, and equal the engine's "
                      "published state (%3/%2)").arg(rows).arg(quantities.size()).arg(matched));
    }

    // ---- 7. help: the Editor's manual index ---------------------------------------------------------
    {
        int reachable=0,entries=0; QStringList broken;
        for(const auto &a: attributes()) {
            ++entries;
            if(ws && ws->manualIndex().topic(a.helpFile,a.helpAnchor)) ++reachable; else broken<<"attribute:"+a.name;
        }
        for(const auto &a: quantityAttributes()) {
            ++entries;
            if(ws && ws->manualIndex().topic(a.helpFile,a.helpAnchor)) ++reachable; else broken<<"qvalue:"+a.name;
        }
        const bool total=ws && ws->manualIndex().find("total");
        check(entries>=attributes().size()+5 && reachable==entries && total,
              QString("the Editor's manual index has a topic for every attribute and quantity value attribute, and "
                      "for total: %1/%2%3").arg(reachable).arg(entries)
                  .arg(broken.isEmpty()?QString():"; broken: "+broken.join(' ')));
    }

    // ---- 8. the sample programs ------------------------------------------------------------------------
    {
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) sources<<"fe/"+name+"#read";
        int files=0,rows=0,failed=0; QStringList where,failures;
        QMap<QString,int> kinds;
        for(const auto &sourceName: sources) {
            const bool read=sourceName.endsWith("#read");
            auto bytes=readPath(read?sourceName.chopped(5):sourceName);
            ProgramImportOptions options;
            if(read) {
                int line=1; const auto start=readSectionStart(bytes,&line);
                if(start<0) continue;
                bytes=bytes.mid(start); options.firstLine=line;
            }
            const auto program=importProgramText(bytes,options);
            if(!program.valid) continue;
            ++files;
            QStringList here;
            rows+=sourceOnly(program,&here);
            for(const auto &h: here) where<<sourceName+": "+h;
            const auto strings=program.program.stringVariables();
            for(const auto &field: program.program.expressionFields()) {
                if(field.statement->kind==Statement::Kind::Opaque) continue;
                Context context; context.allowUnknownSymbols=true; context.elements=field.elements; context.strings=strings;
                const auto parsed=parse(field.text,context);
                if(!parsed.expr) { ++failed; failures<<sourceName+": "+field.text.simplified().left(60); continue; }
                QStringList typed,opaque; nodes(*parsed.expr,typed,opaque);
                for(const auto &t: typed) ++kinds[t];
            }
        }
        QStringList kindText; for(auto it=kinds.begin();it!=kinds.end();++it) kindText<<it.key()+" "+QString::number(it.value());
        writePath(evidence("corpus-references.txt"),("typed nodes by kind: "+kindText.join(", ")+"\nsource-only of the rows:\n  "+
                  where.join("\n  ")+"\nfields that do not parse:\n  "+failures.join("\n  ")+"\n").toUtf8());
        check(files>=60 && rows==0 && failed==0 && kinds.value("subelement")>=50 && kinds.value("indexed attribute")>=20,
              QString("sample programs: %1 valid imports; %2 source-only node or block of expr.quantity_values or "
                      "expr.attributes; %3 expression fields that do not parse; typed nodes %4 (corpus-references.txt)")
                  .arg(files).arg(rows).arg(failed).arg(kindText.join(", ")));
    }

    probe.forceTerminate();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
