// D-258 Task 19 (plan section 4.5): Explain selection, Find where used and
// Explain error. Each posts one chat message with its context; nothing here
// changes a document or talks to the engine.
#include "assist/editorassist.h"
#include "actions.h"
#include "assist/chatpanel.h"
#include "assist/chatqueue.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feindex.h"
#include "ide/manualindex.h"
#include "shell.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QTextBlock>

namespace Assist {
namespace {

using SB = QsciScintillaBase;
constexpr int ExcerptLimit = 4000, UseLimit = 200;

const QRegularExpression &errorLine()
{
    static const QRegularExpression re(R"(\b(?:(FATAL|SYNTAX|DATAFILE) )?ERROR (\d+):\s*(.*))");
    return re;
}

QString kindName(Ide::SymbolKind k)
{
    static const char *names[] = {"parameter", "macro", "constraint", "boundary", "quantity", "method instance",
                                  "extra attribute", "procedure", "function", "variable", "vertex", "edge", "face",
                                  "body", "section", "file"};
    return names[int(k)];
}

QString documentName(const QString &path) { return path.isEmpty() ? QString("untitled") : QFileInfo(path).fileName(); }

// The document position under viewport point `at`, or the caret when the
// click is in a margin.
void clickedAt(Ide::FeEditor *e, const QPoint &at, int *line, int *column)
{
    const long pos = e->SendScintilla(SB::SCI_POSITIONFROMPOINTCLOSE, (unsigned long)at.x(), long(at.y()));
    if (pos >= 0) e->lineIndexFromPosition(int(pos), line, column);
    else e->getCursorPosition(line, column);
}

void explainSelection(Shell &shell, Ide::FeEditor *e, const QString &path, int line)
{
    int lineFrom = -1, indexFrom = -1, lineTo = -1, indexTo = -1;
    e->getSelection(&lineFrom, &indexFrom, &lineTo, &indexTo);
    QString text;
    if (lineFrom >= 0) text = e->selectedText();
    else { lineFrom = lineTo = line; text = e->text(line); }
    while (text.endsWith('\n') || text.endsWith('\r')) text.chop(1);
    const bool cut = text.size() > ExcerptLimit;
    if (cut) text = text.left(ExcerptLimit);
    const QString where = lineFrom == lineTo ? QString("line %1").arg(lineFrom + 1)
                                             : QString("lines %1-%2").arg(lineFrom + 1).arg(lineTo + 1);
    QString message = QString("Explain %1 of %2:\n\n```\n%3\n```").arg(where, documentName(path), text);
    if (cut) message += QString("\n\n(cut at %1 characters; read the rest with editor_get)").arg(ExcerptLimit);
    postToAgent(shell, message, [path, lineFrom, lineTo](ChatContext &c) {
        c.editorFile = path;
        c.editorFrom = lineFrom + 1;
        c.editorTo = lineTo + 1;
    });
}

// A symbol and the lines that use it, read from the index when the menu opens.
struct SymbolUses { QString name, kind; int defined = 0; QVector<int> uses; };

SymbolUses usesOf(const Ide::FeIndex &ix, int symbol)
{
    const auto &s = ix.symbols[symbol];
    SymbolUses u{s.name, kindName(s.kind), s.definition.line + 1, {}};
    for (int r : ix.referencesTo(symbol)) u.uses << ix.references[r].range.line + 1;
    return u;
}

void findWhereUsed(Shell &shell, const SymbolUses &u, const QString &path)
{
    QJsonArray uses;
    QStringList lines;
    for (int line : u.uses) {
        if (uses.size() < UseLimit) uses.append(line);
        if (lines.size() < 20) lines << QString::number(line);
    }
    const QJsonObject info{{"name", u.name}, {"kind", u.kind}, {"defined", u.defined}, {"uses", uses}};
    QString message = QString("Where is the %1 %2 used in %3, and what does each use do? It is defined on line %4")
                          .arg(u.kind, u.name, documentName(path)).arg(u.defined);
    message += lines.isEmpty() ? QString(" and the Editor finds no use.")
                               : QString("; the Editor finds %1 %2 on line%3 %4%5.").arg(u.uses.size())
                                     .arg(u.uses.size() == 1 ? "use" : "uses", lines.size() == 1 ? "" : "s", lines.join(", "),
                                          u.uses.size() > lines.size() ? QString(", ...") : QString());
    postToAgent(shell, message, [path, info, defined = u.defined](ChatContext &c) {
        c.editorFile = path;
        c.editorFrom = c.editorTo = defined;
        c.symbol = info;
    });
}

QString manualFor(Shell &shell, const EngineError &error)
{
    if (!shell.editorWorkspace) return {};
    const auto &manual = shell.editorWorkspace->manualIndex();
    const Ide::Topic *t = manual.topic("debugging.htm", error.kind == "SYNTAX" || error.message.startsWith("Syntax error")
                                                                ? "syntax debugging" : "debugging");
    return t ? t->file + '#' + t->anchor : QString();
}

QString sourceDirectory()
{
    const QDir doc(Actions::documentationRoot());
    const QString src = QDir::cleanPath(doc.filePath("../src"));
    return QFileInfo(QDir(src).filePath("userio.c")).isFile() ? src : QString();
}

void explainError(Shell &shell, const EngineError &error)
{
    QJsonObject info{{"number", error.number}, {"kind", error.kind.isEmpty() ? QString("ERROR") : error.kind + " ERROR"},
                     {"message", error.message}};
    QString message = QString("Explain this engine error and how to fix it:\n\n```\n%1ERROR %2: %3\n```")
                          .arg(error.kind.isEmpty() ? QString() : error.kind + ' ').arg(error.number).arg(error.message);
    QString file = error.file;
    if (!file.isEmpty()) {
        info["file"] = file;
        info["line"] = error.line;
        message += QString("\n\nIt names %1 line %2.").arg(documentName(file)).arg(error.line);
    }
    const QString src = sourceDirectory();
    const QStringList sites = src.isEmpty() ? QStringList() : errorCallSites(src, error.number);
    if (!sites.isEmpty()) {
        info["call_sites"] = QJsonArray::fromStringList(sites);
        message += "\n\nkb_error call site" + QString(sites.size() == 1 ? ": " : "s: ") + sites.join(", ") + '.';
    }
    const QString manual = manualFor(shell, error);
    if (!manual.isEmpty()) {
        info["manual"] = manual;
        message += "\n\nManual: " + manual + '.';
    }
    postToAgent(shell, message, [info, file, line = error.line](ChatContext &c) {
        c.error = info;
        if (!file.isEmpty() && line > 0) {
            c.editorFile = file;
            c.editorFrom = c.editorTo = line;
        }
    });
}

} // namespace

EngineError parseEngineError(const QStringList &lines, int at)
{
    EngineError out;
    if (at < 0 || at >= lines.size()) return out;
    int e = -1;
    // The error line itself, the "FILE Line N:" header above it, or a
    // continuation line below it.
    for (int k : {at, at + 1, at + 2}) {
        if (k < lines.size() && errorLine().match(lines[k]).hasMatch()) { e = k; break; }
        if (k < lines.size() && lines[k].trimmed().isEmpty()) break;
    }
    for (int k = at - 1; e < 0 && k >= qMax(0, at - 6); --k) {
        if (lines[k].trimmed().isEmpty()) break;
        if (errorLine().match(lines[k]).hasMatch()) e = k;
    }
    if (e < 0) return out;
    const auto m = errorLine().match(lines[e]);
    out.number = m.captured(2).toInt();
    out.kind = m.captured(1);
    QStringList message{m.captured(3).trimmed()};
    static const QRegularExpression fileAt(R"(\bfile (\S+) at line (\d+))");
    for (int k = e + 1; k < lines.size() && k <= e + 6; ++k) {
        const QString row = lines[k];
        if (row.trimmed().isEmpty() || row.startsWith("Enter ") || errorLine().match(row).hasMatch()) break;
        const auto f = fileAt.match(row);
        if (f.hasMatch() && out.file.isEmpty()) { out.file = f.captured(1); out.line = f.captured(2).toInt(); continue; }
        message << row.trimmed();
    }
    static const QRegularExpression header(R"(^(.*\S) Line (\d+):\s*$)");
    for (int k = e - 1; out.file.isEmpty() && k >= qMax(0, e - 2); --k) {
        const auto h = header.match(lines[k]);
        if (h.hasMatch()) { out.file = QDir::fromNativeSeparators(h.captured(1)); out.line = h.captured(2).toInt(); }
    }
    out.message = message.join('\n');
    return out;
}

QStringList errorCallSites(const QString &srcDir, int number, int limit)
{
    static QHash<QString, QStringList> cache;
    const QString key = srcDir + '|' + QString::number(number);
    if (cache.contains(key)) return cache.value(key).mid(0, limit);
    const QRegularExpression call(QString(R"(kb_error\s*\(\s*%1\s*,)").arg(number));
    QStringList sites;
    const QDir dir(srcDir);
    for (const QString &name : dir.entryList({"*.c"}, QDir::Files, QDir::Name)) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString text = QString::fromLatin1(f.readAll());
        if (!text.contains(call)) continue;
        int line = 1, from = 0;
        auto it = call.globalMatch(text);
        while (it.hasNext()) {
            const int at = int(it.next().capturedStart());
            line += int(QStringView(text).mid(from, at - from).count('\n'));
            from = at;
            sites << QString("src/%1:%2").arg(name).arg(line);
        }
    }
    cache.insert(key, sites);
    return sites.mid(0, limit);
}

