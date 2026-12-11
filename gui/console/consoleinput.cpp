#include "consoleinput.h"
#include "../theme.h"
#include "../ide/completionpopup.h"

#include <QCoreApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QTextCharFormat>

namespace {
constexpr int historyLimit=500;
}

ConsoleInput::ConsoleInput(QWidget *parent) : QLineEdit(parent)
{
    setObjectName("consoleInput");
    connect(this,&QLineEdit::textEdited,this,[this] { browsing=-1; textEdited(); });
    // setText (history, Tab, a cleared line) recomputes too.
    connect(this,&QLineEdit::textChanged,this,[this] {
        if(!text().isEmpty() && !offered.isEmpty()) setSuggestion({});
        refresh();
    });
    // The check of a word still being typed depends on the caret.
    connect(this,&QLineEdit::cursorPositionChanged,this,[this] { if(!applying) refresh(); });
}

void ConsoleInput::setAssistEnabled(bool on)
{
    if(assist==on) return;
    assist=on;
    refresh();
}

void ConsoleInput::textEdited() { refresh(); }

void ConsoleInput::refresh()
{
    const auto line=text();
    ghostText=assist && browsing<0?Console::suggestion(line,entries,vocabulary):QString();
    found=assist?Console::lint(line,vocabulary,cursorPosition()):QVector<Console::Issue>();
    if(completions && completions->isVisible()) showCompletions();
    applyFormats();
    updateHint();
    update();
}

void ConsoleInput::showCompletions()
{
    const QString line=text();
    const int cursor=cursorPosition();
    if(!assist || !Console::inCommandText(line,cursor)) {
        if(completions) completions->hide();
        return;
    }
    int start;
    const QString prefix=Console::wordBefore(line,cursor,&start);
    if(prefix.isEmpty() && start<cursor) {
        if(completions) completions->hide();
        return;
    }
    if(!completions) {
        completions=new Ide::CompletionPopup(window());
        connect(this,&QObject::destroyed,completions,&QObject::deleteLater);
        completions->setAccessibleName("Console completions");
        completions->accepted=[this](const Ide::CompletionItem &item) {
            const QString command=text();
            int begin;
            Console::wordBefore(command,cursorPosition(),&begin);
            int end=cursorPosition();
            while(end<command.size() && (command[end].isLetterOrNumber() || command[end]==u'_')) ++end;
            completions->hide();
            setSelection(begin,end-begin);
            insert(item.insertText);
        };
    }
    if(completions->parentWidget()!=window()) completions->setParent(window());
    const auto names=vocabulary.complete(prefix,Console::atStatementStart(line,start),-1,true);
    QVector<Ide::CompletionItem> items;
    items.reserve(names.size());
    for(const auto &name:names)
        items.append({name,name,vocabulary.category(name),{},{},0});
    completions->showItems(items,{},mapTo(window(),cursorRect().bottomLeft()),Theme::current()==Theme::Scheme::Dark);
}

bool ConsoleInput::acceptGhost()
{
    if(text().isEmpty() && !offered.isEmpty()) {
        const auto line=offered;
        setSuggestion({});
        setText(line);
    } else if(!ghostText.isEmpty() && cursorPosition()==text().size()) {
        setText(text()+ghostText);
    } else return false;
    end(false);
    return true;
}

void ConsoleInput::setSuggestion(const QString &line)
{
    if(offered==line) return;
    // The placeholder and an offered line would overlap; hide one.
    if(offered.isEmpty() && !line.isEmpty()) setProperty("assistPlaceholder",placeholderText());
    offered=line;
    setPlaceholderText(offered.isEmpty()?property("assistPlaceholder").toString():QString());
    updateHint();
    update();
}

void ConsoleInput::setHistory(const QStringList &list)
{
    entries=list.mid(qMax(0,int(list.size())-historyLimit));
    browsing=-1;
}

void ConsoleInput::remember(const QString &line)
{
    if(line.trimmed().isEmpty()) return;
    entries.removeAll(line);
    entries<<line;
    while(entries.size()>historyLimit) entries.removeFirst();
    browsing=-1;
}

void ConsoleInput::browse(int step)
{
    if(entries.isEmpty()) return;
    if(browsing<0) {
        if(step>0) return;
        draft=text();
        browsing=entries.size();
    }
    // Typed text filters the history, as in fish and zsh.
    int at=browsing;
    for(;;) {
        at+=step;
        if(at<0) return;
        if(at>=entries.size()) { browsing=-1; setText(draft); end(false); return; }
        if(draft.isEmpty() || entries[at].startsWith(draft)) break;
    }
    browsing=at;
    setText(entries[at]);
    end(false);
}

bool ConsoleInput::event(QEvent *e)
{
    // Tab normally moves focus before keyPressEvent sees it.
    if(e->type()==QEvent::KeyPress) {
        auto key=static_cast<QKeyEvent *>(e);
        if(key->key()==Qt::Key_Space && key->modifiers()==Qt::ControlModifier && assist) {
            showCompletions();
            return true;
        }
        if(completions && completions->handleKey(key)) return true;
        if(key->key()==Qt::Key_Tab && !(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier)) && acceptGhost())
            return true;
    }
    return QLineEdit::event(e);
}

void ConsoleInput::keyPressEvent(QKeyEvent *e)
{
    switch(e->key()) {
    case Qt::Key_Up: browse(-1); return;
    case Qt::Key_Down: browse(+1); return;
    case Qt::Key_Right:
    case Qt::Key_End:
        if(e->modifiers()==Qt::NoModifier && cursorPosition()==text().size() && acceptGhost()) return;
        break;
    case Qt::Key_Escape:
        if(!offered.isEmpty()) { setSuggestion({}); return; }
        if(!ghostText.isEmpty()) { ghostText.clear(); updateHint(); update(); return; }
        if(!text().isEmpty()) { browsing=-1; clear(); return; }
        break;
    default: break;
    }
    QLineEdit::keyPressEvent(e);
}

