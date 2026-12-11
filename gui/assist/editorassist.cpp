#include "assist/editorassist.h"
#include "assist/agentoverlay.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feindex.h"
#include "ide/outlinemodel.h"
#include "shell.h"
#include "theme.h"
#include "ide/problemsmodel.h"
#include <QEvent>
#include <Qsci/qscilexer.h>
#include <QFontDatabase>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>
#include <memory>
#include <QFileInfo>
#include <QHelpEvent>
#include <QImage>
#include <QPainter>
#include <QToolTip>

namespace Assist {
namespace {

using SB = QsciScintillaBase;

QJsonObject refuse(const QString &why) { return {{"error", why}}; }

QString nameAt(Ide::EditorWorkspace &w, int i)
{
    const QString path = w.pathAt(i);
    return path.isEmpty() ? QString("untitled") : QFileInfo(path).fileName();
}

QStringList openNames(Ide::EditorWorkspace &w)
{
    QStringList names;
    for (int i = 0; i < w.documentCount(); ++i) names << nameAt(w, i);
    return names;
}

// The open document for `path`: the current one when empty, else by path,
// then by file name when exactly one open document has it.
int documentFor(Shell &shell, const QString &path, QString *why)
{
    auto *w = shell.editorWorkspace;
    if (!w || w->documentCount() == 0) { *why = "no document is open in the Editor"; return -1; }
    if (path.isEmpty()) {
        if (w->currentIndex() < 0) *why = "no document is current in the Editor";
        return w->currentIndex();
    }
    int i = w->indexOfPath(path);
    if (i < 0) i = w->indexOfPath(QFileInfo(path).absoluteFilePath());
    if (i < 0) {
        int found = -1, count = 0;
        for (int k = 0; k < w->documentCount(); ++k)
            if (!w->pathAt(k).isEmpty() && QFileInfo(w->pathAt(k)).fileName() == QFileInfo(path).fileName()) { found = k; ++count; }
        if (count == 1) i = found;
    }
    if (i < 0) *why = "\"" + path + "\" is not open in the Editor; open: " + openNames(*w).join(", ");
    return i;
}

bool lineVisible(Ide::FeEditor *e, int line)
{
    if (!e->isVisible()) return false;
    const long display = e->SendScintilla(SB::SCI_VISIBLEFROMDOCLINE, (unsigned long)line);
    const long first = e->SendScintilla(SB::SCI_GETFIRSTVISIBLELINE);
    return display >= first && display < first + e->SendScintilla(SB::SCI_LINESONSCREEN);
}

// "N. label" for a numbered tag in the symbol margin, on hover.
class MarkTips : public QObject
{
public:
    explicit MarkTips(Ide::FeEditor *editor) : QObject(editor), editor_(editor) { editor->viewport()->installEventFilter(this); }
    QStringList labels;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() != QEvent::ToolTip || labels.isEmpty()) return false;
        auto *help = static_cast<QHelpEvent *>(event);
        int margins = 0;
        for (int m = 0; m < 5; ++m) margins += int(editor_->SendScintilla(SB::SCI_GETMARGINWIDTHN, (unsigned long)m));
        if (help->pos().x() >= margins) return false;
        const long pos = editor_->SendScintilla(SB::SCI_POSITIONFROMPOINT, (unsigned long)margins + 1, long(help->pos().y()));
        const long line = editor_->SendScintilla(SB::SCI_LINEFROMPOSITION, (unsigned long)pos);
        const long bits = editor_->SendScintilla(SB::SCI_MARKERGET, (unsigned long)line);
        for (int n = 0; n < labels.size(); ++n)
            if (bits & (1L << (AgentMarkFirst + n))) {
                QToolTip::showText(help->globalPos(), QString("%1. %2").arg(n + 1).arg(labels[n]), editor_->viewport());
                return true;
            }
        return false;
    }

private:
    Ide::FeEditor *editor_;
};

