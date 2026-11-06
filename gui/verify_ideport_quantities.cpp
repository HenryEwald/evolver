// V08-01 acceptance gate: named quantities and method instances.
//
// The method catalog is reconciled row by row with src/quantity.c
// basic_gen_methods[], read at run time.  Then a unit cube soap film whose
// volume is held by a fixed named quantity is typed in the Editor (D-238 Task
// 34, ide-port-quantities; the Author, Quantities, Declarations and Expression
// docks are removed): one named method instance with a vector integrand, a
// fixed quantity referencing it, an energy quantity with an inline vector
// integrand, a 2-form flux, and edge and vertex integrals named on elements.
// The text is validated in the preview engine and applied to the active
// simulation; the handwritten datafile runs in a separate real engine.  Both
// publish their quantities and run the same command script, and every printed
// energy, count and quantity value is compared as the engine's own %.17g
// text.  Invalid declarations are refused by the authoring validator.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/methodcatalog.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "engine.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

QString canonical(const QString &text,Context::Where where,int coordinates=3)
{
    if(text.isEmpty()) return QString();
    Context context; context.where=where; context.allowUnknownSymbols=true;
    context.spaceDimension=3; context.integrandCoordinates=coordinates;
    const auto parsed=parse(text,context);
    return parsed.expr?emitSource(*parsed.expr):"<unparsed:"+text+">";
}

QString instanceSignature(const MethodInstance &m)
{
    QStringList vector,form;
    for(const auto &v: m.vectorIntegrand) vector<<canonical(v,Context::MethodIntegrand);
    for(const auto &v: m.formIntegrand) form<<canonical(v,Context::MethodIntegrand);
    return QString("%1 global=%2 modulus=%3 k=%4 scalar=[%5] vector=[%6] form=[%7]")
        .arg(m.method.toLower()).arg(m.global).arg(canonical(m.modulus,Context::DatafileValue))
        .arg(m.kVectorOrder).arg(canonical(m.scalarIntegrand,Context::MethodIntegrand))
        .arg(vector.join(" | ")).arg(form.join(" | "));
}

// What both sources state: declarations, quantities and their methods,
// element values and namings by label, topology by label.
QStringList modelSignature(const ModelDocument &model)
{
    QStringList lines;
    lines<<"dimension "+QString::number(model.settings.spaceDimension)+" "+model.settings.representation;
    for(const auto &p: model.parameters)
        lines<<"parameter "+p.name.toUpper()+" = "+canonical(p.value,Context::DatafileValue);
    QHash<AuthorId,QString> names,vertexLabel,edgeLabel;
    for(const auto &m: model.methodInstances) {
        names.insert(m.authorId,"method "+m.name.toLower());
        lines<<"method_instance "+m.name.toLower()+" "+instanceSignature(m);
    }
    for(const auto &q: model.quantities) {
        names.insert(q.authorId,q.name.toLower());
        QStringList methods;
        for(const auto &use: q.methods)
            methods<<(use.inlineInstance?"inline "+instanceSignature(use.instance)
                                        :QString(use.globalMethod?"global_method ":"method ")+
                                         names.value(use.reference,"?"));
        lines<<QString("quantity %1 %2 target=%3 modulus=%4 tolerance=%5 volconst=%6 : %7")
                   .arg(q.name.toLower(),q.role,canonical(q.target,Context::DatafileValue),
                        canonical(q.modulus,Context::DatafileValue),canonical(q.tolerance,Context::DatafileValue),
                        canonical(q.volconst,Context::DatafileValue),methods.join(" ;; "));
    }
    auto properties=[&](const ElementProperties &p) {
        QStringList parts;
        if(p.fixed) parts<<"fixed";
        for(const auto &q: p.quantities) parts<<names.value(q,"?");
        return parts.join(",");
    };
    for(const auto &v: model.vertices) {
        vertexLabel.insert(v.authorId,v.sourceLabel);
        QStringList values;
        for(const auto &x: v.coordinates) values<<canonical(x,Context::DatafileValue);
        lines<<"vertex "+v.sourceLabel+" "+values.join(" ")+" ["+properties(v.properties)+"]";
    }
    for(const auto &e: model.edges) {
        edgeLabel.insert(e.authorId,e.sourceLabel);
        lines<<"edge "+e.sourceLabel+" "+vertexLabel.value(e.tail)+" "+vertexLabel.value(e.head)+
               " ["+properties(e.properties)+"]";
    }
    for(const auto &f: model.facets) {
        QStringList loop;
        for(const auto &r: f.boundary) loop<<(r.reversed?"-":"")+edgeLabel.value(r.target);
        lines<<"facet "+f.sourceLabel+" "+loop.join(" ")+" ["+properties(f.properties)+"]";
    }
    return lines;
}

