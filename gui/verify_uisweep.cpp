// UI sweep (planning/gui/validation/ui-sweep/): a systematic bug hunt over
// every control a user can reach in the running Shell.
//
// --verify-ui-sweep DIR exercises, in three states (no model; fe/cube.fe
// loaded; a fluid design template open in Design), every registry QAction,
// every other menu item, the viewport context menu and every interactive
// widget shown in the main window (buttons, check boxes, combo boxes, spin
// boxes, line edits and tabs, which covers the toolbars, ribbon and docks).
// Each control is fired as a user would fire it, by its own signal path:
// QAction::trigger, QAbstractButton::click, a combo index plus `activated`,
// a spin box step, typed text plus editingFinished, a tab change. No QTest
// mouse function and no QCursor call is used, so the user's cursor never
// moves; new windows are shown without activation and placed off the desktop
// (main.cpp's VerificationWindows), and modal dialogs are recorded and
// rejected. A generated ActionForm is accepted with its defaults (file paths
// redirected into DIR), because that is what its OK button does.
//
// After each control the route checks: the GUI is still running (a crash ends
// the process; progress.txt names the control in flight), the engine is still
// alive, no error banner or engine error was raised, no critical message box
// opened, a registry action's enabled state agrees with Actions::availability
// over the engine's published capability map, a disabled control exposes a
// reason, and every command that reached the engine went out through
// Shell::dispatch (it is in History) and is well formed (no unsubstituted
// {placeholder}, no bare redefinable letter at the main prompt, balanced
// quotes). External launches are trapped by QDesktopServices URL handlers and
// recorded, the clipboard is restored after each control, and a short
// denylist of controls that quit the GUI or launch an external process is
// listed with its reasons as SKIP rows.
//
// --monkey SEED --steps N instead fires N seeded random valid controls,
// including Design Undo, open and close of models and designs and engine
// restarts. On the first failure it replays the sequence from a fresh start
// and removes steps one at a time while the same failure still reproduces,
// and writes the minimal replayable sequence to monkey-minimal.txt.
//
// checks.txt has one row per control and state: PASS, FAIL or SKIP, then the
// state, the control identity and the detail, and a summary count.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "feedback.h"
#include "shell.h"
#include "verify_workspacecommon.h"
#include "fluid/templates.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabBar>
#include <QTextBrowser>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <functional>
#include <memory>

namespace {

QString clean(QString text)
{
    text.replace('\t',' ').replace('\n',' ').replace('\r',' ');
    text.remove('&');
    return text.simplified();
}

// QDesktopServices hands a URL to a registered handler by invoking a slot by
// name. The GUI builds without moc, so an existing Qt slot is borrowed:
// QTextBrowser::setSource(QUrl) calls the virtual doSetSource, overridden here
// to record the URL instead of loading it. Nothing reaches the desktop.
class UrlTrap : public QTextBrowser
{
public:
    QStringList urls;
protected:
    void doSetSource(const QUrl &url,QTextDocument::ResourceType) override { urls << url.toString(); }
};

// New top-level windows are shown without activation, so a dialog opened by a
// control never takes the foreground from the user.
class QuietWindows : public QObject
{
protected:
    bool eventFilter(QObject *object,QEvent *event) override
    {
        if(event->type()==QEvent::Show || event->type()==QEvent::Polish)
            if(auto w=qobject_cast<QWidget *>(object); w && w->isWindow())
                w->setAttribute(Qt::WA_ShowWithoutActivating);
        return false;
    }
};

// Top-level windows as guarded pointers: rejecting or accepting one can
// delete another (WA_DeleteOnClose) while the list is being walked.
QList<QPointer<QWidget>> topLevels()
{
    QList<QPointer<QWidget>> list;
    for(auto w : QApplication::topLevelWidgets()) list << QPointer<QWidget>(w);
    return list;
}

QString widgetPath(const QObject *object)
{
    QStringList parts;
    for(auto o=object;o;o=o->parent()) {
        if(o->inherits("QMainWindow")) break;
        QString name=o->objectName();
        if(name.isEmpty() || name.startsWith("qt_")) continue;
        parts.prepend(name);
    }
    return parts.join('/');
}

bool shown(const QWidget *w)
{
    return w && w->isVisible() && w->window() && w->window()->isVisible() && !w->visibleRegion().isEmpty();
}

QString widgetLabel(QWidget *w)
{
    QString text;
    if(auto b=qobject_cast<QAbstractButton *>(w)) text=b->text();
    if(text.isEmpty()) text=w->accessibleName();
    if(text.isEmpty()) text=w->toolTip().section('\n',0,0);
    if(text.isEmpty()) if(auto l=qobject_cast<QLineEdit *>(w)) text=l->placeholderText();
    if(text.isEmpty()) if(auto c=qobject_cast<QComboBox *>(w)) text=c->currentText();
    return clean(text).left(48);
}

// A disabled control must say why: a tooltip, status tip or accessible
// description that is more than its own label.
QString disabledReason(QWidget *w)
{
    const QString label=widgetLabel(w);
    for(const QString &t : {w->toolTip(),w->statusTip(),w->accessibleDescription(),w->whatsThis()})
        if(!clean(t).isEmpty() && clean(t)!=label) return clean(t);
    return QString();
}

QString actionReason(QAction *a)
{
    const QString label=clean(a->text());
    for(const QString &t : {a->toolTip(),a->statusTip(),a->whatsThis()})
        if(!clean(t).isEmpty() && clean(t)!=label) return clean(t);
    return QString();
}

// Words that describe what a registry action does rather than why it is
// unavailable (actionshell.cpp sets them for design.* and stability.*).
bool descriptiveOnly(const QString &tip)
{
    return tip.startsWith("Edits the local Design document") || tip.startsWith("Opens the Stability tools")
        || tip.startsWith("Opens the Convergence monitor") || tip.startsWith("Sends the engine command")
        || tip.startsWith("Opens a form;");
}

struct Control {
    QString kind,id;                 // the row's identity
    std::function<bool()> fire;      // false: the control vanished before firing
    QString skip;                    // non-empty: denylisted, with this reason
    bool enabled=true;
    QString reason;                  // the disabled control's explanation
    QString capabilityProblem;       // registry: enabled state vs capability map
};

struct Outcome {
    QStringList opened,critical,sent,history,errors,urls,notes;
    QString banner,engineState,formNote;
    bool engineAlive=true,bypass=false;
    QStringList malformed,bypassed;
};

class Sweep {
public:
    Sweep(Shell &s,const QDir &o,QTextStream &l) : shell(s),out(o),log(l) {}

