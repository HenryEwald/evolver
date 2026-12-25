// VP3: production display controls, real engine snapshots and framebuffer probes.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "actions.h"
#include "renderrules.h"
#include <QPlainTextEdit>
#include <QToolButton>
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDockWidget>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QPushButton>
#include <QSet>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#include <functional>
#include <QtMath>
#include <QAction>
#include <QApplication>
#include <QTabWidget>
#include "criticalpanel.h"
#include "ribbon.h"
#include "theme.h"
#include "verifysettle.h"
#include "workspacechrome.h"
#include "ide/editorworkspace.h"
#include "tutorial/player.h"

// D-253 button roles: before/after evidence. This block is the same in the
// pre-change capture build, so it reads only object names that both builds have.
namespace ButtonRoleEvidence {
inline bool openLessonPanel(Shell &shell)
{
    Tutorial::PresentationScope panel("panel");
    return shell.openTutorial(":/tutorials/evolve-first-run.json");
}
inline QString schemeName(int i) { return i == 1 ? "dark" : "light"; }
inline QString scaleName(QWidget *w) { return QString::number(w->devicePixelRatioF(), 'g', 3); }
inline void pump(int ms = 250) { QTest::qWait(ms); }
// The Theme menu's own actions (themeScheme1 = Dark, themeScheme2 = Light).
inline bool useScheme(Shell &shell, int i)
{
    auto *a = shell.findChild<QAction *>("themeScheme" + QString::number(i));
    if (a) a->trigger();
    pump(300);
    return a != nullptr;
}
inline QRect around(QWidget *in, const QList<QWidget *> &parts, int margin)
{
    QRect r;
    for (auto *w : parts)
        if (w && w->isVisible()) r |= QRect(w->mapTo(in, QPoint(0, 0)), w->size());
    return r.adjusted(-margin, -margin, margin, margin).intersected(in->rect());
}
// Floats a dock at a fixed logical size, so its grab shows the whole panel
// whatever room the window left it; restore() docks it again.
struct Floated {
    QDockWidget *dock = nullptr; bool wasFloating = false;
    explicit Floated(QDockWidget *d, QSize size) : dock(d)
    {
        if (!dock) return;
        wasFloating = dock->isFloating();
        dock->setFloating(true); dock->show(); dock->resize(size); dock->raise();
        pump(400);
    }
    ~Floated() { if (dock) { dock->setFloating(wasFloating); pump(150); } }
};
// Saves <surface>-<scheme>@<scale>.png for each surface into dir and returns the ribbon grab.
inline QImage capture(Shell &shell, const QString &dir, int scheme, const std::function<bool()> &ready, QStringList *saved)
{
    QDir().mkpath(dir);
    const QString tag = "-" + schemeName(scheme) + "@" + scaleName(&shell) + ".png";
    auto save = [&](const QString &name, const QPixmap &p) { if (!p.isNull() && p.save(dir + "/" + name + tag)) *saved << name + tag; };
    QImage ribbon;
    // Design: ribbon (reference) and the study card.
    shell.selectWorkspace(Shell::Workspace::Design); ready(); pump(400);
    if (shell.ribbon) { auto p = shell.ribbon->grab(); ribbon = p.toImage(); save("design-ribbon", p); }
    if (shell.designStudyDock) { shell.designStudyDock->show(); shell.designStudyDock->raise(); pump(300); }
    if (auto *card = shell.findChild<QWidget *>("designStudyCard"); card && card->isVisible()) save("design-study-card", card->grab());
    // Evolve: the Evolution panel and Stability > Perturb.
    shell.selectWorkspace(Shell::Workspace::Evolve); ready(); pump(300);
    if (auto *dock = shell.findChild<QDockWidget *>("evolution")) {
        shell.workspaceChrome->openPanel(dock); pump(300);
        save("evolution-panel", dock->grab());
    }
    Critical::runAction(shell, "stability.perturb"); pump(300);
    if (auto *dock = shell.findChild<QDockWidget *>("stabilityDock")) {
        { Floated f(dock, QSize(520, 640)); save("stability-perturb", dock->grab()); }
        dock->hide();
    }
    // A dialog: the production show_expr action form.
    if (auto *form = shell.openActionForm("display.show_expr")) {
        pump(300); save("dialog-show-expr", form->window()->grab()); form->window()->close(); pump(100);
    }
    // The tutorial player footer: on the lesson's first page, Start and Close.
    if (openLessonPanel(shell)) {
        pump(400);
        if (auto *dock = shell.findChild<QDockWidget *>("tutorialDock")) {
            Floated f(dock, QSize(380, 600));
            QList<QWidget *> parts;
            for (const char *n : {"tutorialStart", "tutorialResume", "tutorialBack", "tutorialContinue", "tutorialPause", "tutorialExit"}) parts << dock->findChild<QWidget *>(n);
            const QRect r = around(dock, parts, 6);
            if (!r.isEmpty()) save("tutorial-footer", dock->grab(r));
            save("tutorial-player", dock->grab());
        }
        shell.tutorial->close();
    }
    // The Editor find bar, with Replace shown.
    shell.selectWorkspace(Shell::Workspace::Editor); ready(); pump(300);
    if (auto *ws = shell.editorWorkspace) {
        ws->openFile(QFileInfo("fe/cube.fe").absoluteFilePath()); pump(300);
        ws->openFind(true); pump(300);
        if (auto *bar = shell.findChild<QWidget *>("ideFindBar"); bar && bar->isVisible()) save("editor-find-bar", bar->grab());
    }
    shell.selectWorkspace(Shell::Workspace::Evolve); ready(); pump(200);
    return ribbon;
}
}

