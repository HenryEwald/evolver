#include "help/helpcard.h"
#include "help/controlhelp.h"
#include "actions.h"
#include "learn/index.h"
#include "motion.h"
#include "theme.h"
#include "tutorial/coachplace.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QEvent>
#include <QFontDatabase>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

namespace Help {

namespace {
constexpr int CardWidth = 340, Margin = 12;

QString rgba(const QColor &c)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
}

HelpCard::HelpCard(QWidget *window) : QFrame(window)
{
    setObjectName("helpCard");
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(CardWidth);
    hide();
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto header = new QWidget;
    header->setObjectName("helpCardHeader");
    auto headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(12, 10, 12, 10);
    headerLayout->setSpacing(2);
    title_ = new QLabel;
    title_->setObjectName("helpCardTitle");
    title_->setWordWrap(true);
    QFont bold = title_->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.1);
    title_->setFont(bold);
    meta_ = new QLabel;
    meta_->setObjectName("helpCardMeta");
    meta_->setWordWrap(true);
    meta_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(font().pointSizeF() * 0.85);
    meta_->setFont(mono);
    headerLayout->addWidget(title_);
    headerLayout->addWidget(meta_);
    layout->addWidget(header);

    scroll_ = new QScrollArea;
    scroll_->setObjectName("helpCardScroll");
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body_ = new QWidget;
    body_->setObjectName("helpCardBody");
    bodyLayout_ = new QVBoxLayout(body_);
    bodyLayout_->setContentsMargins(0, 0, 0, 0);
    bodyLayout_->setSpacing(0);
    scroll_->setWidget(body_);
    layout->addWidget(scroll_, 1);

    auto footer = new QWidget;
    footer->setObjectName("helpCardFooter");
    // Two buttons per row: the full labels do not fit 340 px in one.
    auto footerLayout = new QGridLayout(footer);
    footerLayout->setContentsMargins(12, 8, 12, 8);
    footerLayout->setSpacing(6);
    int slot = 0;
    auto button = [&](const char *name, const QString &text, const QString &role, const QString &icon) {
        auto b = new QPushButton(text);
        b->setObjectName(name);
        b->setFocusPolicy(Qt::StrongFocus);
        Theme::setRole(b, role, icon);
        footerLayout->addWidget(b, slot / 2, slot % 2, Qt::AlignLeft);
        ++slot;
        return b;
    };
    manual_ = button("helpCardManual", "Open manual", "help", "book-open");
    copy_ = button("helpCardCopy", "Copy command", "command", "copy");
    ask_ = button("helpCardAsk", "Ask agent", "help", "circle-help");
    report_ = button("helpCardReport", "Report broken", "help", "triangle-alert");
    guide_ = button("helpCardGuide", "Quick guide", "help", "graduation-cap");
    footerLayout->setColumnStretch(0, 1);
    footerLayout->setColumnStretch(1, 1);
    layout->addWidget(footer);

    connect(manual_, &QPushButton::clicked, this, [this] {
        if (manualUrl_.isEmpty()) return;
        if (openUrl) openUrl(manualUrl_);
        else QDesktopServices::openUrl(QUrl(manualUrl_));
    });
    connect(copy_, &QPushButton::clicked, this, [this] {
        if (!command_.isEmpty()) QGuiApplication::clipboard()->setText(command_);
    });
    connect(report_, &QPushButton::clicked, this, [this] { if (onReportBroken) onReportBroken(id_); });
    connect(ask_, &QPushButton::clicked, this, [this] { if (onAskAgent) onAskAgent(id_); });
    connect(guide_, &QPushButton::clicked, this, [this] { if (onLearn) onLearn(QString(id_)); });

    setGraphicsEffect(new QGraphicsOpacityEffect(this));
    restyle();
}

QString HelpCard::richText(const QString &plain)
{
    // The catalog marks commands and keywords with backticks, as Markdown.
    // D-275 Task 30: [label](evolver-settings:key) is a link; other text
    // that looks like one stays literal.
    static const QRegularExpression link(R"(\[([^\]\[`]+)\]\(((?:evolver-settings|evolver-learn):[^)\s]+)\))");
    const QStringList parts = plain.split('`');
    QString out;
    for (int i = 0; i < parts.size(); ++i) {
        if (i % 2) {
            const QString text = parts[i].toHtmlEscaped();
            out += i + 1 < parts.size() ? "<code>" + text + "</code>" : "`" + text;
            continue;
        }
        int at = 0;
        for (auto it = link.globalMatch(parts[i]); it.hasNext();) {
            const auto m = it.next();
            out += parts[i].mid(at, m.capturedStart() - at).toHtmlEscaped();
            out += "<a href=\"" + m.captured(2).toHtmlEscaped() + "\">" + m.captured(1).toHtmlEscaped() + "</a>";
            at = m.capturedEnd();
        }
        out += parts[i].mid(at).toHtmlEscaped();
    }
    return out;
}

