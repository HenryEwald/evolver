#include "learn/learnresults.h"
#include "help/controlhelp.h"
#include "learn/learncard.h"
#include "learn/levelbadge.h"
#include "learn/link.h"
#include "theme.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QVBoxLayout>

namespace Learn {

namespace {

constexpr int SummaryRole = Qt::UserRole + 2, AboutRole = Qt::UserRole + 3, SpansRole = Qt::UserRole + 4, SummarySpansRole = Qt::UserRole + 5;
constexpr int Pad = 8, IconSize = 18;

using Spans = QList<QPair<int, int>>;

QFont bold(QFont f)
{
    f.setBold(true);
    return f;
}

// One line of text, cut to the width, with `spans` marked.
void line(QPainter *p, const QRect &at, const QString &text, const QFont &font, const Spans &spans, const QColor &mark)
{
    const QString shown = QFontMetrics(font).elidedText(text, Qt::ElideRight, at.width());
    const int kept = shown == text ? int(text.size()) : int(shown.size()) - 1;   // without the ellipsis
    QList<QTextLayout::FormatRange> marks;
    for (const auto &[start, length] : spans) {
        QTextLayout::FormatRange range;
        range.start = start;
        range.length = qMin(length, kept - start);
        if (range.length <= 0) continue;
        range.format.setBackground(mark);
        range.format.setForeground(Theme::readableOn(mark));
        marks << range;
    }
    QTextLayout layout(shown, font);
    layout.setFormats(marks);
    layout.beginLayout();
    layout.createLine().setLineWidth(at.width() + Pad);
    layout.endLayout();
    layout.draw(p, at.topLeft());
}

// A result has two lines, the title and the summary, with the matching words marked.
class RowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const int line = QFontMetrics(bold(option.font)).height();
        switch (index.data(SearchResults::RowRole).toInt()) {
        case SearchResults::Header: return {0, line + 18};
        case SearchResults::Result: return {0, line + option.fontMetrics.height() + 12};
        default: return {0, line + 14};
        }
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto scheme = Theme::current();
        const auto &t = Theme::tokens(scheme);
        const int kind = index.data(SearchResults::RowRole).toInt();
        const bool current = option.state & QStyle::State_Selected, over = option.state & QStyle::State_MouseOver;
        const QString title = index.data(Qt::DisplayRole).toString();
        p->save();
        if (kind == SearchResults::Header) {
            p->setFont(bold(option.font));
            p->setPen(t.text);
            p->drawText(option.rect.adjusted(Pad, 8, -Pad, -4), Qt::AlignLeft | Qt::AlignBottom, title);
            p->restore();
            return;
        }
        const QColor back = current ? Theme::selectedFill(scheme) : t.hover;
        if (current || over) {
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(back);
            p->drawRoundedRect(option.rect.adjusted(1, 1, -1, -1), 4, 4);
        }
        const QColor ink = current || over ? Theme::readableOn(back) : t.text;
        QRect r = option.rect.adjusted(Pad, 5, -Pad, -5);
        const QRect icon(r.left(), r.center().y() - IconSize / 2, IconSize, IconSize);
        index.data(Qt::DecorationRole).value<QIcon>().paint(p, icon);
        r.setLeft(icon.right() + 1 + Pad);

        const QString about = index.data(AboutRole).toString();
        if (!about.isEmpty()) {
            const int width = option.fontMetrics.horizontalAdvance(about);
            p->setFont(option.font);
            p->setPen(current || over ? ink : t.mutedText);
            p->drawText(r, Qt::AlignRight | Qt::AlignVCenter, about);
            r.setRight(r.right() - width - 2 * Pad);
        }

