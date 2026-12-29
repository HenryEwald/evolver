#include "assist/assisthostimpl.h"
#include "assist/agentdrive.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/editorassist.h"
#include "assist/fixledger.h"
#include "assist/lessonoffer.h"
#include "assist/uiinventory.h"
#include "assist/uilayout.h"
#include "actions.h"
#include "agentdock.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "ide/manualindex.h"
#include "ide/editorworkspace.h"
#include "mcp/assisthost.h"
#include "mcp/policy.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/player.h"
#include "settings/settingrow.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSaveFile>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocumentFragment>
#include <QTextStream>
#include <QTimer>
#include <QUuid>
#include <QWindow>

namespace Assist {
namespace {

constexpr int ValueLimit = 200;

QJsonObject inventoryRow(const QString &path,const QObject &object,QString text,bool enabled,const QRect &rect)
{
    return {{"object_path",path},{"class",object.metaObject()->className()},
            {"text",text.left(ValueLimit)},{"enabled",enabled},
            {"rect",QJsonArray{rect.x(),rect.y(),rect.width(),rect.height()}}};
}

QString inventoryText(QWidget *widget)
{
    if (auto *bar=qobject_cast<QTabBar *>(widget)) {
        QStringList tabs;
        for (int i=0;i<bar->count();++i) tabs.append(bar->tabText(i));
        return tabs.join(" | ");
    }
    const auto text=widget->property("text").toString();
    if (qobject_cast<QAbstractButton *>(widget) || qobject_cast<QLabel *>(widget))
        return text.isEmpty() ? widget->accessibleName() : text;
    // What the control shows: the chosen item, the typed text or the value.
    QString shown;
    if (auto *box=qobject_cast<QComboBox *>(widget)) shown=box->currentText();
    else if (auto *line=qobject_cast<QLineEdit *>(widget); line && line->echoMode()==QLineEdit::Normal) shown=line->text();
    else if (auto *spin=qobject_cast<QAbstractSpinBox *>(widget)) shown=spin->text();
    else if (auto *view=qobject_cast<QAbstractItemView *>(widget); view && view->currentIndex().isValid())
        shown=view->currentIndex().data().toString();
    if (!shown.isEmpty()) return shown.size()>ValueLimit ? shown.left(ValueLimit-1)+QChar(0x2026) : shown;
    return widget->accessibleName().isEmpty() ? widget->property("placeholderText").toString() : widget->accessibleName();
}

} // namespace

namespace {
bool dynamicId(const QString &id)
{
    for (const char *prefix : {"evolve.inspector:", "editor.range:", "design.feature:"})
        if (id.startsWith(QLatin1String(prefix)) && id.size() > int(qstrlen(prefix))) return true;
    return false;
}

// One of nine screen regions, by the centre of `r` in `window`.
QString region(const QRect &r, const QRect &window)
{
    static const char *rows[] = {"top", "middle", "bottom"}, *cols[] = {"left", "center", "right"};
    if (window.width() <= 0 || window.height() <= 0) return "center";
    const int col = qBound(0, (r.center().x() - window.left()) * 3 / window.width(), 2);
    const int row = qBound(0, (r.center().y() - window.top()) * 3 / window.height(), 2);
    if (row == 1 && col == 1) return "center";
    if (row == 1) return QString("middle-") + cols[col];
    return QString(rows[row]) + "-" + cols[col];
}

QJsonValue valueOf(QWidget *c)
{
    QJsonValue v;
    if (auto *b = qobject_cast<QAbstractButton *>(c); b && b->isCheckable()) return b->isChecked();
    if (auto *box = qobject_cast<QComboBox *>(c)) v = box->currentText();
    else if (auto *line = qobject_cast<QLineEdit *>(c)) { if (line->echoMode() == QLineEdit::Normal) v = line->text(); }
    else if (auto *spin = qobject_cast<QAbstractSpinBox *>(c)) v = spin->text();
    else if (auto *slider = qobject_cast<QAbstractSlider *>(c)) return slider->value();
    else if (auto *label = qobject_cast<QLabel *>(c)) {
        if (Qt::mightBeRichText(label->text())) v = QTextDocumentFragment::fromHtml(label->text()).toPlainText();
        // A buddy label's & marks its mnemonic; the user sees the text without it.
        else if (label->buddy()) v = QString(label->text()).replace("&&", QChar(0xF000)).remove('&').replace(QChar(0xF000), '&').trimmed();
        else v = label->text();
    }
    if (v.isString() && v.toString().size() > ValueLimit) v = v.toString().left(ValueLimit - 1) + QChar(0x2026);
    return v;
}

class HostImpl : public Mcp::AssistHost
{
public:
    explicit HostImpl(Shell &shell) : shell_(shell)
    {
        // D-258 Task 20: ui_plan_propose and the gate read the dock's level.
        if (shell.chat) shell.chat->plans.level = [&shell] { return assistConsent(shell); };
    }