void HelpCard::addSection(const QString &heading, const QString &rich, const char *name)
{
    if (rich.isEmpty()) return;
    auto section = new QWidget;
    section->setObjectName(QString("helpCardSection_") + name);
    section->setProperty("helpSection", true);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(3);
    auto h = new QLabel;
    Theme::setCaption(h, heading);
    auto text = new QLabel(rich);
    text->setObjectName(QString("helpCardText_") + name);
    text->setWordWrap(true);
    text->setTextFormat(Qt::RichText);
    // Only cards with a link take link focus, so Tab order stays as before elsewhere.
    text->setTextInteractionFlags(rich.contains("<a href=") ? Qt::TextBrowserInteraction : Qt::TextSelectableByMouse);
    text->setOpenExternalLinks(false);
    connect(text, &QLabel::linkActivated, this, [this](const QString &url) {
        const QString lesson = url.startsWith("evolver-learn:") ? url.mid(14) : QString();
        if (onLearn && Learn::bundled().find(lesson)) onLearn(lesson);
        else if (openUrl) openUrl(url);
        else if (!url.startsWith("evolver-settings:") && !url.startsWith("evolver-learn:")) QDesktopServices::openUrl(QUrl(url));
    });
    layout->addWidget(h);
    layout->addWidget(text);
    bodyLayout_->addWidget(section);
}