void installEditorMenus()
{
    Ide::FeEditor::contextMenuHook = [](Ide::FeEditor *e, QMenu *menu, const QPoint &at) {
        if (auto *shell = dynamic_cast<Shell *>(e->window())) addEditorMenuItems(*shell, e, menu, at);
    };
}

void addEditorMenuItems(Shell &shell, Ide::FeEditor *e, QMenu *menu, const QPoint &at)
{
    auto *w = shell.editorWorkspace;
    if (!w || !shell.chat) return;
    int index = -1;
    for (int i = 0; i < w->documentCount(); ++i)
        if (w->editorAt(i) == e) index = i;
    if (index < 0) return;
    const QString path = w->pathAt(index);
    int line = 0, column = 0;
    clickedAt(e, at, &line, &column);
    menu->addSeparator();
    const bool selected = e->hasSelectedText();
    QPointer<Ide::FeEditor> editor(e);
    auto *explain = menu->addAction(selected ? QString("Explain selection") : QString("Explain line %1").arg(line + 1), menu,
                                    [&shell, editor, path, line] { if (editor) explainSelection(shell, editor, path, line); });
    explain->setObjectName("editorExplainSelection");
    explain->setToolTip("Ask the agent in the Chat tab to explain the selected text, or this line");
    const Ide::FeIndex *ix = w->indexAt(index);
    const int symbol = ix ? ix->symbolAt(line, column) : -1;
    if (symbol >= 0 && ix->symbols[symbol].kind != Ide::SymbolKind::Section && ix->symbols[symbol].kind != Ide::SymbolKind::File) {
        const SymbolUses uses = usesOf(*ix, symbol);
        auto *used = menu->addAction(QString("Find where %1 is used").arg(uses.name), menu,
                                     [&shell, uses, path] { findWhereUsed(shell, uses, path); });
        used->setObjectName("editorFindWhereUsed");
        used->setToolTip("Ask the agent in the Chat tab where this symbol is used, with the uses the Editor found");
    }
}

void addConsoleMenuItems(Shell &shell, QPlainTextEdit *transcript, QMenu *menu, const QPoint &at)
{
    if (!shell.chat) return;
    const QTextBlock block = transcript->cursorForPosition(at).block();
    QStringList lines;
    const int first = qMax(0, block.blockNumber() - 6);
    for (QTextBlock b = transcript->document()->findBlockByNumber(first); b.isValid() && b.blockNumber() <= block.blockNumber() + 8; b = b.next())
        lines << b.text();
    const EngineError error = parseEngineError(lines, block.blockNumber() - first);
    if (error.number < 0) return;
    menu->addSeparator();
    auto *explain = menu->addAction(QString("Explain error %1").arg(error.number), menu, [&shell, error] { explainError(shell, error); });
    explain->setObjectName("consoleExplainError");
    explain->setToolTip("Ask the agent in the Chat tab what this engine error means, with its call site and manual section");
}

}