    Shell &shell;
    QDir out;
    QTextStream &log;
    QFile dialogsFile,progressFile;
    QTextStream dialogs;
    QString state;          // empty, cube, fluid
    int workspace=0;        // the state's workspace
    int pass=0,fail=0,skip=0;
    QMap<QString,int> rootCounts;
    UrlTrap trap;
    Engine *hooked=nullptr;
    QStringList sentNow;
    QString pendingChunks;
    QSet<QWidget *> baseline;
    QStringList opened,critical;
    QTimer dismiss;
    bool formsLive=true;
    QString cubePath;
    QString templateResource,templateTitle;
    int designBase=0;
    int restarts=0,reloads=0,knownFailures=0;
    QJsonValue cubeCounts;
    int dispatchedSinceFresh=0;

    Engine *engine() const { return shell.engine; }

    void row(const QString &verdict,const QString &id,const QString &detail)
    {
        log<<verdict<<' '<<state<<' '<<id<<(detail.isEmpty()?QString():" | "+detail)<<'\n';
        log.flush();
        if(verdict=="PASS") ++pass; else if(verdict=="FAIL") ++fail; else ++skip;
    }

    template<class F> bool wait(F condition,int limit)
    {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(20);
        return condition();
    }

    bool alive() const { auto e=engine(); return e && !e->failed && !e->finished; }
    bool idle() const
    {
        auto e=engine();
        if(!e || e->failed || e->finished) return true;
        // Waiting at any prompt (file_name, graphics, a menu) is settled: the
        // engine is asking the user, not working.
        if(!e->inputContext().isEmpty()) return true;
        return e->ready && !e->busy();
    }
    bool modelPresent() const { auto e=engine(); return e && e->stateValues.value("model_present").toBool(); }

    void hook()
    {
        if(hooked==engine() || !engine()) return;
        hooked=engine();
        hooked->controlSent=[this](const QJsonObject &frame) {
            const QString type=frame.value("message_type").toString();
            const auto payload=frame.value("payload").toObject();
            if(type=="submit_input") {
                pendingChunks+=payload.value("text").toString();
                if(payload.value("final").toBool()) { sentNow << "main\t"+pendingChunks; pendingChunks.clear(); }
            } else if(type=="prompt_reply")
                sentNow << payload.value("input_context").toString()+"\t"+payload.value("text").toString();
        };
    }

    void startDismissing()
    {
        baseline.clear();
        for(auto w : QApplication::topLevelWidgets()) if(w->isVisible()) baseline.insert(w);
        opened.clear(); critical.clear();
        dismiss.start();
    }

    void recordDialogControls(QWidget *w,const QString &who,const QString &control)
    {
        QStringList names;
        for(auto c : w->findChildren<QWidget *>()) {
            if(!(qobject_cast<QAbstractButton *>(c) || qobject_cast<QComboBox *>(c) ||
                 qobject_cast<QAbstractSpinBox *>(c) || qobject_cast<QLineEdit *>(c))) continue;
            if(!c->isVisibleTo(w)) continue;
            names << QString::fromLatin1(c->metaObject()->className())+(c->isEnabled()?"":"(disabled)")+":"+widgetLabel(c);
        }
        dialogs<<state<<'\t'<<control<<'\t'<<who<<'\t'<<names.size()<<'\t'<<names.join("; ")<<'\n';
        dialogs.flush();
    }

    QString currentControl;

    void sweepWindows()
    {
        for(const auto &guard : topLevels()) {
            QWidget *w=guard.data();
            if(!w || w==&shell || !w->isVisible() || baseline.contains(w)) continue;
            if(qobject_cast<QDockWidget *>(w)) continue;
            const QString cls=QString::fromLatin1(w->metaObject()->className());
            if(cls=="QTipLabel" || cls.startsWith("QComboBox") || cls=="QCalendarPopup") continue;
            if(formsLive && w->objectName().startsWith("actionForm_")) continue;
            QString who=cls+":"+w->objectName()+" \""+clean(w->windowTitle())+"\"";
            if(auto box=qobject_cast<QMessageBox *>(w)) {
                who+=" ["+clean(box->text()).left(200)+"]";
                if(box->icon()==QMessageBox::Critical) critical << who;
            }
            opened << who;
            baseline.insert(w);
            recordDialogControls(w,who,currentControl);
            if(auto m=qobject_cast<QMenu *>(w)) m->close();
            else if(auto d=qobject_cast<QDialog *>(w)) d->reject();
            else w->close();
        }
    }

