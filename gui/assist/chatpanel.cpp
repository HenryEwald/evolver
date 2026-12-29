#include "responsive.h"
#include "assist/chatpanel.h"
#include <QJsonDocument>
#include "agentdock.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/editorassist.h"
#include "assist/lessonoffer.h"
#include "assist/sessionsummary.h"
#include "automation.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "mcp/sessions.h"
#include "mcp/tools_issues.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/player.h"
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextFrame>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <memory>

namespace Assist {
namespace {

// Enter sends; Shift+Enter is a new line.
class EnterSends : public QObject
{
public:
    EnterSends(QObject *parent, std::function<void()> send) : QObject(parent), send_(std::move(send)) {}
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress) return false;
        auto *k = static_cast<QKeyEvent *>(e);
        if ((k->key() != Qt::Key_Return && k->key() != Qt::Key_Enter) || (k->modifiers() & Qt::ShiftModifier)) return false;
        send_();
        return true;
    }

private:
    std::function<void()> send_;
};

// One chip per context field: key, label and value.
struct Chip { QString key, label, value; };

QString currentWorkspace(Shell &shell)
{
    if (shell.controlHelp && shell.controlHelp->workspace) return shell.controlHelp->workspace();
    switch (shell.workspace()) {
    case Shell::Workspace::Design: return "design";
    case Shell::Workspace::Editor: return "editor";
    default: return "evolve";
    }
}

// The context the next message would carry, before the user drops chips.
ChatContext gather(Shell &shell, const QString &fromControl, QVector<Chip> *chips)
{
    ChatContext c;
    c.consent = assistConsent(shell);  // D-258 Task 15: not a chip; the user sets it in the dock
    c.workspace = currentWorkspace(shell);
    chips->append({"workspace", "Workspace", c.workspace});
    if (shell.selection.isSet()) {
        c.selection = shell.selectionSummary();
        chips->append({"selection", "Selection", c.selection});
    }
    if (c.workspace == "editor" && shell.editorWorkspace && shell.editorWorkspace->currentIndex() >= 0) {
        c.editorFile = shell.editorWorkspace->pathAt(shell.editorWorkspace->currentIndex());
        QString value = QFileInfo(c.editorFile).fileName();
        int lineFrom = -1, indexFrom = -1, lineTo = -1, indexTo = -1;
        if (auto *e = shell.editorWorkspace->currentEditor()) e->getSelection(&lineFrom, &indexFrom, &lineTo, &indexTo);
        if (lineFrom >= 0) {
            c.editorFrom = lineFrom + 1;
            c.editorTo = lineTo + 1;
            value += c.editorFrom == c.editorTo ? QString(" line %1").arg(c.editorFrom)
                                                : QString(" lines %1-%2").arg(c.editorFrom).arg(c.editorTo);
        }
        if (!c.editorFile.isEmpty()) chips->append({"editor", "Editor", value});
    }
    if (shell.tutorial && shell.tutorial->active()) {
        const auto &session = shell.tutorial->session();
        c.lesson = session.lesson().id;
        chips->append({"lesson", "Lesson", session.lesson().title.isEmpty() ? c.lesson : session.lesson().title});
        if (const auto *step = session.currentStep()) {
            c.step = step->instanceId;
            chips->append({"step", "Step", QString("%1. %2").arg(session.current() + 1).arg(step->title)});
        }
    }
    if (!fromControl.isEmpty()) {
        c.fromControl = fromControl;
        const auto *entry = Help::find(fromControl);
        chips->append({"control", "Control", entry ? entry->title : fromControl});
    }
    return c;
}

void drop(ChatContext &c, const QSet<QString> &dropped)
{
    if (dropped.contains("workspace")) c.workspace.clear();
    if (dropped.contains("selection")) c.selection.clear();
    if (dropped.contains("editor")) { c.editorFile.clear(); c.editorFrom = c.editorTo = -1; }
    if (dropped.contains("lesson")) { c.lesson.clear(); c.step.clear(); }
    if (dropped.contains("step")) c.step.clear();
    if (dropped.contains("control")) c.fromControl.clear();
}

