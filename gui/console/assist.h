#pragma once
// Console assistance (D-221): ghost completion, a lexical check of the typed
// line, help-topic lookup in doc/evhelp.txt, and the request and reply shapes
// of the optional AI help.  Pure logic: no widgets, no engine.  Nothing here
// evaluates an Evolver expression or decides what the engine will accept;
// the engine stays the authority, and every finding is advice.
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Console {

struct Keyword { QString name, category; };
// The engine's own keyword tables (gui/console/keywords.inc).
const QVector<Keyword> &builtinKeywords();

// doc/evhelp.txt, the file the engine's `help` command reads.
class HelpIndex {
public:
    bool load(const QString &path);
    void loadText(const QString &text);
    bool isEmpty() const { return order.isEmpty(); }
    // Exact topic first, then case-insensitive; empty when none.
    QString topic(const QString &name) const;
    QString entry(const QString &name) const;
    QString summary(const QString &name) const;   // first sentence, one line
    QStringList topics() const { return order; }
    // Topics within a small edit distance or sharing a prefix, best first.
    QStringList similar(const QString &word,int count=5) const;
    // Topics whose name or text best match the words of a question.
    QStringList search(const QString &question,int count=8) const;
    // Topics whose text names this topic as a word ("see also").
    QStringList mentioning(const QString &name,int count=6) const;
private:
    QStringList order;
    QHash<QString,QString> text;
    QHash<QString,QString> folded;   // lower-case name -> topic
};

// Every word the console knows: keywords, help topics and published names.
class Vocabulary {
public:
    void setHelp(const HelpIndex *index);
    bool setUserNames(const QStringList &names);   // procedures, variables, quantities...; true on change
    bool known(const QString &word) const;
    QString category(const QString &word) const;    // "command", "toggle", "user", "topic"... or empty
    // Completions for a word prefix; statement-start puts commands first.
    QStringList complete(const QString &prefix,bool statementStart,int count=8,bool includeExact=false) const;
    // The nearest known word to a misspelling, or empty.
    QString closest(const QString &word) const;
    const QStringList &userNames() const { return user; }
private:
    void rebuild();
    const HelpIndex *help=nullptr;
    QStringList user;
    QHash<QString,QString> exact;    // name -> category (single letters are case-sensitive)
    QHash<QString,QString> folded;   // lower-case name -> category
    QStringList ordered;             // completion candidates
};

// The identifier that ends at the cursor; start receives its first index.
QString wordBefore(const QString &text,int cursor,int *start=nullptr);
bool inCommandText(const QString &line,int cursor);
bool atStatementStart(const QString &text,int wordStart);

// The text that would complete the line: a newer history entry that extends
// it, else the best vocabulary word for the identifier at its end.  Only the
// part after the typed text is returned (the ghost).
QString suggestion(const QString &text,const QStringList &history,const Vocabulary &vocabulary);

struct Issue {
    enum Severity { Warning, Error };
    int start=0, length=0;
    Severity severity=Error;
    QString message;
};
// Lexical check of one command line: strings, comments, brackets and the word
// that starts each statement.  Unknown names are judged against vocabulary.
// cursor: the caret position; a word still being typed there that begins a
// known word is not reported yet (-1: judge every word).
QVector<Issue> lint(const QString &text,const Vocabulary &vocabulary,int cursor=-1);
bool hasError(const QVector<Issue> &issues);

struct HelpRequest {
    enum Kind { NotHelp, Overview, Topic, Unknown, Question };
    Kind kind=NotHelp;
    QString topic;          // Topic: the canonical topic; Unknown: the word
    QString question;       // Question: the text after `help`
    QStringList suggestions;// Unknown: similar topics
};
HelpRequest classifyHelp(const QString &line,const HelpIndex &index,const Vocabulary &vocabulary);

// Transcript line classes for highlighting.
enum class LineKind { Plain, Echo, Error, Warning, Note, Assistant };
LineKind classifyLine(const QString &line);

// The local manual page and anchor for a topic, from doc/*.htm `name=` anchors.
QString manualAnchor(const QString &documentationDirectory,const QString &topic);

// AI help.  The context is built from the help entries that match the
// question, the published state and the end of the transcript.
QString aiSystemPrompt();
QString aiUserPrompt(const QString &question,const HelpIndex &index,const QJsonObject &state,
                     const QString &transcriptTail,const QStringList &userNames);
QJsonObject geminiRequest(const QString &system,const QString &user);
QString geminiAnswer(const QByteArray &reply,QString *error);
// Inline `code` spans of an answer, in order, single-line and de-duplicated.
QStringList codeSpans(const QString &answer);

} // namespace Console
