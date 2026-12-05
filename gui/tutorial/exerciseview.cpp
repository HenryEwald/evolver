// Guided tutorials: an exercise attached to one Editor document (see exerciseview.h).
#include "tutorial/exerciseview.h"
#include "ide/feeditor.h"

#include <Qsci/qsciscintillabase.h>

#include <QComboBox>
#include <QSignalBlocker>
#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QTimer>

namespace Tutorial {

using SB = QsciScintillaBase;

namespace {

// Draws the empty slots and maps clicks in them to their insertion points.
class SlotLayer : public QWidget
{
public:
    SlotLayer(ExerciseView *view, QWidget *viewport) : QWidget(viewport), view_(view)
    {
        setObjectName("tutorialBlankLayer");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        setGeometry(viewport->rect());
        viewport->installEventFilter(this);
        show();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == parentWidget()) {
            if (e->type() == QEvent::Resize) setGeometry(parentWidget()->rect());
            if (e->type() == QEvent::MouseButtonPress) {
                const auto *click = static_cast<QMouseEvent *>(e);
                if (click->button() == Qt::LeftButton && click->modifiers() == Qt::NoModifier) {
                    const auto &ranges = view_->ranges();
                    for (int i = 0; i < ranges.size(); ++i) {
                        const auto &r = ranges[i];
                        if (r.begin == r.end && !view_->choiceBox(i) && view_->rect(i).contains(click->position().toPoint())) {
                            view_->select(i);
                            return true;
                        }
                    }
                }
            }
        }
        return QWidget::eventFilter(o, e);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor accent = palette().color(QPalette::Highlight);
        for (int i = 0; i < view_->ranges().size(); ++i) {
            const auto &r = view_->ranges()[i];
            if (r.lost || r.end > r.begin) continue;
            const QRect box = view_->rect(i);
            if (box.isNull()) continue;
            QColor fill = accent;
            fill.setAlpha(40);
            p.setBrush(fill);
            p.setPen(QPen(accent, 1.2, Qt::DashLine));
            p.drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
        }
    }

private:
    ExerciseView *view_;
};

} // namespace

ExerciseView::ExerciseView(Ide::FeEditor *editor, const Exercise &exercise, QList<BlankRange> ranges, QObject *parent)
    : QObject(parent), editor_(editor), exercise_(exercise), ranges_(std::move(ranges))
{
    if (!editor) return;
    const QColor accent = editor->palette().color(QPalette::Highlight);
    const unsigned long colour = accent.red() | (accent.green() << 8) | (accent.blue() << 16);
    editor->SendScintilla(SB::SCI_INDICSETSTYLE, (unsigned long)Indicator, long(SB::INDIC_STRAIGHTBOX));
    editor->SendScintilla(SB::SCI_INDICSETFORE, (unsigned long)Indicator, colour);
    editor->SendScintilla(SB::SCI_INDICSETALPHA, (unsigned long)Indicator, 45L);
    editor->SendScintilla(SB::SCI_INDICSETOUTLINEALPHA, (unsigned long)Indicator, 200L);
    editor->SendScintilla(SB::SCI_INDICSETUNDER, (unsigned long)Indicator, 1L);
    connect(editor, &QsciScintillaBase::SCN_MODIFIED, this,
            [this](int position, int type, const char *, int length, int, int, int, int, int, int) {
                modified(position, type, length);
            });
    layer_ = new SlotLayer(this, editor->viewport());
    connect(editor, &QsciScintillaBase::SCN_UPDATEUI, layer_.data(), [this](int) { if (layer_) layer_->update(); });
    connect(editor, &QsciScintillaBase::SCN_ZOOM, layer_.data(), [this] { if (layer_) layer_->update(); });
    next_ = new QShortcut(QKeySequence(Qt::Key_F8), editor, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    previous_ = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F8), editor, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(next_.data(), &QShortcut::activated, this, [this] { move(1); });
    connect(previous_.data(), &QShortcut::activated, this, [this] { move(-1); });
    for (int i = 0; i < exercise_.blanks.size(); ++i) {
        const auto &b = exercise_.blanks[i];
        if (b.choices.isEmpty()) { choices_ << nullptr; continue; }
        auto *box = new QComboBox(editor->viewport());
        box->setObjectName("tutorialBlankChoice_" + b.id);
        box->setAccessibleName(b.label);
        box->addItem(QString::fromUtf8("Choose\u2026"));
        box->addItems(b.choices);
        connect(box, &QComboBox::activated, this, [this, i, box](int row) {
            if (row > 0) choose(i, box->itemText(row));
        });
        choices_ << box;
    }
    connect(editor, &QsciScintillaBase::SCN_UPDATEUI, this, [this](int) { placeChoices(); });
    repaint();
}