void render(QTextBrowser *view, const ChatQueue &chat)
{
    const auto &t = Theme::tokens(Theme::current());
    QScrollBar *bar = view->verticalScrollBar();
    const bool atEnd = bar->value() >= bar->maximum() - 4;
    QTextDocument *doc = view->document();
    doc->clear();
    QTextCursor c(doc);
    for (const auto &m : chat.messages()) {
        QTextFrameFormat frame;
        frame.setBorder(1);
        frame.setBorderBrush(m.author == "agent" ? t.agentAccent : t.border);
        frame.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        frame.setBackground(m.author == "user" ? t.raised : t.panel);
        frame.setPadding(6);
        frame.setTopMargin(4);
        frame.setBottomMargin(4);
        if (m.author == "user") frame.setLeftMargin(32);
        else frame.setRightMargin(32);
        c.insertFrame(frame);
        QTextCharFormat head;
        head.setFontWeight(QFont::Bold);
        head.setForeground(t.mutedText);
        const QString who = m.author == "user" ? "You" : m.author == "agent" ? "Agent" : "Evolver";
        c.insertText(who + "  " + m.time.toLocalTime().toString("HH:mm"), head);
        c.insertBlock();
        c.setCharFormat(QTextCharFormat());
        // The user's words stay plain text; the agent's are markdown without
        // raw HTML.
        if (m.author == "user") c.insertText(m.text);
        else c.insertMarkdown(m.text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub | QTextDocument::MarkdownNoHTML));
        if (!m.final) c.insertText(QString(QChar(0x2026)));
        c = doc->rootFrame()->lastCursorPosition();
    }
    if (atEnd) bar->setValue(bar->maximum());
}