    QJsonObject snapshot(int limit) override
    {
        QJsonArray controls;
        bool truncated = false;
        const QString ws = workspace();
        if (auto *overlay = shell_.agentOverlay)
            for (const auto &[e, r] : overlay->exposedEntries(ws)) {
                if (controls.size() >= limit) { truncated = true; break; }
                QWidget *c = r.widget;
                QJsonObject row{{"id", e->id}, {"label", e->title}, {"enabled", c->isEnabled()},
                                {"region", region(r.rect, c->window()->rect())}};
                if (!c->isEnabled()) row["disabled_reason"] = disabledReason(*e, c);
                const QJsonValue v = valueOf(c);
                if (!v.isUndefined() && !v.isNull()) row["value"] = v;
                controls.append(row);
            }
        QJsonObject result{{"workspace", ws}, {"controls", controls}, {"truncated", truncated}};
        // A modal dialog or popup takes the input, but its controls are often not
        // catalogued; name it and its buttons so the caller can operate it.
        QWidget *open = QApplication::activePopupWidget();
        if (!open) open = QApplication::activeModalWidget();
        if (open && open->isVisible()) {
            const auto roots = topLevelObjects();
            QJsonArray buttons;
            for (auto *b : open->findChildren<QAbstractButton *>())
                if (b->isVisible() && buttons.size() < 20)
                    buttons.append(QJsonObject{{"object_path", objectPath(*b, roots)}, {"text", QString(b->text()).remove('&')},
                                               {"enabled", b->isEnabled()}});
            result["open_window"] = QJsonObject{{"kind", open == QApplication::activePopupWidget() ? "popup" : "modal"},
                                                {"object_path", objectPath(*open, roots)}, {"class", open->metaObject()->className()},
                                                {"title", open->windowTitle()}, {"buttons", buttons}};
        }
        return result;
    }

    bool testMode() const override { return shell_.property("testProfile").isValid(); }