    // Accept each ActionForm the control opened with its defaults, as its OK
    // button would; file paths that need not exist are redirected into DIR.
    QString handleForms()
    {
        QStringList notes;
        for(const auto &top : topLevels()) {
            QWidget *w=top.data();
            if(!w || !w->isVisible() || baseline.contains(w) || !w->objectName().startsWith("actionForm_")) continue;
            baseline.insert(w);
            auto form=dynamic_cast<ActionForm *>(w);
            const QString id=w->objectName().mid(QString("actionForm_").size());
            recordDialogControls(w,"ActionForm:"+id,currentControl);
            if(!form) { w->close(); continue; }
            if(auto spec=Actions::find(id)) {
                for(const auto &p : spec->parameters)
                    if(p.kind==ParamSpec::FilePath && !p.mustExist && !p.directory) {
                        QDir().mkpath(out.filePath("files"));
                        form->setValue(p.id,QDir::fromNativeSeparators(out.filePath("files/"+id+"-"+p.id+".out")));
                    }
                form->refresh();
            }
            QPointer<QWidget> guard(w);
            QPushButton *ok=nullptr;
            if(auto box=w->findChild<QDialogButtonBox *>())
                for(auto b : box->buttons()) {
                    const auto role=box->buttonRole(b);
                    if(role==QDialogButtonBox::AcceptRole || role==QDialogButtonBox::YesRole || role==QDialogButtonBox::ApplyRole) {
                        ok=qobject_cast<QPushButton *>(b); break;
                    }
                }
            if(ok && ok->isEnabled()) {
                notes << "form "+id+" accepted: "+clean(form->command()).left(120);
                ok->click();
            } else {
                QString why;
                for(auto l : w->findChildren<QLabel *>())
                    if(l->isVisibleTo(w) && l->objectName().contains("error",Qt::CaseInsensitive)) why=clean(l->text());
                notes << "form "+id+" OK disabled"+(why.isEmpty()?QString():": "+why.left(120));
            }
            QTest::qWait(60);
            if(guard && guard->isVisible()) {
                if(auto d=qobject_cast<QDialog *>(guard.data())) d->reject(); else guard->close();
            }
        }
        return notes.join("; ");
    }

    QString settleEngine(QStringList *notes)
    {
        QTest::qWait(80);
        if(!wait([&] { return idle(); },20000)) {
            notes->append("still busy after 20 s; Stop requested");
            shell.requestStop();
            if(!wait([&] { return idle(); },20000)) return "busy";
        }
        auto e=engine();
        if(!e) return "none";
        if(e->failed || e->finished) return "dead";
        const QString ctx=e->inputContext();
        if(!ctx.isEmpty() && ctx!="file_name") return "prompt:"+ctx;
        return "idle";
    }

    static bool wellFormed(const QString &context,const QString &text,QString *why)
    {
        const QString t=text.trimmed();
        static const QRegularExpression placeholder(R"(\{[a-z_][a-z0-9_]*\})");
        if(context=="main" && t.isEmpty()) { *why="empty command"; return false; }
        if(placeholder.match(t).hasMatch()) { *why="unsubstituted placeholder "+placeholder.match(t).captured(); return false; }
        if(context=="main" && QRegularExpression("^[A-Za-z]$").match(t).hasMatch()) { *why="bare redefinable letter"; return false; }
        int quotes=0;
        for(int i=0;i<t.size();++i) {
            if(t[i]=='\\') { ++i; continue; }
            if(t[i]=='"') ++quotes;
        }
        if(quotes%2) { *why="unbalanced quotes"; return false; }
        return true;
    }

    // Fire one control and check everything after it.
    Outcome exercise(const Control &c)
    {
        Outcome o;
        currentControl=c.kind+":"+c.id;
        {
            progressFile.resize(0); progressFile.seek(0);
            progressFile.write((state+" "+currentControl+"\n").toUtf8()); progressFile.flush();
        }
        if(shell.errorBanner && shell.errorBanner->open()) shell.errorBanner->dismiss();
        hook();
        sentNow.clear(); pendingChunks.clear(); trap.urls.clear();
        const int historyBefore=shell.historyRecords.size();
        auto clip=QApplication::clipboard();
        std::unique_ptr<QMimeData> savedClip(new QMimeData);
        if(auto m=clip->mimeData()) for(const auto &f : m->formats()) savedClip->setData(f,m->data(f));
        const QString clipText=clip->text();
        startDismissing();
        formsLive=true;
        const bool fired=c.fire();
        QTest::qWait(120);
        o.formNote=handleForms();
        formsLive=false;
        QTest::qWait(60);
        o.engineState=settleEngine(&o.notes);
        sweepWindows();
        dismiss.stop();
        o.opened=opened; o.critical=critical; o.urls=trap.urls;
        if(!fired) o.notes << "control vanished before firing";
        hook();
        o.engineAlive=alive();
        if(shell.errorBanner && shell.errorBanner->open()) {
            o.banner=clean(shell.errorBanner->label?shell.errorBanner->label->text():shell.errorBanner->command());
            shell.errorBanner->dismiss();
        }
        QStringList commands;
        for(int i=historyBefore;i<shell.historyRecords.size();++i) {
            const auto &h=shell.historyRecords[i];
            commands << h.command;
            o.history << h.command;
            if(h.outcome=="error") o.errors << h.command;
        }
        for(const auto &s : sentNow) {
            const QString context=s.section('\t',0,0),text=s.section('\t',1);
            o.sent << text;
            QString why;
            if(!wellFormed(context,text,&why)) o.malformed << why+": "+text.left(80);
            if(!commands.contains(text)) {
                // D-030: the shell's own display request after a model load
                // (shell.cpp) is the one documented submission outside
                // dispatch; anything else bypassed History.
                if(text=="autodisplay on") o.notes << "internal autodisplay on (D-030)";
                else o.bypassed << text.left(80);
            }
        }
        dispatchedSinceFresh+=o.sent.size();
        if(clip->text()!=clipText) { clip->setMimeData(savedClip.release()); o.notes << "clipboard restored"; }
        return o;
    }

