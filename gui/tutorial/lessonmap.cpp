// Guided tutorials, overlay coach: the lesson map and the pill (see lessonmap.h).
#include "tutorial/lessonmap.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"

#include <QApplication>
#include <QEasingCurve>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLocale>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTime>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace Tutorial {

namespace {
QString rgba(const QColor &c)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
QColor faded(QColor c, double a)
{
    c.setAlphaF(a);
    return c;
}
QString sheetStyle(const char *name, int radius)
{
    const QPalette p = qApp->palette();
    const QColor window = p.color(QPalette::Window);
    const QColor back = window.lightness() < 128 ? window.darker(115) : window.lighter(103);
    return QString("QFrame#%1 { background: %2; border: 1px solid %3; border-radius: %4px; }")
        .arg(name, rgba(back), rgba(faded(p.color(QPalette::Highlight), 0.55)))
        .arg(radius);
}
} // namespace

LessonMap::LessonMap(QWidget *window) : QFrame(window), window_(window)
{
    setObjectName("tutorialLessonMap");
    setAccessibleName("Lesson map");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(sheetStyle("tutorialLessonMap", 0));
    setFixedWidth(Width);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *head = new QHBoxLayout;
    head->setContentsMargins(16, 12, 10, 12);
    title_ = new QLabel;
    title_->setObjectName("tutorialMapTitle");
    QFont f = title_->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.2);
    title_->setFont(f);
    title_->setWordWrap(true);
    head->addWidget(title_, 1);
    auto *close = new QToolButton;
    close->setObjectName("tutorialMapClose");
    close->setText(QString::fromUtf8("✕"));
    close->setToolTip("Close the lesson map (Esc)");
    close->setAccessibleName("Close the lesson map");
    close->setAutoRaise(true);
    connect(close, &QToolButton::clicked, this, [this] { this->close(); });
    head->addWidget(close);
    v->addLayout(head);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("tutorialMapScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget;
    list_ = new QVBoxLayout(body);
    list_->setContentsMargins(0, 0, 0, 12);
    list_->setSpacing(0);
    scroll->setWidget(body);
    v->addWidget(scroll, 1);
    slide_ = new QVariantAnimation(this);
    slide_->setDuration(180);
    slide_->setEasingCurve(QEasingCurve::OutCubic);
    connect(slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant &x) { move(x.toInt(), top_); });
    connect(slide_, &QVariantAnimation::finished, this, [this] {
        if (!open_) hide();
    });
    window->installEventFilter(this);
    hide();
}

void LessonMap::setRows(const QString &lessonTitle, const QList<Row> &rows)
{
    title_->setText(lessonTitle);
    rows_ = rows;
    while (auto *item = list_->takeAt(0)) {
        if (auto *w = item->widget()) w->deleteLater();
        delete item;
    }
    QString group;
    for (const auto &r : rows) {
        if (r.workspace != group) {
            group = r.workspace;
            auto *g = new QLabel(group.toUpper());
            g->setObjectName("tutorialMapGroup_" + group);
            g->setProperty("mutedText", true);
            g->setContentsMargins(16, 10, 16, 2);
            list_->addWidget(g);
        }
        const QString state = r.state.isEmpty() ? QString() : "  ·  " + r.state;
        auto *b = new QPushButton(QString("%1  %2  %3%4").arg(r.index + 1, 2).arg(Card::kindIcon(r.kind), r.title, state));
        b->setObjectName(QString("tutorialMapRow_%1").arg(r.index));
        b->setFlat(true);
        b->setCheckable(true);
        b->setChecked(r.current);
        b->setEnabled(r.reachable);
        b->setAccessibleName(QString("Step %1, %2%3").arg(r.index + 1).arg(r.title, state));
        b->setStyleSheet("text-align: left; padding: 6px 16px;");
        const int index = r.index;
        connect(b, &QPushButton::clicked, this, [this, index] {
            close();
            if (onRow) onRow(index);
        });
        list_->addWidget(b);
    }
    list_->addStretch(1);
}

void LessonMap::place()
{
    const int h = qMax(120, window_->height() - top_);
    resize(Width, h);
    if (slide_->state() != QAbstractAnimation::Running) move(open_ ? window_->width() - Width : window_->width(), top_);
}

void LessonMap::open(int top)
{
    top_ = top;
    open_ = true;
    place();
    show();
    raise();
    slide_->stop();
    if (Coach::reduceMotion()) move(window_->width() - Width, top_);
    else {
        slide_->setStartValue(window_->width());
        slide_->setEndValue(window_->width() - Width);
        slide_->start();
    }
    // The current row takes focus, so Up, Down and Enter work at once.
    for (auto *b : findChildren<QPushButton *>())
        if (b->isChecked()) { b->setFocus(Qt::OtherFocusReason); break; }
}