    QJsonObject inventory(int offset,int limit,bool recordMissing) override
    {
        QHash<QWidget *,QString> ids;
        if (auto *overlay=shell_.agentOverlay)
            for (const auto &[entry,control] : overlay->exposedEntries(workspace())) ids.insert(control.widget,entry->id);
        QMap<QString,QJsonObject> rows;
        const auto roots=topLevelObjects();
        for (auto *widget : visibleWidgets()) {
            const QString path=objectPath(*widget,roots);
            const QString catalog=ids.value(widget);
            if (interactiveWidget(widget) || !catalog.isEmpty()) {
                auto row=inventoryRow(path,*widget,inventoryText(widget),widget->isEnabled(),
                                      QRect(widget->mapToGlobal(QPoint()),widget->size()));
                if (!catalog.isEmpty()) row["catalog_id"]=catalog;
                // D-275 Task 30: a control in a Settings row names its setting.
                if (auto *setting=SettingRow::owning(widget))
                    row["setting"]=settingInventory(setting->spec(),setting->currentValue(),setting->secretText());
                rows.insert(path,row);
            }
            if (!qobject_cast<QMenu *>(widget) && !qobject_cast<QMenuBar *>(widget)) continue;
            for (auto *action : widget->actions()) {
                const auto rect=actionRect(widget,action);
                if (rect.isEmpty() || !action->isVisible() || action->isSeparator()) continue;
                const QString key=menuPath(path,widget,action);
                auto row=inventoryRow(key,*action,action->text(),widget->isEnabled() && action->isEnabled(),
                                      QRect(widget->mapToGlobal(rect.topLeft()),rect.size()));
                const auto *entry=Help::findByObject(action->objectName());
                if (!entry && action->objectName().startsWith("action_"))
                    entry=Help::findByObject(action->objectName().mid(7));
                if (entry) row["catalog_id"]=entry->id;
                if (action->menu()) row["submenu"]=true;
                rows.insert(key,row);
            }
        }
        QJsonArray page, overflow;
        int rowIndex=0;
        for (const auto &row : rows) {
            if (rowIndex++<offset) continue;
            if (page.size()<limit) page.append(row);
            else overflow.append(row);
        }
        QJsonObject result{{"controls",page},{"total",rows.size()}};
        const QDir profile(shell_.property("testProfile").toString());
        if (!overflow.isEmpty()) {
            result["next_offset"]=offset+int(page.size());
            if (testMode()) {
                const QString workspace=profile.filePath("workspace");
                const QString file=QDir(workspace).filePath("inventory-"+QUuid::createUuid().toString(QUuid::Id128)+".json");
                Mcp::Policy policy;
                policy.addRoot(workspace,true);
                QString why;
                if (!policy.canWrite(file,&why)) return {{"error",why}};
                QSaveFile output(file);
                const auto bytes=QJsonDocument(overflow).toJson();
                if (!output.open(QIODevice::WriteOnly) || output.write(bytes)!=bytes.size() || !output.commit())
                    return {{"error","Cannot save inventory: "+output.errorString()}};
                result["overflow_file"]=file;
            }
        }
        if (recordMissing && testMode()) {
            const auto sessionFile=shell_.property("testLedgerPath").toString();
            FixLedger ledger(sessionFile.isEmpty() ? profile.filePath("ledger/fix-ledger.md") : sessionFile);
            QSet<QString> already;
            for (const auto &entry : ledger.entries())
                if (entry.kind=="uncatalogued") already.insert(entry.target);
            int recorded=0;
            for (const auto &row : rows) {
                const QString path=row.value("object_path").toString();
                if (row.contains("catalog_id") || already.contains(path)) continue;
                FixEntry entry;
                entry.target=path;
                entry.kind="uncatalogued";
                entry.build=fixLedgerBuild();
                entry.buildHash=fixLedgerBuildHash();
                entry.session=shell_.property("testLedgerSession").toString();
                entry.tried="Inspect visible controls in " + workspace();
                entry.reproSteps={entry.tried,"Inspect the control at " + path};
                entry.triage="unconfirmed";
                entry.observed="Visible control has no help catalog entry.";
                entry.expected="Visible interactive controls have a help catalog entry (gui/mcp/AGENTS.md).";
                QString why;
                if (ledger.record(entry,&why).isEmpty()) return {{"error",why},{"recorded",recorded}};
                ++recorded;
            }
            result["recorded"]=recorded;
        }
        return result;
    }

    QJsonObject capture(const QString &target,const QString &theme,bool checks) override
    {
        if (!testMode()) return {{"error","ui_capture requires test mode"}};
        QWidget *widget=nullptr;
        if (target=="window") widget=&shell_;
        else if (target.startsWith('/')) widget=resolveUiPath(target).widget;
        else {
            if (shell_.agentOverlay) widget=shell_.agentOverlay->resolve(target).widget;
            if (!widget) widget=shell_.findChild<QDockWidget *>(target);
        }
        if (!widget || !widget->isVisible() || widget->window()->isMinimized())
            return {{"error","capture target must be visible"}};
        const QDir workspace(QDir(shell_.property("testProfile").toString()).filePath("workspace"));
        const QString file=workspace.filePath("captures/"+QUuid::createUuid().toString(QUuid::Id128)+".png");
        Mcp::Policy policy;
        policy.addRoot(workspace.absolutePath(),true);
        QString why;
        if (!policy.canWrite(file,&why)) return {{"error",why}};
        if (!workspace.mkpath("captures")) return {{"error","Cannot create captures directory"}};

        auto apply=[&](std::optional<Theme::Scheme> scheme) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            if (shell_.browser) shell_.renderDesign();
            if (shell_.editorWorkspace) shell_.editorWorkspace->applyTheme(Theme::current());
        };
        const int saved=shell_.property("themeScheme").toInt();
        const bool change=theme!="current";
        const auto restore=qScopeGuard([&] {
            if (change) apply(saved==1 ? std::optional<Theme::Scheme>(Theme::Scheme::Dark) :
                              saved==2 ? std::optional<Theme::Scheme>(Theme::Scheme::Light) : std::nullopt);
        });
        const QPointer<QWidget> live(widget);
        if (change) apply(theme=="light" ? Theme::Scheme::Light : Theme::Scheme::Dark);
        if (!live || !live->isVisible()) return {{"error","capture target changed during theme switch"}};
        auto pixmap=live->grab();
        if (pixmap.isNull()) return {{"error","capture returned an empty image"}};
        const double dpr=pixmap.devicePixelRatio();
        if (pixmap.width()>1024 || pixmap.height()>1024)
            pixmap=pixmap.scaled(1024,1024,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        QSaveFile output(file);
        if (!output.open(QIODevice::WriteOnly) || !pixmap.save(&output,"PNG") || !output.commit())
            return {{"error","Cannot save capture: "+output.errorString()}};
        return {{"path",file},{"device_pixel_ratio",dpr},{"width",pixmap.width()},{"height",pixmap.height()},
                {"findings",checks ? layoutFindings(*live) : QJsonArray{}}};
    }