// D-253 checks: (a) role coverage, (b) contrast, (c) one primary per surface,
// (d) icon and label adjacency, (e) Design ribbon pixel identity.
namespace ButtonRoleChecks {
inline bool reference(Shell &shell, QWidget *w)
{
    static const QSet<QString> names{"workspaceBar", "evolvePanelRail", "evolveRailSecondary", "evolveDrawer",
                                     "viewportHud", "ideActivity", "ribbonPage_Editor"};
    for (QWidget *p = w; p; p = p->parentWidget()) {
        if (p == shell.ribbon || names.contains(p->objectName()) || p->objectName().startsWith("ribbonGroup_Editor_")) return true;
    }
    return false;
}
inline QString role(QAbstractButton *b)
{
    const QString r = b->property("role").toString();
    return r.isEmpty() && b->property("primaryAction").toBool() ? QString("primary") : r;
}
inline QString describe(QAbstractButton *b)
{
    QString text = b->text(); text.replace('&', "");
    return QString("%1 '%2' (%3)").arg(b->metaObject()->className(), b->objectName().isEmpty() ? QString("<unnamed>") : b->objectName(), text);
}
// The surface a primary belongs to: its dock, else its window.
inline QWidget *surface(QWidget *w)
{
    for (QWidget *p = w; p; p = p->parentWidget())
        if (qobject_cast<QDockWidget *>(p) || p->isWindow()) return p;
    return w->window();
}
struct Measure { bool measured = false; double gap = 0, offset = 0, iconRow = 0; QRect icon, ink; QString why; };
inline QStringList &measureLog() { static QStringList lines; return lines; }
// Replaces the button's icon by its own icon box painted solid magenta (in
// every mode, so a disabled button is measured too), grabs, and finds the
// icon box and the label's ink box. Role icons are square glyph boxes padded
// on the label side (Theme::setRole); the box, not the stroke, is the icon's
// extent, as in the 6 px gap rule.
inline Measure measure(QAbstractButton *b)
{
    Measure m;
    const QIcon saved = b->icon();
    const qreal dpr = b->devicePixelRatioF();
    const QSize logical = b->iconSize();
    QImage box(logical * dpr, QImage::Format_ARGB32);
    box.fill(Qt::transparent);
    const bool trailing = b->layoutDirection() == Qt::RightToLeft;
    const int pad = qMax(0, logical.width() - logical.height());   // the label-side pad (Theme::setRole)
    const int from = trailing ? qRound(pad * dpr) : 0;
    const int to = trailing ? box.width() : box.width() - qRound(pad * dpr);
    for (int y = 0; y < box.height(); ++y)
        for (int x = from; x < to; ++x) box.setPixel(x, y, qRgba(255, 0, 255, 255));
    QPixmap solid = QPixmap::fromImage(box); solid.setDevicePixelRatio(dpr);
    QIcon probe;
    for (auto mode : {QIcon::Normal, QIcon::Disabled, QIcon::Active, QIcon::Selected})
        for (auto state : {QIcon::Off, QIcon::On}) probe.addPixmap(solid, mode, state);
    const bool blocked = b->blockSignals(true);
    b->setIcon(probe);
    const QImage g = b->grab().toImage().convertToFormat(QImage::Format_RGB32);
    b->setIcon(saved);
    b->blockSignals(blocked);
    const int inset = qRound(3 * dpr), w = g.width(), h = g.height();
    const QColor ground = g.pixelColor(inset, h / 2);
    QRect icon, ink;
    for (int y = inset; y < h - inset; ++y)
        for (int x = inset; x < w - inset; ++x) {
            const QColor c = g.pixelColor(x, y);
            if (c.red() > 200 && c.green() < 90 && c.blue() > 200) icon |= QRect(x, y, 1, 1);
            else if (std::abs(c.red() - ground.red()) + std::abs(c.green() - ground.green()) + std::abs(c.blue() - ground.blue()) > 90
                     && !(c.red() > 140 && c.blue() > 140 && c.green() < 110)) ink |= QRect(x, y, 1, 1);
        }
    if (icon.isEmpty() || ink.isEmpty()) { m.why = icon.isEmpty() ? "icon not found" : "label ink not found"; return m; }
    m.measured = true;
    m.icon = icon; m.ink = ink;
    m.gap = (trailing ? icon.left() - ink.right() - 1 : ink.left() - icon.right() - 1) / dpr;
    const QRect group = icon | ink;
    m.offset = (group.left() + group.right() + 1) / 2.0 / dpr - w / 2.0 / dpr;
    m.iconRow = (icon.top() + icon.bottom() + 1) / 2.0 / dpr - h / 2.0 / dpr;
    measureLog() << QString("%1 size %2x%3 iconSize %4x%5 dpr %6 icon %7,%8 %9x%10 ink %11,%12 %13x%14 gap %15 offset %16")
                        .arg(b->objectName()).arg(b->width()).arg(b->height()).arg(logical.width()).arg(logical.height()).arg(dpr)
                        .arg(icon.x()).arg(icon.y()).arg(icon.width()).arg(icon.height())
                        .arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height()).arg(m.gap).arg(m.offset);
    return m;
}
struct Tally { int buttons = 0, roles = 0, measured = 0; };
// Audits every visible button in every visible window; logs each failure once per sweep.
inline void audit(Shell &shell, const QString &where, const std::function<void(bool, const QString &)> &check, Tally &tally)
{
    QHash<QWidget *, QStringList> primaries;
    bool roles = true, adjacent = true;
    // A dialog is a top-level and also a child of the shell: each button once.
    QList<QAbstractButton *> buttons;
    QSet<QAbstractButton *> seen;
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (!top->isVisible()) continue;
        for (auto *b : top->findChildren<QAbstractButton *>())
            if (!seen.contains(b)) { seen.insert(b); buttons << b; }
    }
    {
        for (auto *b : buttons) {
            if (!b->isVisible() || b->width() <= 0 || b->objectName().startsWith("qt_") || reference(shell, b)) continue;
            const QString r = role(b);
            auto *push = qobject_cast<QPushButton *>(b);
            if (push) {
                ++tally.buttons;
                if (r.isEmpty()) { roles = false; check(false, where + ": (a) role on " + describe(b)); }
            }
            if (r.isEmpty()) continue;
            ++tally.roles;
            if (r == "primary") primaries[surface(b)] << describe(b);
            const bool iconOnly = b->property("iconOnly").toBool() || b->text().isEmpty();
            if (iconOnly || b->icon().isNull() || ((push && push->menu()) || (qobject_cast<QToolButton *>(b) && static_cast<QToolButton *>(b)->menu())) || b->property("compact").toBool()) continue;
            const Measure m = measure(b);
            if (!m.measured) { adjacent = false; check(false, where + ": (d) measurable icon and label on " + describe(b) + ": " + m.why); continue; }
            ++tally.measured;
            const bool listRow = b->property("listRow").toBool();
            const bool ok = m.gap >= 3 && m.gap <= 8 && std::abs(m.iconRow) <= 2 && (listRow || std::abs(m.offset) <= 2);
            if (!ok) {
                adjacent = false;
                check(false, QString("%1: (d) %2 gap %3 px, group offset %4 px, icon row %5 px")
                                 .arg(where, describe(b)).arg(m.gap, 0, 'f', 1).arg(listRow ? QString("n/a (list row)") : QString::number(m.offset, 'f', 1))
                                 .arg(m.iconRow, 0, 'f', 1));
            }
        }
    }
    bool single = true;
    for (auto it = primaries.cbegin(); it != primaries.cend(); ++it)
        if (it.value().size() > 1) { single = false; check(false, where + ": (c) one primary on " + it.key()->objectName() + ": " + it.value().join(", ")); }
    if (roles) check(true, where + ": (a) every visible QPushButton outside the reference surfaces carries a role");
    if (single) check(true, where + ": (c) at most one primary per surface");
    if (adjacent) check(true, where + ": (d) icon and label gap 3-8 px, group centred within 2 px");
}
inline void run(Shell &shell, const QString &directory, const QImage &ribbonDark, const QImage &ribbonLight,
                const std::function<bool()> &ready, const std::function<void(bool, const QString &)> &check)
{
    // (b) contrast of every enabled role text state.
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        QStringList low;
        for (const auto &p : Theme::roleTextPairs(scheme))
            if (Theme::contrast(p.ink, p.ground) < 4.5)
                low << QString("%1 %2 %3:1").arg(p.role, p.state).arg(Theme::contrast(p.ink, p.ground), 0, 'f', 2);
        check(low.isEmpty(), s + ": (b) every role text state >= 4.5:1" + (low.isEmpty() ? QString() : ": " + low.join("; ")));
    }
    // (e) Design ribbon against the capture taken with the pre-change build.
    // Every pixel must match except inside the strip's Apply and open Evolve
    // button: it is the primaryAction alias whose white-on-accent ink (2.9:1
    // in Dark) D-253 corrects; its box must keep the same place and size.
    const QString platform = QGuiApplication::platformName();
    QRect alias;
    if (auto *open = shell.ribbon ? shell.ribbon->findChild<QWidget *>("ribbonApplyOpenEvolve") : nullptr; open && !open->isHidden()) {
        const qreal dpr = shell.ribbon->devicePixelRatioF();
        const QRect r(open->mapTo(shell.ribbon, QPoint(0, 0)), open->size());
        alias = QRect(QPoint(qFloor(r.left() * dpr), qFloor(r.top() * dpr)), QPoint(qCeil((r.right() + 1) * dpr) - 1, qCeil((r.bottom() + 1) * dpr) - 1));
    }
    for (const auto &[scheme, image] : {std::pair{1, ribbonDark}, std::pair{2, ribbonLight}}) {
        const QString name = QString("design-ribbon-%1@%2.png").arg(ButtonRoleEvidence::schemeName(scheme), ButtonRoleEvidence::scaleName(&shell));
        const QString path = QFileInfo("planning/gui/validation/button-roles/baseline/" + platform + "/" + name).absoluteFilePath();
        QImage before(path);
        const QImage now = image.convertToFormat(QImage::Format_RGB32);
        int outside = 0, inside = 0;
        if (!before.isNull() && before.size() == now.size()) {
            before = before.convertToFormat(QImage::Format_RGB32);
            for (int y = 0; y < now.height(); ++y)
                for (int x = 0; x < now.width(); ++x)
                    if (before.pixel(x, y) != now.pixel(x, y)) ++(alias.contains(x, y) ? inside : outside);
        }
        // The alias box: its 1 px border ring is the accent in both builds.
        bool sameBox = alias.isEmpty();
        if (!alias.isEmpty() && !before.isNull() && before.size() == now.size()) {
            sameBox = true;
            for (int x = alias.left(); x <= alias.right(); ++x)
                for (int y : {alias.top(), alias.bottom()}) sameBox &= before.pixel(x, y) == now.pixel(x, y);
            for (int y = alias.top(); y <= alias.bottom(); ++y)
                for (int x : {alias.left(), alias.right()}) sameBox &= before.pixel(x, y) == now.pixel(x, y);
        }
        check(!before.isNull() && before.size() == now.size() && outside == 0 && sameBox,
              QString("(e) Design ribbon pixel-identical to the pre-change capture %1 outside the Apply and open Evolve ink (%2)")
                  .arg(platform + "/" + name,
                       before.isNull() ? QString("no baseline for this platform and scale")
                       : before.size() != now.size() ? QString("size %1x%2, was %3x%4").arg(now.width()).arg(now.height()).arg(before.width()).arg(before.height())
                       : QString("%1 pixels differ outside, %2 inside the alias button; its box %3").arg(outside).arg(inside).arg(sameBox ? "unchanged" : "changed")));
    }
    // (a), (c), (d) in every workspace and both schemes, with each Evolve panel opened in turn.
    Tally tally;
    for (int scheme : {1, 2}) {
        ButtonRoleEvidence::useScheme(shell, scheme);
        const QString s = ButtonRoleEvidence::schemeName(scheme);
        shell.selectWorkspace(Shell::Workspace::Evolve); ready(); ButtonRoleEvidence::pump(300);
        for (const QString &name : WorkspaceChrome::primaryPanels() + WorkspaceChrome::secondaryPanels())
            if (auto *dock = shell.findChild<QDockWidget *>(name)) {
                shell.workspaceChrome->openPanel(dock); ButtonRoleEvidence::pump(250);
                audit(shell, s + " Evolve/" + name, check, tally);
            }
        Critical::runAction(shell, "stability.perturb"); ButtonRoleEvidence::pump(250);
        if (auto *tabs = shell.findChild<QTabWidget *>("stabilityTabs"))
            for (int i = 0; i < tabs->count(); ++i) {
                tabs->setCurrentIndex(i); ButtonRoleEvidence::pump(150);
                audit(shell, s + " Evolve/stability/" + tabs->tabText(i), check, tally);
            }
        if (auto *dock = shell.findChild<QDockWidget *>("stabilityDock")) dock->hide();
        if (auto *form = shell.openActionForm("display.show_expr")) {
            ButtonRoleEvidence::pump(250); audit(shell, s + " dialog show_expr", check, tally); form->window()->close();
        }
        if (ButtonRoleEvidence::openLessonPanel(shell)) {
            ButtonRoleEvidence::pump(300); audit(shell, s + " tutorial player", check, tally);
            shell.tutorial->close();
        }
        shell.selectWorkspace(Shell::Workspace::Editor); ready(); ButtonRoleEvidence::pump(300);
        if (shell.editorWorkspace) { shell.editorWorkspace->openFind(true); ButtonRoleEvidence::pump(200); }
        audit(shell, s + " Editor", check, tally);
        shell.selectWorkspace(Shell::Workspace::Design); ready(); ButtonRoleEvidence::pump(400);
        for (QDockWidget *dock : {shell.designFluidDock, shell.designMeshDock, shell.designStudyDock, shell.designResultsDock})
            if (dock) { dock->show(); dock->raise(); ButtonRoleEvidence::pump(250); audit(shell, s + " Design/" + dock->objectName(), check, tally); }
    }
    check(tally.buttons > 40 && tally.roles > 40 && tally.measured > 20,
          QString("role audit covered %1 visible QPushButtons, %2 role buttons, %3 icon-and-label measurements")
              .arg(tally.buttons).arg(tally.roles).arg(tally.measured));
    QFile measured(directory + "/button-roles-measurements.txt");
    if (measured.open(QIODevice::WriteOnly | QIODevice::Text)) measured.write(measureLog().join('\n').toUtf8());
    QFile summary(directory + "/button-roles-tally.txt");
    if (summary.open(QIODevice::WriteOnly | QIODevice::Text))
        summary.write(QString("%1 %2 %3\n").arg(tally.buttons).arg(tally.roles).arg(tally.measured).toUtf8());
    shell.selectWorkspace(Shell::Workspace::Evolve); ready(); ButtonRoleEvidence::pump(200);
}
}