QComboBox *ExerciseView::choiceBox(int index) const
{
    return index >= 0 && index < choices_.size() ? choices_[index].data() : nullptr;
}

bool ExerciseView::choose(int index, const QString &text)
{
    if (!editor_ || index < 0 || index >= ranges_.size() || ranges_[index].lost) return false;
    const auto &r = ranges_[index];
    const QByteArray utf8 = text.toUtf8();
    // One Undo step that replaces the slot's text, as typing it would.
    editor_->SendScintilla(SB::SCI_BEGINUNDOACTION);
    editor_->SendScintilla(SB::SCI_SETTARGETRANGE, (unsigned long)r.begin, long(r.end));
    editor_->SendScintilla(SB::SCI_REPLACETARGET, uintptr_t(utf8.size()), utf8.constData());
    editor_->SendScintilla(SB::SCI_ENDUNDOACTION);
    return true;
}

void ExerciseView::placeChoices()
{
    for (int i = 0; i < choices_.size(); ++i) {
        auto *box = choices_[i].data();
        if (!box) continue;
        const QRect r = rect(i);
        if (r.isNull()) { box->hide(); continue; }
        const int w = qMax(box->sizeHint().width(), r.width());
        box->setGeometry(r.left(), r.top(), w, qMax(r.height(), box->sizeHint().height() - 6));
        const int row = box->findText(answer(i));
        if (box->currentIndex() != qMax(0, row)) {
            const QSignalBlocker block(box);
            box->setCurrentIndex(qMax(0, row));
        }
        box->show();
        box->raise();
    }
}

ExerciseView::~ExerciseView()
{
    if (editor_) {
        editor_->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)Indicator);
        editor_->SendScintilla(SB::SCI_INDICATORCLEARRANGE, 0UL, long(editor_->length()));
    }
    delete layer_.data();
    for (auto &box : choices_) delete box.data();
    delete next_.data();
    delete previous_.data();
}

void ExerciseView::modified(int position, int type, int length)
{
    const bool insert = type & SB::SC_MOD_INSERTTEXT, remove = type & SB::SC_MOD_DELETETEXT;
    if ((!insert && !remove) || length <= 0) return;
    if (insert) applyInsert(ranges_, position, length);
    else applyDelete(ranges_, position, length);
    ++revision_;
    // Scintilla is mid-change: repaint and report once it has finished.
    QTimer::singleShot(0, this, [this] {
        repaint();
        if (changed) changed();
    });
}

QString ExerciseView::answer(int index) const
{
    if (!editor_ || index < 0 || index >= ranges_.size() || ranges_[index].lost) return QString();
    const auto &r = ranges_[index];
    if (r.end <= r.begin) return QString();
    return QString::fromUtf8(editor_->bytes(int(r.begin), int(r.end)).left(int(r.end - r.begin)));
}

QStringList ExerciseView::answers() const
{
    QStringList out;
    for (int i = 0; i < ranges_.size(); ++i) out << answer(i);
    return out;
}