    QJsonObject describe(const QStringList &ids) override
    {
        QJsonArray entries, unknown;
        for (const auto &id : ids) {
            const auto *e = Help::find(id);
            if (!e) { unknown.append(id); continue; }
            QJsonObject o = Help::toJson(*e);
            if (auto *overlay = shell_.agentOverlay) {
                const auto r = overlay->resolve(id);
                o["where"] = r.where;
                o["visible"] = r.visible;
            }
            entries.append(o);
        }
        return {{"entries", entries}, {"unknown", unknown}};
    }

    QJsonObject highlight(const QStringList &ids, bool numbered, int afterMs) override
    {
        if (const QJsonArray unknown = unknownOf(ids); !unknown.isEmpty()) return {{"unknown", unknown}};
        auto *overlay = shell_.agentOverlay;
        if (!overlay) return {{"unknown", QJsonArray::fromStringList(ids)}};
        QMap<QString, int> numbers;
        if (numbered)
            for (int i = 0; i < ids.size(); ++i) numbers.insert(ids[i], i + 1);
        overlay->highlight(ids, numbers);
        if (afterMs > 0) overlay->clear(afterMs);
        QJsonArray targets;
        for (const auto &id : ids) {
            const auto r = overlay->resolve(id);
            targets.append(QJsonObject{{"id", id}, {"number", numbers.value(id)}, {"visible", r.visible}, {"where", r.where}});
        }
        return {{"targets", targets}};
    }

    QJsonObject callout(const QString &id, const QString &title, const QString &text, const QString &placement,
                        int afterMs) override
    {
        auto *overlay = shell_.agentOverlay;
        if (!overlay || !unknownOf({id}).isEmpty()) return {{"unknown", QJsonArray{id}}};
        overlay->callout(id, title, text, placement);
        if (afterMs > 0) overlay->clear(afterMs);
        int number = 0;
        for (const auto &item : overlay->items())
            if (item.callout && item.id == id) number = item.number;
        const auto r = overlay->resolve(id);
        return {{"id", id}, {"number", number}, {"visible", r.visible}, {"where", r.where}};
    }

    void clear(int afterMs) override
    {
        if (shell_.agentOverlay) shell_.agentOverlay->clear(afterMs);
        // A later editor_mark cancels a delayed clear, as a later highlight
        // cancels the overlay's.
        const int generation = ++*markGeneration_;
        if (afterMs <= 0) clearEditorMarks(shell_);
        else QTimer::singleShot(afterMs, &shell_, [shell = &shell_, latest = std::weak_ptr<int>(markGeneration_), generation] {
            if (auto g = latest.lock(); g && *g == generation) clearEditorMarks(*shell);
        });
    }

    QJsonObject editorGet(const QString &path, int from, int to, int limit) override
    {
        return Assist::editorGet(shell_, path, from, to, limit);
    }
    QJsonObject editorOutline(const QString &path, int depth, int limit) override
    {
        return Assist::editorOutline(shell_, path, depth, limit);
    }
    QJsonObject editorMark(const QString &path, const QJsonArray &marks) override
    {
        ++*markGeneration_;
        return Assist::editorMark(shell_, path, marks);
    }
    QJsonObject editorReveal(const QString &path, int line, int column) override
    {
        return Assist::editorReveal(shell_, path, line, column);
    }
    QJsonObject editorPropose(const QString &path, int from, int to, const QString &replacement, const QString &reason) override
    {
        return Assist::editorPropose(shell_, path, from, to, replacement, reason);
    }
    QJsonObject editorProposal(const QString &id) override { return Assist::editorProposal(shell_, id); }
    void act(const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> current) override
    {
        Assist::uiAct(shell_, args, std::move(done), std::move(current));
    }