MarkTips *tipsOf(Ide::FeEditor *e, bool create)
{
    // No Q_OBJECT in this project: found by object name.
    auto *tips = static_cast<MarkTips *>(e->findChild<QObject *>("agentMarkTips", Qt::FindDirectChildrenOnly));
    if (!tips && create) {
        tips = new MarkTips(e);
        tips->setObjectName("agentMarkTips");
    }
    return tips;
}

void clearMarks(Ide::FeEditor *e)
{
    e->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)AgentIndicator);
    e->SendScintilla(SB::SCI_INDICATORCLEARRANGE, 0UL, e->SendScintilla(SB::SCI_GETLENGTH));
    for (int n = 0; n < AgentMarkLimit; ++n) e->markerDeleteAll(AgentMarkFirst + n);
    if (auto *tips = tipsOf(e, false)) tips->labels.clear();
}

// The violet box behind marked text and the numbered tags, in the agent
// overlay's accent so they read as the agent's, not the Editor's.
void defineMarks(Ide::FeEditor *e)
{
    const QColor accent = Theme::tokens(Theme::current()).agentAccent;
    e->SendScintilla(SB::SCI_INDICSETSTYLE, (unsigned long)AgentIndicator, long(SB::INDIC_STRAIGHTBOX));
    e->SendScintilla(SB::SCI_INDICSETFORE, (unsigned long)AgentIndicator, accent);
    e->SendScintilla(SB::SCI_INDICSETALPHA, (unsigned long)AgentIndicator, 45L);
    e->SendScintilla(SB::SCI_INDICSETOUTLINEALPHA, (unsigned long)AgentIndicator, 160L);
    for (int n = 0; n < AgentMarkLimit; ++n) {
        QImage tag(14, 14, QImage::Format_ARGB32_Premultiplied);
        tag.fill(Qt::transparent);
        QPainter p(&tag);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawRoundedRect(QRectF(1, 1, 12, 12), 3, 3);
        QFont f = p.font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(tag.rect(), Qt::AlignCenter, QString::number(n + 1));
        p.end();
        e->markerDefine(tag, AgentMarkFirst + n);
    }
}

QJsonArray outlineJson(const QVector<Ide::OutlineNode> &nodes, int depth, int *budget, bool *truncated)
{
    QJsonArray out;
    for (const auto &n : nodes) {
        if (*budget <= 0) { *truncated = true; break; }
        --*budget;
        QJsonObject o{{"icon", n.icon}, {"name", n.name}, {"line", n.line + 1}, {"end_line", n.endLine + 1}};
        if (!n.detail.isEmpty()) o["detail"] = n.detail;
        if (n.errors) o["errors"] = n.errors;
        if (!n.children.isEmpty()) {
            if (depth > 1) o["children"] = outlineJson(n.children, depth - 1, budget, truncated);
            else o["child_count"] = n.children.size();
        }
        out.append(o);
    }
    return out;
}

// Task 19: one editor_propose: lines from..to of `editor` and their text
// when proposed; Accept checks that text is still there.
struct Proposal
{
    QString id, path, original, replacement, reason, choice = "pending";
    QPointer<Ide::FeEditor> editor;
    QPointer<QFrame> panel;
    int from = 0, to = 0;
};

QHash<QString, std::shared_ptr<Proposal>> &proposals()
{
    static QHash<QString, std::shared_ptr<Proposal>> all;
    return all;
}

QString linesText(Ide::FeEditor *e, int from, int to)
{
    QString text;
    for (int line = from; line <= to; ++line) text += e->text(line - 1);
    while (text.endsWith('\n') || text.endsWith('\r')) text.chop(1);
    return text;
}

void clearProposalMarks(Ide::FeEditor *e)
{
    e->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)ProposalIndicator);
    e->SendScintilla(SB::SCI_INDICATORCLEARRANGE, 0UL, e->SendScintilla(SB::SCI_GETLENGTH));
}

void closeProposal(Proposal &p, const QString &choice)
{
    if (p.choice == "pending") p.choice = choice;
    if (p.editor) clearProposalMarks(p.editor);
    if (p.panel) p.panel->deleteLater();
}