void LessonMap::close()
{
    if (!open_) return;
    open_ = false;
    slide_->stop();
    if (Coach::reduceMotion() || !isVisible()) hide();
    else {
        slide_->setStartValue(x());
        slide_->setEndValue(window_->width());
        slide_->start();
    }
    if (onClosed) onClosed();
}

void LessonMap::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        close();
        e->accept();
        return;
    }
    QFrame::keyPressEvent(e);
}

bool LessonMap::eventFilter(QObject *o, QEvent *e)
{
    if (o == window_ && e->type() == QEvent::Resize && isVisible()) place();
    return QFrame::eventFilter(o, e);
}

namespace {
// D-259: the progress stroke. GitHub-style greens with 3:1 against the pill
// background in either palette.
QColor ringGreen()
{
    return qApp->palette().color(QPalette::Window).lightness() < 128 ? QColor(0x3f, 0xb9, 0x50) : QColor(0x1a, 0x7f, 0x37);
}

QString mutedStyle()
{
    return QString("color: %1;").arg(rgba(faded(qApp->palette().color(QPalette::WindowText), 0.72)));
}

QLabel *caption(const QString &text)
{
    auto *l = new QLabel(text.toUpper());
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * 0.8);
    f.setLetterSpacing(QFont::PercentageSpacing, 106);
    l->setFont(f);
    l->setStyleSheet(mutedStyle());
    return l;
}

QLabel *figure(const char *name, double scale, bool bold)
{
    auto *l = new QLabel;
    l->setObjectName(name);
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * scale);
    f.setBold(bold);
    l->setFont(f);
    return l;
}