    const Ide::ManualIndex *manualIndex() override
    {
        if (!manualLoaded_) {
            manual_ = Ide::ManualIndex::load(Actions::documentationRoot());
            manualLoaded_ = true;
        }
        return &manual_;
    }

    QJsonObject manual(const QString &query, int limit) override
    {
        manualIndex();
        const Ide::Topic *t = nullptr;
        if (query.contains('#')) t = manual_.topic(query.section('#', 0, 0), query.section('#', 1));
        if (!t) t = manual_.find(query);
        if (!t) t = manual_.search(query).value(0);
        if (!t) return {};
        bool truncated = false;
        const QString text = manual_.section(*t, limit, &truncated);
        return {{"file", t->file}, {"anchor", t->anchor}, {"title", t->title}, {"text", text}, {"truncated", truncated}};
    }

    ChatQueue *chat() override { return shell_.chat; }

    QJsonObject tutorialState() override
    {
        QJsonObject o = shell_.tutorial ? shell_.tutorial->agentState() : QJsonObject{{"active", false}};
        if (const auto offer = shell_.chat ? LessonOffer::of(shell_).state() : QJsonObject(); !offer.isEmpty()) o["offer"] = offer;
        return o;
    }

    bool tutorialNote(const QString &kind, QString *why) override
    {
        if (kind != "help_used") { *why = "unknown kind \"" + kind + "\"; use help_used"; return false; }
        if (!shell_.tutorial) { *why = "no lesson is running"; return false; }
        return shell_.tutorial->noteHelpUsed(why);
    }

    QString runningTutorial() const override
    {
        if (!shell_.tutorial) return {};
        using State = Tutorial::Session::State;
        const auto &session = shell_.tutorial->session();
        const bool over = session.state() == State::Finished || session.state() == State::Exited;
        return over ? QString() : session.lesson().id;
    }

    QString tutorialLibrary() const override
    {
        return shell_.tutorial ? shell_.tutorial->practiceRoot + "/library" : QString();
    }

    Learn::AdviceApp lessonApp() override { return shell_.adviceApp(); }

    QString offerLesson(Learn::Draft &draft, const QStringList &basedOn, const QString &note, QString *why) override
    {
        if (!shell_.chat) { *why = "the chat is not available"; return {}; }
        return LessonOffer::of(shell_).offer(draft, basedOn, note, why);
    }

    QString lessonGuard(const QString &id) override
    {
        if (shell_.chat) {   // an object path ends in the object's name
            const auto *known = Help::find(id);
            const QString object = known ? known->object : id.section('/', -1).section('[', 0, 0);
            if (const QString why = LessonOffer::of(shell_).guard(object); !why.isEmpty()) return why;
        }
        if (!shell_.tutorial) return {};
        const auto *e = Help::find(id);
        return shell_.tutorial->agentGuard(id, e ? e->object : QString());
    }

private:
    QString workspace() const
    {
        if (shell_.controlHelp && shell_.controlHelp->workspace) return shell_.controlHelp->workspace();
        switch (shell_.workspace()) {
        case Shell::Workspace::Design: return "design";
        case Shell::Workspace::Editor: return "editor";
        default: return "evolve";
        }
    }

    QJsonArray unknownOf(const QStringList &ids) const
    {
        QJsonArray unknown;
        for (const auto &id : ids)
            if (!dynamicId(id) && !Help::find(id)) unknown.append(id);
        return unknown;
    }

    // The engine's reason for a registry action; else the control's tooltip.
    QString disabledReason(const Help::Entry &e, QWidget *c) const
    {
        if (const auto *spec = Actions::find(e.object)) {
            const auto status = Actions::availability(*spec, shell_.publishedValues(), shell_.haveEngineState());
            if (!status.explanation.isEmpty()) return status.explanation;
        }
        // Their tooltips name the control; the state that enables them is the run.
        if (e.object == "stopAction") return "No engine command is running.";
        if (e.object == "forceTerminateAction") return "Available after Stop, while the engine has not yet stopped.";
        if (!c->toolTip().isEmpty()) return QTextDocumentFragment::fromHtml(c->toolTip()).toPlainText();
        return "disabled";
    }

