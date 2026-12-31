#include "github.h"
#include "commandhistory.h"
#include "help/controllocator.h"
#include <QListWidget>
#include <QSpinBox>
#include "appsettings.h"
#include "assist/reportdialog.h"
#include "shell.h"
#include "reportlog.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QUrlQuery>
#include <QWindow>
#include <QtTest/QTest>

int verifyGithub(Shell &shell,Engine &,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed&=ok;
    };
    auto automatic=shell.findChild<QAction *>("githubAutomatic");
    auto manual=shell.findChild<QAction *>("githubCheck");
    auto report=shell.findChild<QAction *>("githubReportAction");
    auto help=manual?qobject_cast<QMenu *>(manual->parent()):nullptr;
    check(help && help->title().remove('&')=="Help" && help->actions().contains(manual)
          && manual->isVisible() && manual->text()=="Check for Updates...","manual check appears under Help");
    check(automatic && automatic->isChecked() && manual && manual->isEnabled() && report &&
          !qApp->property("interactiveStartup").toBool(),"Help actions available without automatic network access in verification");
    if(automatic) {
        automatic->trigger();
        check(!appSettings().value("updates/automatic",true).toBool(),"automatic checks can be disabled");
        automatic->trigger();
    }

    auto fixture=[](QString tag) {
        const QString name="SurfaceEvolver-2.70a-win64-setup.exe";
        QJsonObject asset{{"name",name},{"size",3},
            {"digest","sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
            {"browser_download_url","https://github.com/HenryEwald/evolver/releases/download/"+tag+"/"+name}};
        return QJsonObject{{"tag_name",tag},{"draft",false},{"prerelease",tag.contains("-beta.")},
                           {"assets",QJsonArray{asset}}};
    };
    QString error;
    auto select=[&](QJsonArray items,QString installed="2.70a-beta.2") {
        return GitHub::selectRelease(QJsonDocument(items).toJson(),installed,error);
    };
    auto ten=fixture("v2.70a-beta.10");
    auto two=fixture("v2.70a-beta.2");
    auto stable=fixture("v2.70a");
    auto draft=fixture("v2.70a-beta.11");
    draft["draft"]=true;
    const auto release=select({ten,draft,two});
    check(error.isEmpty() && release.tag=="v2.70a-beta.10" && release.sha256.size()==32 &&
          release.size==3,"numeric beta ordering ignores drafts and API order");
    QFile fixtureFile(QDir(directory).filePath("installer.bin"));
    auto write=[&](QByteArray data) {
        if(!fixtureFile.open(QIODevice::WriteOnly)) return false;
        const bool ok=fixtureFile.write(data)==data.size();
        fixtureFile.close();
        return ok;
    };
    check(write("abc") && GitHub::verifyInstaller(fixtureFile.fileName(),release) &&
          write("abd") && !GitHub::verifyInstaller(fixtureFile.fileName(),release) &&
          write("ab") && !GitHub::verifyInstaller(fixtureFile.fileName(),release),
          "verify downloaded bytes and reject same-size tampering or truncation");
    check(select({ten,stable}).tag=="v2.70a" && select({ten},"2.69").tag.isEmpty() &&
          select({two}).tag.isEmpty() && select({two},"2.70a-beta.3").tag.isEmpty(),
          "stable supersedes beta, stable skips betas, no repeat or downgrade");
    for(const auto &field:{"digest","browser_download_url","size"}) {
        auto bad=ten;
        auto asset=bad["assets"].toArray().first().toObject();
        asset[field]="https://example.org/setup.exe";
        bad["assets"]=QJsonArray{asset};
        check(select({bad,two}).url.isEmpty() && !error.isEmpty(),QString("reject invalid ")+field);
    }
    check(GitHub::selectRelease("garbage","2.70a",error).url.isEmpty() && !error.isEmpty(),
          "malformed response reports an error");

    ReportLog::diagnostic("error","private-model.fe");
    ReportLog::diagnostic("error","1234");
    ReportLog::engineStopped(37);
    check(ReportLog::lastFailure().contains("exit code 37") &&
          ReportLog::lastFailure().contains("Engine error 1234") &&
          !ReportLog::lastFailure().contains("private-model"),"engine failure persists safe diagnostic codes only");
    if(report) report->trigger();
    auto dialog=shell.findChild<QDialog *>("githubReport");
    if(dialog) dialog->move(shell.pos()+QPoint(40,40));
    check(dialog && QTest::qWaitFor([&] { return dialog->windowHandle() && dialog->windowHandle()->isExposed(); },3000)
          && dialog->frameGeometry().right()<0,"Report a Bug opens off desktop");
    if(!dialog) return 1;
    auto title=dialog->findChild<QLineEdit *>("reportSummary");
    auto details=dialog->findChild<QPlainTextEdit *>("reportDetails");
    auto feature=dialog->findChild<QComboBox *>("reportFeature");
    auto field=dialog->findChild<QComboBox *>("reportField");
    if(feature) feature->setCurrentIndex(feature->findData("analysis.area"));
    check(field && field->findText("operand")>0,"feature selection offers its specific input fields");
    if(field) field->setCurrentIndex(1);
    if(feature) feature->setCurrentIndex(feature->findData("evolve.step"));
    check(field && field->currentText().isEmpty() && field->findText("operand")==-1,"changing features clears stale input");
    auto pick=dialog->findChild<QPushButton *>("pickReportFields");
    auto fields=dialog->findChild<QListWidget *>("pickedFields");
    auto remove=dialog->findChild<QPushButton *>("removeReportField");
    check(pick && fields && remove && title && details,"draft has a field picker and removal");
    if(pick && fields && remove && title && details) {
        details->setPlainText("Keep this draft");
        QTest::mouseClick(pick,Qt::LeftButton);
        auto bar=shell.findChild<QDialog *>("reportPicker");
        auto done=bar?bar->findChild<QPushButton *>("finishPicking"):nullptr;
        check(done && bar->isVisible() && !dialog->isVisible() && !QApplication::activeModalWidget(),
              "picking releases the draft's window modality");
        auto click=[&](QWidget *widget) {
            if(widget && widget->isVisible()) QTest::mouseClick(widget,Qt::LeftButton);
        };
        click(shell.findChild<QWidget *>("workspaceEditor"));
        check(shell.workspace()==Shell::Workspace::Editor,"workspace navigation works while picking");
        click(shell.findChild<QWidget *>("workspaceEvolve"));
        QTest::qWait(250);
        auto count=shell.findChild<QSpinBox *>("runCount");
        auto refine=Help::locate(&shell,"evolve","evolve.refine").widget.data();
        const auto before=shell.historyRecords.size();
        auto picking=bar?bar->findChild<QCheckBox *>("pickingFields"):nullptr;
        if(picking) picking->click();
        if(count) count->setValue(9173);
        click(count);
        check(picking && !picking->isChecked() && !fields->count(),"paused picker leaves clicks alone");
        if(picking) picking->click();
        click(count);
        click(count);
        click(refine);
        click(done);
        check(fields->count()==2 && fields->item(0)->text().contains("evolve.runCount") &&
              !fields->item(0)->text().contains("9173") && fields->item(1)->text().contains("evolve.refine") &&
              shell.historyRecords.size()==before,"two distinct picks without values, duplicates or command execution");
        check(dialog->isVisible() && fields->isVisible() && details->toPlainText()=="Keep this draft",
              "Done restores the draft and its picked fields");
        if(fields->count()==2) {
            fields->setCurrentRow(0);
            click(remove);
            check(fields->count()==1 && fields->item(0)->text().contains("evolve.refine"),
                  "removing one field keeps the other");
        }
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        click(pick);
        QTest::keyClick(&shell,Qt::Key_Escape);
        check(dialog->isVisible() && fields->count()==1,"Escape returns to draft with previous picks");
        details->clear();
    }
    auto extra=dialog->findChild<QPlainTextEdit *>("reportLogs");
    check(extra && extra->toPlainText().isEmpty(),"diagnostics are opt-in");
    for(auto name:{"addSession","addCrash","addSystem"})
        if(auto add=dialog->findChild<QPushButton *>(name)) add->click();
    check(extra && extra->toPlainText().contains("exit code 37") && extra->toPlainText().contains("Qt ")
          && extra->toPlainText().count("Desktop started")==2,"editable session, crash and system details");
    if(extra) extra->clear();
    auto buttons=dialog->findChild<QDialogButtonBox *>();
    QPushButton *review=nullptr;
    if(buttons) for(auto button:buttons->buttons())
        if(buttons->buttonRole(button)==QDialogButtonBox::AcceptRole) review=qobject_cast<QPushButton *>(button);
    check(title && details && review && !review->isEnabled(),"incomplete report cannot be opened on GitHub");
    if(title && details && review) {
        title->setText("C++ & #1");
        details->setPlainText(QString(2001,'x'));
        check(review->isEnabled() && review->text().contains("Copy"),"long reports offer a clipboard handoff");
        if(feature) feature->setCurrentIndex(0);
        details->setPlainText(QString(63999,'x'));
        check(!review->isEnabled(),"picked field is counted in the submitted body");
        if(remove) remove->click();
        check(review->isEnabled(),"removing the last pick updates the body limit");
        details->setPlainText(QString(64001,'x'));
        check(!review->isEnabled(),"oversized issue body is blocked");
        details->setPlainText("a+b\n&labels=oops %23 "+QString(QChar(0x03c0)));
        const auto url=GitHub::issueUrl(title->text(),details->toPlainText());
        const auto query=QUrlQuery(url).queryItems(QUrl::FullyDecoded);
        check(review->isEnabled() && url.toString(QUrl::RemoveQuery)=="https://github.com/HenryEwald/evolver/issues/new"
              && query.size()==2 && query[0].second==title->text() && !url.toEncoded().contains('+') &&
              query[1].second=="Desktop v"+qApp->applicationVersion()+"\n\n"+details->toPlainText(),
              "issue contains only encoded summary, desktop version and details");
    }
    dialog->reject();
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    for(bool optIn:{false,true}) {
        bool defaultOff=false;
        QTimer::singleShot(0,&shell,[&] {
            auto local=shell.findChild<QDialog *>("reportBroken");
            if(!local) return;
            auto share=local->findChild<QCheckBox *>("reportGithub");
            auto observed=local->findChild<QPlainTextEdit *>("reportObserved");
            auto buttons=local->findChild<QDialogButtonBox *>();
            if(!share || !observed || !buttons) { local->reject(); return; }
            defaultOff=!share->isChecked();
            share->setChecked(optIn);
            observed->setPlainText("Sample observation");
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        const auto id=reportBroken(&shell,"evolve.step","Step");
        auto draftDialog=shell.findChild<QDialog *>("githubReport");
        auto body=draftDialog?draftDialog->findChild<QPlainTextEdit *>("reportDetails"):nullptr;
        auto selected=draftDialog?draftDialog->findChild<QComboBox *>("reportFeature"):nullptr;
        check(defaultOff && !id.isEmpty() && (optIn ? body && selected && selected->currentData()=="evolve.step"
                                                    && body->toPlainText().contains("Sample observation")
                                                    : !draftDialog),
              optIn?"opt-in prepares a draft after recording":"local report stays local by default");
        if(draftDialog) draftDialog->reject();
    }
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<Qt::endl;
    return passed?0:1;
}