int verifyVisualStyles(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory); QFile file(directory+"/checks.txt");
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    auto check=[&](bool ok,const QString &text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();passed &=ok;};
    auto wait=[&](auto condition){QElapsedTimer t;t.start();while(!condition()&&!engine.failed&&t.elapsed()<120000)QTest::qWait(10);return condition()&&!engine.failed;};
    // History saves the state after a command, so the engine is ready and then
    // busy again: a command sent in that gap was refused (FIX-097).
    auto ready=[&]{return Verify::settled(shell,engine,120000);};
    auto run=[&](const QString &cmd){return shell.dispatch(cmd,"Visual styles verification")&&ready();};
    auto &v=*shell.viewport;
    auto load=[&](const QString &path){const auto generation=engine.stateGeneration;return shell.openModel(QFileInfo(path).absoluteFilePath())&&ready()&&wait([&]{return engine.stateGeneration>generation;})&&run("showq");};
    auto frame=[&]{QTest::qWait(30);return v.grabFramebuffer().convertToFormat(QImage::Format_RGB32);};
    auto sample=[&](const QImage &im,const double *point){QPointF px;if(!v.projectPoint(point,&px))return QColor();const auto dpr=v.devicePixelRatioF();const QPoint p=(px*dpr).toPoint();return im.rect().contains(p)?im.pixelColor(p):QColor();};
    auto nearEdge=[&](const QImage &im,const double *point,QColor expected){QPointF px;if(!v.projectPoint(point,&px))return false;const QPoint p=(px*v.devicePixelRatioF()).toPoint();for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){const QPoint q=p+QPoint(x,y);if(im.rect().contains(q)){const auto c=im.pixelColor(q);if(std::abs(c.red()-expected.red())+std::abs(c.green()-expected.green())+std::abs(c.blue()-expected.blue())<15)return true;}}return false;};
    auto flatCamera=[&]{v.camera.setIdentity(4);v.fit();ready();};
    auto faceCamera=[&](const Snapshot::Facet &f){double n[3];for(int k=0;k<3;++k){int a=(k+1)%3,b=(k+2)%3;n[k]=(f.point[1][a]-f.point[0][a])*(f.point[2][b]-f.point[0][b])-(f.point[1][b]-f.point[0][b])*(f.point[2][a]-f.point[0][a]);}v.standardView(n);ready();};
    auto centre=[](const Snapshot::Facet &f,double p[3]){for(int k=0;k<3;++k)p[k]=(f.point[0][k]+f.point[1][k]+f.point[2][k])/3;};
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0&&shell.frameGeometry().bottom()<0,"native window exposed off desktop");
    const auto gpu=v.renderer.toLower();check(v.isValid()&&v.failure.isEmpty()&&!gpu.isEmpty()&&!gpu.contains("software")&&!gpu.contains("llvmpipe")&&!gpu.contains("gdi generic"),"real hardware graphics");
    log<<"DPR "<<v.devicePixelRatioF()<<'\n';
    log<<"renderer "<<v.renderer<<"\nOpenGL "<<v.version<<'\n';
    check(ready()&&v.hasSnapshot(),"real cube snapshot ready");
    {   // D-253 button roles: captures, then checks (a)-(e); the dock layout and scheme are put back.
        QHash<QDockWidget *,bool> docks;for(auto *d:shell.findChildren<QDockWidget *>())docks.insert(d,d->isVisible());
        const int scheme=shell.property("themeScheme").toInt();
        QStringList saved;const std::function<bool()> settled=[&]{return ready();};
        ButtonRoleEvidence::useScheme(shell,1);const QImage ribbonDark=ButtonRoleEvidence::capture(shell,directory+"/button-roles",1,settled,&saved);
        ButtonRoleEvidence::useScheme(shell,2);const QImage ribbonLight=ButtonRoleEvidence::capture(shell,directory+"/button-roles",2,settled,&saved);
        check(saved.size()==16,QString("button-role captures saved (%1 of 16): ").arg(saved.size())+saved.join(", "));
        ButtonRoleChecks::run(shell,directory,ribbonDark,ribbonLight,settled,check);
        ButtonRoleEvidence::useScheme(shell,scheme);
        for(auto it=docks.cbegin();it!=docks.cend();++it)if(it.key()->isVisible()!=it.value())it.key()->setVisible(it.value());
        QTest::qWait(300);check(ready()&&v.hasSnapshot(),"layout and scheme restored after the button-role checks");
    }
    if(!v.hasSnapshot())return 1;
    // Baseline precedes changes to layout or mesh. Never rewrite the VP1 file.
    QFile baselineSize("planning/viewport/validation/VP1-baseline/probes.json");baselineSize.open(QIODevice::ReadOnly);
    const auto target=QJsonDocument::fromJson(baselineSize.readAll()).object();
    const QSize oldMinimum=v.minimumSize(),oldMaximum=v.maximumSize(),oldShell=shell.size();
    v.setFixedSize(qRound(target["width"].toInt()/v.devicePixelRatioF()),qRound(target["height"].toInt()/v.devicePixelRatioF()));
    QTest::qWait(100);
    v.setPresentation(ViewPresentation::legacy());flatCamera();const auto legacy=frame();
    QFile baseline("planning/viewport/validation/VP1-baseline/probes.json");
    check(baseline.open(QIODevice::ReadOnly),"VP1 baseline exists");
    const auto base=QJsonDocument::fromJson(baseline.readAll()).object();int equal=0,total=0;
    for(auto item:base.value("probes").toArray()){auto p=item.toObject();QPoint at(p["x"].toInt(),p["y"].toInt());++total;if(legacy.rect().contains(at)&&legacy.pixelColor(at).name()==p["rgb"].toString())++equal;}
    log<<"baseline framebuffer "<<legacy.width()<<'x'<<legacy.height()<<" probes "<<equal<<'/'<<total<<'\n';
    check(legacy.width()==base["width"].toInt()&&legacy.height()==base["height"].toInt()&&total>0&&equal==total,"Legacy matches every VP1 baseline probe");
    legacy.save(directory+"/legacy.png");
    v.setMinimumSize(oldMinimum);v.setMaximumSize(oldMaximum);shell.resize(oldShell);QTest::qWait(100);
    shell.displayDock->show();shell.displayDock->raise();QTest::qWait(100);
    auto *styles=shell.findChild<QComboBox *>("presentationStyle");auto *lights=shell.findChild<QComboBox *>("presentationLighting");
    check(styles&&lights,"production style and lighting controls exist");
    auto select=[&](QComboBox *combo,int index){if(!combo)return;combo->setCurrentIndex(index);QMetaObject::invokeMethod(combo,"activated",Q_ARG(int,index));};
    // D-275 Task 10: a HUD style change shows on the Display panel in the same turn.
    if(auto *hudStyle=v.findChild<QAction *>("viewport.style_3")) {
        const int before=styles?styles->currentIndex():-1;
        hudStyle->trigger();
        check(styles && styles->currentIndex()==3 && v.presentation.style==ViewPresentation::Style::Wireframe,
              "HUD style change reaches the Display panel in the same turn");
        if(styles && before>=0) select(styles,before);
    } else check(false,"HUD style action viewport.style_3 exists");
    auto option=[&](const QString &name,bool on){frame();QTest::qWait(80);auto *box=shell.findChild<QCheckBox *>(name);if(box&&box->isChecked()!=on)box->click();check(box&&box->isChecked()==on,name+" production control");};
    auto p=ViewPresentation::legacy();p.animate=false;v.setPresentation(p);flatCamera();
    const double fill[3]={1,.31,.61},edge[3]={1,.5,.5};
    const auto authority=engine.geometryBytes;const auto history=shell.historyRecords.size();
    using S=ViewPresentation::Style;using L=ViewPresentation::Lighting;
    for(auto light:{L::Legacy,L::Studio})for(auto style:{S::Engine,S::Shaded,S::ShadedEdges,S::Wireframe,S::HiddenLine}) {
        select(styles,int(style));select(lights,int(light));const auto im=frame();
        const QString name=styleName(style)+(light==L::Legacy?" Legacy":" Studio");
        const auto colour=sample(im,fill);log<<name<<" fill "<<colour.name()<<" edges "<<v.paintedSegments()<<" triangles "<<v.paintedTriangles()<<'\n';
        if(style==S::Wireframe)check(v.paintedTriangles()==0&&colour==QColor("#141924"),name+" background at interior");
        else if(style==S::HiddenLine)check(colour==Theme::tokens(Theme::current()).viewportBottom,name+" unlit background fill");
        else check(v.paintedTriangles()>0&&colour!=QColor("#141924"),name+" fill interior present");
        if(style==S::Shaded)check(v.paintedSegments()==0&&!nearEdge(im,edge,Qt::black),name+" no regular edge pixel");
        else check(v.paintedSegments()>0&&nearEdge(im,edge,Qt::black),name+" regular edge pixel present");
        im.save(directory+"/"+QString(name).replace(' ','-')+".png");
    }
    check(v.renderEvidence().studioFailure.isEmpty(),"Studio shader linked with no fallback");
    check(engine.geometryBytes==authority&&shell.historyRecords.size()==history,"local styles and lighting leave engine and History unchanged");
    p=ViewPresentation::studio();p.animate=false;v.setPresentation(p);frame();
    const auto grad=frame();const auto top=grad.pixelColor(grad.width()/2,5),bottom=grad.pixelColor(grad.width()/2,grad.height()-5);
    check(top.lightness()>bottom.lightness()+10,"Studio gradient runs from brighter top to darker bottom");
    option("presentationGradientbackground",false);const auto solid=frame();
    check(solid.pixelColor(solid.width()/2,5)==QColor("#141924")&&solid.pixelColor(solid.width()/2,solid.height()-5)==QColor("#141924"),"gradient control restores exact flat background");
    // Engine hidden_surface off is no longer reachable: 2.70a removed the H key.
    // Rear tessellation spokes lie inside the front silhouette, away from its spokes.
    check(run("vertex[1].y := 0.2; showq"),"rear-edge fixture deforms only the rear vertex through engine");
    double rear[3]={0,.35,.25};p=v.presentation;p.style=S::Wireframe;v.setPresentation(p);const auto wire=frame();
    p.style=S::HiddenLine;v.setPresentation(p);const auto hidden=frame();
    log<<"rear wire "<<sample(wire,rear).name()<<" hidden "<<sample(hidden,rear).name()<<'\n';
    check(nearEdge(wire,rear,Qt::black)&&sample(hidden,rear)==Theme::tokens(Theme::current()).viewportBottom,"Hidden line occludes a rear edge behind the front face");
    // Production show_expr form, with exact dispatched text recorded in History.
    check(load("fe/cube.fe"),"undeformed cube for show predicate");flatCamera();
    shell.openActionForm("display.show_expr");ActionForm *form=nullptr;for(auto *child:shell.children())if(auto *candidate=dynamic_cast<ActionForm *>(child))form=candidate;
    check(form&&form->isVisible(),"existing Display show_expr form opens");
    if(form){form->setValue("element","facets");form->setValue("predicate","id <= 6");const auto cmd=form->command();auto *button=form->findChild<QPushButton *>("runButton");if(button)button->click();const bool settled=ready();QString lastCommand;for(auto i=shell.historyRecords.size();i-->0;)if(shell.historyRecords.at(i).kind!=CommandHistory::Kind::SavedState){lastCommand=shell.historyRecords.at(i).command;break;}
        check(settled&&lastCommand==cmd,"show_expr facet where id <= 6 dispatched through production form"+(lastCommand==cmd?QString():" (last command row: "+lastCommand+")"));}
    // Isolate an excluded engine facet to avoid confusing another face seen through it.
    Snapshot::Facet excluded{};bool haveExcluded=false;for(auto &f:v.snapshot().facets)if(f.color==EvolverDisplay::unshown){excluded=f;haveExcluded=true;break;}
    check(haveExcluded,"show predicate publishes UNSHOWN facet");
    if(haveExcluded){faceCamera(excluded);double at[3];centre(excluded,at);
        // The opposite side is also excluded with this predicate; log the probe explicitly.
        for(auto style:{S::Engine,S::Shaded,S::ShadedEdges,S::Wireframe,S::HiddenLine}){select(styles,int(style));auto im=frame();check(sample(im,at)==QColor("#141924"),styleName(style)+" hidden-facet interior is not filled");}
    }
    check(load("fe/cube.fe")&&run("set facet[1] color red; shading off"),"engine facet 1 red with shading off");
    auto facet1=v.snapshot().facets.first();faceCamera(facet1);double at[3];centre(facet1,at);
    for(auto style:{S::Engine,S::Shaded,S::ShadedEdges})for(auto light:{L::Legacy,L::Studio}){select(styles,int(style));select(lights,int(light));auto c=sample(frame(),at);check(c.red()>c.green()+80&&c.red()>c.blue()+80,styleName(style)+" engine red colour and shading off, lighting "+QString::number(int(light)));}
    select(styles,int(S::HiddenLine));check(sample(frame(),at)==Theme::tokens(Theme::current()).viewportBottom,"Hidden line intentionally uses unlit background colour");
    check(run("interp_normals on; backcull on; showq"),"engine interpolation and culling enabled");
    for(auto style:{S::Engine,S::Shaded,S::ShadedEdges,S::Wireframe,S::HiddenLine})for(auto light:{L::Legacy,L::Studio}) {
        select(styles,int(style));select(lights,int(light));frame();
        bool normals=true;int offset=0;const auto &buffer=v.renderEvidence().fillVertices();
        if(style!=S::Wireframe)for(const auto &f:v.snapshot().facets) {
            bool published=false;for(auto &normal:f.normal)for(double x:normal)published |=x!=0;
            if(f.color==EvolverDisplay::clear||f.color==EvolverDisplay::unshown)continue;
            if(published)for(int i=0;i<3;++i)for(int k=0;k<3;++k)normals &=std::abs(buffer.value(offset+i*10+k+3)-f.normal[i][k])<1e-6;
            offset+=30;if(f.backColor!=f.color&&f.backColor!=EvolverDisplay::clear)offset+=30;
        }
        check(v.display().backcull&&v.display().interpNormals&&normals,styleName(style)+" published interpolation/culling retained, lighting "+QString::number(int(light)));
    }
    check(run("interp_normals off; backcull off; showq"),"engine interpolation and culling restored");
    // CLEAR, backcull and interpolation are tested independently of style routing.
    check(run("set facets color clear; set edges color clear"),"CLEAR engine fixture");
    for(auto style:{S::Engine,S::Shaded,S::ShadedEdges,S::Wireframe,S::HiddenLine}){select(styles,int(style));frame();check(v.paintedTriangles()==0&&v.paintedSegments()==0,styleName(style)+" CLEAR never drawn");}
    struct ClassSample {QString path;RenderRules::EdgeClass expected;};
    for(auto item:QList<ClassSample>{{"fe/mound.fe",RenderRules::EdgeClass::Constraint},{"fe/cat.fe",RenderRules::EdgeClass::Boundary},{"fe/phelanc.fe",RenderRules::EdgeClass::Triple}}) {
        check(load(item.path),item.path+" loaded");p=ViewPresentation::studio();p.animate=false;p.style=S::Shaded;v.setPresentation(p);option("presentationEdgeclasses",true);frame();
        for(auto i=v.renderEvidence().classCounts.cbegin();i!=v.renderEvidence().classCounts.cend();++i)log<<item.path<<' '<<RenderRules::edgeClassName(i.key())<<" segments "<<i.value()<<'\n';
        int count=v.renderEvidence().classCounts.value(item.expected);
        if(!count&&item.expected==RenderRules::EdgeClass::Constraint) {
            log<<"NOTE mound.fe initially publishes no constraint class; substitute mound.fe after g 1\n";
            check(run("g 1; showq"),"mound.fe constraint substitute evolves once in engine");frame();count=v.renderEvidence().classCounts.value(item.expected);
            log<<"mound.fe (g 1) constraint segments "<<count<<'\n';
            if(!count) {
                check(load("fe/octa.fe"),"octa.fe alternative edge-class sample loads");frame();
                for(auto i=v.renderEvidence().classCounts.cbegin();i!=v.renderEvidence().classCounts.cend();++i)
                    log<<"octa.fe alternative "<<RenderRules::edgeClassName(i.key())<<" segments "<<i.value()<<'\n';
                count=v.renderEvidence().classCounts.value(item.expected);
                log<<"octa.fe alternative constraint segments "<<count<<'\n';
            }
        }
        if(!count&&item.expected==RenderRules::EdgeClass::Boundary){
            log<<"NOTE cat.fe's fixed bits take priority over boundary; substitute cat.fe with engine fixed edges unset\n";
            check(run("unset edges fixed"),"cat.fe substitute removes fixed priority via engine");frame();count=v.renderEvidence().classCounts.value(item.expected);
            log<<"cat.fe (unset edges fixed) boundary segments "<<count<<'\n';
        }
        check(count>0&&v.paintedSegments()>0,item.path+" emphasized "+RenderRules::edgeClassName(item.expected)+" segments");
        frame().save(directory+"/classes-"+QFileInfo(item.path).baseName()+".png");
    }
    check(load("fe/cube.fe")&&run("shading off"),"orientation fixture");p=ViewPresentation::legacy();p.animate=false;p.style=S::Shaded;v.setPresentation(p);facet1=v.snapshot().facets.first();faceCamera(facet1);centre(facet1,at);option("presentationOrientationtint",true);const auto tintBefore=sample(frame(),at);
    check(run("reverse_orientation facet[1]"),"facet 1 reversed through dispatcher");const auto tintAfter=sample(frame(),at);
    log<<"orientation before "<<tintBefore.name()<<" after "<<tintAfter.name()<<'\n';
    const auto &tokens=Theme::tokens(Theme::current());check((tintBefore==tokens.frontTint&&tintAfter==tokens.backTint)||(tintBefore==tokens.backTint&&tintAfter==tokens.frontTint),"orientation reversal swaps exact front/back tint");
    option("presentationOrientationtint",false);check(sample(frame(),at)!=tintAfter,"turning tint off restores engine colour");
    // Shared centre for the real quad's tessellation; test emitted coordinates.
    check(load("fe/quad.fe")&&run("quadratic; showq"),"quad quadratic engine tessellation loads");p=ViewPresentation::legacy();p.style=S::Shaded;p.animate=false;v.setPresentation(p);frame();const auto before=v.renderEvidence().fillVertices();
    auto *shrink=shell.findChild<QDoubleSpinBox *>("presentationShrink");check(shrink!=nullptr,"production shrink control");if(shrink)shrink->setValue(.2);frame();const auto after=v.renderEvidence().fillVertices();
    double shared[3]={0,0,0};int corners=0;const auto id=v.snapshot().facets.first().facetId;int grouped=0;
    for(auto &f:v.snapshot().facets)if(f.facetId==id){++grouped;for(auto &point:f.point){for(int k=0;k<3;++k)shared[k]+=point[k];++corners;}}
    for(auto &x:shared)x/=corners;
    bool sharedShrink=before.size()==after.size()&&grouped>1;
    int offset=0;for(auto &f:v.snapshot().facets){if(f.color==EvolverDisplay::clear||f.color==EvolverDisplay::unshown)continue;
        if(f.facetId==id){double oldCentre[3]={0,0,0},newCentre[3]={0,0,0};for(int j=0;j<3;++j)for(int k=0;k<3;++k){double expected=shared[k]+.8*(f.point[j][k]-shared[k]);sharedShrink &=std::abs(after[offset+j*10+k]-expected)<1e-6;oldCentre[k]+=before[offset+j*10+k]/3;newCentre[k]+=after[offset+j*10+k]/3;}
            log<<"quad facet "<<id<<" triangle centre before "<<oldCentre[0]<<','<<oldCentre[1]<<','<<oldCentre[2]<<" after "<<newCentre[0]<<','<<newCentre[1]<<','<<newCentre[2]<<'\n';}
        offset+=30;if(f.backColor!=f.color&&f.backColor!=EvolverDisplay::clear)offset+=30;
    }
    check(sharedShrink,"tessellated quad shrinks toward one source facet centre");
    option("presentationVertexmarkers",true);frame();QSet<QPair<quint64,qint32>> ids;for(auto &f:v.snapshot().facets)for(auto id:f.vertexId)if(id)ids.insert({id,f.transformIndex});
    check(v.renderEvidence().paintedPoints()==ids.size(),"one vertex marker per published identity and transform");
    check(load("fe/cube.fe")&&run("set facets color blue; set facet[1] color red; shading off"),"X-ray coloured overlapping fixture");p=ViewPresentation::legacy();p.style=S::Shaded;p.animate=false;v.setPresentation(p);facet1=v.snapshot().facets.first();faceCamera(facet1);centre(facet1,at);
    // View from the opposite side: red facet is behind the opaque blue one.
    v.orbit(360,0);v.commitCamera();ready();const auto opaque=sample(frame(),at);option("presentationXray",true);const auto transparent=sample(frame(),at);
    log<<"X-ray opaque "<<opaque.name()<<" transparent "<<transparent.name()<<'\n';
    check(opaque.blue()>opaque.red()+100&&transparent.red()>opaque.red()+10&&transparent!=opaque,"rear red facet visible through blue front in X-ray");
    // Sorting is checked at rest, and a real drag defers it until release.
    auto sorted=[&]{float last=-INFINITY;bool ok=true;const auto &verts=v.renderEvidence().fillVertices();for(int i=0;i<verts.size();i+=30){QVector3D c;for(int j=0;j<3;++j)c+=QVector3D(verts[i+j*10],verts[i+j*10+1],verts[i+j*10+2])/3;float x=(v.camera.modelView()*QVector4D(c,1)).x();ok &=x>=last-1e-6;last=x;}return ok;};
    check(sorted(),"X-ray triangles sorted ascending view-space x at rest");
    QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,QPoint(300,300));QTest::mouseMove(&v,QPoint(360,320));frame();QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,QPoint(360,320));ready();frame();check(sorted(),"X-ray sorted after real drag ends");
    // Grid pixels below the model and spacing in both HUD and Display text.
    option("presentationXray",false);option("presentationGroundgrid",true);v.orbit(30,25);v.commitCamera();ready();auto grid=frame();
    double low[3],high[3],extent=0;v.snapshot().bounds(low,high);for(int k=0;k<3;++k)extent=qMax(extent,high[k]-low[k]);
    check(v.renderEvidence().gridSegments()>0&&std::abs(v.renderEvidence().gridStep-RenderRules::gridSpacing(extent))<1e-12&&v.presentationNotice().contains(QString::number(RenderRules::gridSpacing(extent))),"grid lines and exact spacing text");
    bool gridPixel=false;
    for(int side=0;side<4 && !gridPixel;++side)for(int tick=-4;tick<=14 && !gridPixel;++tick) {
        double point[3]={tick*.1,side%2?1.3:-.3,low[2]};
        if(side>=2)std::swap(point[0],point[1]);
        gridPixel=nearEdge(grid,point,tokens.gridMajor)||nearEdge(grid,point,tokens.gridMinor);
        if(gridPixel)log<<"grid visible probe "<<point[0]<<','<<point[1]<<','<<point[2]<<'\n';
    }
    check(gridPixel,"grid pixel outside cube at minimum Z");grid.save(directory+"/grid.png");
    // Two real white faces with controlled model orientation, same material.
    check(load("fe/cube.fe")&&run("set facets color white; shading on"),"Studio light direction fixture");p=ViewPresentation::studio();p.style=S::Shaded;p.animate=false;p.gradientBackground=false;v.setPresentation(p);flatCamera();v.orbit(50,-35);v.commitCamera();ready();auto studio=frame();
    double maxKey=-2,minKey=2,upperBrightness=0,lowerBrightness=0;QVector3D upperNormal,lowerNormal;
    const auto normalMatrix=v.camera.axisRotation()*v.camera.modelView();
    const auto key=QVector3D(-.4f,-.5f,.75f).normalized();
    for(auto &f:v.snapshot().facets) {
        double c[3];centre(f,c);QPointF px,a,b,d;
        if(!v.projectPoint(c,&px)||!v.projectPoint(f.point[0],&a)||!v.projectPoint(f.point[1],&b)||!v.projectPoint(f.point[2],&d))continue;
        const auto hit=v.pickAt(px.toPoint());if(!hit.hit||hit.id!=f.facetId)continue;
        QVector3D ab(f.point[1][0]-f.point[0][0],f.point[1][1]-f.point[0][1],f.point[1][2]-f.point[0][2]);
        QVector3D ac(f.point[2][0]-f.point[0][0],f.point[2][1]-f.point[0][1],f.point[2][2]-f.point[0][2]);
        auto n=(normalMatrix*QVector4D(QVector3D::crossProduct(ab,ac),0)).toVector3D().normalized();
        const double winding=(b.x()-a.x())*(d.y()-a.y())-(b.y()-a.y())*(d.x()-a.x());
        if(winding>0)n=-n; // OpenGL CCW, framebuffer Y increases downward.
        const double facing=QVector3D::dotProduct(n,key),brightness=sample(studio,c).red();
        log<<"Studio visible facet "<<f.facetId<<" eye normal "<<n.x()<<','<<n.y()<<','<<n.z()<<" key dot "<<facing<<" brightness "<<brightness<<'\n';
        if(facing>maxKey){maxKey=facing;upperBrightness=brightness;upperNormal=n;}
        if(facing<minKey){minKey=facing;lowerBrightness=brightness;lowerNormal=n;}
    }
    log<<"Studio upper-left normal "<<upperNormal.x()<<','<<upperNormal.y()<<','<<upperNormal.z()<<" brightness "<<upperBrightness
       <<" lower-right normal "<<lowerNormal.x()<<','<<lowerNormal.y()<<','<<lowerNormal.z()<<" brightness "<<lowerBrightness<<'\n';
    check(maxKey>minKey+.1&&upperBrightness>lowerBrightness+20&&upperNormal.x()<lowerNormal.x()&&upperNormal.y()<lowerNormal.y(),"Studio upper-left facing facet brighter than lower-right facing facet");
    // D-137 fixture and phase-22 loop, pinned Studio + Shaded with edges.
    check(load("fe/cube.fe")&&run("'r'; 'r'; 'r'; 'r'"),"6144 facet model prepared");
    auto benchmark=[&](int count,double floor){check(run("showq"),QString::number(count)+" displayed");p=ViewPresentation::studio();p.style=S::ShadedEdges;p.animate=false;v.setPresentation(p);QTest::qWait(300);int frames=v.frames;QElapsedTimer t;t.start();while(t.elapsed()<3000){v.orbit(4,1);QTest::qWait(1);}double fps=(v.frames-frames)/(t.nsecsElapsed()/1e9);
        log<<"Studio ShadedEdges model facets "<<engine.stateValues["counts"].toObject()["facets"].toString()<<" published facets "<<v.snapshot().facets.size()<<" truncated "<<v.snapshot().truncated<<" fps "<<fps<<" floor "<<floor<<'\n';
        check(engine.stateValues["counts"].toObject()["facets"].toString().toInt()==count&&fps>=floor,QString::number(count)+" orbit frame-rate floor");v.commitCamera();ready();};
    benchmark(6144,60);{const bool sent=shell.dispatch("'r'; 'r'","Visual styles verification");const bool settled=sent&&ready();const auto tail=shell.transcript->toPlainText().split('\n').mid(qMax(0,int(shell.transcript->toPlainText().count('\n'))-3));
        if(!settled)log<<"98304 refine: sent "<<sent<<" ready "<<engine.ready<<" busy "<<engine.busy()<<" failed "<<engine.failed<<" prompt "<<engine.inputContext()<<" transcript tail "<<tail.join(" | ")<<'\n';
        check(settled,"98304 facet model prepared");}benchmark(98304,30);
    check(v.failure.isEmpty(),"no OpenGL errors after all styles and passes");return passed?0:1;
}