    Shell &shell_;
    Ide::ManualIndex manual_;
    bool manualLoaded_ = false;
    std::shared_ptr<int> markGeneration_ = std::make_shared<int>(0);   // a delayed clear holds it weakly
};

} // namespace

std::unique_ptr<Mcp::AssistHost> makeAssistHost(Shell &shell)
{
    return std::make_unique<HostImpl>(shell);
}

int verifyUiInventory(Shell &shell,const QString &directory)
{
    QFile checks(QDir(directory).filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool condition,const QString &description) {
        log << (condition ? "PASS " : "FAIL ") << description << '\n';
        log.flush();
        passed &= condition;
    };
    QDialog dialog(&shell);
    dialog.setObjectName("inventoryFixture");
    dialog.setAttribute(Qt::WA_ShowWithoutActivating);
    dialog.setGeometry(-4000,-4000,300,150);
    QPushButton fixture("Planted unnamed control",&dialog);
    fixture.setGeometry(10,10,220,30);
    dialog.show();
    QApplication::processEvents();
    check(dialog.windowHandle() && dialog.windowHandle()->isExposed(),"native fixture dialog is exposed");
    const auto host=makeAssistHost(shell);
    const auto first=host->inventory(0,1,false);
    QFile overflow(first.value("overflow_file").toString());
    check(first.value("controls").toArray().size()==1 && overflow.open(QIODevice::ReadOnly),
          "inventory spills rows beyond its page to a workspace JSON file");
    auto rows=first.value("controls").toArray();
    for (const auto &row : QJsonDocument::fromJson(overflow.readAll()).array()) rows.append(row);
    const QString path=widgetPath(fixture);
    bool found=false;
    QSet<QString> ids;
    for (const auto &v : rows) {
        const auto row=v.toObject();
        if (row.value("object_path")==path && !row.contains("catalog_id")) found=true;
        if (row.contains("catalog_id")) ids.insert(row.value("catalog_id").toString());
    }
    check(found && resolveUiPath(path).widget==&fixture,"unnamed widget has a resolvable object path");
    const auto snapshot=host->snapshot(200).value("controls").toArray();
    bool complete=!snapshot.isEmpty();
    for (const auto &row : snapshot) complete &= ids.contains(row.toObject().value("id").toString());
    check(complete,"all visible catalogued controls in the workspace have inventory ids");
    const auto firstRecord=host->inventory(0,1,true), repeat=host->inventory(0,1,true);
    check(!firstRecord.contains("error") && firstRecord.value("recorded").toInt()>0 &&
          !repeat.contains("error") && repeat.value("recorded").toInt(-1)==0,
          "missing entries are recorded once per object path");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}

int verifyUiCapture(Shell &shell,const QString &directory)
{
    QFile checks(QDir(directory).filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool condition,const QString &description) {
        log << (condition ? "PASS " : "FAIL ") << description << '\n';
        log.flush();
        passed &= condition;
    };
    check(shell.windowHandle() && shell.windowHandle()->isExposed(),"native Shell is exposed");
    const auto original=Theme::current();
    auto host=makeAssistHost(shell);
    for (auto workspace : {Shell::Workspace::Evolve,Shell::Workspace::Design,Shell::Workspace::Editor}) {
        shell.selectWorkspace(workspace);
        QApplication::processEvents();
        QImage light;
        for (const auto &theme : {"light","dark"}) {
            const auto result=host->capture("window",theme,true);
            const QImage image(result.value("path").toString());
            const bool valid=!image.isNull() && qMax(image.width(),image.height())<=1024 &&
                result.value("device_pixel_ratio").toDouble()>=1 && result.value("findings").isArray();
            if (QString(theme)=="light") light=image;
            check(valid && (QString(theme)=="light" || (!light.isNull() && light!=image)),
                  QString("workspace %1 %2 capture is bounded and themed").arg(int(workspace)).arg(theme));
            if (result.contains("error")) log << "  " << result.value("error").toString() << '\n';
        }
    }
    check(original==Theme::current(),"capture restored the original theme");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}

} // namespace Assist
