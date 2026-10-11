// gui/fluid/savereview.cpp
#include "savereview.h"
#include "../theme.h"
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Fluid {
namespace {
struct Advice {
    const char *match;
    const char *title;
    const char *hint;
};
// Matched in order against the generator's messages (generator.cpp, mesher.cpp).
const Advice advice[] = {
    {"has no support under gravity", "Liquid has nothing to rest on",
     "Add a Wall, such as a Plate, whose face touches the liquid, or turn gravity off."},
    {"partially coincident faces", "Faces overlap only in part",
     "Sketch the new profile strictly inside the face it sits on, clear of that face's edges."},
    {"neither nested nor an exactly coincident interface", "Bodies overlap",
     "Move the bodies apart, put one wholly inside the other, or make them share a whole face."},
    {"target edge length too large for face", "Mesh is too coarse",
     "Set a smaller mesh length on this feature or in the Mesh settings."},
    {"too large for the smallest face", "Mesh length reduced",
     "A finer mesh than the design setting was used for a small face. Set the Mesh length yourself to choose it."},
    {"estimated facet count exceeds", "Mesh is too fine",
     "Increase the mesh length; the model would be too large to evolve."},
    {"no liquid to generate", "Nothing to simulate",
     "Give at least one solid the Liquid or Gas role."},
    {"contact angle must be strictly between", "Contact angle out of range",
     "Use a contact angle between 0 and 180 degrees."},
    {"contact angle near 0 or 180", "Extreme contact angle",
     "Angles close to 0 or 180 degrees can make the solve unstable."},
    {"positive interface tension required", "Missing interface tension",
     "Set a tension for this pair of fluids in the Fluids panel."},
    {"experimental", "Experimental wall",
     "This wall representation has not passed its physics checks; results may be wrong."},
    {"must be positive", "Dimension must be positive",
     "Check the feature's dimensions and parameters."},
};

SaveIssue issue(bool error, const QString &message)
{
    SaveIssue result;
    result.error = error;
    result.detail = message;
    result.title = error ? "Generate problem" : "Warning";
    for (const auto &a : advice) {
        if (message.contains(QLatin1String(a.match), Qt::CaseInsensitive)) {
            result.title = a.title;
            result.hint = a.hint;
            break;
        }
    }
    return result;
}

QString rgba(const QColor &c, int alpha)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(alpha);
}
}

QVector<SaveIssue> saveIssues(const QStringList &errors, const QStringList &warnings)
{
    QVector<SaveIssue> result;
    QStringList seen;
    for (const auto &e : errors)
        if (!seen.contains(e)) {
            seen << e;
            result << issue(true, e);
        }
    for (const auto &w : warnings)
        if (!seen.contains(w)) {
            seen << w;
            result << issue(false, w);
        }
    return result;
}