// Under the last replaced line, inside the text area; kept in the view when
// the range scrolls away so the buttons stay reachable.
void place(Proposal &p)
{
    if (!p.editor || !p.panel) return;
    auto *e = p.editor.data();
    int margins = 0;
    for (int m = 0; m < 5; ++m) margins += int(e->SendScintilla(SB::SCI_GETMARGINWIDTHN, (unsigned long)m));
    const long end = e->SendScintilla(SB::SCI_GETLINEENDPOSITION, (unsigned long)(p.to - 1));
    const int height = int(e->SendScintilla(SB::SCI_TEXTHEIGHT, 0UL));
    const int y = int(e->SendScintilla(SB::SCI_POINTYFROMPOSITION, 0UL, end)) + height;
    const QSize view = e->viewport()->size();
    p.panel->setFixedWidth(qMax(200, view.width() - margins - 16));
    p.panel->adjustSize();
    p.panel->move(margins + 8, qBound(0, y, qMax(0, view.height() - p.panel->height())));
    p.panel->raise();
}

void accept(Shell &shell, const std::shared_ptr<Proposal> &p, QLabel *status)
{
    auto *e = p->editor.data();
    if (!e || p->choice != "pending") return;
    if (p->to > e->lines() || linesText(e, p->from, p->to) != p->original) {
        status->setText("These lines changed since the agent proposed this; Reject it and ask again.");
        return;
    }
    QString row = e->text(p->to - 1);
    while (row.endsWith('\n') || row.endsWith('\r')) row.chop(1);
    // One Editor undo step; Ctrl+Z restores the proposed lines.
    e->beginUndoAction();
    e->setSelection(p->from - 1, 0, p->to - 1, int(row.size()));
    e->replaceSelectedText(p->replacement);
    e->endUndoAction();
    closeProposal(*p, "accepted");
    if (auto *w = shell.editorWorkspace)
        for (int i = 0; i < w->documentCount(); ++i)
            if (w->editorAt(i) == e) w->validateNow(i);
}

QFrame *buildPanel(Shell &shell, const std::shared_ptr<Proposal> &p)
{
    auto *e = p->editor.data();
    const auto &t = Theme::tokens(Theme::current());
    auto *panel = new QFrame(e->viewport());
    panel->setObjectName("editorProposal");
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setStyleSheet(QString("QFrame#editorProposal{background:%1;border:1px solid %2;border-radius:6px}"
                                 "QFrame#editorProposal QLabel{color:%3;border:none}")
                             .arg(t.raised.name(), t.agentAccent.name(), t.text.name()));
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(4);
    const QString lines = p->from == p->to ? QString("line %1").arg(p->from) : QString("lines %1-%2").arg(p->from).arg(p->to);
    auto *title = new QLabel("Agent proposal: replace " + lines);
    title->setObjectName("editorProposalTitle");
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    layout->addWidget(title);
    if (!p->reason.isEmpty()) {
        auto *reason = new QLabel(p->reason);
        reason->setObjectName("editorProposalReason");
        reason->setWordWrap(true);
        layout->addWidget(reason);
    }
    auto *text = new QPlainTextEdit(p->replacement);
    text->setObjectName("editorProposalText");
    text->setReadOnly(true);
    // The document's own monospace font; long lines wrap, so only more than
    // 12 rows scroll.
    text->setFont(e->lexer() ? e->lexer()->defaultFont() : QFontDatabase::systemFont(QFontDatabase::FixedFont));
    text->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    if (p->replacement.count('\n') < 11) text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QColor added = t.agentAccent;
    added.setAlpha(40);
    text->setStyleSheet(QString("QPlainTextEdit{background:%1;color:%2;border:none}").arg(added.name(QColor::HexArgb), t.text.name()));
    const int rows = qBound(1, int(p->replacement.count('\n')) + 1, 12);
    text->setFixedHeight(rows * text->fontMetrics().lineSpacing() + int(2 * text->document()->documentMargin())
                         + 2 * text->frameWidth() + 8);
    layout->addWidget(text);
    auto *buttons = new QHBoxLayout;
    auto *status = new QLabel;
    status->setObjectName("editorProposalStatus");
    status->setWordWrap(true);
    auto *acceptButton = new QPushButton("Accept");
    acceptButton->setObjectName("editorProposalAccept");
    acceptButton->setToolTip("Replace the marked lines with this text as one undo step, then run Check");
    auto *rejectButton = new QPushButton("Reject");
    rejectButton->setObjectName("editorProposalReject");
    rejectButton->setToolTip("Keep the text as it is and close this proposal");
    buttons->addWidget(status, 1);
    buttons->addWidget(rejectButton);
    buttons->addWidget(acceptButton);
    layout->addLayout(buttons);
    QObject::connect(acceptButton, &QPushButton::clicked, panel, [&shell, p, status] { accept(shell, p, status); });
    QObject::connect(rejectButton, &QPushButton::clicked, panel, [p] { closeProposal(*p, "rejected"); });
    QObject::connect(e->verticalScrollBar(), &QScrollBar::valueChanged, panel, [p] { place(*p); });
    QObject::connect(e->horizontalScrollBar(), &QScrollBar::valueChanged, panel, [p] { place(*p); });
    QObject::connect(e, &QsciScintillaBase::SCN_UPDATEUI, panel, [p](int) { place(*p); });
    panel->show();
    return panel;
}

} // namespace