    void report(const Control &c,const Outcome &o)
    {
        const QString id=c.kind+":"+c.id;
        QStringList problems,detail;
        if(!c.capabilityProblem.isEmpty()) problems << c.capabilityProblem;
        if(!o.engineAlive) problems << "engine died";
        if(!o.banner.isEmpty()) problems << "error banner: "+o.banner.left(160);
        for(const auto &e : o.errors) problems << "engine error: "+e.left(80);
        for(const auto &m : o.critical) problems << "critical dialog: "+m;
        for(const auto &m : o.malformed) problems << "malformed: "+m;
        for(const auto &b : o.bypassed) problems << "bypassed Shell::dispatch: "+b;
        if(o.engineState=="busy") problems << "engine stuck busy";
        // Every swept control runs with its form defaults (small counts), so
        // one that keeps the engine busy for 20 s and needs Stop has left the
        // engine waiting on something the user cannot see.
        else if(o.notes.contains("still busy after 20 s; Stop requested")) problems << "engine busy 20 s until Stop";
        if(!o.sent.isEmpty()) detail << "sent "+QString::number(o.sent.size())+": "+o.sent.first().left(60);
        if(!o.opened.isEmpty()) detail << "opened "+o.opened.join(", ").left(200);
        if(!o.urls.isEmpty()) detail << "external URL trapped: "+o.urls.join(", ").left(120);
        if(!o.formNote.isEmpty()) detail << o.formNote;
        if(o.engineState.startsWith("prompt:")) detail << "left engine at "+o.engineState;
        detail << o.notes;
        row(problems.isEmpty()?"PASS":"FAIL",id,(problems+detail).join("; "));
        // Triage evidence: the console's last lines after a failing control.
        if(!problems.isEmpty() && shell.transcript) {
            QFile f(out.filePath("failures.txt"));
            if(f.open(QIODevice::Append|QIODevice::Text)) {
                const auto lines=shell.transcript->toPlainText().split('\n');
                f.write(("== "+state+" "+id+"\n"+lines.mid(qMax(0,lines.size()-14)).join('\n')+"\n").toUtf8());
            }
        }
    }

    // Triage aids: EVOLVER_UI_SWEEP_ONLY limits the sweep to controls whose
    // "kind:id" matches the regular expression; EVOLVER_UI_SWEEP_STATES lists
    // the states to run (empty,cube,fluid). Neither is set in the batch.
    QRegularExpression only;
    bool selected(const Control &c) const
    {
        return only.pattern().isEmpty() || only.match(c.kind+":"+c.id).hasMatch();
    }

    void run(const Control &c)
    {
        if(!selected(c)) return;
        if(!c.skip.isEmpty()) { row("SKIP",c.kind+":"+c.id,c.skip); return; }
        if(!c.enabled) {
            QStringList problems;
            if(!c.capabilityProblem.isEmpty()) problems << c.capabilityProblem;
            if(c.reason.isEmpty()) problems << "disabled without a reason";
            row(problems.isEmpty()?"PASS":"FAIL",c.kind+":"+c.id,
                problems.isEmpty()?"disabled: "+c.reason.left(140):problems.join("; "));
            return;
        }
        // Each editor control gets independent input. In particular, Insert
        // Constraint leaves an unfinished declaration for Run selection and
        // Apply if we carry its edit into the next check.
        QPointer<Ide::FeEditor> editor=workspace==1 && shell.editorWorkspace
            ?shell.editorWorkspace->currentEditor():nullptr;
        const QString before=editor?editor->text():QString();
        const bool modified=editor && editor->isModified();
        QElapsedTimer t; t.start();
        auto o=exercise(c);
        o.notes << QString("%1 ms").arg(t.elapsed());
        report(c,o);
        if(editor && shell.editorWorkspace->currentEditor()==editor && editor->text()!=before) {
            editor->setText(before);
            editor->setModified(modified);
        }
        restore(o);
    }

    // ---- states ----------------------------------------------------------
    bool restartEngine(bool loadCube)
    {
        ++restarts;
        if(!shell.restartRequested) return false;
        shell.restartRequested();
        hook();
        if(!wait([&] { return engine() && (engine()->inputContext()=="file_name" || engine()->ready || engine()->failed); },20000))
            return false;
        dispatchedSinceFresh=0;
        if(!loadCube) return alive();
        return loadModel();
    }

    bool loadModel()
    {
        ++reloads;
        if(!alive()) return false;
        const quint64 before=engine()->geometrySnapshot;
        if(!shell.openModel(cubePath,"UI sweep")) return false;
        const bool ok=wait([&] { return idle() && modelPresent() && engine()->geometrySnapshot>before; },20000);
        QTest::qWait(150);
        return ok;
    }

    bool openTemplate()
    {
        QString why;
        shell.designUndo.setClean();
        if(!shell.newDesignFromTemplate(templateResource,&why)) { log<<"template failed: "<<why<<'\n'; return false; }
        WorkspaceEvidence::settle(shell,2);
        QTest::qWait(300);
        designBase=shell.designUndo.index();
        shell.designUndo.setClean();
        return true;
    }

    void restore(const Outcome &o)
    {
        if(!shell.sketchEditing.isEmpty()) shell.finishSketch();
        if(state=="fluid") {
            if(shell.designUndo.index()!=designBase && shell.designUndo.count()>=designBase)
                shell.designUndo.setIndex(designBase);
        }
        const bool atPrompt=o.engineState.startsWith("prompt:") || o.engineState=="busy";
        // A failed command can leave engine state half changed; the next
        // control starts from a fresh engine so one error is not reported
        // again as the next control's error.
        const bool errored=!o.errors.isEmpty() || !o.banner.isEmpty();
        if(!alive() || atPrompt || errored) restartEngine(state=="cube");
        else if(state=="empty" && modelPresent()) restartEngine(false);
        else if(state=="cube") {
            if(!modelPresent() || engine()->stateValues.value("counts")!=cubeCounts || dispatchedSinceFresh>60)
                restartEngine(true);
        }
        if(WorkspaceEvidence::current(shell)!=workspace) WorkspaceEvidence::quietSwitch(shell,workspace);
        if(state=="fluid" && (shell.designUndo.count()<designBase || shell.design.name!=templateTitleName))
            openTemplate();
        QApplication::processEvents();
    }
    QString templateTitleName;

