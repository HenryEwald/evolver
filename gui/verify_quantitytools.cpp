// 21ao: the Q report, quantity and method instance declaration listings,
// on_quantity and on_method_instance queries, convert_to_quantities and showq
// against an independent engine, a -q engine, the everything_quantities
// datafile keyword and a fresh CLI replay.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyQuantityTools(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(out.filePath(name)); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<30000) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
               (QTest::qWait(150),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    const QString cube=root.filePath("fe/cube.fe");
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,cube,root.absolutePath());
    check(settle(second),"independent engine ready at identical p1 thread count");
    // The -q startup conversion (21ad) of the same datafile.
    Engine third(nullptr); third.options=QStringList{"-p1","-q"};
    third.launch(executable,cube,root.absolutePath());
    check(settle(third),"-q engine ready");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QString report="{ printf \"energy %.17g\\n\", total_energy; list vertices; list edges; list facets; list bodies }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": complete lists and energy reported");
        check(!read(a).isEmpty() && read(a)==read(b),name+": exact energy and complete list parity");
        for(const auto &key : {"counts","total_energy","quantities","everything_quantities"})
            check(active.stateValues.value(key)==second.stateValues.value(key),name+": published "+key+" equal");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    // The same command redirected in both engines and later in the CLI.
    auto redirected=[&](const QString &command,const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        script<<command+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
        if(!typed(active,command+" >>> "+Actions::quoteString(a)) ||
           !typed(second,command+" >>> "+Actions::quoteString(b))) return QByteArray("<not printed>");
        return read(a)==read(b)?read(a):QByteArray("<differs>");
    };
    auto current=[&](ActionForm *form) { return form->findChild<QLabel *>("currentValue")->text(); };
    auto problem=[&](ActionForm *form) { return form->findChild<QLabel *>("commandProblem")->text(); };
    auto open=[&](const QString &id,const QMap<QString,QString> &values) {
        auto form=shell.openActionForm(id);
        for(auto it=values.cbegin();it!=values.cend();++it) form->setValue(it.key(),it.value());
        form->refresh();
        return form;
    };
    // Run the form; the second engine gets the same text typed. Both print
    // the same report on stdout and return to the prompt without an error.
    auto run=[&](ActionForm *form,const QString &expected,const QString &name) {
        check(form->command()==expected,name+": exact preview "+expected+" (got "+form->command()+")");
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown to the user");
        const auto a=active.stderrBytes.size(),b=second.stderrBytes.size();
        const auto oa=active.stdoutBytes.size(),ob=second.stdoutBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<expected;
        check(settle(active) && typed(second,expected),name+": guided and typed command finish");
        check(!active.stderrBytes.mid(a).contains("ERROR") && !second.stderrBytes.mid(b).contains("ERROR"),name+": no engine error");
        const auto printedA=active.stdoutBytes.mid(oa),printedB=second.stdoutBytes.mid(ob);
        const auto file=QString(name).replace(QRegularExpression("[^A-Za-z0-9_]+"),"-");
        save(file+"-stdout-gui.txt",printedA); save(file+"-stdout-typed.txt",printedB);
        check(printedA==printedB,name+": control and typed command print the same report");
        return printedA;
    };

    const QStringList ids={"analysis.quantity_report","analysis.list_quantity","analysis.list_method_instance",
                           "analysis.on_quantity","analysis.on_method_instance",
                           "model.convert_to_quantities","display.showq"};
    for(const auto &id : ids) {
        const auto spec=Actions::find(id);
        check(spec && shell.findChild<QAction *>("action_"+id),id+": registry action in the "+(spec?spec->menu:QString())+" menu");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(!manual.fragment().isEmpty() &&
              read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),
              id+": local manual anchor exists ("+QFileInfo(manual.toLocalFile()).fileName()+"#"+manual.fragment()+")");
        check(spec->coverageRow=="analysis.quantities" || spec->coverageRow=="model.quantity_conversion",
              id+": closes a quantity tools coverage row");
    }
    check(read(root.filePath("doc/commands.htm")).contains("LIST METHOD_INSTANCE <em>instancename</em>"),
          "manual lists LIST QUANTITY and LIST METHOD_INSTANCE");
    for(const auto &p : Actions::find("analysis.on_quantity")->parameters)
        if(p.id=="element") check(p.choices==QStringList{"vertices","edges","facets"},
            "on_quantity offers no facetedges (a facetedge on_quantity ends the CLI)");

    // 1. Old-style cube: Q, the conversion and its published mode.
    check(both("load "+Actions::quoteString(cube)) && both("autodisplay on"),"cube in both engines");
    compare("cube-before");
    check(!active.stateValues.value("everything_quantities").toBool() &&
          third.stateValues.value("everything_quantities").toBool(),
          "published everything_quantities: 0 in the loaded cube, 1 in the -q engine");
    auto form=open("analysis.quantity_report",{});
    run(form,"'Q'","Q old-style cube");
    form=open("model.convert_to_quantities",{});
    check(current(form)=="Current: everything_quantities 0 (old-style energies)","convert: current mode shown ("+current(form)+")");
    const auto converted=run(form,"convert_to_quantities","convert_to_quantities");
    check(converted.contains("Converting to all named quantities...Done."),"engine reports the conversion");
    check(wait([&] { return active.stateValues.value("everything_quantities").toBool(); }),"published everything_quantities 1 after the control");
    form=open("model.convert_to_quantities",{});
    const auto status=Actions::availability(*Actions::find("model.convert_to_quantities"),active.stateValues,true);
    check(current(form)=="Current: everything_quantities 1 (already named quantities)" &&
          status.state==Actions::Availability::Disabled && status.explanation.contains("Already converted") &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"convert unavailable once converted ("+status.explanation+")");
    form->close();
    check(redirected("print everything_quantities","mode").trimmed()=="1","everything_quantities variable reads 1 in both engines");
    auto analysisSummary=shell.findChild<QLabel *>("analysisQuantitySummary");
    check(analysisSummary && analysisSummary->text().endsWith("everything_quantities 1"),
          "Advanced Analysis shows the quantity mode ("+(analysisSummary?analysisSummary->text():QString())+")");
    compare("cube-converted");

    // The control's conversion against -q and the everything_quantities keyword.
    check(both("show_all_quantities on"),"internal quantities shown in both engines (Q is the listing; list quantities is ERROR 1899)");
    form=open("analysis.quantity_report",{});
    const auto all=run(form,"'Q'","Q converted cube");
    check(all.contains("default_area") && all.contains("body_1_vol_meth"),"converted Q lists default_area and body_1_vol_meth");
    const auto controlQ=redirected("Q","q-converted");
    check(typed(third,"show_all_quantities on"),"-q engine shows internal quantities");
    const QString qa=out.filePath("q-startup.txt");
    check(typed(third,"Q >>> "+Actions::quoteString(qa)) && !controlQ.isEmpty() && read(qa)==controlQ,
          "Q after the control equals the -q startup conversion byte for byte");
    QByteArray keyword="everything_quantities\n"+read(cube);
    const QString keywordModel=out.filePath("cube-everything.fe");
    check(save("cube-everything.fe",keyword),"cube with the everything_quantities datafile keyword written");
    check(typed(third,"load "+Actions::quoteString(keywordModel)) && typed(third,"show_all_quantities on") &&
          third.stateValues.value("everything_quantities").toBool(),"keyword model loads with published everything_quantities 1");
    const QString qk=out.filePath("q-keyword.txt");
    check(typed(third,"Q >>> "+Actions::quoteString(qk)) && read(qk)==controlQ,
          "Q after the control equals the everything_quantities keyword conversion");
    const QString ek=out.filePath("keyword-report.txt");
    check(typed(third,report+" >>> "+Actions::quoteString(ek)) &&
          read(ek)==read(out.filePath("cube-converted-gui.txt")),"keyword model energy and lists equal the converted cube");

    // 2. Declaration listings and element queries on the converted cube.
    form=open("analysis.list_quantity",{{"name","body_1_vol"}});
    check(current(form)=="Current: body_1_vol fixed quantity, value 1, 1 method instance","list quantity: published quantity shown ("+current(form)+")");
    run(form,"list quantity body_1_vol","list quantity body_1_vol");
    form=open("analysis.list_quantity",{{"name","nosuch"}});
    check(form->command().isEmpty() && problem(form).contains("no quantity nosuch"),"unknown quantity refused ("+problem(form)+")");
    auto revision=active.stateRevision;
    check(!shell.runAction("analysis.list_quantity",{{"name","nosuch"}},"Unknown quantity") && active.stateRevision==revision,
          "dispatcher refuses the unknown quantity");
    form->close();
    form=open("analysis.on_quantity",{{"element","facets"},{"name","body_1_vol"}});
    check(current(form).startsWith("Current: body_1_vol fixed quantity"),"on_quantity: published quantity shown");
    auto listed=run(form,"list facets where on_quantity body_1_vol","on_quantity facets");
    check(listed.count("/*area")==24,"all 24 cube facets contribute to body_1_vol");
    form=open("analysis.on_quantity",{{"element","edges"},{"name","body_1_vol"},{"test","does not contribute"}});
    listed=run(form,"list edges where not on_quantity body_1_vol","not on_quantity edges");
    check(listed.count("/*length")==36,"no edge contributes to body_1_vol (36 listed)");
    form=open("analysis.on_quantity",{{"element","vertices"},{"name","nosuch"}});
    check(form->command().isEmpty() && !shell.runAction("analysis.on_quantity",form->values(),"Unknown"),"on_quantity refuses an unknown quantity");
    form->close();
    form=open("analysis.on_method_instance",{{"element","facets"},{"name","body_1_vol_meth"}});
    check(current(form)=="Current: body_1_vol_meth method facet_volume on facet of quantity body_1_vol, value 1",
          "on_method_instance: published instance shown ("+current(form)+")");
    listed=run(form,"list facets where on_method_instance body_1_vol_meth","on_method_instance facets");
    check(listed.count("/*area")==24,"all 24 facets are on body_1_vol_meth");
    check(redirected("list facets where on_quantity body_1_vol","onq-facets").count("/*area")==24 &&
          redirected("list facets where on_method_instance body_1_vol_meth","onm-facets").count("/*area")==24,
          "redirected queries agree in both engines");

    // 3. ignore_constraints and ignore_fixed: declaration options, shown and listed at run time.
    check(both("define quantity qi info_only method edge_length ignore_fixed ignore_constraints global") && both("recalc"),
          "runtime quantity with ignore_fixed and ignore_constraints in both engines");
    QString instance;
    for(const auto &q : active.stateValues.value("quantities").toArray())
        if(q.toObject().value("name").toString()=="qi")
            instance=q.toObject().value("methods").toArray().first().toObject().value("name").toString();
    check(instance=="qi1_edge_length","inline instance published as qi1_edge_length");
    form=open("analysis.list_method_instance",{{"name",instance}});
    check(current(form).startsWith("Current: qi1_edge_length method edge_length on edge of quantity qi, value ") &&
          current(form).endsWith(", global, ignore_constraints, ignore_fixed"),
          "list method_instance: published options shown ("+current(form)+")");
    const auto declared=run(form,"list method_instance qi1_edge_length","list method_instance qi1_edge_length");
    check(declared.contains("ignore_constraints") && declared.contains("ignore_fixed"),"engine listing prints both options");
    form=open("analysis.list_quantity",{{"name","qi"}});
    const auto quantityDeclared=run(form,"list quantity qi","list quantity qi");
    check(quantityDeclared.contains("global") && quantityDeclared.contains("ignore_fixed"),"quantity listing prints the options");
    auto methods=shell.findChild<QListWidget *>("analysisMethodList");
    bool shownInDock=false;
    for(int i=0;methods && i<methods->count();++i)
        shownInDock|=methods->item(i)->text().startsWith("qi1_edge_length") &&
                     methods->item(i)->text().endsWith("global  ignore_constraints  ignore_fixed");
    check(shownInDock,"Advanced Analysis method list shows the options");
    form=open("analysis.list_method_instance",{{"name","unattached_name"}});
    check(current(form).contains("not a published method instance") && form->command()=="list method_instance unattached_name",
          "an unpublished instance name is explained, not refused (define method_instance can add one)");
    form->close();
    const auto typedOption=active.stderrBytes.size();
    check(both("ignore_fixed") && active.stderrBytes.mid(typedOption).contains("ERROR 3988"),
          "ignore_fixed alone is not a command (ERROR 3988): a declaration option only");
    check(redirected("list method_instance qi1_edge_length","mi-listing").contains("ignore_fixed"),"redirected listing agrees");

    // 4. showq publishes a display and stays at the main prompt.
    const auto geometry=active.geometrySnapshots;
    form=open("display.showq",{});
    run(form,"showq","showq");
    check(wait([&] { return active.geometrySnapshots>geometry; }) && active.stateName=="READY_MAIN",
          "showq publishes a geometry snapshot and returns to READY_MAIN");
    check(both("g 5"),"evolve both");
    compare("cube-evolved");
    check(both("check"),"consistency check");
    const auto checkPath=out.filePath("cube-consistency.txt");
    check(typed(active,"print check_count >>> "+Actions::quoteString(checkPath)) && read(checkPath).trimmed()=="0","zero consistency count");
    form=open("analysis.quantity_report",{});
    run(form,"'Q'","Q evolved");
    redirected("Q","q-evolved");
    shell.grab().save(out.filePath("window.png"));

    // Fresh CLI replay of every command both engines received.
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-stdout.txt",cli.readAllStandardOutput());
    const auto cliErrors=cli.readAllStandardError(); save("cli-stderr.txt",cliErrors);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    check(cliErrors.count("ERROR")==1 && cliErrors.contains("ERROR 3988"),"fresh CLI refuses only the bare ignore_fixed");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() &&
        read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");

    // Program blocks and NO_MODEL.
    auto block=open("analysis.on_quantity",{{"element","edges"},{"name","later_quantity"}});
    block->setBlockMode([](const QMap<QString,QString> &) {});
    check(block->command()=="list edges where on_quantity later_quantity","a program block may name a quantity defined later");
    block->close();
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids)
        check(!shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),id+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    save("q-stdout.txt",third.stdoutBytes); save("q-stderr.txt",third.stderrBytes);
    second.stop(); third.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