QString spanText(const Emission &emission,const AuthorId &id,const QString &role)
{
    for(const auto &span: emission.fields)
        if(span.authorId==id && span.role==role)
            return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
    return QString();
}

QString linkText(const SourceDocument &source,const AuthorId &id,const QString &role)
{
    for(const auto &link: source.links(id))
        if(link.role==role)
            return QString::fromUtf8(source.sourceBytes().mid(link.byteBegin,link.byteEnd-link.byteBegin));
    return QString();
}

// basic_gen_methods[] as src/quantity.c states it, comments removed.
struct SourceMethod { QString name,element; QStringList needs,specs; };
QList<SourceMethod> sourceMethods(const QByteArray &bytes)
{
    QString text=QString::fromLatin1(bytes);
    text.remove(QRegularExpression("/\\*.*?\\*/",QRegularExpression::DotMatchesEverythingOption));
    text.remove(QRegularExpression("//[^\\n]*"));
    const int start=text.indexOf("basic_gen_methods[] =");
    const int open=text.indexOf('{',start),close=text.indexOf("};",start);
    const auto body=text.mid(open+1,close-open-1);
    QList<SourceMethod> result;
    const QRegularExpression row("\\{\\s*\"([^\"]+)\"\\s*,\\s*(\\w+)\\s*,([^,]*),([^,]*),");
    auto flags=[](const QString &value) {
        QStringList out;
        for(const auto &f: value.split(QRegularExpression("[|\\s]+"),Qt::SkipEmptyParts))
            if(f!="0" && f!="NOSPEC") out<<f;
        return out;
    };
    auto it=row.globalMatch(body);
    while(it.hasNext()) {
        const auto m=it.next();
        result.append({m.captured(1),m.captured(2).toLower(),flags(m.captured(3)),flags(m.captured(4))});
    }
    return result;
}

} // namespace