// D-258 Task 20: the newest plan as a card above the chips: title, numbered
// steps with their resolved commands, and Approve and watch, Edit plan and
// Cancel. A new plan shows the Chat tab. Returns what End chat calls to hide
// the card until the next plan.
std::function<void()> buildPlanCard(Shell &shell, ChatQueue &chat, QFrame *card)
{
    auto *box = new QVBoxLayout(card);
    box->setContentsMargins(8, 6, 8, 6);
    box->setSpacing(4);
    auto *title = new QLabel;
    title->setObjectName("agentPlanTitle");
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    box->addWidget(title);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMaximumHeight(220);
    auto *steps = new QLabel;
    steps->setObjectName("agentPlanSteps");
    steps->setTextFormat(Qt::RichText);
    steps->setWordWrap(true);
    steps->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    steps->setTextInteractionFlags(Qt::TextSelectableByMouse);
    scroll->setWidget(steps);
    steps->setAutoFillBackground(false);   // setWidget turns it on
    scroll->viewport()->setAutoFillBackground(false);
    box->addWidget(scroll);
    auto *editor = new QPlainTextEdit;
    editor->setObjectName("agentPlanEditor");
    editor->setTabChangesFocus(true);
    editor->setFixedHeight(editor->fontMetrics().lineSpacing() * 6 + 12);
    editor->hide();
    box->addWidget(editor);
    auto *status = new QLabel;
    status->setObjectName("agentPlanStatus");
    status->setWordWrap(true);
    box->addWidget(status);
    auto *row = new QHBoxLayout;
    auto *cancel = new QPushButton("Cancel");
    cancel->setObjectName("agentPlanCancel");
    auto *edit = new QPushButton("Edit plan");
    edit->setObjectName("agentPlanEdit");
    edit->setToolTip("Change the plan in your own words and send it back to the agent");
    auto *send = new QPushButton("Send to agent");
    send->setObjectName("agentPlanSend");
    send->hide();
    auto *approve = new QPushButton("Approve and watch");
    approve->setObjectName("agentPlanApprove");
    approve->setToolTip("Let the agent carry out these steps; each one shows where it acts");
    Theme::setRole(approve, "primary");
    Theme::setRole(edit, "command", "square");
    Theme::setRole(send, "command", "square");
    Theme::setRole(cancel, "command", "square");
    row->addStretch(1);
    row->addWidget(cancel);
    row->addWidget(edit);
    row->addWidget(send);
    row->addWidget(approve);
    box->addLayout(row);

    // The plan on show and its choice, so a redraw keeps the user's edits.
    auto shown = std::make_shared<QString>();
    auto hidden = std::make_shared<QString>();
    auto show = [&shell, &chat, card, title, scroll, steps, editor, status, cancel, edit, send, approve, shown, hidden] {
        const Plan *p = chat.plans.current();
        if (!p || p->id == *hidden) {
            card->hide();
            shown->clear();
            return;
        }
        const QString key = p->id + '/' + p->choice;
        if (key == *shown) return;
        const bool fresh = !shown->startsWith(p->id + '/');
        *shown = key;
        const auto &t = Theme::tokens(Theme::current());
        card->setStyleSheet(QString("QFrame#agentPlanCard{background:%1;border:1px solid %2;border-radius:6px}")
                                .arg(t.panel.name(), t.agentAccent.name()));
        title->setText("Plan: " + p->title);
        QString html = "<ol style=\"margin-left:0px;-qt-list-indent:1\">";
        for (const auto &item : p->items) {
            html += "<li>" + item.text.toHtmlEscaped();
            const auto call=item.call.tool+" "+QString::fromUtf8(QJsonDocument(item.call.args).toJson(QJsonDocument::Compact));
            html += "<br><code style='white-space:pre-wrap'>"+call.toHtmlEscaped()+"</code>";
            html += "</li>";
        }
        steps->setText(html + "</ol>");
        // As tall as the steps, up to 220 px; longer plans scroll.
        const int width = qMax(100, (card->parentWidget() ? card->parentWidget()->width() : card->width()) - 40);
        scroll->setFixedHeight(qMin(220, steps->heightForWidth(width) + 2));
        const bool pending = p->choice == "pending";
        if (fresh) editor->hide();
        cancel->setVisible(pending);
        edit->setVisible(pending && !editor->isVisible());
        send->setVisible(pending && editor->isVisible());
        approve->setVisible(pending && !editor->isVisible());
        if (pending) status->setText(editor->isVisible() ? "Change the plan, then press Send to agent." : QString());
        else {
            editor->hide();
            status->setText(p->choice == "approved" ? "Approved. The agent may now carry out these steps."
                            : p->choice == "edited" ? "Your changes went to the agent."
                                                    : "Cancelled.");
        }
        status->setVisible(!status->text().isEmpty());
        card->show();
        if (pending && fresh) {
            if (auto *dock = shell.findChild<QDockWidget *>("agentDock")) {
                dock->show();
                dock->raise();
                if (auto *tabs = shell.findChild<QTabWidget *>("agentTabs"))
                    if (auto *panel = shell.findChild<QWidget *>("agentChat")) tabs->setCurrentWidget(panel);
            }
        }
    };
    chat.plans.changed = show;
    auto decide = [&chat, status](const QString &choice, const QString &text) {
        const Plan *p = chat.plans.current();
        if (!p || !chat.plans.decide(p->id, choice, text)) {
            status->setText("This plan is no longer waiting for you.");
            status->show();
        }
    };
    QObject::connect(approve, &QPushButton::clicked, card, [decide] { decide("approved", {}); });
    QObject::connect(cancel, &QPushButton::clicked, card, [decide] { decide("cancelled", {}); });
    QObject::connect(edit, &QPushButton::clicked, card, [&chat, editor, status, edit, send, approve] {
        const Plan *p = chat.plans.current();
        if (!p) return;
        editor->setPlainText(PlanBook::planText(*p));
        editor->show();
        edit->hide();
        approve->hide();
        send->show();
        status->setText("Change the plan, then press Send to agent.");
        status->show();
        editor->setFocus();
    });
    QObject::connect(send, &QPushButton::clicked, card, [decide, editor, status] {
        const QString text = editor->toPlainText();
        if (text.trimmed().isEmpty() || text.size() > PlanBook::EditLimit) {
            status->setText(QString("Write the plan you want, at most %1 characters.").arg(PlanBook::EditLimit));
            status->show();
            return;
        }
        decide("edited", text);
    });
    show();
    return [&chat, hidden, show] {
        if (const Plan *p = chat.plans.current()) *hidden = p->id;
        show();
    };
}

}

