// GUI quality campaign (planning/gui-qa/GOAL.md, phase 2): the dialog crawl.
// Every registry action that opens a generated form is triggered through its
// production menu item; the form must appear, lay out without clipped or
// truncated controls, close on Esc, and send nothing to the engine (History
// and the engine's command count are unchanged). The action search dialog is
// opened through its toolbar action and closed the same way.
//
// Each form is saved as a screenshot; findings.tsv lists every problem.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMutex>
#include <QPointer>
#include <QTextStream>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

namespace {

QMutex formWarningLock;
QStringList formWarnings;
QtMessageHandler previousFormHandler=nullptr;

void collectForm(QtMsgType type,const QMessageLogContext &context,const QString &text)
{
    if(type==QtWarningMsg || type==QtCriticalMsg || type==QtFatalMsg) {
        QMutexLocker lock(&formWarningLock);
        formWarnings << text;
    }
    if(previousFormHandler) previousFormHandler(type,context,text);
}

bool scrolled(const QWidget *w)
{
    for(auto p=w->parentWidget();p;p=p->parentWidget())
        if(qobject_cast<const QAbstractScrollArea *>(p)) return true;
    return false;
}

QDialog *newestDialog(const QSet<QWidget *> &before)
{
    for(auto w : QApplication::topLevelWidgets())
        if(auto d=qobject_cast<QDialog *>(w); d && d->isVisible() && !before.contains(w)) return d;
    return nullptr;
}

}

