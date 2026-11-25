// 21ah1: engine-owned captions and measured backend colormap behavior.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

int verifyDisplayText(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<30000) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) { return wait([&] {
        return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
        (QTest::qWait(150),e.ready && !e.busy()); };
    auto typed=[&](Engine &e,const QString &command) { return e.submit(command) && settle(e); };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(QDir(directory).filePath(name)); if(f.open(QIODevice::WriteOnly)) f.write(bytes);
    };
    auto display=[&](Engine &e) { return e.stateValues.value("display").toObject(); };
    auto texts=[&](Engine &e) { return display(e).value("texts").toArray(); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "real Qt window exposed off desktop");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid(),"real GPU context active");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    Engine second(nullptr);
    second.launch(executable,QDir(active.workingDirectory()).filePath("fe/cube.fe"),active.workingDirectory());
    check(settle(second) && typed(second,"autodisplay on"),"independent typed engine ready");
    shell.displayDock->show(); shell.displayDock->raise(); QTest::qWait(100);
    for(const auto &id : QStringList{"display.text_add","display.text_delete","display.colorfile"}) {
        const auto *spec=Actions::find(id);
        auto button=shell.displayDock->findChild<QPushButton *>("displayControl_"+id);
        auto manual=shell.displayDock->findChild<QLabel *>("displayManual_"+id);
        QUrl url(manual?manual->property("manualUrl").toString():QString()); QFile page(url.toLocalFile());
        check(spec && spec->coverageRow=="display.text" && button && url.isLocalFile() &&
              page.open(QIODevice::ReadOnly) && page.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),
              id+": named dock control and reachable manual anchor");
    }
    auto runForm=[&](const QString &id,const QMap<QString,QString> &values) {
        auto button=shell.displayDock->findChild<QPushButton *>("displayControl_"+id);
        if(auto scroll=shell.displayDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(50);
        ActionForm *form=nullptr;
        for(auto child : shell.children())
            if(child->objectName()=="actionForm_"+id)
                if(auto candidate=dynamic_cast<ActionForm *>(child)) form=candidate;
        check(form && form->isVisible(),id+": dock opens production form");
        if(!form) return QString();
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        const auto command=form->command();
        check(!command.isEmpty(),id+": exact command preview");
        if(id=="display.text_add") check(form->findChild<QPlainTextEdit *>()!=nullptr,
                                        "caption form accepts real line breaks");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        return command;
    };
    auto equal=[&](const QString &name) {
        const auto a=Snapshot::decode(active.geometryBytes,active.geometryManifest);
        const auto b=Snapshot::decode(second.geometryBytes,second.geometryManifest);
        check(a.valid && b.valid && a.edges.size()==b.edges.size() && a.facets.size()==b.facets.size() &&
              active.geometryBytes==second.geometryBytes,name+": identical primitive counts and SHA-256");
        log<<name<<" hash "<<QCryptographicHash::hash(active.geometryBytes,QCryptographicHash::Sha256).toHex()<<'\n';
        check(texts(active)==texts(second),name+": engine text IDs, strings, coordinates and sizes agree");
        check(shell.viewport->display().texts.size()==texts(active).size(),name+": viewport consumes engine entries");
    };
    check(texts(active).isEmpty() && texts(second).isEmpty(),"new model has no positioned annotations");
    const auto initialBytes=active.geometryBytes;
    const auto initialCounts=active.stateValues.value("counts"),initialEnergy=active.stateValues.value("total_energy");
    const auto before=shell.viewport->grabFramebuffer(); before.save(QDir(directory).filePath("before.png"));
    const QString caption="Engine caption \"one\" \\ two\nSecond line";
    auto command=runForm("display.text_add",{{"name","caption_id"},{"x","0.08"},{"y","0.08"},{"size","0.04"},{"text",caption}});
    check(command=="caption_id := display_text(0.08,0.08,0.04,\"Engine caption \\\"one\\\" \\\\ two\\nSecond line\")",
          "form previews exact escaped string without changing caption bytes");
    auto mark=active.geometrySnapshot,otherMark=second.geometrySnapshot;
    check(settle(active) && typed(second,command),"form and independent typed add complete");
    equal("add caption");
    const auto entry=texts(active).isEmpty()?QJsonObject():texts(active).first().toObject();
    check(entry.value("id").toString()=="1" && entry.value("text").toString()==caption &&
          entry.value("x").toString().toDouble()==0.08 && entry.value("y").toString().toDouble()==0.08 &&
          entry.value("size").toString().toDouble()==0.04 &&
          !shell.viewport->display().texts.isEmpty() && shell.viewport->display().texts.first().size==0.04,
          "published annotation retains its ID, text, lower-left coordinates and height through the viewport");
    check(shell.findChild<QLabel *>("displayTexts")->text().contains("ID 1"),"dock lists authoritative IDs for deletion");
    const auto after=shell.viewport->grabFramebuffer(); after.save(QDir(directory).filePath("caption.png"));
    const QRect region(int(after.width()*0.06),int(after.height()*0.87),int(after.width()*0.60),int(after.height()*0.10));
    check(after.size()==before.size() && after.copy(region)!=before.copy(region),
          "actual caption pixels change at the engine's window coordinates");
    check(active.geometryBytes==initialBytes,"caption leaves geometry bytes unchanged");
    // Position is in window units: changing the camera does not move a caption.
    check(typed(active,"show_trans \"r\"") && typed(second,"show_trans \"r\""),"camera rotates in both engines");
    equal("camera rotation");
    const auto rotated=shell.viewport->grabFramebuffer(); rotated.save(QDir(directory).filePath("rotated.png"));
    check(rotated.copy(region)==after.copy(region),"caption pixel position survives camera rotation");
    command=runForm("display.text_delete",{{"id","1"}});
    check(command=="delete_text(1)" && settle(active) && typed(second,command),"delete form and typed command complete");
    equal("delete caption");
    const auto removed=shell.viewport->grabFramebuffer(); removed.save(QDir(directory).filePath("deleted.png"));
    check(texts(active).isEmpty() && removed.copy(region)==before.copy(region),"delete removes engine entry and actual viewport pixels");
    check(typed(active,"delete_text(100)") && typed(second,"delete_text(100)") && texts(active).isEmpty(),
          "unused valid ID is the engine's no-op");
    for(const auto &invalid : QStringList{"0","101","-1"}) {
        mark=active.geometrySnapshot; otherMark=second.geometrySnapshot;
        const auto state=texts(active);
        check(typed(active,"delete_text("+invalid+")") && typed(second,"delete_text("+invalid+")"),
              "invalid ID "+invalid+": recoverable error returns to main");
        check(active.geometrySnapshot==mark && second.geometrySnapshot==otherMark && texts(active)==state,
              "invalid ID "+invalid+": no partial capture or text mutation");
    }
    QString error;
    check(Actions::preview(*Actions::find("display.text_delete"),{{"id","0"}},&error).isEmpty() &&
          Actions::preview(*Actions::find("display.text_delete"),{{"id","101"}},&error).isEmpty(),
          "delete form refuses out-of-range IDs before dispatch");
    command=runForm("display.text_add",{{"name","caption_id"},{"x","0.08"},{"y","0.25"},{"text","Recovered"}});
    check(settle(active) && typed(second,command) && texts(active).first().toObject().value("id").toString()=="1",
          "add after recoverable errors reuses the freed engine ID");
    equal("recovered caption");
    // Recovery midway through a block retains the engine's completed text;
    // there is no stale partial geometry publication.
    check(typed(active,"{ next_id := display_text(0.1,0.1,0.04,\"Before error\"); delete_text(0); }") &&
          typed(second,"{ next_id := display_text(0.1,0.1,0.04,\"Before error\"); delete_text(0); }") && texts(active).size()==2,
          "recovery publishes the engine's completed annotation mutation");
    equal("partial command recovery");
    // Measure two real colormap resources. Normal non-RGB snapshots carry
    // body color indices, so a file's RGB palette is not recoverable from them.
    QDir().mkpath("build-21-gui/t21ah1");
    const auto mapA=QFileInfo("build-21-gui/t21ah1/a.map").absoluteFilePath();
    const auto mapB=QFileInfo("build-21-gui/t21ah1/b.map").absoluteFilePath();
    QFile a(mapA),b(mapB); a.open(QIODevice::WriteOnly); a.write("1 0 0 1\n"); a.close();
    b.open(QIODevice::WriteOnly); b.write("0 1 0 1\n"); b.close();
    save("red.map","1 0 0 1\n"); save("green.map","0 1 0 1\n");
    check(typed(active,"rgb_colors off") && typed(second,"rgb_colors off"),"normal indexed-color snapshot selected");
    QByteArray mapBytes;
    for(const auto &path : QStringList{mapA,mapB}) {
        check(typed(active,"colorfile := "+Actions::quoteString(path)) &&
              typed(second,"colorfile := "+Actions::quoteString(path)) &&
              display(active).value("colorfile").toString()==path,"colorfile retains the exact resource filename");
        check(typed(active,"colormap on") && typed(second,"colormap on"),"real graphgen reads colormap resource");
        equal("backend colormap");
        if(mapBytes.isEmpty()) mapBytes=active.geometryBytes;
        else check(mapBytes==active.geometryBytes,"different RGB file palettes produce identical indexed snapshot bytes");
        check(typed(active,"colormap off") && typed(second,"colormap off"),"backend colormap disabled after measurement");
    }
    mark=active.geometrySnapshot;
    const auto missing=QFileInfo("build-21-gui/t21ah1/missing.map").absoluteFilePath();
    check(typed(active,"colorfile := "+Actions::quoteString(missing)) && display(active).value("colorfile").toString()==missing &&
          active.geometrySnapshot==mark,"colorfile assignment alone neither reads a missing file nor redraws");
    auto color=shell.findChild<QPushButton *>("displayControl_display.colorfile");
    check(!active.stateValues.value("capabilities").toObject().value("display_colormap").toBool() &&
          color && !color->isEnabled() && color->toolTip().contains("palette") &&
          shell.findChild<QLabel *>("displayTexts")->text().contains("snapshot carries color indices"),
          "published measured capability reason disables the named colorfile control");
    bool sameTopology=true;
    for(const auto *key : {"vertices","edges","facets","facetedges","bodies"})
        sameTopology &= active.stateValues.value("counts").toObject().value(key)==initialCounts.toObject().value(key);
    log<<"energy before "<<initialEnergy.toString()<<" after "<<active.stateValues.value("total_energy").toString()<<'\n';
    check(sameTopology && active.stateValues.value("total_energy")==initialEnergy,
          "annotations and colorfile leave topology and energy unchanged");
    // Oversized aggregate publication omits complete entries, keeping the
    // frozen 64 KiB control-frame bound and the engine session usable.
    const QString huge="large_id := display_text(0.1,0.1,0.04,\""+QString(8000,'x')+"\")";
    check(typed(active,huge) && display(active).value("texts_truncated").toBool() &&
          display(active).value("text_count").toString()=="3" && texts(active).size()==2 &&
          shell.findChild<QLabel *>("displayTexts")->text().contains("omitted"),
          "whole-entry budget omission is explicit and keeps the real engine connected");
    auto staleDelete=shell.openActionForm("display.text_delete");
    staleDelete->setValue("id","1");
    check(staleDelete->findChild<QPushButton *>("runButton")->isEnabled(),"delete form binds its engine session and model generation");
    auto generation=active.stateGeneration;
    check(typed(active,"load \"fe/cube.fe\"") && typed(second,"load \"fe/cube.fe\"") &&
          active.stateGeneration>generation && texts(active).isEmpty() && texts(second).isEmpty() &&
          shell.viewport->display().texts.isEmpty(),"reload clears engine-owned annotations and viewport entries");
    command=runForm("display.text_add",{{"name","fresh_id"},{"x","0.08"},{"y","0.25"},{"text","Fresh model"}});
    check(settle(active) && typed(second,command) && texts(active).first().toObject().value("id").toString()=="1",
          "fresh model's text IDs restart without retaining an old annotation");
    equal("fresh model caption");
    const auto freshTexts=texts(active);
    check(!staleDelete->findChild<QPushButton *>("runButton")->isEnabled() &&
          staleDelete->findChild<QLabel *>("actionAvailability")->text().contains("previous model"),
          "open delete form refuses the reused ID in a new model generation");
    QTest::mouseClick(staleDelete->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(texts(active)==freshTexts && !active.busy(),"stale delete gesture cannot remove the fresh model caption");
    staleDelete->reject();
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    shell.grab().save(QDir(directory).filePath("window.png"));
    check(shell.dispatch("quit","Gate") && wait([&] { return active.stateName=="NO_MODEL"; }) &&
          shell.viewport->display().texts.isEmpty(),"model close clears published viewport annotations");
    check(!shell.findChild<QPushButton *>("displayControl_display.text_add")->isEnabled() &&
          !shell.findChild<QPushButton *>("displayControl_display.text_delete")->isEnabled(),
          "annotation controls disable at NO_MODEL");
    second.stop(); wait([&] { return second.finished; });
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<" ("<<count<<" checks)\n";
    return passed?0:1;
}