int verifyIdePortQuantities(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    // ---- 0. prerequisite and the active simulation -------------------------
    QFile v07(root.filePath("planning/gui/validation/V07-native/checks.txt"));
    check(v07.open(QIODevice::ReadOnly) && v07.readAll().contains("RESULT PASS"),
          "prerequisite V07 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    // D-238 Task 34: the Author, Quantities, Declarations and Expression docks
    // are removed. The declarations and namings the docks built are the
    // handwritten reference's text, typed back in the Editor as one edit.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");

    // ---- 1. method catalog reconciliation ---------------------------------
    QFile quantitySource(root.filePath("src/quantity.c"));
    check(quantitySource.open(QIODevice::ReadOnly),"src/quantity.c is readable");
    const auto engineMethods=sourceMethods(quantitySource.readAll());
    const auto &catalog=methodCatalog();
    QStringList catalogDiff;
    for(int i=0;i<qMax(engineMethods.size(),catalog.size());++i) {
        const auto a=i<engineMethods.size()?engineMethods[i].name+"/"+engineMethods[i].element+"/"+
            engineMethods[i].needs.join('|')+"/"+engineMethods[i].specs.join('|'):QString("<none>");
        const auto b=i<catalog.size()?catalog[i].name+"/"+catalog[i].element+"/"+catalog[i].needs.join('|')+
            "/"+catalog[i].specs.join('|'):QString("<none>");
        if(a!=b) catalogDiff<<a+" || "+b;
    }
    log<<"catalog_rows engine "<<engineMethods.size()<<" catalog "<<catalog.size()<<'\n'
       <<"catalog_differences "<<catalogDiff.join(" ;; ")<<'\n';
    check(engineMethods.size()>100 && catalogDiff.isEmpty(),
          QString("the method catalog lists all %1 basic_gen_methods[] rows with identical element type, "
                  "NEED_* and SPEC_* flags, in table order").arg(engineMethods.size()));
    {
        QStringList missing;
        for(const auto &name: {"method_instance","quantity","facet_vector_integral","facet_2form_integral",
                               "edge_scalar_integral","vertex_scalar_integral"})
            if(!ws || !ws->manualIndex().find(name)) missing<<name;
        check(missing.isEmpty(),"the Editor's manual index has the quantity declaration and the methods this gate "
              "uses (missing: "+missing.join(", ")+")");
    }

    // ---- 2. the declarations and namings, typed in the Editor ----------------------------
    QFile handFile(root.filePath("planning/gui/fixtures/authoring/v08-quantities-handwritten.fe"));
    check(handFile.open(QIODevice::ReadOnly),"the handwritten reference datafile is readable");
    const auto handBytes=handFile.readAll();
    const QString handText=QString::fromUtf8(handBytes).replace("\r\n","\n");
    const QString editorPath=QDir(directory).absoluteFilePath("v08-generated.fe");
    QString why;
    const QString typed=IdePort::typeBack(shell,handText,
        "// A named method instance[\\s\\S]*?(?=vertices\\n)|  zsum(?=\\n)|  quantity toplen(?=\\n)",editorPath,&why);
    const int doc=ws?ws->indexOfPath(editorPath):-1;
    Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
    check(!typed.isEmpty() && typed==handText,
          "the method instance, five quantities and the toplen and zsum namings typed back in the Editor give the "
          "handwritten reference's text exactly "+why);
    {
        const auto withDecls=IdePort::bytes(shell,doc);
        bool one=false;
        if(ed) { ed->undo(); one=!IdePort::bytes(shell,doc).contains("method_instance"); ed->redo(); }
        check(one && IdePort::bytes(shell,doc)==withDecls,"the typed declarations are one Editor edit: one Undo "
              "removes them all and Redo restores them");
    }
    const auto editorBytes=IdePort::bytes(shell,doc);
    const auto imported=SourceDocument::importRoot(editorBytes,editorPath);
    const auto &model=imported.document();
    AuthorId cvolId,volId,potId,fluxId,toplenId,zsumId;
    for(const auto &m: model.methodInstances) if(m.name=="cvol") cvolId=m.authorId;
    for(const auto &q: model.quantities) {
        if(q.name=="vol") volId=q.authorId;
        if(q.name=="pot") potId=q.authorId;
        if(q.name=="flux") fluxId=q.authorId;
        if(q.name=="toplen") toplenId=q.authorId;
        if(q.name=="zsum") zsumId=q.authorId;
    }
    int topEdges=0,topVertices=0;
    for(const auto &e: model.edges) topEdges+=e.properties.quantities.contains(toplenId);
    for(const auto &v: model.vertices) topVertices+=v.properties.quantities.contains(zsumId);
    check(imported.currentTextValid() && imported.opaqueRegions().isEmpty() && imported.readSection() &&
          model.methodInstances.size()==1 && model.quantities.size()==5 && topEdges==4 && topVertices==4,
          "the Editor's text imports with one method instance, five quantities, top edges 5-8 naming toplen and "
          "top vertices 5-8 naming zsum; its read section is a program record, not source-only (21e)");
    {
        int errors=0,warnings=0;
        for(const auto &d: model.validate()) {
            errors+=d.severity==Diagnostic::Error; warnings+=d.severity==Diagnostic::Warning;
            log<<"validation "<<d.code<<": "<<d.message<<'\n';
        }
        check(errors==0 && warnings==0,"the Editor's model validates with no errors or warnings");
    }

    // ---- 3. refusals (the authoring validator, as the engine refuses) ----------------------
    EditorDocument document;
    check(document.openSource(handBytes,handFile.fileName(),&why),"the handwritten text opens in an authoring document "+why);
    const int historyBefore=document.historySize();
    const auto sourceBefore=document.source();
    auto quantityWith=[&](const QString &name,const QString &role,const QString &target,const MethodInstance &m) {
        Quantity q; q.name=name; q.role=role; q.target=target;
        QuantityMethod use; use.instance=m; q.methods={use};
        return q;
    };
    auto method=[](const QString &name,const QString &scalar={},const QVector<QString> &vector={},
                   const QVector<QString> &form={}) {
        MethodInstance m; m.method=name; m.scalarIntegrand=scalar; m.vectorIntegrand=vector; m.formIntegrand=form;
        return m;
    };
    auto refused=[&](const Quantity &q,const QString &needle) {
        why.clear();
        const bool no=document.declareQuantity(q,&why).isEmpty();
        log<<"refusal "<<q.name<<": "<<why<<'\n';
        return no && why.contains(needle);
    };
    check(refused(quantityWith("bad1","energy",{},method("facet_nonsense")),"1559"),
          "an unknown method is refused (engine error 1559)");
    check(refused(quantityWith("bad2","energy",{},method("facet_vector_integral",{},{"0","z"})),"q1..q3"),
          "two vector components in R^3 are refused");
    check(refused(quantityWith("bad3","energy",{},method("facet_vector_integral","z",{"0","0","z"})),"1714"),
          "a scalar integrand on a vector method is refused (engine error 1714)");
    check(refused(quantityWith("bad4","energy",{},method("edge_scalar_integral")),"1725"),
          "a scalar method without its integrand is refused (engine error 1725)");
    check(refused(quantityWith("bad5","fixed",{},method("facet_area")),"1735") &&
          refused(quantityWith("bad6","energy","1",method("facet_area")),"only a fixed quantity"),
          "a fixed quantity without a target, and a target on an energy quantity, are refused");
    check(refused(quantityWith("bad7","energy",{},method("vertex_scalar_integral","x4")),"only 3 coordinates"),
          "a coordinate beyond R^3 in an integrand is refused with the dimension named");
    check(refused(quantityWith("x2","energy",{},method("facet_area")),"engine token") &&
          refused(quantityWith("vol","energy",{},method("facet_area")),"duplicated"),
          "a reserved name and a duplicate quantity name are refused");
    {
        auto q=quantityWith("bad8","fixed","1",method("facet_area")); q.tolerance="-1";
        check(refused(q,"2128"),"a nonpositive tolerance is refused (engine error 2128)");
    }
    check(refused(quantityWith("bad9","energy",{},method("simplex_k_vector_integral",{},{"x"})),"k_vector_order"),
          "a k-vector method without k_vector_order is refused");
    check(refused(quantityWith("bad10","energy",{},method("facet_2form_integral",{},{},{"x","y"})),"q1..q3"),
          "a 2-form with two components in R^3 is refused");
    {
        const auto &dm=document.model();
        AuthorId dCvol,dToplen;
        for(const auto &m: dm.methodInstances) if(m.name=="cvol") dCvol=m.authorId;
        for(const auto &q: dm.quantities) if(q.name=="toplen") dToplen=q.authorId;
        check(!document.removeDeclaration(dCvol,&why) && why.contains("quantity vol") &&
              !document.removeDeclaration(dToplen,&why) && why.contains("edge"),
              "an instance still referenced and a quantity still named by elements cannot be removed");
        check(!document.removeDeclaration(dm.parameters[0].authorId,&why) && why.contains("GRAV"),
              "a parameter used as a quantity modulus cannot be removed");
    }
    check(document.historySize()==historyBefore && document.source()==sourceBefore,
          "every refusal leaves the source and history unchanged");

    // ---- 4. source and IR mappings -----------------------------------------------------
    const auto emission=model.emitCanonical();
    check(spanText(emission,volId,"target")=="TARGETVOL" && spanText(emission,volId,"tolerance")=="1e-9" &&
          spanText(emission,cvolId,"vector_formula:2")=="z" &&
          spanText(emission,potId,"method:0:vector_formula:2")=="z^2/2" &&
          spanText(emission,fluxId,"method:0:form_formula:2")=="z" &&
          spanText(emission,toplenId,"method:0:scalar_formula")=="1",
          "generated field spans map targets, settings and every integrand component to their owners");
    int componentLines=0;
    for(const auto &span: emission.spans) componentLines+=span.authorId==potId && span.role.startsWith("method:0:vector:");
    check(componentLines==3,"each vector component is its own generated qK: line span");
    {
        static const QRegularExpression vertexLine("\\n5 +0 +0 +1 +zsum\\b"),edgeLine("\\n5 +5 +6 +toplen\\b");
        const auto emitted=QString::fromUtf8(emission.source);
        check(vertexLine.match(emitted).hasMatch() && edgeLine.match(emitted).hasMatch(),
              "canonical elements name quantities bare, the spelling every element section accepts");
    }
    const auto generated=SourceDocument::importRoot(emission.source,"v08-canonical.fe");
    check(generated.currentTextValid() && modelSignature(generated.document())==modelSignature(model),
          "importing the canonical source reproduces the same quantities, methods, namings and topology");
    const auto &hand=model;
    check(linkText(imported,hand.quantities.value(0).authorId,"target")=="TARGETVOL" &&
          linkText(imported,hand.methodInstances.value(0).authorId,"vector_formula:2")=="z" &&
          linkText(imported,hand.quantities.value(1).authorId,"method:0:vector_formula:2")=="z^2/2" &&
          linkText(imported,hand.quantities.value(2).authorId,"method:0:form_formula:0")=="x",
          "the Editor's multi-line integrands map each component to its exact source bytes");
    QFile qmoundFile(root.filePath("fe/qmound.fe")),knottyFile(root.filePath("fe/knotty.fe"));
    qmoundFile.open(QIODevice::ReadOnly); knottyFile.open(QIODevice::ReadOnly);
    const auto qmoundBytes=qmoundFile.readAll();
    const auto qmound=SourceDocument::importRoot(qmoundBytes.left(qmoundBytes.indexOf("\nvertices")),qmoundFile.fileName());
    const auto &qm=qmound.document();
    check(qm.quantities.size()==1 && qm.quantities[0].role=="fixed" && qm.quantities[0].target=="1" &&
          qm.quantities[0].methods.value(0).instance.method=="facet_vector_integral" &&
          qm.quantities[0].methods.value(0).instance.global &&
          qm.quantities[0].methods.value(0).instance.vectorIntegrand==QVector<QString>({"0","0","z"}),
          "fe/qmound.fe's volume quantity imports: fixed = 1, global facet_vector_integral, q1..q3 = 0, 0, z");
    // knotty.fe's `boundary 1 parameter 1` spelling and extra attributes are
    // V08c/V12 scope; its quantity declarations are imported on their own.
    const auto knottyBytes=knottyFile.readAll();
    const auto knotty=SourceDocument::importRoot(knottyBytes.left(knottyBytes.indexOf("\nvertices")),knottyFile.fileName());
    const auto &kn=knotty.document();
    int knotGlobal=0;
    for(const auto &q: kn.quantities) knotGlobal+=q.methods.size()==1 && q.methods[0].instance.global;
    const auto *knotLength=kn.quantities.isEmpty()?nullptr:&kn.quantities.last();
    check(kn.quantities.size()==9 && knotGlobal==9 && knotLength && knotLength->name=="knot_length" &&
          knotLength->role=="fixed" && knotLength->target=="24" &&
          knotLength->methods[0].instance.method=="edge_tension" && kn.quantities[0].role=="energy",
          "fe/knotty.fe's nine global knot and length quantities import with roles, moduli and targets");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(model.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==emission.source,
          "author JSON keeps instances, quantities, integrands and namings exactly");

    // ---- 5. preview, apply and the engine's published quantities ------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,
          "typing every declaration and naming left the active simulation untouched");
    {
        QFile authorJson(QDir(directory).filePath("v08-author.json"));
        if(authorJson.open(QIODevice::WriteOnly)) authorJson.write(model.serialize());
    }
    if(ws && doc>=0) {
        ws->validateNow(doc);
        wait([&] { return !ws->previewRunning(doc); },60000);
    }
    check(ws && doc>=0 && ws->previewOutcome(doc).ran && ws->previewOutcome(doc).accepted &&
          active.stateGeneration==activeGeneration,
          "Validate accepts the Editor's model in the preview engine; active simulation unchanged");
    check(IdePort::apply(shell,editorPath,60000,&why) && active.stateGeneration>activeGeneration &&
          active.ready && active.haveState,"Apply loads the Editor's model into the active simulation "+why);
    const auto generatedQuantities=active.stateValues.value("quantities").toArray();
    const auto generatedCounts=active.stateValues.value("counts").toObject();

    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,handFile.fileName(),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the handwritten datafile");
    const auto handQuantities=probe.stateValues.value("quantities").toArray();
    const auto handCounts=probe.stateValues.value("counts").toObject();
    QStringList publishedNames;
    for(const auto &q: handQuantities) publishedNames<<q.toObject().value("name").toString()+":"+
                                                       q.toObject().value("kind").toString();
    log<<"published_quantities "<<QJsonDocument(generatedQuantities).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_counts "<<QJsonDocument(generatedCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_names "<<publishedNames.join(" ")<<'\n';
    check(generatedQuantities==handQuantities && !handQuantities.isEmpty(),
          "both engines publish identical quantities: names, kinds, values, targets, moduli and method instances");
    check(publishedNames.contains("vol:fixed") && publishedNames.contains("pot:energy") &&
          publishedNames.contains("flux:info") && publishedNames.contains("toplen:info") &&
          publishedNames.contains("zsum:info"),"the engine reads each declared role");
    check(generatedCounts==handCounts,"both engines load identical element counts");

    QFile script(root.filePath("planning/gui/fixtures/authoring/v08-quantities.cmd"));
    check(script.open(QIODevice::ReadOnly|QIODevice::Text),"the shared quantity command script is readable");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(script.readAll()).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    auto run=[&](Engine &engine,bool viaShell) {
        int sent=0;
        for(const auto &command: commands) {
            const bool ok=viaShell?shell.dispatch(command,"V08 quantities"):engine.submit(command);
            if(!ok) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    const auto activeOut=active.stdoutBytes.size();
    const int generatedSent=run(active,true);
    const int handSent=run(probe,false);
    check(generatedSent==commands.size() && handSent==commands.size(),
          QString("all %1 script commands run in both engines").arg(commands.size()));
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V08 (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    const int expectedValues=44;
    wait([&] { return values(active.stdoutBytes.mid(activeOut)).size()>=expectedValues &&
                      values(probe.stdoutBytes).size()>=expectedValues; },15000);
    const auto generatedValues=values(active.stdoutBytes.mid(activeOut)),handValues=values(probe.stdoutBytes);
    QFile table(QDir(directory).filePath("quantities.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"stage quantity\tgenerated\thandwritten\tequal\n";
    int identical=0; double worstVolume=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto g=generatedValues.value(it.key());
        rows<<it.key()<<'\t'<<g<<'\t'<<it.value()<<'\t'<<(g==it.value()?"yes":"NO")<<'\n';
        identical+=g==it.value();
        if(it.key().endsWith(" vol")) worstVolume=qMax(worstVolume,std::fabs(g.toDouble()-1.0));
    }
    table.close();
    log<<"quantity_values "<<handValues.size()<<" identical "<<identical<<'\n'
       <<"worst_volume_deviation "<<QString::number(worstVolume,'g',17)<<'\n'
       <<"energy_load "<<generatedValues.value("load energy")<<" energy_final "<<generatedValues.value("r2g10 energy")<<'\n';
    check(handValues.size()==expectedValues && identical==expectedValues,
          QString("all %1 energies, counts and quantity values print identically (%.17g) for the Editor's and the "
                  "handwritten source").arg(expectedValues));
    check(worstVolume<1e-8,"the fixed quantity holds the volume at 1 within 1e-8 at every stage");
    check(generatedValues.value("load energy").toDouble()>6.2499 && generatedValues.value("load energy").toDouble()<6.2501 &&
          std::fabs(generatedValues.value("load pot").toDouble()-0.25)<1e-12 &&
          generatedValues.value("r2g10 energy").toDouble()<generatedValues.value("load energy").toDouble(),
          "the film starts at area 6 plus potential GRAV*1/2 = 0.25 and evolves downward");
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 6. evidence ----------------------------------------------------------------------
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        QHash<AuthorId,QString> owner;
        for(const auto &q: model.quantities) owner.insert(q.authorId,"quantity "+q.name);
        for(const auto &m: model.methodInstances) owner.insert(m.authorId,"method_instance "+m.name);
        for(const auto &span: emission.fields)
            if(owner.contains(span.authorId))
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "
                   <<owner.value(span.authorId)<<" "<<span.role<<" = "
                   <<QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# Editor text import signature\n"<<modelSignature(model).join('\n')<<'\n';
    }
    if(ed) ed->setModified(false);
    check(ws && ws->grab().save(QDir(directory).filePath("v08-quantities.png")),"Editor screenshot saved as evidence");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