        const bool two = kind == SearchResults::Result;
        const QFont titleFont = two ? bold(option.font) : option.font;
        const int height = QFontMetrics(titleFont).height();
        const QColor mark = current ? t.accent : Theme::selectedFill(scheme);
        p->setPen(ink);
        line(p, QRect(r.left(), two ? r.top() : r.center().y() - height / 2, r.width(), height), title, titleFont,
             index.data(SpansRole).value<Spans>(), mark);
        if (two) {
            p->setPen(current || over ? ink : t.mutedText);
            line(p, QRect(r.left(), r.bottom() + 1 - option.fontMetrics.height(), r.width(), option.fontMetrics.height()),
                 index.data(SummaryRole).toString(), option.font, index.data(SummarySpansRole).value<Spans>(), mark);
        }
        p->restore();
    }
};

struct Section { Match::Kind kind; const char *title, *icon; };
constexpr Section sections[] = {{Match::Tutorial, "Tutorials", "graduation-cap"},
                                {Match::Control, "Quick guides for controls", "mouse-pointer-click"},
                                {Match::Manual, "Manual", "book-open"}};

// What stands at the right of a result: enough to tell equal titles apart.
QString aboutOf(const Match &m)
{
    QStringList list;
    if (m.kind == Match::Tutorial) {
        if (const Entry *e = bundled().find(m.id)) {
            if (const int level = levelNumber(e->level)) list << levelWord(level);
            list << facts(*e);
        }
    } else if (m.kind == Match::Control) {
        if (const auto *h = Help::find(m.id); h && h->workspace != "global")
            list << h->workspace.left(1).toUpper() + h->workspace.mid(1);
    } else {
        list << m.id.section('#', 0, 0);
    }
    return list.join(QString::fromUtf8(" · "));
}

} // namespace

SearchResults::SearchResults(QWidget *parent) : QWidget(parent)
{
    setObjectName("learnSearchPage");
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(8, 2, 8, 8);
    column->setSpacing(8);
    none_ = new QLabel;
    none_->setObjectName("learnNoResults");
    none_->setTextFormat(Qt::PlainText);
    none_->setWordWrap(true);
    column->addWidget(none_);
    list_ = new QListWidget;
    list_->setObjectName("learnResults");
    list_->setAccessibleName("Search results");
    list_->setItemDelegate(new RowDelegate(list_));
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setFocusPolicy(Qt::NoFocus);   // the search field keeps it, and its keys move the row
    list_->setMouseTracking(true);
    column->addWidget(list_, 1);
    connect(list_, &QListWidget::itemClicked, this, [this] { openCurrent(); });
}

void SearchResults::loadManual(const QString &folder)
{
    manual_ = Ide::ManualIndex::begin(folder);
    auto turn = new QTimer(this);
    connect(turn, &QTimer::timeout, this, [this, turn] {
        if (!manual_.loadNext()) return;
        turn->deleteLater();
        if (!text_.isEmpty()) addManual();
    });
    turn->start(0);
}

const Ide::ManualIndex &SearchResults::manual()
{
    while (!manual_.loadNext()) {}
    return manual_;
}

void SearchResults::setText(const QString &text)
{
    text_ = text.trimmed();
    all_.clear();
    matches_ = search(text_, bundled(), 100000, manual_.complete() ? &manual_ : nullptr);
    fill();
}

// The manual's section is the last one, so the rows before it stay as they are.
void SearchResults::addManual()
{
    const int row = list_->currentRow(), at = list_->verticalScrollBar()->value();
    const bool result = row >= 0 && list_->item(row)->data(RowRole).toInt() != Ask;
    matches_ = search(text_, bundled(), 100000, &manual_);
    fill();
    if (!result) return;
    list_->setCurrentRow(row);
    list_->verticalScrollBar()->setValue(at);
}

