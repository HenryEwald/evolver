#include "shell.h"
#include "engine.h"
#include "actions.h"
#include "viewport.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

int verifyDisplayBackend(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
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
    auto display=[&](Engine &e) { return e.stateValues.value("display").toObject(); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context active");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    Engine second(nullptr);
    second.launch(executable,QDir(active.workingDirectory()).filePath("fe/cube.fe"),active.workingDirectory());
    check(settle(second) && typed(second,"autodisplay on"),"independent typed engine ready");
    auto equal=[&](const QString &name) {
        const auto a=Snapshot::decode(active.geometryBytes,active.geometryManifest);
        const auto b=Snapshot::decode(second.geometryBytes,second.geometryManifest);
        check(a.valid && b.valid && a.edges.size()==b.edges.size() && a.facets.size()==b.facets.size() &&
              active.geometryBytes==second.geometryBytes,name+": primitive counts and SHA-256 agree");
        check(display(active)==display(second),name+": published engine state agrees");
        log<<name<<" hash "<<QCryptographicHash::hash(active.geometryBytes,QCryptographicHash::Sha256).toHex()<<'\n';
    };
    for(const auto &word : QStringList{"close_show","show_off"}) {
        const auto *spec=Actions::find("display."+word);
        auto button=shell.findChild<QPushButton *>("displayControl_display."+word);
        auto status=Actions::availability(*spec,active.stateValues,true);
        check(button && !button->isEnabled() && !status.usable() && status.explanation.contains("null"),word+": named unavailable control has measured engine reason");
        const auto before=active.geometryBytes;
        check(typed(active,word) && typed(second,word),word+": typed no-op returns to main");
        equal(word);
        check(active.geometryBytes==before && shell.viewport->hasSnapshot(),word+": integrated viewport remains open");
    }
    for(const auto &name : QStringList{"close_show","show_off","view_transform_parity","view_transform_swap_colors","torus_periods","inverse_periods"}) {
        auto manual=shell.findChild<QLabel *>(QString("displayManual_")+(name=="close_show" || name=="show_off"?"display.":"")+name);
        QUrl url(manual?manual->property("manualUrl").toString():QString()); QFile page(url.toLocalFile());
        check(url.isLocalFile() && page.open(QIODevice::ReadOnly) &&
              page.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),name+": reachable local manual anchor");
    }
    QFile cube("fe/cube.fe"); cube.open(QIODevice::ReadOnly);
    const auto fixture=QDir(directory).absoluteFilePath("transforms.fe");
    QFile f(fixture); f.open(QIODevice::WriteOnly);
    f.write("view_transforms 2\n1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\nswap_colors\n-1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n");
    f.write(cube.readAll()); f.close();
    ActionForm *staleSwap=nullptr;
    for(const auto &path : QStringList{fixture,QFileInfo("fe/twointor.fe").absoluteFilePath()}) {
        check(typed(active,"load "+Actions::quoteString(path)) && typed(second,"load "+Actions::quoteString(path)),"fixture reload in both engines: "+path);
        check(typed(active,"autodisplay on") && typed(second,"autodisplay on"),"fixture displays in both engines");
        equal("fixture");
        if(staleSwap) {
            check(!staleSwap->findChild<QPushButton *>("runButton")->isEnabled() &&
                  staleSwap->findChild<QLabel *>("actionAvailability")->text().contains("previous model"),
                  "open swap form refuses indexes from the previous model generation");
            const auto unchanged=display(active);
            QTest::mouseClick(staleSwap->findChild<QPushButton *>("runButton"),Qt::LeftButton);
            check(display(active)==unchanged && !active.busy(),"stale swap gesture cannot change fresh model state");
            staleSwap->reject(); staleSwap=nullptr;
        }
        const auto block=display(active);
        QString expected,command="{";
        if(path==fixture) {
            check(block.value("transform_count").toString()=="3" && block.value("transform_swap_colors").toBool(),
                  "direct transforms include the engine's automatic identity and declared swap");
            const auto caps=active.stateValues.value("capabilities").toObject();
            check(!caps.value("transform_parity_array").toBool() && caps.value("transform_parity_array_reason").toString().contains("2381"),
                  "parity array has a published unavailable syntax reason");
            for(const auto &word : QStringList{"view_transform_parity"})
                for(const auto &suffix : QStringList{"[1]","[0]","[1] := 1"}) {
                    const auto probe=suffix.contains(":=")?word+suffix:"print "+word+suffix;
                    const int first=active.diagnostics.size(),other=second.diagnostics.size();
                    check(typed(active,probe) && typed(second,probe) && active.diagnostics.size()>first && second.diagnostics.size()>other &&
                          active.diagnostics.last().code==(suffix.contains(":=")?"2380":"2381") &&
                          second.diagnostics.last().code==active.diagnostics.last().code,probe+": both real interpreters refuse the unavailable name");
                }
            const auto colors=block.value("view_transform_swap_colors").toArray();
            check(colors==QJsonArray{"0","0","1"},"engine color array includes identity, same-color and swapped reflection entries");
            for(int i=0;i<colors.size();++i) {
                expected+=colors[i].toString()+"\n";
                command+=QString("printf \"%.17g\\n\",view_transform_swap_colors[%1];").arg(i+1);
            }
        } else {
            check(block.value("periods_available").toBool(),"torus exposes both read-only period matrices");
            for(const auto *name : {"torus_periods","inverse_periods"}) {
                const auto rows=block.value(name).toArray();
                check(rows.size()==3 && rows[0].toArray().size()==3,QString(name)+": complete 3 by 3 matrix");
                for(int i=0;i<rows.size();++i) for(int j=0;j<rows[i].toArray().size();++j) {
                    expected+=rows[i].toArray()[j].toString()+"\n";
                    command+=QString("printf \"%.17g\\n\", %1[%2][%3];").arg(name).arg(i+1).arg(j+1);
                }
            }
        }
        const auto report=QDir(directory).absoluteFilePath("interpreter-values.txt");
        QFile::remove(report);
        command+="} >>> "+Actions::quoteString(report);
        check(typed(second,command),"independent interpreter reads each published value");
        QFile reportFile(report); reportFile.open(QIODevice::ReadOnly);
        check(QString::fromUtf8(reportFile.readAll()).replace("\r\n","\n")==expected,"published decimals equal interpreter values exactly");
        QFile retained(QDir(directory).filePath(path==fixture?"transform-values.txt":"period-values.txt"));
        retained.open(QIODevice::WriteOnly); retained.write(expected.toUtf8());
        check(shell.findChild<QLabel *>("displayBackendValues")->text().contains(path==fixture?"view_transform_parity":"inverse_periods"),"read-only dock consumes published values");
        if(path==fixture) {
            check(typed(active,"set facets backcolor blue") && typed(second,"set facets backcolor blue"),"oriented color fixture displays in both engines");
            const auto swapped=active.geometryBytes;
            const auto priorCounts=active.stateValues.value("counts"),priorEnergy=active.stateValues.value("total_energy");
            auto button=shell.findChild<QPushButton *>("displayControl_display.transform_color");
            shell.displayDock->show(); shell.displayDock->raise();
            if(auto scroll=shell.displayDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
            QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(50);
            ActionForm *form=nullptr;
            for(auto child : shell.children()) if(child->objectName()=="actionForm_display.transform_color")
                if(auto candidate=dynamic_cast<ActionForm *>(child)) form=candidate;
            check(form && form->isVisible(),"named swap control opens production form");
            if(form) {
                form->setValue("index","4");
                check(!form->findChild<QPushButton *>("runButton")->isEnabled(),"form refuses index above current engine allocation");
                form->setValue("index","3"); form->setValue("value","0");
                const auto source=form->command();
                check(source=="{ view_transform_swap_colors[3] := 0; show_trans \"\"; }","swap form shows exact write and redraw preview");
                QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
                check(settle(active) && typed(second,source),"form and independent typed indexed write complete");
                equal("color swap write");
                check(display(active).value("view_transform_swap_colors").toArray()[2].toString()=="0" &&
                      active.geometryBytes!=swapped,"indexed write updates actual engine color storage and oriented primitive colors");
                check(active.stateValues.value("counts")==priorCounts && active.stateValues.value("total_energy")==priorEnergy,
                      "color swap leaves topology and energy unchanged");
                log<<"color swap energy before "<<priorEnergy.toString()<<" after "<<active.stateValues.value("total_energy").toString()<<'\n';
                QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(50);
                for(auto child : shell.children()) if(child->objectName()=="actionForm_display.transform_color")
                    if(auto candidate=dynamic_cast<ActionForm *>(child)) staleSwap=candidate;
                if(staleSwap) staleSwap->setValue("index","3");
                check(staleSwap && staleSwap->isVisible(),"swap form remains open across the next model reload");
            }
        }
        const auto before=display(active);
        // The registered color array and periods have ordinary array checks.
        const auto invalid=path==fixture?"print view_transform_swap_colors[0]":"print torus_periods[0][1]";
        check(typed(active,invalid) && typed(second,invalid),"invalid checked index recovers in both engines");
        check(display(active)==before,"recoverable error preserves published arrays");
        equal("recovery");
    }
    check(typed(active,"load \"fe/cube.fe\"") && typed(second,"load \"fe/cube.fe\""),"reload clears periodic and transform arrays");
    check(!display(active).value("periods_available").toBool() && !display(active).contains("torus_periods") &&
          display(active).value("transform_count").toString()=="1","reload drops periods and restores the engine's identity transform");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }) && display(active).isEmpty() &&
          shell.findChild<QLabel *>("displayBackendValues")->text()=="No model backend arrays.","NO_MODEL clears read-only backend dock");
    check(typed(active,QFileInfo("fe/cube.fe").absoluteFilePath()),"session remains usable after NO_MODEL");
    shell.grab().save(QDir(directory).filePath("window.png"));
    for(const auto &pair : QList<QPair<QString,QByteArray>>{{"stdout.txt",active.stdoutBytes},{"stderr.txt",active.stderrBytes},
        {"typed-stdout.txt",second.stdoutBytes},{"typed-stderr.txt",second.stderrBytes}}) {
        QFile evidence(QDir(directory).filePath(pair.first)); evidence.open(QIODevice::WriteOnly); evidence.write(pair.second);
    }
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
