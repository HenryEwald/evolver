#include "transcriptview.h"
#include "assist.h"
#include "../theme.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QAbstractTextDocumentLayout>
#include <QPainterPath>
#include <QScrollBar>
#include <QTextDocument>
#include <QTimer>
#include <QToolTip>

namespace Console {

namespace {

// S1: a card's head and end are marked by the dispatch and completion
// events that wrote them, never inferred from printed text. Output that
// looks like an echo or a completion line is plain output.
class CardData : public QTextBlockUserData
{
public:
    enum Role { None, Head, End } role=None;
    int group=-1;              // the journal group that wrote this line
    QString outcome;           // End only: the protocol outcome
    bool folded=false;
    QString summary, exact;
};

CardData *dataOf(const QTextBlock &block) { return static_cast<CardData *>(block.userData()); }
bool isHead(const QTextBlock &block) { const auto *d=dataOf(block); return d && d->role==CardData::Head; }
bool isEnd(const QTextBlock &block) { const auto *d=dataOf(block); return d && d->role==CardData::End; }

CardData *ensureData(QTextBlock block)
{
    if(!block.userData()) block.setUserData(new CardData);
    return dataOf(block);
}

QColor mix(const QColor &a,const QColor &b,double t)
{
    return QColor::fromRgbF(a.redF()+(b.redF()-a.redF())*t,a.greenF()+(b.greenF()-a.greenF())*t,
                            a.blueF()+(b.blueF()-a.blueF())*t);
}

} // namespace

TranscriptView::TranscriptView(QWidget *parent) : QPlainTextEdit(parent)
{
    setObjectName("consoleTranscript");
    // Room for the card's border and outcome stripe left of the text.
    document()->setDocumentMargin(8);
    viewport()->setMouseTracking(true);
    connect(document(),&QTextDocument::blockCountChanged,this,[this](int) { blocksChanged(); });
    // Eviction at the block limit keeps the count, so it is seen as a removal
    // at the start of the document.
    connect(document(),&QTextDocument::contentsChange,this,[this](int at,int removed,int) {
        if(at==0 && removed>0) showOrphans();
    });
    // A reader's own scroll decides whether the tail is followed. A hidden
    // view keeps the last decision; its scroll range is not current. A range
    // that grows under the reader leaves the value, and the decision, alone.
    connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this](int value) {
        if(isVisible()) followTail=value>=verticalScrollBar()->maximum();
    });
    connect(verticalScrollBar(),&QScrollBar::rangeChanged,this,[this](int,int maximum) {
        if(followTail && isVisible() && verticalScrollBar()->value()<maximum) verticalScrollBar()->setValue(maximum);
    });
}

// Output that arrived while the console was hidden (Apply from Design) was
// placed against a stale scroll range; show the tail when it is followed.
void TranscriptView::showEvent(QShowEvent *event)
{
    QPlainTextEdit::showEvent(event);
    QTimer::singleShot(0,this,[this] { if(followTail && isVisible()) verticalScrollBar()->setValue(verticalScrollBar()->maximum()); });
}

TranscriptView::Card TranscriptView::cardAt(const QTextBlock &block) const
{
    Card card;
    QTextBlock head;
    for(auto b=block;b.isValid();b=b.previous())
        if(isHead(b)) { head=b; break; }
    if(!head.isValid()) return card;
    card.head=head;
    card.group=dataOf(head)->group;
    card.last=card.head;
    // The card runs to the next head or to the end its own group wrote. An
    // end of another group (a hidden dump) is an ordinary line here.
    for(auto b=card.head.next();b.isValid();b=b.next()) {
        if(isHead(b)) break;
        card.last=b;
        if(isEnd(b) && dataOf(b)->group==card.group) {
            card.finished=true;
            card.outcome=dataOf(b)->outcome;
            if(card.outcome!="ok") card.error=true;
            break;
        }
        const auto text=b.text();
        if(text.isEmpty() || isEnd(b)) continue;
        ++card.lines;
        if(classifyLine(text)==LineKind::Error) card.error=true;
    }
    // A line after the card's end belongs to no card.
    if(block.blockNumber()>card.last.blockNumber()) return {};
    return card;
}