QJsonObject editorGet(Shell &shell, const QString &path, int from, int to, int limit)
{
    QString why;
    const int i = documentFor(shell, path, &why);
    if (i < 0) return refuse(why);
    auto *w = shell.editorWorkspace;
    auto *e = w->editorAt(i);
    const int lines = e->lines();
    from = from > 0 ? from : 1;
    to = to > 0 ? qMin(to, lines) : lines;
    if (from > lines || from > to) return refuse(QString("lines %1 to %2 are outside the document's %3 lines").arg(from).arg(to).arg(lines));
    QString text;
    int last = from - 1;
    bool truncated = false;
    for (int line = from; line <= to; ++line) {
        const QString row = e->text(line - 1);
        if (text.size() + row.size() > limit) {
            if (text.isEmpty()) { text = row.left(limit); last = line; }
            truncated = true;
            break;
        }
        text += row;
        last = line;
    }
    QJsonObject r{{"path", w->pathAt(i)}, {"name", nameAt(*w, i)}, {"untitled", w->pathAt(i).isEmpty()},
                  {"unsaved", e->isModified()}, {"lines", lines}, {"from", from}, {"to", last},
                  {"text", text}, {"truncated", truncated}, {"documents", QJsonArray::fromStringList(openNames(*w))}};
    if (truncated && last < to) r["next_from"] = last + 1;
    int lineFrom = -1, indexFrom = -1, lineTo = -1, indexTo = -1;
    e->getSelection(&lineFrom, &indexFrom, &lineTo, &indexTo);
    if (lineFrom >= 0)
        r["selection"] = QJsonObject{{"from_line", lineFrom + 1}, {"from_column", indexFrom + 1},
                                     {"to_line", lineTo + 1}, {"to_column", indexTo + 1}};
    int caretLine = 0, caretIndex = 0;
    e->getCursorPosition(&caretLine, &caretIndex);
    r["caret"] = QJsonObject{{"line", caretLine + 1}, {"column", caretIndex + 1}};
    return r;
}

QJsonObject editorOutline(Shell &shell, const QString &path, int depth, int limit)
{
    QString why;
    const int i = documentFor(shell, path, &why);
    if (i < 0) return refuse(why);
    auto *w = shell.editorWorkspace;
    const QString text = w->editorAt(i)->text();
    // The workspace's index of the current revision, else one built now.
    Ide::FeIndex built;
    const Ide::FeIndex *index = w->indexAt(i);
    if (!index) {
        built = Ide::FeIndex::build(text, w->pathAt(i), w->pathAt(i).endsWith(".cmd", Qt::CaseInsensitive), 0);
        index = &built;
    }
    int budget = limit;
    bool truncated = false;
    const QJsonArray nodes = outlineJson(Ide::buildOutline(*index, text), depth, &budget, &truncated);
    return {{"path", w->pathAt(i)}, {"name", nameAt(*w, i)}, {"shape", Ide::shapeText(index->shape)},
            {"nodes", nodes}, {"truncated", truncated}};
}