    // ---- enumeration -----------------------------------------------------
    QStringList denyReason(const QString &id,const QString &text)
    {
        static const QMap<QString,QString> registry{
            {"session.quit","quits the engine session (File > Quit); the sweep would lose its engine"},
            {"session.system","runs an operating-system command"},
            {"session.shell","starts an operating-system shell from the engine"},
            {"export.geomview_8","launches the external geomview program"},
            {"export.geomview_9","launches the external geomview program"},
            {"export.geomview_A","launches the external geomview program"},
            {"export.geomview_B","launches the external geomview program"},
            {"export.geomview_C","launches the external geomview program"},
        };
        if(registry.contains(id)) return {registry.value(id)};
        const QString t=clean(text);
        if(QRegularExpression("^(Exit|Quit|Quit Evolver|Close window)$",QRegularExpression::CaseInsensitiveOption).match(t).hasMatch())
            return {"closes the GUI"};
        return {};
    }

    QList<Control> registryControls()
    {
        QList<Control> list;
        const auto values=shell.publishedValues();
        const bool have=shell.haveEngineState();
        for(const auto &spec : Actions::all()) {
            auto a=shell.findChild<QAction *>("action_"+spec.id);
            if(!a) continue;
            Control c; c.kind="action"; c.id=spec.id;
            QPointer<QAction> p(a);
            c.fire=[p] { if(!p) return false; p->trigger(); return true; };
            c.enabled=a->isEnabled();
            const auto status=Actions::availability(spec,values,have);
            if(status.usable()!=a->isEnabled())
                c.capabilityProblem=QString("enabled=%1 but capability map says %2 (%3)")
                    .arg(a->isEnabled()?"yes":"no",status.usable()?"available":"unavailable",clean(status.explanation).left(80));
            if(!c.enabled) {
                c.reason=actionReason(a);
                if(descriptiveOnly(c.reason)) c.reason.clear();
            }
            const auto deny=denyReason(spec.id,a->text());
            if(!deny.isEmpty()) c.skip=deny.first();
            list << c;
        }
        return list;
    }

    void walkMenu(QMenu *menu,const QString &path,QSet<QMenu *> &seen,QList<QPair<QString,QPointer<QAction>>> &found)
    {
        if(!menu || seen.contains(menu)) return;
        seen.insert(menu);
        emit menu->aboutToShow();
        for(auto a : menu->actions()) {
            if(a->isSeparator() || !a->isVisible()) continue;
            const QString here=path+" > "+clean(a->text());
            if(a->menu()) { walkMenu(a->menu(),here,seen,found); continue; }
            found << qMakePair(here,QPointer<QAction>(a));
        }
        emit menu->aboutToHide();
    }

    QList<Control> menuControls()
    {
        QList<Control> list;
        QSet<QMenu *> seen;
        QList<QPair<QString,QPointer<QAction>>> found;
        for(auto a : shell.menuBar()->actions())
            if(a->menu() && a->isVisible()) walkMenu(a->menu(),clean(a->text()),seen,found);
        QSet<QString> ids;
        for(const auto &[path,a] : found) {
            if(!a || a->objectName().startsWith("action_")) continue;   // registry rows run above
            Control c; c.kind="menu"; c.id=path;
            if(ids.contains(c.id)) continue;
            ids.insert(c.id);
            QPointer<QAction> p=a;
            c.fire=[p] { if(!p) return false; p->trigger(); return true; };
            c.enabled=a->isEnabled();
            if(!c.enabled) c.reason=actionReason(a);
            // A disabled placeholder entry such as "No saved views" states
            // its own condition; its text is the reason.
            if(!c.enabled && c.reason.isEmpty() && clean(a->text()).startsWith("No "))
                c.reason="placeholder: "+clean(a->text());
            const auto deny=denyReason(QString(),a->text());
            if(!deny.isEmpty()) c.skip=deny.first();
            list << c;
        }
        return list;
    }

    bool inMainWindow(QWidget *w)
    {
        if(!w || w->window()!=&shell || !shown(w)) return false;
        for(auto p=w;p;p=p->parentWidget()) {
            if(qobject_cast<QMenu *>(p)) return false;
            if(p==shell.viewport) return false;
        }
        return true;
    }