bool ExerciseView::anyLost() const
{
    for (const auto &r : ranges_)
        if (r.lost) return true;
    return false;
}

QByteArray ExerciseView::text() const
{
    return editor_ ? editor_->text().toUtf8() : QByteArray();
}

void ExerciseView::select(int index)
{
    if (!editor_ || index < 0 || index >= ranges_.size() || ranges_[index].lost) return;
    const auto &r = ranges_[index];
    editor_->SendScintilla(SB::SCI_SETSELECTION, (unsigned long)r.end, long(r.begin));
    editor_->SendScintilla(SB::SCI_SCROLLCARET);
    editor_->setFocus(Qt::OtherFocusReason);
    repaint();
}

int ExerciseView::move(int direction)
{
    if (!editor_) return -1;
    const qint64 caret = editor_->SendScintilla(SB::SCI_GETCURRENTPOS);
    QList<int> order;
    for (int i = 0; i < ranges_.size(); ++i)
        if (!ranges_[i].lost) order << i;
    std::sort(order.begin(), order.end(), [this](int a, int b) { return ranges_[a].begin < ranges_[b].begin; });
    if (order.isEmpty()) return -1;
    int chosen = -1;
    // A selected blank leaves the caret at its end, so it is skipped; past the
    // last blank the walk wraps to the first, and back again.
    if (direction > 0) {
        for (int i : order)
            if (ranges_[i].begin > caret || (ranges_[i].begin == caret && ranges_[i].end > caret)) { chosen = i; break; }
        if (chosen < 0) chosen = order.first();
    } else {
        for (int k = int(order.size()) - 1; k >= 0; --k)
            if (ranges_[order[k]].end < caret) { chosen = order[k]; break; }
        if (chosen < 0) chosen = order.last();
    }
    select(chosen);
    return chosen;
}

QRect ExerciseView::rect(int index) const
{
    if (!editor_ || index < 0 || index >= ranges_.size() || ranges_[index].lost) return QRect();
    const auto &r = ranges_[index];
    const long line = editor_->SendScintilla(SB::SCI_LINEFROMPOSITION, (unsigned long)r.begin);
    const long endLine = editor_->SendScintilla(SB::SCI_LINEFROMPOSITION, (unsigned long)r.end);
    const int x = int(editor_->SendScintilla(SB::SCI_POINTXFROMPOSITION, 0UL, long(r.begin)));
    const int y = int(editor_->SendScintilla(SB::SCI_POINTYFROMPOSITION, 0UL, long(r.begin)));
    const int h = int(editor_->SendScintilla(SB::SCI_TEXTHEIGHT, (unsigned long)line));
    const int digit = QFontMetrics(editor_->font()).horizontalAdvance(QLatin1Char('0'));
    int right = endLine == line ? int(editor_->SendScintilla(SB::SCI_POINTXFROMPOSITION, 0UL, long(r.end)))
                                : editor_->viewport()->width();
    right = qMax(right, x + 3 * qMax(digit, 4));
    const QRect box(x - 1, y, right - x + 2, h);
    if (!editor_->viewport()->rect().intersects(box)) return QRect();
    return box.intersected(editor_->viewport()->rect());
}

QWidget *ExerciseView::viewport() const
{
    return editor_ ? editor_->viewport() : nullptr;
}

void ExerciseView::repaint()
{
    if (!editor_) return;
    editor_->SendScintilla(SB::SCI_SETINDICATORCURRENT, (unsigned long)Indicator);
    editor_->SendScintilla(SB::SCI_INDICATORCLEARRANGE, 0UL, long(editor_->length()));
    for (const auto &r : ranges_)
        if (!r.lost && r.end > r.begin)
            editor_->SendScintilla(SB::SCI_INDICATORFILLRANGE, (unsigned long)r.begin, long(r.end - r.begin));
    if (layer_) layer_->update();
    placeChoices();
}

} // namespace Tutorial