void ConsoleInput::focusOutEvent(QFocusEvent *e)
{
    if(completions) completions->hide();
    QLineEdit::focusOutEvent(e);
    update();
}

void ConsoleInput::applyFormats()
{
    // QLineEdit draws per-range formats only through an input-method event
    // whose attributes are relative to the cursor; no text changes.
    const auto &tokens=Theme::tokens(Theme::current());
    QList<QInputMethodEvent::Attribute> attributes;
    for(const auto &issue:found) {
        QTextCharFormat format;
        const QColor colour=issue.severity==Console::Issue::Error?tokens.error:tokens.warning;
        if(issue.severity==Console::Issue::Error) format.setForeground(colour);
        format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        format.setUnderlineColor(colour);
        attributes<<QInputMethodEvent::Attribute(QInputMethodEvent::TextFormat,
                                                  issue.start-cursorPosition(),issue.length,format);
    }
    QInputMethodEvent event(QString(),attributes);
    applying=true;
    QCoreApplication::sendEvent(this,&event);
    applying=false;
    setToolTip(found.isEmpty()?QString():found.first().message);
}

void ConsoleInput::updateHint()
{
    QString message; int severity=-1;
    for(const auto &issue:found)
        if(issue.severity==Console::Issue::Error) { message=issue.message; severity=1; break; }
    if(message.isEmpty() && !found.isEmpty()) { message=found.first().message; severity=0; }
    if(message.isEmpty() && text().isEmpty() && !offered.isEmpty())
        message="Tab inserts the suggested command: "+offered;
    if(message.isEmpty() && !ghostText.isEmpty() && cursorPosition()==text().size())
        message="Tab or Right accepts: "+text()+ghostText;
    if(message.isEmpty() && assist && describe) {
        // The word under or before the cursor.
        int start=0;
        const auto line=text();
        int end=cursorPosition();
        while(end<line.size() && (line[end].isLetterOrNumber() || line[end]==QLatin1Char('_'))) ++end;
        const auto word=Console::wordBefore(line,end,&start);
        if(!word.isEmpty()) {
            const auto summary=describe(word);
            if(!summary.isEmpty()) message=word+" - "+summary;
        }
    }
    const auto key=message+QChar(0)+QString::number(severity);
    if(property("hintKey").toString()==key) return;
    setProperty("hintKey",key);
    if(hintChanged) hintChanged(message,severity);
}

void ConsoleInput::paintEvent(QPaintEvent *e)
{
    QLineEdit::paintEvent(e);
    const bool whole=text().isEmpty() && !offered.isEmpty();
    if(!whole && (ghostText.isEmpty() || cursorPosition()!=text().size())) return;
    QStyleOptionFrame option;
    initStyleOption(&option);
    const QRect area=style()->subElementRect(QStyle::SE_LineEditContents,&option,this);
    const QRect cursor=cursorRect();
    // cursorRect is centred on the caret; the ghost starts just after it.
    const int x=cursor.center().x()+1;
    QPainter painter(this);
    painter.setClipRect(area);
    painter.setPen(palette().color(QPalette::PlaceholderText));
    painter.setFont(font());
    painter.drawText(QRect(x,area.top(),area.right()-x,area.height()),
                     Qt::AlignLeft|Qt::AlignVCenter,whole?offered:ghostText);
}

// ---- transcript -------------------------------------------------------------

TranscriptHighlighter::TranscriptHighlighter(QTextDocument *document) : QSyntaxHighlighter(document) {}

void TranscriptHighlighter::highlightBlock(const QString &text)
{
    const auto &tokens=Theme::tokens(Theme::current());
    // Block state 1: inside an AI answer, between its header and "[end AI help]".
    const bool inAnswer=previousBlockState()==1;
    setCurrentBlockState(inAnswer?1:0);
    if(inAnswer) {
        if(text=="[end AI help]") {
            QTextCharFormat marker; marker.setForeground(tokens.accent);
            setFormat(0,text.size(),marker);
            setCurrentBlockState(0);
            return;
        }
        QTextCharFormat body; body.setForeground(tokens.text); body.setFontItalic(true);
        setFormat(0,text.size(),body);
        static const QRegularExpression code("`[^`]+`");
        QTextCharFormat command; command.setForeground(tokens.accent); command.setFontWeight(QFont::Bold);
        for(auto it=code.globalMatch(text);it.hasNext();) {
            const auto m=it.next();
            setFormat(m.capturedStart(),m.capturedLength(),command);
        }
        return;
    }
    QTextCharFormat format;
    switch(Console::classifyLine(text)) {
    case Console::LineKind::Plain: return;
    case Console::LineKind::Echo:
        format.setForeground(tokens.accent); format.setFontWeight(QFont::Bold); break;
    case Console::LineKind::Error:
        format.setForeground(tokens.error); format.setFontWeight(QFont::Bold); break;
    case Console::LineKind::Warning:
        format.setForeground(tokens.warning); break;
    case Console::LineKind::Note:
        if(text.startsWith("[execution ") && text.contains(" completed: ok at ")) {
            format.setForeground(tokens.finish);
            format.setFontWeight(QFont::DemiBold);
        } else format.setForeground(tokens.mutedText);
        break;
    case Console::LineKind::Assistant:
        format.setForeground(tokens.accent); format.setFontWeight(QFont::Bold);
        if(text.startsWith("[AI help -")) setCurrentBlockState(1);
        break;
    }
    setFormat(0,text.size(),format);
}