QJsonObject editorMark(Shell &shell, const QString &path, const QJsonArray &marks)
{
    QString why;
    const int i = documentFor(shell, path, &why);
    if (i < 0) return refuse(why);
    auto *w = shell.editorWorkspace;
    auto *e = w->editorAt(i);
    const int lines = e->lines();
    for (const auto &v : marks) {
        const QJsonObject m = v.toObject();
        const int from = m.value("from").toInt(), to = m.value("to").toInt(from);
        if (from > lines || to > lines)
            return refuse(QString("lines %1 to %2 are outside the document's %3 lines").arg(from).arg(to).arg(lines));
    }
    clearMarks(e);
    QJsonArray out;
    if (!marks.isEmpty()) {
        defineMarks(e);
        auto *tips = tipsOf(e, true);
        e->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)AgentIndicator);
        for (int n = 0; n < marks.size(); ++n) {
            const QJsonObject m = marks[n].toObject();
            const int from = m.value("from").toInt(), to = m.value("to").toInt(from);
            const QString label = m.value("label").toString();
            const long start = e->SendScintilla(SB::SCI_POSITIONFROMLINE, (unsigned long)(from - 1));
            const long end = e->SendScintilla(SB::SCI_GETLINEENDPOSITION, (unsigned long)(to - 1));
            e->SendScintilla(SB::SCI_INDICATORFILLRANGE, (unsigned long)start, end - start);
            e->markerAdd(from - 1, AgentMarkFirst + n);
            tips->labels << label;
            out.append(QJsonObject{{"number", n + 1}, {"from", from}, {"to", to}, {"label", label},
                                   {"visible", i == w->currentIndex() && lineVisible(e, from - 1)}});
        }
    }
    return {{"path", w->pathAt(i)}, {"name", nameAt(*w, i)}, {"marks", out}};
}

QJsonObject editorReveal(Shell &shell, const QString &path, int line, int column)
{
    auto *w = shell.editorWorkspace;
    if (!w) return refuse("the Editor is not available");
    QString why;
    int i = documentFor(shell, path, &why);
    if (i < 0 && !path.isEmpty()) {
        const QString file = QFileInfo(path).absoluteFilePath();
        if (!QFileInfo(file).isFile()) return refuse("no file \"" + path + "\"");
        why.clear();
        if (!w->openFile(file, &why)) return refuse(why.isEmpty() ? "cannot open \"" + path + "\"" : why);
        i = w->indexOfPath(file);
    }
    if (i < 0) return refuse(why);
    auto *e = w->editorAt(i);
    if (line > e->lines()) return refuse(QString("line %1 is outside the document's %2 lines").arg(line).arg(e->lines()));
    w->setCurrent(i);
    shell.selectWorkspace(Shell::Workspace::Editor);
    // A third of the way down the view; the caret and the focus stay where
    // the user left them.
    e->ensureLineVisible(line - 1);
    const long display = e->SendScintilla(SB::SCI_VISIBLEFROMDOCLINE, (unsigned long)(line - 1));
    const long rows = e->SendScintilla(SB::SCI_LINESONSCREEN);
    e->SendScintilla(SB::SCI_SETFIRSTVISIBLELINE, (unsigned long)qMax(0L, display - rows / 3));
    if (column > 1) e->SendScintilla(SB::SCI_SCROLLRANGE, (unsigned long)e->positionFromLineIndex(line - 1, column - 1),
                                     e->positionFromLineIndex(line - 1, column - 1));
    if (shell.agentOverlay) shell.agentOverlay->highlight({QString("editor.range:%1-%1").arg(line)}, {});
    return {{"path", w->pathAt(i)}, {"name", nameAt(*w, i)}, {"line", line}, {"column", qMax(1, column)},
            {"visible", lineVisible(e, line - 1)}};
}

