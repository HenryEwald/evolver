#include "assist/assisthostimpl.h"
#include "assist/agentdrive.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/editorassist.h"
#include "actions.h"
#include "agentdock.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "ide/manualindex.h"
#include "mcp/assisthost.h"
#include "shell.h"
#include "tutorial/player.h"
#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QTextDocumentFragment>
#include <QTimer>

namespace Assist {
namespace {

constexpr int ValueLimit = 200;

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
    else if (auto *label = qobject_cast<QLabel *>(c))
        v = Qt::mightBeRichText(label->text()) ? QTextDocumentFragment::fromHtml(label->text()).toPlainText() : label->text();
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
        return {{"workspace", ws}, {"controls", controls}, {"truncated", truncated}};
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
    void act(const QJsonObject &args, std::function<void(QJsonObject)> done) override
    {
        Assist::uiAct(shell_, args, std::move(done));
    }

    QJsonObject manual(const QString &query, int limit) override
    {
        if (!manualLoaded_) {
            manual_ = Ide::ManualIndex::load(Actions::documentationRoot());
            manualLoaded_ = true;
        }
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
        return shell_.tutorial ? shell_.tutorial->agentState() : QJsonObject{{"active", false}};
    }

    bool tutorialNote(const QString &kind, QString *why) override
    {
        if (kind != "help_used") { *why = "unknown kind \"" + kind + "\"; use help_used"; return false; }
        if (!shell_.tutorial) { *why = "no lesson is running"; return false; }
        return shell_.tutorial->noteHelpUsed(why);
    }

    QString lessonGuard(const QString &id) override
    {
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

} // namespace Assist