bool openChatLink(Shell &shell, const QString &url)
{
    // D-275 Task 30: a reply may point at a setting row.
    if (url.startsWith("evolver-settings:")) return shell.openSettingsLink(url);
    if (url.startsWith("evolver-learn:")) return shell.openLearnLink(url);
    if (url.startsWith("evolver-target:")) {
        const QString id = QUrl::fromPercentEncoding(url.mid(15).toUtf8()).trimmed();
        if (id.isEmpty() || !shell.agentOverlay) return false;
        shell.agentOverlay->highlight({id}, {});
        return true;
    }
    if (url.startsWith("evolver-line:")) {
        // evolver-line:FILE:LINE, with a 1-based line; a relative file is
        // taken beside the Editor's current file.
        const QString rest = QUrl::fromPercentEncoding(url.mid(13).toUtf8());
        const int colon = rest.lastIndexOf(':');
        bool ok = false;
        const int line = colon > 0 ? rest.mid(colon + 1).toInt(&ok) : 0;
        QString file = colon > 0 ? rest.left(colon) : rest;
        if (!ok || line < 1 || file.isEmpty() || !shell.editorWorkspace) return false;
        if (QFileInfo(file).isRelative() && shell.editorWorkspace->currentIndex() >= 0)
            file = QFileInfo(shell.editorWorkspace->pathAt(shell.editorWorkspace->currentIndex())).dir().filePath(file);
        shell.selectWorkspace(Shell::Workspace::Editor);
        return shell.editorWorkspace->jumpTo(QFileInfo(file).absoluteFilePath(), line - 1, 0);
    }
    const QUrl u(url);
    if (u.scheme() == "https" || u.scheme() == "http") return QDesktopServices::openUrl(u);
    return false;
}