void clearEditorMarks(Shell &shell)
{
    if (auto *w = shell.editorWorkspace)
        for (int i = 0; i < w->documentCount(); ++i)
            if (auto *e = w->editorAt(i)) clearMarks(e);
}

QJsonObject editorPropose(Shell &shell, const QString &path, int from, int to, const QString &replacement, const QString &reason)
{
    QString why;
    const int i = documentFor(shell, path, &why);
    if (i < 0) return refuse(why);
    auto *w = shell.editorWorkspace;
    auto *e = w->editorAt(i);
    if (e->isReadOnly()) return refuse(nameAt(*w, i) + " is read-only");
    if (to > e->lines()) return refuse(QString("lines %1 to %2 are outside the document's %3 lines").arg(from).arg(to).arg(e->lines()));
    for (auto &old : proposals())
        if (old->editor == e && old->choice == "pending") closeProposal(*old, "withdrawn");
    static int serial = 0;
    auto p = std::make_shared<Proposal>();
    p->id = QString("proposal-%1").arg(++serial);
    p->path = w->pathAt(i);
    p->editor = e;
    p->from = from;
    p->to = to;
    p->original = linesText(e, from, to);
    p->replacement = replacement;
    while (p->replacement.endsWith('\n')) p->replacement.chop(1);
    p->reason = reason;
    proposals().insert(p->id, p);
    w->setCurrent(i);
    shell.selectWorkspace(Shell::Workspace::Editor);
    // The replaced text in the error colour; the new text in the panel below.
    e->SendScintilla(SB::SCI_INDICSETSTYLE, (unsigned long)ProposalIndicator, long(SB::INDIC_STRAIGHTBOX));
    e->SendScintilla(SB::SCI_INDICSETFORE, (unsigned long)ProposalIndicator, Theme::tokens(Theme::current()).error);
    e->SendScintilla(SB::SCI_INDICSETALPHA, (unsigned long)ProposalIndicator, 50L);
    e->SendScintilla(SB::SCI_INDICSETOUTLINEALPHA, (unsigned long)ProposalIndicator, 140L);
    e->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)ProposalIndicator);
    const long start = e->SendScintilla(SB::SCI_POSITIONFROMLINE, (unsigned long)(from - 1));
    const long end = e->SendScintilla(SB::SCI_GETLINEENDPOSITION, (unsigned long)(to - 1));
    e->SendScintilla(SB::SCI_INDICATORFILLRANGE, (unsigned long)start, end - start);
    e->ensureLineVisible(to - 1);
    e->ensureLineVisible(from - 1);
    p->panel = buildPanel(shell, p);
    place(*p);
    return {{"proposal_id", p->id}, {"path", p->path}, {"name", nameAt(*w, i)}, {"from", from}, {"to", to},
            {"visible", lineVisible(e, from - 1)}};
}

QJsonObject editorProposal(Shell &shell, const QString &id)
{
    const auto it = proposals().constFind(id);
    if (it == proposals().constEnd()) return refuse("no proposal \"" + id + "\"");
    Proposal &p = **it;
    if (!p.editor && p.choice == "pending") p.choice = "withdrawn";
    QJsonObject r{{"proposal_id", p.id}, {"choice", p.choice}, {"path", p.path}, {"from", p.from}, {"to", p.to}};
    auto *w = shell.editorWorkspace;
    if (p.choice == "accepted" && p.editor && w)
        for (int i = 0; i < w->documentCount(); ++i) {
            if (w->editorAt(i) != p.editor) continue;
            int errors = 0;
            const auto problems = w->problemsAt(i);
            for (const auto &problem : problems) errors += problem.severity == Ide::LintError;
            r["check"] = QJsonObject{{"running", w->previewRunning(i)}, {"problems", int(problems.size())}, {"errors", errors}};
        }
    return r;
}

}