    QList<Control> widgetControls()
    {
        QList<Control> list;
        QMap<QString,int> seenIds;
        auto identity=[&](QWidget *w) {
            QString id=widgetPath(w->parentWidget())+"/"+(w->objectName().isEmpty()?QString::fromLatin1(w->metaObject()->className()):w->objectName())
                +"["+widgetLabel(w)+"]";
            const int n=seenIds[id]++;
            return n?id+"#"+QString::number(n+1):id;
        };
        for(auto w : shell.findChildren<QWidget *>()) {
            if(!inMainWindow(w)) continue;
            QPointer<QWidget> p(w);
            Control c;
            c.enabled=w->isEnabled();
            if(!c.enabled) c.reason=disabledReason(w);
            if(auto b=qobject_cast<QAbstractButton *>(w)) {
                // Tool buttons that only carry a QAction already swept as an
                // action still run here: the button is its own entry point.
                if(qobject_cast<QTabBar *>(w->parentWidget())) continue;   // tab close buttons
                c.kind=b->isCheckable()?"toggle":"button";
                c.id=identity(w);
                const bool checkable=b->isCheckable();
                c.fire=[this,p,checkable] {
                    auto button=qobject_cast<QAbstractButton *>(p.data());
                    if(!button || !button->isEnabled()) return false;
                    button->click();
                    // A toggle is put back the way the user found it.
                    if(checkable) {
                        QTest::qWait(120); handleForms(); QTest::qWait(30);
                        if(p && button->isEnabled() && button->isVisible()) button->click();
                    }
                    return true;
                };
                const auto deny=denyReason(QString(),b->text());
                if(!deny.isEmpty()) c.skip=deny.first();
            } else if(auto box=qobject_cast<QComboBox *>(w)) {
                if(box->count()<2 && !box->isEditable()) continue;
                c.kind="combo"; c.id=identity(w);
                c.fire=[p] {
                    auto combo=qobject_cast<QComboBox *>(p.data());
                    if(!combo || combo->count()<1) return false;
                    const int was=combo->currentIndex();
                    const int next=(was+1)%combo->count();
                    combo->setCurrentIndex(next); emit combo->activated(next);
                    QTest::qWait(150);
                    if(p && combo->isEnabled() && combo->currentIndex()!=was && was>=0 && was<combo->count()) {
                        combo->setCurrentIndex(was); emit combo->activated(was);
                    }
                    return true;
                };
            } else if(auto spin=qobject_cast<QAbstractSpinBox *>(w)) {
                if(spin->isReadOnly()) continue;
                c.kind="spin"; c.id=identity(w);
                c.fire=[p] {
                    auto s=qobject_cast<QAbstractSpinBox *>(p.data());
                    if(!s) return false;
                    s->stepBy(1); emit s->editingFinished();
                    QTest::qWait(150);
                    if(p && s->isEnabled()) { s->stepBy(-1); emit s->editingFinished(); }
                    return true;
                };
            } else if(auto edit=qobject_cast<QLineEdit *>(w)) {
                if(edit->isReadOnly() || qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget())) continue;
                c.kind="edit"; c.id=identity(w);
                c.fire=[p] {
                    auto e=qobject_cast<QLineEdit *>(p.data());
                    if(!e) return false;
                    const QString was=e->text();
                    // A plausible user edit: append a digit and leave the field.
                    e->end(false); e->insert("1"); emit e->editingFinished();
                    QTest::qWait(150);
                    if(p && e->isEnabled() && !e->isReadOnly() && e->text()!=was) { e->setText(was); emit e->editingFinished(); }
                    return true;
                };
            } else if(auto bar=qobject_cast<QTabBar *>(w)) {
                if(bar->count()<2) continue;
                c.kind="tabs"; c.id=identity(w);
                c.fire=[p] {
                    auto t=qobject_cast<QTabBar *>(p.data());
                    if(!t) return false;
                    const int was=t->currentIndex();
                    for(int i=0;i<t->count() && p;++i) if(t->isTabEnabled(i)) { t->setCurrentIndex(i); QTest::qWait(60); }
                    if(p && was>=0 && was<t->count()) t->setCurrentIndex(was);
                    return true;
                };
            } else continue;
            list << c;
        }
        return list;
    }