TranscriptView::Card TranscriptView::lastCard() const
{
    for(auto b=document()->lastBlock();b.isValid();b=b.previous())
        if(isHead(b)) return cardAt(b);
    return {};
}

QList<TranscriptView::Card> TranscriptView::cards() const
{
    QList<Card> all;
    for(auto b=document()->firstBlock();b.isValid();b=b.next())
        if(isHead(b)) { all<<cardAt(b); b=all.last().last; }
    return all;
}

bool TranscriptView::folded(const QTextBlock &head) const
{
    const auto *data=dataOf(head);
    return data && data->folded;
}

void TranscriptView::setFolded(const Card &card,bool fold)
{
    if(!card.isValid()) return;
    ensureData(card.head)->folded=fold;
    for(auto b=card.head.next();b.isValid();b=b.next()) {
        b.setVisible(!fold);
        b.setLineCount(fold?0:qMax(1,b.layout()->lineCount()));
        if(b==card.last) break;
    }
    const int from=card.head.position();
    const int to=qMin(card.last.position()+card.last.length(),document()->characterCount());
    document()->markContentsDirty(from,to-from);
    // The layout recounts lines but does not resize the scroll range for a
    // visibility change; announcing the size makes the editor re-range it.
    auto *layout=document()->documentLayout();
    emit layout->documentSizeChanged(layout->documentSize());
    viewport()->update();
}

void TranscriptView::foldAll(bool fold)
{
    for(const auto &card:cards())
        if(!fold || card.lines>0) setFolded(card,fold);
}

void TranscriptView::setSummary(const QTextBlock &head,const QString &text,const QString &exact)
{
    if(!head.isValid()) return;
    auto *data=ensureData(head);
    data->summary=text;
    data->exact=exact;
    viewport()->update();
}

QString TranscriptView::summary(const QTextBlock &head) const
{
    const auto *data=dataOf(head);
    return data?data->summary:QString();
}

QString TranscriptView::exactSummary(const QTextBlock &head) const
{
    const auto *data=dataOf(head);
    return data?data->exact:QString();
}

QList<QRect> TranscriptView::toggleAreas(const QTextBlock &head) const
{
    QList<QRect> areas;
    for(const auto &spot:hotspots) if(spot.block==head.blockNumber()) areas<<spot.area;
    return areas;
}

void TranscriptView::markHead(const QTextBlock &block,int group)
{
    if(!block.isValid()) return;
    auto *data=ensureData(block);
    data->role=CardData::Head; data->group=group;
    // The echo arrived under a folded card that never finished, which hid it
    // as that card's output; a head is always shown.
    if(!block.isVisible()) {
        QTextBlock shown=block;
        shown.setVisible(true);
        shown.setLineCount(qMax(1,shown.layout()->lineCount()));
        document()->markContentsDirty(block.position(),block.length());
        auto *layout=document()->documentLayout();
        emit layout->documentSizeChanged(layout->documentSize());
    }
    // A command just echoed: fold the finished card before it.
    if(autoFold)
        for(auto p=block.previous();p.isValid();p=p.previous()) {
            if(!isHead(p)) continue;
            const auto before=cardAt(p);
            if(before.finished && !before.error && before.lines>foldLines && !folded(before.head))
                setFolded(before,true);
            break;
        }
    viewport()->update();
}

void TranscriptView::markEnd(const QTextBlock &block,int group,const QString &outcome)
{
    if(!block.isValid() || isHead(block) || isEnd(block)) return;
    auto *data=ensureData(block);
    data->role=CardData::End; data->group=group; data->outcome=outcome;
    viewport()->update();
}

