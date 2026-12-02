// Guided tutorials, overlay coach: try-it view (see tryview.h).
#include "tutorial/tryview.h"

#include <QLabel>
#include <QVBoxLayout>

namespace Tutorial {

TryView::TryView(const TryDef &def, QWidget *parent) : QWidget(parent), def_(def)
{
    setObjectName("tutorialTry");
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    auto *goal = new QLabel(def.goal);
    goal->setObjectName("tutorialTryGoal");
    goal->setWordWrap(true);
    QFont f = goal->font();
    f.setBold(true);
    goal->setFont(f);
    v->addWidget(goal);
    for (int i = 0; i < def.criteria.size(); ++i) {
        auto *row = new QLabel;
        row->setObjectName(QString("tutorialTryCriterion_%1").arg(i));
        row->setWordWrap(true);
        row->setTextFormat(Qt::RichText);
        v->addWidget(row);
        rows_ << row;
    }
    setResults({});
}

void TryView::setResults(const QList<CriterionResult> &results)
{
    for (int i = 0; i < rows_.size(); ++i) {
        const auto &c = def_.criteria[i];
        QString icon = QString::fromUtf8("○"), line = "<b>" + c.label.toHtmlEscaped() + "</b>";   // ○ pending
        if (i < results.size()) {
            const auto &r = results[i];
            icon = r.state == CriterionResult::Pass ? QString::fromUtf8("✓")
                   : r.state == CriterionResult::Fail ? QString::fromUtf8("✗") : QString::fromUtf8("?");
            if (!r.measured.isEmpty()) line += QString::fromUtf8(" — ") + r.measured.toHtmlEscaped();
            if (r.state == CriterionResult::Pass && !c.value.isEmpty() && !c.hasText) {
                const QString target = c.below ? "< " + QString::number(*c.below, 'g', 10)
                                       : c.above ? "> " + QString::number(*c.above, 'g', 10)
                                                 : QString::fromUtf8("%1 ± %2").arg(c.equals, 0, 'g', 10).arg(c.tolerance, 0, 'g', 3);
                line += " (" + target.toHtmlEscaped() + ")";
            }
            if (r.state != CriterionResult::Pass && !r.message.isEmpty()) line += "<br>" + r.message.toHtmlEscaped();
            if (r.state == CriterionResult::CouldNotCheck && r.message.isEmpty()) line += "<br>Could not check.";
        }
        rows_[i]->setText(icon + "  " + line);
        rows_[i]->setProperty("criterionState", i < results.size() ? int(results[i].state) : -1);
    }
}

QString TryView::rowText(int index) const
{
    return index >= 0 && index < rows_.size() ? rows_[index]->text() : QString();
}

} // namespace Tutorial