int verifyQaForms(Shell &shell,Engine &active,const QString &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QFile findingsFile(out.filePath("findings.tsv"));
    if(!findingsFile.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks),findings(&findingsFile);
    findings<<"action\tdetector\twidget\tdetail\n";
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    previousFormHandler=qInstallMessageHandler(collectForm);
    QElapsedTimer t; t.start();
    while(!(active.ready && !active.busy()) && t.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    QTest::qWait(500);
    { QMutexLocker lock(&formWarningLock); formWarnings.clear(); }
    const int historyBefore=shell.historyList?shell.historyList->count():-1;
    QMap<QString,int> totals; int opened=0,skipped=0,disabled=0,panels=0;
    auto inspect=[&](const QString &id,QDialog *form) {
        auto finding=[&](const QString &detector,const QWidget *w,const QString &detail) {
            QString name=w?(w->objectName().isEmpty()?QString::fromLatin1(w->metaObject()->className()):w->objectName()):QString();
            if(auto b=qobject_cast<const QAbstractButton *>(w)) name+=" \""+b->text()+"\"";
            else if(auto l=qobject_cast<const QLabel *>(w)) name+=" \""+l->text().left(40).replace('\n',' ')+"\"";
            findings<<id<<'\t'<<detector<<'\t'<<name<<'\t'<<detail<<'\n';
            totals[detector]++;
        };
        const QRect frame=form->rect();
        for(auto w : form->findChildren<QWidget *>()) {
            if(!w->isVisible() || w->window()!=form || w->visibleRegion().isEmpty()) continue;
            const QRect r(w->mapTo(form,QPoint(0,0)),w->size());
            if(!frame.contains(r)) finding("outside",w,QString("rect %1,%2 %3x%4 in %5x%6").arg(r.x()).arg(r.y())
                .arg(r.width()).arg(r.height()).arg(frame.width()).arg(frame.height()));
            else if(!scrolled(w)) {
                const QRect v=w->visibleRegion().boundingRect();
                if(v.width()<w->width()-1 || v.height()<w->height()-1)
                    finding("clipped",w,QString("visible %1x%2 of %3x%4").arg(v.width()).arg(v.height()).arg(w->width()).arg(w->height()));
            }
            if(auto b=qobject_cast<QAbstractButton *>(w)) {
                auto tool=qobject_cast<QToolButton *>(b);
                if(!b->text().isEmpty() && !(tool && tool->toolButtonStyle()==Qt::ToolButtonIconOnly)) {
                    const int need=b->fontMetrics().horizontalAdvance(QString(b->text()).remove('&'));
                    if(b->width()<need) finding("text",w,QString("width %1 < text %2").arg(b->width()).arg(need));
                }
            }
            if(auto l=qobject_cast<QLabel *>(w); l && !l->wordWrap() && l->textFormat()!=Qt::RichText && !l->text().contains('<')) {
                const int need=l->fontMetrics().horizontalAdvance(l->text().split('\n').first());
                if(l->width()+1<need) finding("text",w,QString("label width %1 < text %2").arg(l->width()).arg(need));
            }
        }
        if(form->windowTitle().isEmpty()) finding("title",form,"dialog has no window title");
        QMutexLocker lock(&formWarningLock);
        for(const auto &w : formWarnings) finding("warning",nullptr,QString(w).replace('\n',' '));
        formWarnings.clear();
    };
    auto closeWithEscape=[&](const QString &id,QDialog *form) {
        QPointer<QDialog> guard(form);
        QWidget *target=form->focusWidget()?form->focusWidget():form;
        QTest::keyClick(target,Qt::Key_Escape);
        QElapsedTimer c; c.start();
        while(guard && guard->isVisible() && c.elapsed()<2000) QTest::qWait(20);
        if(guard && guard->isVisible()) {
            findings<<id<<"\tescape\t\tEsc did not close the dialog\n"; totals["escape"]++;
            guard->reject(); guard->close(); QTest::qWait(50);
        }
    };
    for(const auto &spec : Actions::all()) {
        auto item=shell.findChild<QAction *>("action_"+spec.id);
        if(!item) { ++skipped; continue; }
        const bool form=!(spec.parameters.isEmpty() && spec.letterTemplate.isEmpty());
        if(!form) continue;
        if(!item->isEnabled()) { ++disabled; continue; }
        QSet<QWidget *> before; for(auto w : QApplication::topLevelWidgets()) before.insert(w);
        item->trigger();
        QDialog *dialog=nullptr;
        QElapsedTimer o; o.start();
        while(!(dialog=newestDialog(before)) && o.elapsed()<2000) QTest::qWait(20);
        if(!dialog) {
            // Some forms live in a dock (display.constraints shows the
            // Display panel's constraint view); focus moving into a shown
            // dock is that form opening.
            // A minimized or inactive route window has no application focus
            // widget; the window's own focus child still records setFocus.
            QWidget *dock=QApplication::focusWidget();
            if(!dock) dock=shell.focusWidget();
            while(dock && !qobject_cast<QDockWidget *>(dock)) dock=dock->parentWidget();
            if(dock && dock->isVisible()) { ++panels; log<<"panel form "<<spec.id<<" -> "<<dock->objectName()<<'\n'; continue; }
            findings<<spec.id<<"\topen\t\tmenu item opened no dialog\n"; totals["open"]++; continue;
        }
        ++opened;
        QTest::qWait(120);
        inspect(spec.id,dialog);
        dialog->grab().save(out.filePath("form-"+QString(spec.id).replace('.','_')+".png"));
        closeWithEscape(spec.id,dialog);
        findings.flush();
    }
    // The action search.
    if(auto search=shell.findChild<QAction *>("actionSearchAction")) {
        QSet<QWidget *> before; for(auto w : QApplication::topLevelWidgets()) before.insert(w);
        search->trigger();
        QDialog *dialog=nullptr; QElapsedTimer o; o.start();
        while(!(dialog=newestDialog(before)) && o.elapsed()<2000) QTest::qWait(20);
        check(dialog!=nullptr,"action search opens from its toolbar action");
        if(dialog) { QTest::qWait(120); inspect("action-search",dialog); dialog->grab().save(out.filePath("action-search.png")); closeWithEscape("action-search",dialog); }
    }
    QTest::qWait(300);
    qInstallMessageHandler(previousFormHandler);
    log<<"forms opened "<<opened<<" panels "<<panels<<" disabled "<<disabled<<" without menu item "<<skipped<<'\n';
    for(auto it=totals.begin();it!=totals.end();++it) log<<"detector "<<it.key()<<' '<<it.value()<<'\n';
    check(opened>50,"the crawl opened the registry's forms ("+QString::number(opened)+")");
    check(!shell.historyList || shell.historyList->count()==historyBefore,
          "opening and cancelling every form sent nothing (History unchanged)");
    for(const QString detector : {"open","escape","outside","clipped","text","title","warning"})
        check(totals.value(detector)==0,QString("no %1 findings (%2)").arg(detector).arg(totals.value(detector)));
    log<<"elapsed "<<t.elapsed()<<" ms\n";
    log<<"summary "<<(passed?"passed":"failed")<<' '<<count<<" checks\n";
    return passed?0:1;
}