QWidget *buildChatPanel(Shell &shell)
{
    auto *panel = new QWidget;
    panel->setObjectName("agentChat");
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(6);
    auto *banner = new QLabel("Agent is not listening. Messages wait until the agent calls chat_wait.");
    banner->setObjectName("agentChatBanner");
    banner->setWordWrap(true);
    banner->setMargin(6);
    layout->addWidget(banner);
    auto *view = new QTextBrowser;
    view->setObjectName("agentChatTranscript");
    view->setMinimumHeight(8 * view->fontMetrics().lineSpacing() + 12);
    view->setOpenLinks(false);
    view->setOpenExternalLinks(false);
    layout->addWidget(view, 1);
    auto *card = new QFrame;
    card->setObjectName("agentPlanCard");
    card->hide();
    layout->addWidget(card);
    if (shell.chat) layout->addWidget(LessonOffer::of(shell).card());   // D-297 Task 53
    auto *chips = new QWidget;
    chips->setObjectName("agentChatContext");
    auto *chipRow = new FlowLayout(chips);
    chipRow->setContentsMargins(0, 0, 0, 0);
    chipRow->setSpacing(4);
    layout->addWidget(chips);
    auto *input = new QPlainTextEdit;
    input->setObjectName("agentChatInput");
    input->setPlaceholderText("Ask the agent (Enter sends, Shift+Enter for a new line)");
    input->setTabChangesFocus(true);
    input->setFixedHeight(input->fontMetrics().lineSpacing() * 2 + 12);
    layout->addWidget(input);
    auto *buttons = new QHBoxLayout;
    auto *status = new QLabel;
    status->setObjectName("agentChatStatus");
    status->setWordWrap(true);
    auto *send = new QPushButton("Send");
    send->setObjectName("agentChatSend");
    auto *end = new QPushButton("End chat");
    end->setObjectName("agentChatEnd");
    Theme::setRole(send, "primary");
    Theme::setRole(end, "command", "square");
    buttons->addWidget(status, 1);
    buttons->addWidget(end);
    buttons->addWidget(send);
    layout->addLayout(buttons);

    auto *chat = shell.chat;
    if (!chat) {
        panel->setEnabled(false);
        return panel;
    }
    installEditorMenus();  // D-258 Task 19: Explain selection and Find where used
    auto hidePlans = buildPlanCard(shell, *chat, card);
    // Chips dropped for the next message; cleared when it is sent.
    auto dropped = std::make_shared<QSet<QString>>();
    auto chipsKey = std::make_shared<QString>("-");
    auto refreshChips = [&shell, panel, chips, chipRow, dropped, chipsKey] {
        QVector<Chip> list;
        gather(shell, panel->property("fromControl").toString(), &list);
        QString key;
        for (const auto &c : list)
            if (!dropped->contains(c.key)) key += c.key + '=' + c.value + '\n';
        if (key == *chipsKey) return;
        *chipsKey = key;
        while (auto *item = chipRow->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        for (const auto &c : list) {
            if (dropped->contains(c.key)) continue;
            auto *chip = new QToolButton;
            chip->setObjectName("agentChatChip_" + c.key);
            const QString text = c.label + ": " + c.value;
            chip->setText(chip->fontMetrics().elidedText(text, Qt::ElideMiddle, 280) + "  " + QChar(0x00d7));
            chip->setToolTip(text + "\nClick to leave this out of the next message");
            chip->setAccessibleName("Remove " + text);
            const auto &t = Theme::tokens(Theme::current());
            chip->setStyleSheet(QString("QToolButton{background:%1;color:%2;border:1px solid %3;border-radius:10px;padding:1px 8px}")
                                    .arg(t.raised.name(), t.text.name(), t.border.name()));
            QObject::connect(chip, &QToolButton::clicked, chips, [dropped, chipsKey, key = c.key, chip] {
                dropped->insert(key);
                chip->hide();
            });
            chipRow->addWidget(chip);
        }
        chips->updateGeometry();
    };
    auto refresh = [chat, banner, end] {
        const bool listening = chat->agentListening();
        banner->setVisible(!listening);
        const auto &t = Theme::tokens(Theme::current());
        banner->setStyleSheet(QString("background:%1;color:%2;border:1px solid %3;border-radius:6px")
                                  .arg(t.raised.name(), t.text.name(), t.warning.name()));
        end->setEnabled(!chat->messages().isEmpty());
        end->setToolTip(end->isEnabled() ? QString("End this chat and start a new transcript") : QString("The chat is empty"));
    };
    auto sendNow = [&shell, chat, panel, input, status, dropped, chipsKey, refreshChips] {
        const QString text = input->toPlainText();
        if (text.trimmed().isEmpty()) return;
        if (text.size() > ChatQueue::TextLimit) {
            status->setText(QString("The message is longer than %1 characters.").arg(ChatQueue::TextLimit));
            return;
        }
        QVector<Chip> list;
        ChatContext context = gather(shell, panel->property("fromControl").toString(), &list);
        drop(context, *dropped);
        if (chat->postUser(text, context).isEmpty()) return;
        input->clear();
        status->clear();
        dropped->clear();
        panel->setProperty("fromControl", QString());
        *chipsKey = "-";
        refreshChips();
    };
    input->installEventFilter(new EnterSends(input, sendNow));
    QObject::connect(send, &QPushButton::clicked, panel, sendNow);
    QObject::connect(end, &QPushButton::clicked, panel, [&shell, chat, view, panel, dropped, chipsKey, refreshChips, refresh, hidePlans] {
        chat->endSession(automaticSummary(shell, "End chat"));
        hidePlans();
        dropped->clear();
        panel->setProperty("fromControl", QString());
        *chipsKey = "-";
        render(view, *chat);
        refreshChips();
        refresh();
    });
    QObject::connect(view, &QTextBrowser::anchorClicked, panel, [&shell, status](const QUrl &url) {
        if (!openChatLink(shell, url.toString())) status->setText("Cannot open " + url.toString());
    });
    chat->messageAdded = [view, chat, refresh](const ChatMessage &) { render(view, *chat); refresh(); };
    chat->agentPartUpdated = [view, chat](const QString &) { render(view, *chat); };
    auto *timer = new QTimer(panel);
    timer->setInterval(500);
    QObject::connect(timer, &QTimer::timeout, panel, [refresh, refreshChips] { refresh(); refreshChips(); });
    timer->start();
    render(view, *chat);
    refresh();
    refreshChips();
    return panel;
}

QString automaticSummary(Shell &shell, const QString &event)
{
    auto *chat = shell.chat;
    if (!chat || !shell.automation) return {};
    auto &sessions = shell.automation->sessions();
    const FixLedger ledger(Mcp::issueLedgerPath(sessions));
    const auto recorded = recordedSince(ledger, Mcp::issueSession(sessions), chat->ledgerMark);
    if (!agentSinceSummary(*chat) && recorded.isEmpty()) return {};
    chat->ledgerMark = markLedger(ledger);
    return summaryMarkdown({}, "Evolver posted this summary on " + event + " because the agent did not post one.", recorded);
}

void postAutomaticSummary(Shell &shell, const QString &event)
{
    const QString text = automaticSummary(shell, event);
    if (!text.isEmpty()) shell.chat->postSummary(text);
}

void askAgentAbout(Shell &shell, const QString &helpId, const QString &text)
{
    auto *dock = shell.findChild<QDockWidget *>("agentDock");
    auto *panel = shell.findChild<QWidget *>("agentChat");
    if (!dock || !panel) return;
    dock->show();
    dock->raise();
    if (auto *tabs = shell.findChild<QTabWidget *>("agentTabs")) tabs->setCurrentWidget(panel);
    panel->setProperty("fromControl", helpId);
    if (auto *input = panel->findChild<QPlainTextEdit *>("agentChatInput")) {
        const QString draft = input->toPlainText();
        if (!text.isEmpty() && !draft.endsWith(text)) {   // asked twice, it stands there once
            input->setPlainText(draft.trimmed().isEmpty() ? text : draft + '\n' + text);
            input->moveCursor(QTextCursor::End);
        }
        input->setFocus();
    }
}

void askAgentAboutLesson(Shell &shell)
{
    // The lesson and step chips come from the running lesson itself.
    askAgentAbout(shell, QString());
}

QString postToAgent(Shell &shell, const QString &text, const std::function<void(ChatContext &)> &adjust)
{
    if (!shell.chat) return {};
    QVector<Chip> chips;
    ChatContext context = gather(shell, QString(), &chips);
    if (adjust) adjust(context);
    const QString id = shell.chat->postUser(text, context);
    if (id.isEmpty()) return id;
    if (auto *dock = shell.findChild<QDockWidget *>("agentDock")) {
        dock->show();
        dock->raise();
        if (auto *tabs = shell.findChild<QTabWidget *>("agentTabs"))
            if (auto *panel = shell.findChild<QWidget *>("agentChat")) tabs->setCurrentWidget(panel);
    }
    return id;
}

}