// The live energy trend: the energies the provisional frames carried.
class Trend : public QWidget
{
public:
    explicit Trend(QWidget *parent) : QWidget(parent)
    {
        setObjectName("tutorialPillTrend");
        setAccessibleName("Live energy trend");
        setFixedHeight(36);
    }
    void setValues(const QList<double> &v)
    {
        values_ = v;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (values_.size() < 2) return;
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        const auto [lo, hi] = std::minmax_element(values_.begin(), values_.end());
        const double span = *hi - *lo;
        QPolygonF line;
        const int n = int(values_.size());
        // A flat trend is drawn through the middle, not along the floor.
        for (int i = 0; i < n; ++i)
            line << QPointF(1 + i * (width() - 2.0) / (n - 1),
                            span > 0 ? 2 + (height() - 4.0) * (1 - (values_[i] - *lo) / span) : height() / 2.0);
        g.setPen(QPen(ringGreen(), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        g.drawPolyline(line);
    }

private:
    QList<double> values_;
};

// The pill's border, clockwise from the top centre, so a stroke along it
// grows like a clock hand.
QPainterPath borderPath(const QRectF &r, qreal radius)
{
    const qreal d = 2 * radius;
    QPainterPath p;
    p.moveTo(r.center().x(), r.top());
    p.lineTo(r.right() - radius, r.top());
    p.arcTo(QRectF(r.right() - d, r.top(), d, d), 90, -90);
    p.lineTo(r.right(), r.bottom() - radius);
    p.arcTo(QRectF(r.right() - d, r.bottom() - d, d, d), 0, -90);
    p.lineTo(r.left() + radius, r.bottom());
    p.arcTo(QRectF(r.left(), r.bottom() - d, d, d), 270, -90);
    p.lineTo(r.left(), r.top() + radius);
    p.arcTo(QRectF(r.left(), r.top(), d, d), 180, -90);
    p.closeSubpath();
    return p;
}
} // namespace

Pill::Detail Pill::detailFor(const RunProgress &p, const QString &command)
{
    Detail d;
    d.command = command.trimmed();
    d.energy = p.energy().isEmpty() ? QString("—") : p.energy();
    d.scale = p.scale().isEmpty() ? QString("—") : p.scale();
    d.energies = p.energies();
    if (p.known()) {
        d.ring = true;
        d.fraction = p.fraction();
        d.percent = QString("%1%").arg(int(p.fraction() * 100));
        const auto rate = p.rate();
        const auto left = p.remainingSeconds();
        if (left) {
            d.etaHead = "About " + clockText(qint64(std::ceil(*left))) + " left";
            d.etaSub = "Done around " + QLocale().toString(QTime::currentTime().addSecs(int(std::ceil(*left))), QLocale::ShortFormat);
        } else {
            d.etaHead = "Estimating…";
            d.etaSub = "Needs about a second of progress";
        }
        d.progressHead = QString("%1 / %2").arg(p.done()).arg(p.count());
        const QString unit = p.depth() > 1 ? "passes" : "iterations";
        d.progressSub = rate ? QString("%1 %2/s").arg(*rate, 0, 'f', *rate < 10 ? 1 : 0).arg(unit)
                             : (p.loop() > 1 ? QString("counted loop %1").arg(p.loop()) : unit);
        d.note = p.loop() > 1 ? QString("The estimate covers this command's counted loop %1; later loops are not known in advance. "
                                        "Live values come from the display frames; final numbers arrive when the run ends.").arg(p.loop())
                              : QString("The estimate uses the rate over the last 10 s. Live values come from the display "
                                        "frames; final numbers arrive when the run ends.");
    } else {
        d.etaHead = "No estimate";
        d.etaSub = p.haveFrame() ? "No counted repeat is running" : "Waiting for a display frame";
        d.progressHead = "—";
        d.progressSub = "elapsed only";
        d.note = "Only a counted repeat, such as g 500, has a known end. Commands without one show elapsed time; "
                 "with autodisplay off the engine sends no live frames.";
    }
    return d;
}

Pill::Pill(QWidget *window, const char *name) : QFrame(window), window_(window)
{
    setObjectName(name);
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(sheetStyle(name, 18));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Details sit above the header row, so the pill grows upward from its corner.
    details_ = new QWidget;
    details_->setObjectName("tutorialPillDetails");
    auto *d = new QVBoxLayout(details_);
    d->setContentsMargins(16, 14, 16, 6);
    d->setSpacing(10);
    auto *figures = new QHBoxLayout;
    figures->setSpacing(16);
    auto *eta = new QVBoxLayout;
    eta->setSpacing(1);
    eta->addWidget(caption("Estimated finish"));
    etaHead_ = figure("tutorialPillEta", 1.45, true);
    etaSub_ = figure("tutorialPillEtaSub", 0.95, false);
    etaSub_->setStyleSheet(mutedStyle());
    eta->addWidget(etaHead_);
    eta->addWidget(etaSub_);
    auto *progress = new QVBoxLayout;
    progress->setSpacing(1);
    auto *progressCaption = caption("Progress");
    progressCaption->setAlignment(Qt::AlignRight);
    progress->addWidget(progressCaption);
    progressHead_ = figure("tutorialPillProgress", 1.45, true);
    progressSub_ = figure("tutorialPillRate", 0.95, false);
    progressSub_->setStyleSheet(mutedStyle());
    progressHead_->setAlignment(Qt::AlignRight);
    progressSub_->setAlignment(Qt::AlignRight);
    progress->addWidget(progressHead_);
    progress->addWidget(progressSub_);
    figures->addLayout(eta, 1);
    figures->addLayout(progress, 1);
    d->addLayout(figures);

    auto *values = new QGridLayout;
    values->setHorizontalSpacing(16);
    values->setVerticalSpacing(2);
    values->addWidget(caption("Command"), 0, 0);
    values->addWidget(caption("Energy (live)"), 0, 1);
    values->addWidget(caption("Scale"), 0, 2);
    command_ = figure("tutorialPillCommand", 1.0, false);
    command_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    command_->setTextInteractionFlags(Qt::NoTextInteraction);
    energy_ = figure("tutorialPillEnergy", 1.0, false);
    scale_ = figure("tutorialPillScale", 1.0, false);
    values->addWidget(command_, 1, 0);
    values->addWidget(energy_, 1, 1);
    values->addWidget(scale_, 1, 2);
    values->setColumnStretch(0, 1);
    d->addLayout(values);

    trend_ = new Trend(details_);
    d->addWidget(trend_);
    note_ = figure("tutorialPillNote", 0.9, false);
    note_->setWordWrap(true);
    note_->setStyleSheet(mutedStyle());
    d->addWidget(note_);
    details_->hide();
    v->addWidget(details_);

    head_ = new QWidget;
    auto *h = new QHBoxLayout(head_);
    h->setContentsMargins(16, 6, 8, 6);
    h->setSpacing(12);
    text_ = new QLabel;
    text_->setObjectName("tutorialPillText");
    h->addWidget(text_);
    percent_ = new QLabel;
    percent_->setObjectName("tutorialPillPercent");
    percent_->setStyleSheet(mutedStyle());
    percent_->hide();
    h->addWidget(percent_);
    expand_ = new QToolButton;
    expand_->setObjectName("tutorialPillExpand");
    expand_->setAutoRaise(true);
    expand_->setArrowType(Qt::UpArrow);
    expand_->setAccessibleName("Show run details");
    expand_->setToolTip("Show run details");
    expand_->hide();
    connect(expand_, &QToolButton::clicked, this, [this] { setExpanded(!expanded_); });
    h->addWidget(expand_);
    action_ = new QPushButton;
    action_->setObjectName("tutorialPillAction");
    h->addWidget(action_);
    connect(action_, &QPushButton::clicked, this, [this] {
        if (onAction) onAction();
    });
    v->addWidget(head_);
    window->installEventFilter(this);
    hide();
}

void Pill::present(const QString &text, const QString &action, bool stop)
{
    text_->setText(text);
    action_->setText(action);
    action_->setAccessibleName(action);
    setAccessibleName(text);
    const QColor accent = qApp->palette().color(QPalette::Highlight);
    action_->setStyleSheet(stop ? QString()
                                : QString("QPushButton { color: white; font-weight: bold; border: none; border-radius: 12px;"
                                          " padding: 5px 14px; background: %1; }").arg(rgba(accent)));
    place();
    show();
    raise();
}

void Pill::setDetail(const std::optional<Detail> &detail)
{
    detail_ = detail;
    if (!detail_) {
        expanded_ = false;
        details_->hide();
        expand_->hide();
        percent_->hide();
    } else {
        fill();
        expand_->show();
        percent_->setVisible(!detail_->percent.isEmpty());
    }
    place();
    update();
}

void Pill::fill()
{
    if (!detail_) return;
    percent_->setText(detail_->percent);
    etaHead_->setText(detail_->etaHead);
    etaSub_->setText(detail_->etaSub);
    progressHead_->setText(detail_->progressHead);
    progressSub_->setText(detail_->progressSub);
    command_->setText(detail_->command);
    energy_->setText(detail_->energy);
    scale_->setText(detail_->scale);
    note_->setText(detail_->note);
    static_cast<Trend *>(trend_)->setValues(detail_->energies);
    trend_->setVisible(detail_->energies.size() >= 2);
}

void Pill::setExpanded(bool expanded)
{
    expanded_ = expanded && detail_.has_value();
    details_->setVisible(expanded_);
    expand_->setArrowType(expanded_ ? Qt::DownArrow : Qt::UpArrow);
    expand_->setAccessibleName(expanded_ ? "Hide run details" : "Show run details");
    expand_->setToolTip(expand_->accessibleName());
    place();
    update();
}

QString Pill::text() const
{
    return isVisible() ? text_->text() : QString();
}

QString Pill::detailText() const
{
    if (!detail_) return QString();
    return QStringList{detail_->percent, detail_->etaHead, detail_->etaSub, detail_->progressHead, detail_->progressSub,
                       detail_->command, detail_->energy, detail_->scale, detail_->note}.join(" | ");
}

void Pill::place()
{
    if (expanded_) {
        setFixedWidth(ExpandedWidth);
        auto *l = layout();
        setFixedHeight(l->hasHeightForWidth() ? l->totalHeightForWidth(ExpandedWidth) : l->totalSizeHint().height());
    } else {
        setMinimumSize(0, 0);
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        adjustSize();
    }
    move(window_->width() - width() - 18, window_->height() - height() - 18);
}

void Pill::paintEvent(QPaintEvent *e)
{
    QFrame::paintEvent(e);
    if (!ringShown()) return;
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    const qreal w = 2.5;
    const QRectF r = QRectF(rect()).adjusted(w / 2, w / 2, -w / 2, -w / 2);
    const QPainterPath path = borderPath(r, qMin<qreal>(18 - w / 2, qMin(r.width(), r.height()) / 2));
    QColor track = ringGreen();
    track.setAlphaF(0.22);
    g.setPen(QPen(track, w));
    g.drawPath(path);
    const double f = qBound(0.0, detail_->fraction, 1.0);
    if (f <= 0) return;
    g.setPen(QPen(ringGreen(), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (f >= 1) {
        g.drawPath(path);
        return;
    }
    // pointAtPercent measures along the path's length.
    QPolygonF arc;
    const int steps = qMax(2, int(f * 360));
    for (int i = 0; i <= steps; ++i) arc << path.pointAtPercent(f * i / steps);
    g.drawPolyline(arc);
}

void Pill::mousePressEvent(QMouseEvent *e)
{
    // A click on the header row's text opens or closes the details.
    if (detail_ && head_->geometry().contains(e->position().toPoint())) {
        e->accept();
        return;
    }
    QFrame::mousePressEvent(e);
}

void Pill::mouseReleaseEvent(QMouseEvent *e)
{
    if (detail_ && head_->geometry().contains(e->position().toPoint()) && e->button() == Qt::LeftButton) {
        setExpanded(!expanded_);
        e->accept();
        return;
    }
    QFrame::mouseReleaseEvent(e);
}

bool Pill::eventFilter(QObject *o, QEvent *e)
{
    if (o == window_ && e->type() == QEvent::Resize && isVisible()) place();
    return QFrame::eventFilter(o, e);
}

} // namespace Tutorial