    // The viewport context menu, opened on empty space and on a picked
    // element, each entry chosen with a synthetic Return on the menu.
    QList<Control> contextControls()
    {
        QList<Control> list;
        if(!shell.viewport || !shown(shell.viewport)) return list;
        const QPoint corner(8,shell.viewport->height()-8);
        const QPoint centre=shell.viewport->rect().center();
        for(const auto &[where,pixel] : {qMakePair(QString("empty"),corner),qMakePair(QString("centre"),centre)}) {
            struct Seen { QStringList entries,reasons; QList<bool> enabled; };
            auto seen=std::make_shared<Seen>();
            QPointer<Shell> owner(&shell);
            QTimer::singleShot(250,&shell,[seen,owner] {
                if(!owner) return;
                if(auto m=owner->contextMenu.data()) {
                    for(auto a : m->actions()) {
                        if(a->isSeparator() || !a->isVisible() || a->menu()) continue;
                        seen->entries << clean(a->text()); seen->enabled << a->isEnabled(); seen->reasons << actionReason(a);
                    }
                    m->close();
                }
            });
            const QPoint at=pixel;
            shell.showViewportContextMenu(at,shell.viewport->mapToGlobal(at));
            QTest::qWait(400);
            const auto &entries=seen->entries; const auto &enabled=seen->enabled; const auto &reasons=seen->reasons;
            for(int i=0;i<entries.size();++i) {
                Control c; c.kind="context"; c.id="viewport "+where+" > "+entries[i];
                c.enabled=enabled[i]; c.reason=reasons[i];
                const QString text=entries[i];
                c.fire=[this,at,text] {
                    auto chosen=std::make_shared<bool>(false);
                    QPointer<Shell> owner(&shell);
                    QTimer::singleShot(250,&shell,[chosen,owner,text] {
                        if(!owner) return;
                        auto m=owner->contextMenu.data();
                        if(!m) return;
                        for(auto a : m->actions())
                            if(clean(a->text())==text && a->isEnabled()) {
                                m->setActiveAction(a);
                                QKeyEvent press(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                                QApplication::sendEvent(m,&press);
                                *chosen=true; break;
                            }
                        if(!*chosen && m) m->close();
                    });
                    shell.showViewportContextMenu(at,shell.viewport->mapToGlobal(at));
                    QTest::qWait(400);
                    return *chosen;
                };
                list << c;
            }
        }
        return list;
    }

    void sweepState()
    {
        log<<"STATE "<<state<<" workspace "<<WorkspaceEvidence::names().value(workspace)<<'\n';
        const auto registry=registryControls();
        for(const auto &c : registry) run(c);
        const auto menus=menuControls();
        for(const auto &c : menus) run(c);
        if(state=="cube") for(const auto &c : contextControls()) run(c);
        // Widgets of every workspace reachable in this state.
        for(int ws : (state=="fluid"?QList<int>{2}:QList<int>{0,1,2})) {
            const int was=workspace;
            workspace=ws;
            WorkspaceEvidence::quietSwitch(shell,ws);
            QTest::qWait(200);
            const auto widgets=widgetControls();
            log<<"MEASURED "<<state<<" "<<WorkspaceEvidence::names().value(ws)<<" widgets "<<widgets.size()<<'\n';
            for(const auto &c : widgets) {
                // Pointers die when a panel rebuilds; such a control is
                // reported as vanished rather than guessed at.
                run(c);
            }
            workspace=was;
            WorkspaceEvidence::quietSwitch(shell,was);
        }
    }

    // ---- monkey mode -----------------------------------------------------
    struct Step { QString kind,id; };
    QList<Control> monkeyPool()
    {
        QList<Control> pool;
        for(const auto &c : registryControls()) if(c.enabled && c.skip.isEmpty()) pool << c;
        for(const auto &c : menuControls()) if(c.enabled && c.skip.isEmpty()) pool << c;
        for(const auto &c : widgetControls()) if(c.enabled && c.skip.isEmpty()) pool << c;
        auto special=[&](const QString &id,std::function<bool()> f) { Control c; c.kind="special"; c.id=id; c.fire=f; pool << c; };
        special("design-undo",[this] { shell.stepDesignUndo(false); return true; });
        special("design-redo",[this] { shell.stepDesignUndo(true); return true; });
        special("open-cube",[this] { return idle() && shell.openModel(cubePath,"UI sweep monkey"); });
        special("open-template",[this] { QString why; return shell.newDesignFromTemplate(templateResource,&why); });
        special("close-model",[this] { return restartEngine(false); });
        special("restart-engine",[this] { return restartEngine(false); });
        for(int ws=0;ws<3;++ws) special("workspace-"+WorkspaceEvidence::names().value(ws),[this,ws] { return WorkspaceEvidence::quietSwitch(shell,ws); });
        return pool;
    }

    QString failureSignature(const Outcome &o,const Control &c)
    {
        QStringList s;
        if(!o.engineAlive) s << "engine died";
        if(!o.banner.isEmpty()) s << "banner";
        if(!o.errors.isEmpty()) s << "engine error";
        if(!o.critical.isEmpty()) s << "critical dialog";
        if(!o.malformed.isEmpty()) s << "malformed";
        if(!o.bypassed.isEmpty()) s << "bypassed";
        if(o.engineState=="busy") s << "stuck";
        if(s.isEmpty()) return QString();
        return c.kind+":"+c.id+" -> "+s.join(",");
    }

    // Reset to the monkey's fixed start: fresh engine, no model, a fresh
    // template design, Evolve workspace.
    void freshStart()
    {
        state="monkey";
        restartEngine(false);
        shell.designUndo.setClean();
        openTemplate();
        shell.designUndo.setClean();
        workspace=0;
        WorkspaceEvidence::quietSwitch(shell,0);
        QTest::qWait(200);
    }

    // Replays steps by identity; returns the failure signature of the last
    // step (empty when the sequence no longer fails there).
    QString replay(const QList<Step> &steps,const QString &want)
    {
        freshStart();
        for(int i=0;i<steps.size();++i) {
            Control match;
            bool found=false;
            for(const auto &c : monkeyPool()) if(c.kind==steps[i].kind && c.id==steps[i].id) { match=c; found=true; break; }
            if(!found) continue;
            workspace=WorkspaceEvidence::current(shell);
            const auto o=exercise(match);
            const QString sig=failureSignature(o,match);
            if(!sig.isEmpty()) return sig==want?sig:QString();
            if(!alive()) restartEngine(false);
        }
        return QString();
    }

    int monkey(quint64 seed,int steps)
    {
        QFile seqFile(out.filePath("monkey.txt"));
        seqFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream seq(&seqFile);
        QRandomGenerator random(seed);
        freshStart();
        QList<Step> done;
        QString failure;
        for(int i=0;i<steps && failure.isEmpty();++i) {
            const auto pool=monkeyPool();
            if(pool.isEmpty()) break;
            const auto &c=pool.at(random.bounded(pool.size()));
            workspace=WorkspaceEvidence::current(shell);
            done << Step{c.kind,c.id};
            seq<<i<<'\t'<<WorkspaceEvidence::names().value(workspace)<<'\t'<<c.kind<<'\t'<<c.id<<'\n'; seq.flush();
            const auto o=exercise(c);
            report(c,o);
            failure=failureSignature(o,c);
            // EVOLVER_UI_SWEEP_KNOWN: failures of an already-triaged open
            // class (bugs.md) stay FAIL rows above, but the walk goes on from
            // a fresh engine so one known item does not end the exploration.
            const QRegularExpression known(qEnvironmentVariable("EVOLVER_UI_SWEEP_KNOWN"));
            if(!failure.isEmpty() && !known.pattern().isEmpty() && known.match(failure).hasMatch()) {
                seq<<"#\tknown failure, continuing: "<<failure<<'\n';
                ++knownFailures;
                failure.clear();
                restartEngine(false);
            }
            if(!alive() && failure.isEmpty()) restartEngine(false);
        }
        log<<"MEASURED monkey seed "<<seed<<" steps "<<done.size()<<" known failures passed "<<knownFailures<<'\n';
        if(failure.isEmpty()) {
            row(knownFailures?"FAIL":"PASS","monkey:seed-"+QString::number(seed),QString::number(done.size())+" steps; "+
                (knownFailures?QString::number(knownFailures)+" known open failures, no new failure":QString("no failure")));
            return knownFailures?1:0;
        }
        // Minimise: drop one step at a time (never the failing last one)
        // while the same failure still reproduces from a fresh start.
        QList<Step> minimal=done;
        const QString reproduced=replay(minimal,failure);
        if(reproduced.isEmpty()) {
            row("FAIL","monkey:seed-"+QString::number(seed),failure+" (did not reproduce on replay; full sequence in monkey.txt)");
            return 1;
        }
        for(int i=minimal.size()-2;i>=0;--i) {
            auto trial=minimal; trial.removeAt(i);
            if(!replay(trial,failure).isEmpty()) minimal=trial;
        }
        QFile minFile(out.filePath("monkey-minimal.txt"));
        if(minFile.open(QIODevice::WriteOnly|QIODevice::Text)) {
            QTextStream m(&minFile);
            m<<"# seed "<<seed<<" failure "<<failure<<"\n# replay from: fresh engine, no model, template "<<templateTitle<<", Evolve workspace\n";
            for(const auto &s : minimal) m<<s.kind<<'\t'<<s.id<<'\n';
        }
        row("FAIL","monkey:seed-"+QString::number(seed),failure+"; minimal sequence "+QString::number(minimal.size())+" steps in monkey-minimal.txt");
        return 1;
    }
};

}

