// GUI quality campaign (planning/gui-qa/GOAL.md, phase 2): the exploration
// harness. It crawls the production window the way a person would see it:
// for each window size, theme, presentation and workspace it settles the
// window, saves a screenshot and runs layout detectors over every shown
// widget. The scale factor is per process (QT_SCALE_FACTOR); the driver
// planning/gui-qa/tools/explore.ps1 runs one process per scale.
//
// Detectors (each finding is one line of findings.tsv):
//   warning     a Qt warning or critical message while the state settled
//   clipped     a shown control that its ancestors cut off (outside a scroll area)
//   outside     a shown control placed outside the main window
//   text        a button or tab whose text is wider than the control
//   overlap     two shown, layout-managed siblings whose rectangles overlap
//   overflow    a dock scroll page wider than its viewport (horizontal clipping)
//   menubar     the menu bar cannot show every menu
//   size        the window could not take the requested size
// The route sends nothing to the engine. Theme and workspace changes go through
// the production menu actions and selector; the presentation goes through
// Viewport::setPresentation, the same call the View menu presets make.
//
// Environment: QA_EXPLORE_SIZES ("1024x640,1280x720"), QA_EXPLORE_THEMES
// ("0,1,2"), QA_EXPLORE_PRESENTATIONS ("studio,legacy"), QA_EXPLORE_WORKSPACES
// ("0,1,2") restrict the product; the default is the full product.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "presentation.h"
#include "responsive.h"
#include "shell.h"
#include "viewport.h"
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenuBar>
#include <QMutex>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabBar>
#include <QTextStream>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

namespace {

QMutex warningLock;
QStringList warnings;
QtMessageHandler previousHandler=nullptr;

void collect(QtMsgType type,const QMessageLogContext &context,const QString &text)
{
    if(type==QtWarningMsg || type==QtCriticalMsg || type==QtFatalMsg) {
        QMutexLocker lock(&warningLock);
        warnings << text;
    }
    if(previousHandler) previousHandler(type,context,text);
}

QString describe(const QWidget *w)
{
    QStringList parts;
    for(auto o=static_cast<const QObject *>(w);o;o=o->parent()) {
        QString name=o->objectName();
        if(name.isEmpty()) name=QString::fromLatin1(o->metaObject()->className());
        parts.prepend(name);
        if(o->inherits("QMainWindow")) break;
    }
    QString text;
    if(auto b=qobject_cast<const QAbstractButton *>(w)) text=b->text();
    else if(auto l=qobject_cast<const QLabel *>(w)) text=l->text();
    text=text.left(40).replace('\n',' ').replace('\t',' ');
    return parts.join('/')+(text.isEmpty()?QString():" \""+text+"\"");
}

bool insideScrollArea(const QWidget *w)
{
    for(auto p=w->parentWidget();p;p=p->parentWidget())
        if(qobject_cast<const QAbstractScrollArea *>(p)) return true;
    return false;
}

// A widget a person can see in the main window now.
bool onScreen(const QWidget *w,const QWidget *window)
{
    return w->isVisible() && w->window()==window && !w->visibleRegion().isEmpty();
}

QStringList listEnv(const char *name,const QStringList &fallback)
{
    const QString v=qEnvironmentVariable(name);
    return v.isEmpty()?fallback:v.split(',',Qt::SkipEmptyParts);
}

}