void TranscriptView::showOrphans()
{
    // S1 retention: when the head of a folded card is evicted from the top,
    // its hidden output is left without a chevron to open it. Those lines
    // belong to no card now; show them. Folded output is one hidden run, so
    // the walk stops at the first visible line or the next head.
    if(showingOrphans) return;
    showingOrphans=true;
    int to=-1;
    for(auto b=document()->firstBlock();b.isValid() && !isHead(b) && !b.isVisible();b=b.next()) {
        b.setVisible(true);
        b.setLineCount(qMax(1,b.layout()->lineCount()));
        to=b.position()+b.length();
    }
    if(to>0) {
        document()->markContentsDirty(0,qMin(to,document()->characterCount()));
        auto *layout=document()->documentLayout();
        emit layout->documentSizeChanged(layout->documentSize());
    }
    showingOrphans=false;
}

void TranscriptView::blocksChanged()
{
    const auto last=document()->lastBlock();
    // Output arriving under a card the reader folded stays folded.
    const auto open=cardAt(last);
    if(open.isValid() && folded(open.head) && last!=open.head && last.isVisible()) setFolded(open,true);
}

void TranscriptView::paintEvent(QPaintEvent *event)
{
    const auto &tokens=Theme::tokens(Theme::current());
    const auto offset=contentOffset();
    const int width=viewport()->width();
    const int height=viewport()->height();
    const QColor base=palette().color(QPalette::Base);
    const QColor header=mix(base,tokens.raised,0.85);
    const QColor body=mix(base,tokens.raised,0.3);
    auto geometry=[&](const QTextBlock &b) { return blockBoundingGeometry(b).translated(offset); };
    auto statusColor=[&](const Card &c) {
        if(!c.finished) return tokens.accent;
        if(c.error) return c.outcome=="cancelled"?tokens.warning:tokens.error;
        return tokens.finish;
    };

    // The cards that reach into the viewport, top to bottom.
    struct Shown { Card card; QRectF box, head; };
    QList<Shown> shown;
    auto block=firstVisibleBlock();
    Card card=cardAt(block);
    while(true) {
        if(!card.isValid()) {
            for(;block.isValid() && geometry(block).top()<=height;block=block.next())
                if(isHead(block)) { card=cardAt(block); break; }
            if(!card.isValid()) break;
        }
        const auto head=geometry(card.head);
        if(head.top()>height) break;
        auto end=folded(card.head)?card.head:card.last;
        while(end!=card.head && !end.isVisible()) end=end.previous();
        const QRectF box(2.5,head.top()+1.5,width-5,geometry(end).bottom()-head.top()-2);
        shown<<Shown{card,box,head};
        block=card.last.next();
        card=Card();
    }

    {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        for(const auto &s:shown) {
            QPainterPath path;
            path.addRoundedRect(s.box,4,4);
            painter.setClipPath(path);
            painter.fillRect(s.box,body);
            painter.fillRect(QRectF(s.box.left(),s.box.top(),s.box.width(),s.head.bottom()-s.box.top()),header);
            painter.fillRect(QRectF(s.box.left(),s.box.top(),3,s.box.height()),statusColor(s.card));
            painter.setClipping(false);
            painter.setPen(QPen(tokens.border,1));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }
    }
    QPlainTextEdit::paintEvent(event);

    // Over the text: the chevron replaces the "> " prefix, and the badge on
    // the header's right names the outcome and any published values.
    hotspots.clear();
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    const auto metrics=fontMetrics();
    for(const auto &s:shown) {
        const auto &c=s.card;
        const bool isFolded=folded(c.head);
        QTextCursor at(c.head);
        const QRect start=cursorRect(at);
        at.setPosition(c.head.position()+2);
        const QRect prefix=cursorRect(at);
        const QRect chevron(start.left()-1,start.top(),prefix.left()-start.left(),start.height());
        painter.fillRect(chevron,header);
        const QPointF centre=QRectF(chevron).center();
        const double r=qMin(4.5,start.height()*0.28);
        QPolygonF triangle;
        if(isFolded) triangle<<QPointF(centre.x()-r*0.6,centre.y()-r)<<QPointF(centre.x()+r*0.8,centre.y())<<QPointF(centre.x()-r*0.6,centre.y()+r);
        else triangle<<QPointF(centre.x()-r,centre.y()-r*0.6)<<QPointF(centre.x()+r,centre.y()-r*0.6)<<QPointF(centre.x(),centre.y()+r*0.8);
        painter.setPen(Qt::NoPen);
        painter.setBrush(tokens.accent);
        painter.drawPolygon(triangle);
        const QString foldTip=isFolded?QStringLiteral("Show this command's output"):QStringLiteral("Fold this command's output");
        hotspots<<Hotspot{chevron,c.head.blockNumber(),foldTip};

        QString status;
        if(!c.finished) status=QStringLiteral("running");
        else if(c.error) status=QStringLiteral("✗ ")+(c.outcome=="ok"?QStringLiteral("error"):c.outcome);
        else status=QStringLiteral("✓ ")+c.outcome;
        const QString count=isFolded && c.lines>0?QStringLiteral(" · %1 %2").arg(c.lines).arg(c.lines==1?"line":"lines"):QString();
        // The header text ends here when it fits on one line.
        at.setPosition(c.head.position()+c.head.length()-1);
        const QRect endOfText=cursorRect(at);
        const int textEnd=endOfText.top()==start.top()?endOfText.right():width;
        const int right=int(s.box.right())-8;
        const int fixed=metrics.horizontalAdvance(status+count);
        if(right-fixed<textEnd+16) continue;
        const auto *data=dataOf(c.head);
        QString summaryText;
        if(data && !data->summary.isEmpty()) {
            const int room=right-fixed-textEnd-16-metrics.horizontalAdvance(QStringLiteral("   "));
            if(room>40) summaryText=metrics.elidedText(data->summary,Qt::ElideRight,room)+QStringLiteral("   ");
        }
        const int summaryWidth=metrics.horizontalAdvance(summaryText);
        const int left=right-fixed-summaryWidth;
        const QRect badge(left-4,start.top(),right-left+8,start.height());
        painter.fillRect(badge,header);
        painter.setFont(font());
        painter.setPen(tokens.mutedText);
        painter.drawText(QRect(left,start.top(),summaryWidth,start.height()),Qt::AlignVCenter|Qt::AlignLeft,summaryText);
        const int statusWidth=metrics.horizontalAdvance(status);
        painter.setPen(statusColor(c));
        painter.drawText(QRect(left+summaryWidth,start.top(),statusWidth,start.height()),Qt::AlignVCenter|Qt::AlignLeft,status);
        painter.setPen(tokens.mutedText);
        painter.drawText(QRect(left+summaryWidth+statusWidth,start.top(),right-left-summaryWidth-statusWidth+1,start.height()),
                         Qt::AlignVCenter|Qt::AlignLeft,count);
        const QString exact=data && !data->exact.isEmpty()?data->exact+QStringLiteral("\n"):QString();
        hotspots<<Hotspot{badge,c.head.blockNumber(),exact+foldTip};
    }
}

