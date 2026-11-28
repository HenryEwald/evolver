#pragma once
// D-221: the console's command line and transcript colouring.  The line is
// still the one QLineEdit the shell has always dispatched from; this class
// adds only local aids that never reach the engine on their own.
#include "assist.h"

#include <QLineEdit>
#include <QPointer>
#include <QSyntaxHighlighter>
#include <functional>

class QLabel;
namespace Ide { class CompletionPopup; }

class ConsoleInput : public QLineEdit
{
public:
    explicit ConsoleInput(QWidget *parent=nullptr);

    Console::Vocabulary vocabulary;
    // False while the engine waits for a prompt answer: the reply is free text.
    void setAssistEnabled(bool on);
    bool assistEnabled() const { return assist; }

    QString ghost() const { return ghostText; }
    bool acceptGhost();
    // A whole-line suggestion shown while the line is empty (AI help).
    void setSuggestion(const QString &line);
    QString suggestionLine() const { return offered; }

    QStringList history() const { return entries; }
    void setHistory(const QStringList &list);
    void remember(const QString &line);

    QVector<Console::Issue> issues() const { return found; }
    // Recompute ghost, check and hint (after a vocabulary change).
    void refresh();
    // Message shown under the line; severity -1 plain, 0 warning, 1 error.
    std::function<void(const QString &,int)> hintChanged;
    // Summary of the word at the cursor, for the hint line.
    std::function<QString(const QString &)> describe;

protected:
    bool event(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void focusOutEvent(QFocusEvent *) override;

private:
    void textEdited();
    void applyFormats();
    void updateHint();
    void browse(int step);
    void showCompletions();
    QPointer<Ide::CompletionPopup> completions;

    bool assist=true;
    QString ghostText, offered;
    QStringList entries;
    int browsing=-1;          // index into entries while Up/Down browses
    QString draft;            // the line before browsing started
    QVector<Console::Issue> found;
    bool applying=false;      // inside the formats event
};

// Colours engine errors, warnings, echoed commands and AI help in the
// transcript.  Display only: the transcript text is unchanged.
class TranscriptHighlighter : public QSyntaxHighlighter
{
public:
    explicit TranscriptHighlighter(QTextDocument *document);
protected:
    void highlightBlock(const QString &text) override;
};