int verifyQaExplore(Shell &shell,Engine &active,const QString &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QFile findingsFile(out.filePath("findings.tsv"));
    if(!findingsFile.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks),findings(&findingsFile);
    findings<<"state\tdetector\twidget\tdetail\n";
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    previousHandler=qInstallMessageHandler(collect);
    QElapsedTimer t; t.start();
    while(!(active.ready && !active.busy()) && t.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed");
    const QString scale=qEnvironmentVariable("QT_SCALE_FACTOR","1");
    const double ratio=scale.toDouble()>0?scale.toDouble():1.0;
    log<<"scale "<<scale<<" devicePixelRatio "<<shell.devicePixelRatioF()<<'\n';
    QTest::qWait(500);
    { QMutexLocker lock(&warningLock); for(const auto &w : warnings) findings<<"startup\twarning\t\t"<<QString(w).replace('\n',' ')<<'\n'; warnings.clear(); }

    const QStringList sizes=listEnv("QA_EXPLORE_SIZES",{"1024x640","1280x720","1366x768","1600x960","1920x1080","2560x1440"});
    const QStringList themes=listEnv("QA_EXPLORE_THEMES",{"0","1","2"});
    const QStringList presentations=listEnv("QA_EXPLORE_PRESENTATIONS",{"studio","legacy"});
    auto mode=WorkspaceEvidence::selector(shell);
    QStringList workspaceDefault; for(int i=0;i<(mode?mode->count():1);++i) workspaceDefault << QString::number(i);
    const QStringList workspaces=listEnv("QA_EXPLORE_WORKSPACES",workspaceDefault);
    const QStringList themeNames={"system","dark","light"};
    QMap<QString,int> totals; int states=0,statesWithFindings=0;

    // Name the parts that set the window minimum, for triage.
    auto logParts=[&](const QString &state) {
        auto part=[&](QWidget *w,const QString &name) {
            if(w && w->isVisible())
                log<<"minimum "<<state<<' '<<name<<' '<<w->minimumSizeHint().width()<<'x'
                   <<w->minimumSizeHint().height()<<" at "<<w->geometry().x()<<','<<w->geometry().y()
                   <<' '<<w->width()<<'x'<<w->height()<<'\n';
        };
        part(shell.menuBar(),"menubar");
        part(shell.centralWidget(),"central");
        for(auto bar : shell.findChildren<QToolBar *>()) part(bar,"toolbar "+bar->objectName());
        for(auto dock : shell.findChildren<QDockWidget *>()) part(dock,"dock "+dock->objectName());
        if(shell.statusBar()) part(shell.statusBar(),"statusbar");
        if(shell.menuBar()->cornerWidget()) part(shell.menuBar()->cornerWidget(),"menubar corner");
        // Wide descendants of the central widget, outermost first.
        if(auto c=shell.centralWidget())
            for(auto w : c->findChildren<QWidget *>())
                if(w->isVisible() && qMax(w->minimumSizeHint().width(),w->minimumWidth())>=0.4*c->minimumSizeHint().width())
                    part(w,"wide "+describe(w));
        // A stack is as wide as its widest page, shown or not: name hidden
        // pages that set it (QA-003, QA-008).
        if(auto c=shell.centralWidget())
            for(auto stack : c->findChildren<QStackedWidget *>()) {
                if(!stack->isVisible()) continue;
                for(int i=0;i<stack->count();++i) {
                    auto page=stack->widget(i);
                    if(page->isVisible() || page->sizePolicy().horizontalPolicy()==QSizePolicy::Ignored) continue;
                    if(page->minimumSizeHint().width()>=0.4*c->minimumSizeHint().width())
                        log<<"minimum "<<state<<" hidden page "<<describe(page)<<' '<<page->minimumSizeHint().width()
                           <<'x'<<page->minimumSizeHint().height()<<'\n';
                }
            }
    };
    for(const auto &size : sizes) {
        const auto wh=size.split('x');
        // A size is the physical screen area; the window gets it in logical
        // pixels at this scale, as a maximized window on that screen would.
        const QSize want(qRound(wh.value(0).toInt()/ratio),qRound(wh.value(1).toInt()/ratio));
        shell.showNormal(); shell.resize(want); QTest::qWait(400);
        const QSize got=shell.size();
        if(got!=want) {
            findings<<size<<"\tsize\tShell\trequested "<<want.width()<<'x'<<want.height()<<" logical, got "
                    <<got.width()<<'x'<<got.height()<<" (minimum "<<shell.minimumSizeHint().width()<<'x'
                    <<shell.minimumSizeHint().height()<<")\n";
            totals["size"]++;
            logParts(size);
        }
        // Each step that moves the window size is traced, so a size finding
        // names the step (theme, presentation or workspace) that caused it.
        QSize traced=shell.size();
        auto trace=[&](const QString &step) {
            QCoreApplication::processEvents();
            if(shell.size()!=traced) log<<"resize "<<size<<' '<<step<<' '<<traced.width()<<'x'<<traced.height()
                                       <<" -> "<<shell.width()<<'x'<<shell.height()<<'\n';
            if(shell.size()!=traced) for(auto c : shell.findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
                if(c->isVisible()) log<<"  part "<<describe(c)<<' '<<c->x()<<','<<c->y()<<' '<<c->width()<<'x'<<c->height()
                                      <<" min "<<c->minimumSizeHint().width()<<'x'<<c->minimumSizeHint().height()<<'\n';
            traced=shell.size();
        };
        for(const auto &theme : themes) {
            const int ti=theme.toInt();
            if(auto a=shell.findChild<QAction *>("themeScheme"+theme)) a->trigger();
            trace("theme "+theme);
            for(const auto &pres : presentations) {
                shell.viewport->setPresentation(pres=="legacy"?ViewPresentation::legacy():ViewPresentation::studio());
                trace("presentation "+pres);
                for(const auto &ws : workspaces) {
                    if(mode) mode->setCurrentIndex(ws.toInt());
                    trace("workspace "+ws);
                    QTest::qWait(500);
                    trace("workspace "+ws+" settled");
                    const QString state=QString("%1@%2-%3-%4-ws%5").arg(size,scale,themeNames.value(ti),pres,ws);
                    ++states; int before=0; for(auto v : totals) before+=v;
                    auto finding=[&](const QString &detector,const QWidget *w,const QString &detail) {
                        findings<<state<<'\t'<<detector<<'\t'<<(w?describe(w):QString())<<'\t'<<detail<<'\n';
                        totals[detector]++;
                    };
                    {
                        QMutexLocker lock(&warningLock);
                        for(const auto &w : warnings) finding("warning",nullptr,QString(w).replace('\n',' '));
                        warnings.clear();
                    }
                    // A workspace, theme or presentation must not resize the
                    // window away from the size the user gave it.
                    if(shell.size()!=want && !(got!=want && shell.size()==got))
                        finding("size",&shell,QString("window %1x%2, set to %3x%4 (minimum %5x%6)")
                            .arg(shell.width()).arg(shell.height()).arg(want.width()).arg(want.height())
                            .arg(shell.minimumSizeHint().width()).arg(shell.minimumSizeHint().height()));
                    if(shell.size()!=want && !(got!=want && shell.size()==got)) logParts(state);
                    const QRect window=shell.rect();
                    const auto all=shell.findChildren<QWidget *>();
                    for(auto w : all) {
                        if(!onScreen(w,&shell)) continue;
                        const bool control=qobject_cast<QAbstractButton *>(w) || qobject_cast<QLineEdit *>(w) ||
                                           qobject_cast<QComboBox *>(w) || qobject_cast<QTabBar *>(w) ||
                                           (qobject_cast<QLabel *>(w) && !static_cast<QLabel *>(w)->text().isEmpty());
                        if(!control) continue;
                        const QRect r(w->mapTo(&shell,QPoint(0,0)),w->size());
                        if(!window.contains(r)) finding("outside",w,QString("rect %1,%2 %3x%4 window %5x%6")
                            .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(window.width()).arg(window.height()));
                        else if(!insideScrollArea(w) && w->visibleRegion().boundingRect()!=w->rect()) {
                            const QRect v=w->visibleRegion().boundingRect();
                            // A widget covered by an overlay sibling also loses region;
                            // report only a cut on the widget's own extent.
                            if(v.width()<w->width()-1 || v.height()<w->height()-1)
                                finding("clipped",w,QString("visible %1x%2 of %3x%4").arg(v.width()).arg(v.height())
                                    .arg(w->width()).arg(w->height()));
                        }
                        if(auto b=qobject_cast<QAbstractButton *>(w)) {
                            auto tool=qobject_cast<QToolButton *>(b);
                            if(!b->text().isEmpty() && !(tool && tool->toolButtonStyle()==Qt::ToolButtonIconOnly)) {
                                const int need=b->fontMetrics().horizontalAdvance(QString(b->text()).remove('&'));
                                if(b->width()<need) finding("text",w,QString("width %1 < text %2").arg(b->width()).arg(need));
                            }
                        }
                        if(auto bar=qobject_cast<QTabBar *>(w)) {
                            for(int i=0;i<bar->count();++i) {
                                const QRect tr=bar->tabRect(i);
                                const int need=bar->fontMetrics().horizontalAdvance(bar->tabText(i));
                                if(!bar->tabText(i).isEmpty() && tr.width()>0 && tr.width()<need)
                                    finding("text",w,QString("tab \"%1\" width %2 < text %3").arg(bar->tabText(i)).arg(tr.width()).arg(need));
                            }
                        }
                    }
                    // Overlapping siblings managed by the same layout.
                    for(auto parent : all) {
                        if(!onScreen(parent,&shell) || !parent->layout() || qobject_cast<QStackedWidget *>(parent)) continue;
                        QList<QWidget *> kids;
                        for(int i=0;i<parent->layout()->count();++i)
                            if(auto k=parent->layout()->itemAt(i)->widget(); k && onScreen(k,&shell)) kids << k;
                        for(int i=0;i<kids.size();++i) for(int j=i+1;j<kids.size();++j) {
                            const QRect a=kids[i]->geometry(),b=kids[j]->geometry();
                            const QRect x=a.intersected(b);
                            if(x.width()>2 && x.height()>2)
                                finding("overlap",kids[i],QString("overlaps %1 by %2x%3").arg(describe(kids[j])).arg(x.width()).arg(x.height()));
                        }
                    }
                    for(auto dock : shell.findChildren<QDockWidget *>()) {
                        if(!onScreen(dock,&shell)) continue;
                        for(auto scroll : dock->findChildren<QScrollArea *>()) {
                            if(!onScreen(scroll,&shell) || !scroll->widgetResizable()) continue;
                            const int over=Responsive::overflow(scroll);
                            if(over>2) {
                                // Name the widest widget on the page, so the finding says what forces the width.
                                QString widest; int most=0;
                                for(auto w : scroll->widget()->findChildren<QWidget *>()) {
                                    if(!w->isVisibleTo(scroll->widget())) continue;
                                    const int right=w->mapTo(scroll->widget(),QPoint(0,0)).x()+qMax(w->minimumSizeHint().width(),w->minimumWidth());
                                    if(right>most) { most=right; widest=QString("%1 (min %2, hint %3)").arg(describe(w))
                                        .arg(qMax(w->minimumSizeHint().width(),w->minimumWidth())).arg(w->sizeHint().width()); }
                                }
                                finding("overflow",scroll,QString("page %1 px wider than viewport in dock %2; page min %3, widest %4 ends at %5")
                                    .arg(over).arg(dock->objectName()).arg(scroll->widget()->minimumSizeHint().width()).arg(widest).arg(most));
                            }
                        }
                    }
                    int menuWidth=0; for(auto a : shell.menuBar()->actions()) if(a->isVisible()) menuWidth+=shell.menuBar()->actionGeometry(a).width();
                    if(shell.menuBar()->isVisible() && menuWidth>shell.menuBar()->width())
                        finding("menubar",shell.menuBar(),QString("menus need %1 px of %2").arg(menuWidth).arg(shell.menuBar()->width()));
                    int after=0; for(auto v : totals) after+=v;
                    if(after>before) ++statesWithFindings;
                    QString file=state; file.replace('@',"_").replace('/',"_");
                    shell.grab().save(out.filePath(file+".png"));
                    findings.flush();
                }
            }
        }
    }
    if(mode) mode->setCurrentIndex(0);
    if(auto a=shell.findChild<QAction *>("themeScheme0")) a->trigger();
    qInstallMessageHandler(previousHandler);
    log<<"states "<<states<<" with findings "<<statesWithFindings<<'\n';
    for(auto it=totals.begin();it!=totals.end();++it) log<<"detector "<<it.key()<<' '<<it.value()<<'\n';
    for(const QString detector : {"warning","outside","clipped","text","overlap","overflow","menubar","size"})
        check(totals.value(detector)==0,QString("no %1 findings (%2)").arg(detector).arg(totals.value(detector)));
    log<<"elapsed "<<t.elapsed()<<" ms\n";
    log<<"summary "<<(passed?"passed":"failed")<<' '<<count<<" checks\n";
    return passed?0:1;
}
