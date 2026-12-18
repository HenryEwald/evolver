#pragma once
// The user's change request (2026-12-11): the console transcript reads as
// command cards. Each "> command" line through its "[execution N completed"
// line is drawn as one box, and the box folds its output under the header.
// Display only: the document keeps every line, so copying, the AI help tail
// and the verify routes read the same plain text as before.
// S1: the shell marks a card's head when it echoes a dispatched command and
// its end when the protocol completes that command's journal group. Printed
// text that looks like either is ordinary output and never opens, closes or
// retargets a card.
#include <QPlainTextEdit>
#include <QTextBlock>

namespace Console {

class TranscriptView : public QPlainTextEdit
{
public:
    explicit TranscriptView(QWidget *parent=nullptr);

    struct Card {
        QTextBlock head, last;     // the "> " line and the card's last line
        int group=-1;              // the journal group whose echo opened it
        bool finished=false;       // the "[execution N completed" line arrived
        bool error=false;          // an engine error line, or a failed outcome
        QString outcome;           // "ok", "error", "cancelled", ...
        int lines=0;               // non-empty lines under the header
        bool isValid() const { return head.isValid(); }
    };
    // The card whose header or output holds block; invalid outside cards.
    Card cardAt(const QTextBlock &block) const;
    Card lastCard() const;
    QList<Card> cards() const;

    // The echo of a dispatched command (journal group) and the completion
    // line the protocol wrote for that group.
    void markHead(const QTextBlock &block,int group);
    void markEnd(const QTextBlock &block,int group,const QString &outcome);

    bool folded(const QTextBlock &head) const;
    void setFolded(const Card &card,bool fold);
    void foldAll(bool fold);
    // Shown on the header's right, before the outcome; exact is the tooltip.
    void setSummary(const QTextBlock &head,const QString &text,const QString &exact);
    QString summary(const QTextBlock &head) const;
    QString exactSummary(const QTextBlock &head) const;
    // Where a click folds or opens the card: the chevron and the badge.
    QList<QRect> toggleAreas(const QTextBlock &head) const;

    // A finished, successful card with more than foldLines output lines
    // folds when the next command starts.
    bool autoFold=true;
    static constexpr int foldLines=6;
    // The reader is at the end, so new output scrolls into view.
    bool followTail=true;

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    bool viewportEvent(QEvent *) override;

private:
    struct Hotspot { QRect area; int block; QString tip; };
    QList<Hotspot> hotspots;   // from the last paint, in viewport coordinates
    const Hotspot *hotspotAt(const QPoint &at) const;
    void blocksChanged();
    void showOrphans();
    bool showingOrphans=false;
};

} // namespace Console