void HelpCard::showFor(const Entry &entry, QWidget *control, bool takeFocus)
{
    control_ = control;
    id_ = entry.id;
    command_ = entry.command;
    title_->setText(entry.title);
    QStringList meta{entry.id};
    if (!entry.command.isEmpty()) meta << "command " + entry.command;
    if (!entry.shortcut.isEmpty()) meta << entry.shortcut;
    meta_->setText(meta.join(QString::fromUtf8(" · ")));

    while (QLayoutItem *item = bodyLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    addSection("What it does", richText(entry.what), "what");
    addSection("How it works", richText(entry.how), "how");
    addSection("When to use", richText(entry.when), "when");
    QStringList inputs;
    for (const Input &in : entry.inputs) {
        QString line = "<b>" + in.name.toHtmlEscaped() + "</b>";
        QStringList detail;
        if (!in.unit.isEmpty()) detail << in.unit.toHtmlEscaped();
        if (!in.range.isEmpty()) detail << in.range.toHtmlEscaped();
        if (!detail.isEmpty()) line += " (" + detail.join(", ") + ")";
        if (!in.meaning.isEmpty()) line += ": " + richText(in.meaning);
        inputs << line;
    }
    addSection("Inputs", inputs.join("<br>"), "inputs");
    QStringList related;
    for (const QString &id : entry.related) {
        const Entry *r = Help::find(id);
        related << (r ? r->title : id).toHtmlEscaped();
    }
    addSection("Related", related.join(QString::fromUtf8(" · ")), "related");

    if (onLearn) {
        QStringList tutorials;
        for (const auto *t : Learn::bundled().teaching(entry.id).mid(0, 3))
            tutorials << "<a href=\"evolver-learn:" + t->id.toHtmlEscaped() + "\">" + t->title.toHtmlEscaped() + "</a>";
        addSection("Tutorials", tutorials.join("<br>"), "tutorials");
    }

    ActionSpec spec;
    spec.manualFile = entry.manual.section('#', 0, 0);
    spec.manualAnchor = entry.manual.section('#', 1);
    manualUrl_ = entry.manual.isEmpty() ? QString() : Actions::manualUrl(spec, Actions::documentationRoot());
    manual_->setEnabled(!manualUrl_.isEmpty());
    manual_->setToolTip(entry.manual.isEmpty() ? QString("No manual page for this control")
                        : manualUrl_.isEmpty() ? "Manual page not installed: " + entry.manual
                                               : "Opens " + entry.manual);
    copy_->setEnabled(!command_.isEmpty());
    copy_->setToolTip(command_.isEmpty() ? QString("This control sends no engine command")
                                         : "Copies " + command_ + " to the clipboard");
    report_->setVisible(bool(onReportBroken));
    ask_->setVisible(bool(onAskAgent));
    guide_->setVisible(bool(onLearn));
    guide_->setToolTip("Opens Learn at the quick guide to this control");
    ask_->setToolTip("Asks the connected agent about " + entry.id);
    setAccessibleName("Help: " + entry.title);
    setAccessibleDescription(entry.shortText);

    const bool wasShowing = showing_;
    showing_ = true;
    place();
    show();
    raise();
    focused_ = takeFocus;
    if (takeFocus) (manual_->isEnabled() ? manual_ : copy_->isEnabled() ? copy_ : ask_)->setFocus(Qt::OtherFocusReason);
    if (wasShowing) return;
    // Arrive: fade, and in Full slide the last 8 px toward the place.
    const QPoint end = pos();
    const int slide = Motion::slide();
    auto opacity = static_cast<QGraphicsOpacityEffect *>(graphicsEffect());
    Motion::animate(this, "helpCard", 0.0, 1.0, Motion::duration(Motion::Fast, slide > 0), Motion::out(),
                    [this, opacity, end, slide](const QVariant &v) {
                        const double t = v.toDouble();
                        opacity->setOpacity(t);
                        move(end + QPoint(0, int((1.0 - t) * slide)));
                    });
}

void HelpCard::dismiss()
{
    if (!showing_) return;
    showing_ = false;
    const bool hadFocus = focused_ || isAncestorOf(window()->focusWidget());
    focused_ = false;
    if (hadFocus && control_) control_->setFocus(Qt::OtherFocusReason);
    auto opacity = static_cast<QGraphicsOpacityEffect *>(graphicsEffect());
    Motion::animate(this, "helpCard", opacity->opacity(), 0.0, Motion::exitDuration(Motion::Fast), Motion::out(),
                    [opacity](const QVariant &v) { opacity->setOpacity(v.toDouble()); },
                    [this] { if (!showing_) hide(); });
}

void HelpCard::place()
{
    QWidget *window = parentWidget();
    if (!window) return;
    const QRect bounds = window->rect().adjusted(Margin, Margin, -Margin, -Margin);
    QRect target;
    if (control_ && control_->isVisible())
        target = QRect(control_->mapTo(window, QPoint(0, 0)), control_->size());
    // The body is as tall as its wrapped text at the card's width; it
    // scrolls only when the whole card would not fit the window.
    const int bodyHeight = bodyLayout_->totalHeightForWidth(width());
    scroll_->setFixedHeight(bodyHeight);
    const int want = layout()->totalHeightForWidth(width());
    if (want > bounds.height()) scroll_->setFixedHeight(qMax(60, bodyHeight - (want - bounds.height())));
    const int height = layout()->totalHeightForWidth(width());
    setFixedHeight(height);
    Tutorial::CardRequest request;
    request.bounds = bounds;
    request.target = target;
    request.card = QSize(width(), height);
    request.placement = "auto";
    request.gap = 8;
    request.pad = 2;
    move(Tutorial::placeCard(request).rect.topLeft());
}

void HelpCard::restyle()
{
    if (styling_) return;
    styling_ = true;
    const QPalette p = qApp->palette();
    const QColor window = p.color(QPalette::Window), text = p.color(QPalette::WindowText);
    const bool dark = window.lightness() < 128;
    const QColor back = dark ? window.darker(110) : window.lighter(103);
    const QColor line = mix(back, text, 0.18), footer = mix(back, text, 0.05);
    setStyleSheet(QString("QFrame#helpCard { background: %1; border: 1px solid %2; border-radius: 10px; }"
                          "QWidget#helpCardHeader, QWidget[helpSection=\"true\"] { border-bottom: 1px solid %3; }"
                          "QWidget#helpCardHeader, QScrollArea#helpCardScroll, QScrollArea#helpCardScroll > QWidget,"
                          " QWidget#helpCardBody, QWidget[helpSection=\"true\"] { background: transparent; }"
                          "QWidget#helpCardFooter { background: %4; border-bottom-left-radius: 10px;"
                          " border-bottom-right-radius: 10px; }"
                          "QLabel#helpCardMeta { color: %5; }")
                      .arg(rgba(back), rgba(mix(back, text, 0.35)), rgba(line), rgba(footer),
                           rgba(mix(back, text, 0.68))));
    styling_ = false;
}

bool HelpCard::event(QEvent *e)
{
    if (e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::PaletteChange) restyle();
    return QFrame::event(e);
}

void HelpCard::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) { dismiss(); e->accept(); return; }
    QFrame::keyPressEvent(e);
}

} // namespace Help