const TranscriptView::Hotspot *TranscriptView::hotspotAt(const QPoint &at) const
{
    for(const auto &spot:hotspots) if(spot.area.contains(at)) return &spot;
    return nullptr;
}

void TranscriptView::mousePressEvent(QMouseEvent *event)
{
    if(event->button()==Qt::LeftButton) if(const auto *spot=hotspotAt(event->position().toPoint())) {
        const auto card=cardAt(document()->findBlockByNumber(spot->block));
        if(card.isValid()) {
            setFolded(card,!folded(card.head));
            event->accept();
            return;
        }
    }
    QPlainTextEdit::mousePressEvent(event);
}

void TranscriptView::mouseMoveEvent(QMouseEvent *event)
{
    viewport()->setCursor(hotspotAt(event->position().toPoint())?Qt::PointingHandCursor:Qt::IBeamCursor);
    QPlainTextEdit::mouseMoveEvent(event);
}

bool TranscriptView::viewportEvent(QEvent *event)
{
    if(event->type()==QEvent::ToolTip) {
        auto *help=static_cast<QHelpEvent *>(event);
        if(const auto *spot=hotspotAt(help->pos())) QToolTip::showText(help->globalPos(),spot->tip,viewport(),spot->area);
        else QToolTip::hideText();
        return true;
    }
    return QPlainTextEdit::viewportEvent(event);
}

} // namespace Console