int verifyUiSweep(Shell &shell,Engine &,const QString &directory,quint64 seed,int steps)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    Sweep sweep(shell,out,log);
    sweep.dialogsFile.setFileName(out.filePath("dialogs.tsv"));
    sweep.dialogsFile.open(QIODevice::WriteOnly|QIODevice::Text);
    sweep.dialogs.setDevice(&sweep.dialogsFile);
    sweep.dialogs<<"state\tcontrol\tdialog\tcontrols\tlist\n";
    sweep.progressFile.setFileName(out.filePath("progress.txt"));
    sweep.progressFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QuietWindows quiet;
    qApp->installEventFilter(&quiet);
    for(const char *scheme : {"http","https","file","mailto","ftp"})
        QDesktopServices::setUrlHandler(scheme,&sweep.trap,"setSource");
    sweep.dismiss.setInterval(40);
    QObject::connect(&sweep.dismiss,&QTimer::timeout,&shell,[&sweep] { sweep.sweepWindows(); });
    sweep.cubePath=QDir(shell.engine->workingDirectory()).absoluteFilePath("fe/cube.fe");
    const auto library=Fluid::templateLibrary();
    if(!library.isEmpty()) {
        sweep.templateResource=library.first().resource;
        sweep.templateTitle=library.first().title;
        QString why;
        if(auto d=Fluid::loadTemplate(sweep.templateResource,&why)) sweep.templateTitleName=d->name;
    }
    sweep.only.setPattern(qEnvironmentVariable("EVOLVER_UI_SWEEP_ONLY"));
    const QStringList states=qEnvironmentVariable("EVOLVER_UI_SWEEP_STATES","empty,cube,fluid").split(',');
    if(!sweep.only.pattern().isEmpty() || states.size()<3)
        log<<"FILTER only="<<sweep.only.pattern()<<" states="<<states.join(',')<<'\n';
    QElapsedTimer clock; clock.start();
    int setupFailures=0;
    auto setup=[&](bool ok,const QString &what) {
        log<<(ok?"PASS ":"FAIL ")<<"setup "<<what<<'\n'; log.flush();
        if(ok) ++sweep.pass; else { ++sweep.fail; ++setupFailures; }
        return ok;
    };
    setup(sweep.wait([&] { return shell.engine && (shell.engine->inputContext()=="file_name" || shell.engine->ready); },30000),
          "real engine at a prompt");
    shell.resize(1600,960);
    QTest::qWait(300);
    setup(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed");
    setup(!library.isEmpty(),"fluid template library has a template ("+sweep.templateTitle+")");
    log<<"MEASURED platform "<<QGuiApplication::platformName()<<" window "<<shell.width()<<"x"<<shell.height()<<'\n';

    int code=0;
    if(steps>0) {
        code=sweep.monkey(seed,steps);
    } else {
        // 1. No model.
        sweep.state="empty"; sweep.workspace=0;
        WorkspaceEvidence::quietSwitch(shell,0);
        setup(sweep.idle() && !sweep.modelPresent(),"empty: engine has no model");
        if(states.contains("empty")) sweep.sweepState();
        // 2. fe/cube.fe loaded.
        sweep.state="cube"; sweep.workspace=0;
        WorkspaceEvidence::quietSwitch(shell,0);
        if(states.contains("cube") && setup(sweep.restartEngine(true),"cube: fe/cube.fe loaded through the Open route")) {
            sweep.cubeCounts=shell.engine->stateValues.value("counts");
            sweep.sweepState();
        }
        // 3. A fluid design template open in Design.
        sweep.state="fluid"; sweep.workspace=2;
        sweep.restartEngine(false);
        if(states.contains("fluid") && setup(sweep.openTemplate(),"fluid: template "+sweep.templateTitle+" open in Design")) sweep.sweepState();
    }
    QFile source("fe/cube.fe"),copy(sweep.cubePath);
    setup(source.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly) &&
          QFileInfo(source)!=QFileInfo(copy) &&
          source.readAll()==copy.readAll(),"private cube matches the checkout after the sweep");
    for(const char *scheme : {"http","https","file","mailto","ftp"}) QDesktopServices::unsetUrlHandler(scheme);
    qApp->removeEventFilter(&quiet);
    log<<"MEASURED restarts "<<sweep.restarts<<" reloads "<<sweep.reloads<<" elapsed "<<clock.elapsed()/1000<<" s\n";
    log<<"summary pass "<<sweep.pass<<" fail "<<sweep.fail<<" skip "<<sweep.skip<<"\n";
    log.flush();
    sweep.dialogs.flush();
    sweep.progressFile.resize(0);
    sweep.progressFile.write("finished\n");
    if(steps>0) return code || setupFailures?1:0;
    return sweep.fail?1:0;
}