void SearchResults::fill()
{
    list_->clear();
    const auto add = [this](Row kind, const QString &title, const QString &icon) {
        auto item = new QListWidgetItem(title, list_);
        item->setData(RowRole, kind);
        if (kind == Header) item->setFlags(Qt::NoItemFlags);   // Up and Down pass over it
        else item->setIcon(Theme::icon(icon));
        return item;
    };
    int first = 0;   // matches_ is in the order of the sections
    for (const auto &section : sections) {
        int count = 0;
        while (first + count < matches_.size() && matches_[first + count].kind == section.kind) ++count;
        if (!count) continue;
        add(Header, QString("%1 (%2)").arg(section.title).arg(count), {});
        const int shown = all_.contains(section.kind) ? count : qMin(count, SectionRows);
        for (int i = first; i < first + shown; ++i) {
            const Match &m = matches_[i];
            auto item = add(Result, m.title, section.icon);
            const QString about = aboutOf(m);
            item->setData(MatchRole, i);
            item->setData(SummaryRole, m.summary);
            item->setData(AboutRole, about);
            item->setData(SpansRole, QVariant::fromValue(m.titleSpans));
            item->setData(SummarySpansRole, QVariant::fromValue(m.summarySpans));
            item->setToolTip(m.summary.toHtmlEscaped());
            item->setData(Qt::AccessibleTextRole, QStringList({m.title, m.summary, about}).join(". "));
        }
        if (shown < count) add(More, QString("Show all %1").arg(count), "chevron-down")->setData(MatchRole, first + shown);
        first += count;
    }
    none_->setVisible(matches_.isEmpty() && manual_.complete());
    none_->setText("Nothing in Learn matches \"" + text_.left(80) + "\". Try another word, or choose a page at the left.");
    asks_ = agentIsHere();
    if (asks_) add(Ask, "Ask the agent: \"" + text_.simplified() + "\"", "bot");
    list_->setVisible(list_->count() > 0);
    for (int row = 0; row < list_->count(); ++row)
        if (list_->item(row)->data(RowRole).toInt() != Header) {
            list_->setCurrentRow(row);
            break;
        }
    list_->scrollToTop();
}

bool SearchResults::agentIsHere() const { return askAgent && agentAttached && agentAttached(); }

bool SearchResults::handleKey(int key)
{
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        openCurrent();
        return true;
    }
    const int by = key == Qt::Key_Up ? -1 : key == Qt::Key_Down ? 1 : key == Qt::Key_PageUp ? -SectionRows : key == Qt::Key_PageDown ? SectionRows : 0;
    if (!by) return false;
    int row = list_->currentRow();
    for (int left = qAbs(by), at = row + (by > 0 ? 1 : -1); left && at >= 0 && at < list_->count(); at += by > 0 ? 1 : -1)
        if (list_->item(at)->data(RowRole).toInt() != Header) {
            row = at;
            --left;
        }
    list_->setCurrentRow(row);
    if (row > 0 && list_->item(row - 1)->data(RowRole).toInt() == Header) list_->scrollToItem(list_->item(row - 1));
    if (auto item = list_->currentItem()) list_->scrollToItem(item);
    return true;
}

void SearchResults::openCurrent()
{
    const auto item = list_->currentItem();
    if (!item) return;
    const int at = item->data(MatchRole).toInt();
    switch (item->data(RowRole).toInt()) {
    case Result:
        if (chosen) chosen(Match(matches_[at]));   // a copy: opening it may clear the search
        break;
    case More:
        all_ << matches_[at].kind;
        fill();
        for (int row = 0; row < list_->count(); ++row)   // go on where the list was cut
            if (list_->item(row)->data(RowRole).toInt() == Result && list_->item(row)->data(MatchRole).toInt() == at) {
                list_->setCurrentRow(row);
                list_->scrollToItem(list_->item(row), QAbstractItemView::PositionAtCenter);
            }
        break;
    case Ask:
        if (askAgent) askAgent(QString(text_));
        break;
    default: break;
    }
}

void SearchResults::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    // The icons take the new text colour. An agent may have come or gone
    // while another window was in use.
    if (!list_ || text_.isEmpty()) return;
    if (event->type() != QEvent::PaletteChange && (event->type() != QEvent::ActivationChange || asks_ == agentIsHere())) return;
    const int row = list_->currentRow();
    fill();
    if (row >= 0 && row < list_->count()) list_->setCurrentRow(row);
}

} // namespace Learn