SaveReviewDialog::SaveReviewDialog(QWidget *parent, const QString &fileName, bool datafile, const QVector<SaveIssue> &issues)
    : QDialog(parent)
{
    const auto &t = Theme::tokens(Theme::current());
    const bool errors = std::any_of(issues.cbegin(), issues.cend(), [](const SaveIssue &i) { return i.error; });
    setObjectName("saveReview");
    setWindowTitle("Review before saving");
    setMinimumWidth(520);
    const QColor onAccent = Theme::contrast(t.accent, Qt::white) >= 3 ? QColor(Qt::white) : QColor(Qt::black);
    setStyleSheet(QString(
        "QDialog#saveReview{background:%1;}"
        "QLabel{color:%2;}"
        "QLabel#saveReviewSubtitle,QLabel#saveIssueDetail{color:%3;}"
        "QFrame#saveIssue{background:%4;border:1px solid %5;border-radius:8px;}"
        "QFrame#saveIssue[error=\"true\"]{border-left:4px solid %6;}"
        "QFrame#saveIssue[error=\"false\"]{border-left:4px solid %7;}"
        "QScrollArea,QScrollArea>QWidget>QWidget{background:transparent;border:none;}"
        "QPushButton{padding:6px 16px;border-radius:6px;}"
        "QPushButton#saveReviewSave{background:%8;color:%9;border:1px solid %8;font-weight:bold;}"
        "QPushButton#saveReviewSave:hover{background:%10;}")
        .arg(t.window.name(), t.text.name(), t.mutedText.name(), t.raised.name(), t.border.name(),
             t.error.name(), t.warning.name(), t.accent.name(), onAccent.name(), t.accent.lighter(115).name()));

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(12);

    auto heading = new QHBoxLayout;
    heading->setSpacing(14);
    auto badge = new QLabel(this);
    const QColor tone = errors ? t.error : t.warning;
    badge->setFixedSize(44, 44);
    badge->setAlignment(Qt::AlignCenter);
    badge->setStyleSheet(QString("background:%1;border-radius:22px;").arg(rgba(tone, 40)));
    badge->setPixmap(Theme::icon(errors ? "octagon-x" : "triangle-alert", tone).pixmap(24, 24));
    heading->addWidget(badge, 0, Qt::AlignTop);
    auto words = new QVBoxLayout;
    words->setSpacing(4);
    auto title = new QLabel(errors ? "No model will be generated" : "Check these warnings", this);
    title->setObjectName("saveReviewTitle");
    auto font = title->font();
    font.setPointSizeF(font.pointSizeF() * 1.35);
    font.setBold(true);
    title->setFont(font);
    words->addWidget(title);
    QString subtitle;
    if (errors)
        subtitle = datafile ? QString("%1 can still be saved with the design, but it will hold no model: Explore / Evolve opens it empty until these are fixed.").arg(fileName)
                            : QString("%1 can still be saved, but Generate refuses the design until these are fixed.").arg(fileName);
    else
        subtitle = QString("The model is generated. Review these before saving %1.").arg(fileName);
    auto sub = new QLabel(subtitle, this);
    sub->setObjectName("saveReviewSubtitle");
    sub->setWordWrap(true);
    words->addWidget(sub);
    heading->addLayout(words, 1);
    layout->addLayout(heading);

    auto list = new QWidget;
    auto rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);
    for (const auto &i : issues) {
        auto card = new QFrame(list);
        card->setObjectName("saveIssue");
        card->setProperty("error", i.error);
        auto cardLayout = new QHBoxLayout(card);
        cardLayout->setContentsMargins(12, 10, 12, 10);
        cardLayout->setSpacing(10);
        auto icon = new QLabel(card);
        icon->setPixmap(Theme::icon(i.error ? "octagon-x" : "triangle-alert", i.error ? t.error : t.warning).pixmap(18, 18));
        cardLayout->addWidget(icon, 0, Qt::AlignTop);
        auto text = new QVBoxLayout;
        text->setSpacing(3);
        auto name = new QLabel(i.title, card);
        auto bold = name->font();
        bold.setBold(true);
        name->setFont(bold);
        text->addWidget(name);
        auto detail = new QLabel(i.detail, card);
        detail->setObjectName("saveIssueDetail");
        detail->setWordWrap(true);
        detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->addWidget(detail);
        if (!i.hint.isEmpty()) {
            auto hint = new QLabel(QString::fromUtf8("\xe2\x86\x92 ") + i.hint, card);
            hint->setObjectName("saveIssueHint");
            hint->setWordWrap(true);
            text->addWidget(hint);
        }
        cardLayout->addLayout(text, 1);
        rows->addWidget(card);
    }
    rows->addStretch();
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(list);
    scroll->setMinimumHeight(qMin(360, 90 * int(issues.size()) + 10));
    layout->addWidget(scroll, 1);

    auto footer = new QHBoxLayout;
    if (!errors) {
        skipWarnings = new QCheckBox("Don't show this when there are only warnings", this);
        skipWarnings->setObjectName("saveReviewSkipWarnings");
        footer->addWidget(skipWarnings);
    }
    footer->addStretch();
    auto cancel = new QPushButton("Cancel", this);
    cancel->setObjectName("saveReviewCancel");
    auto save = new QPushButton(errors ? "Save design only" : "Save", this);
    save->setObjectName("saveReviewSave");
    save->setIcon(Theme::icon("save", onAccent));
    save->setDefault(true);
    footer->addWidget(cancel);
    footer->addWidget(save);
    layout->addLayout(footer);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
}

bool SaveReviewDialog::skipWarningsLater() const
{
    return skipWarnings && skipWarnings->isChecked();
}
}
