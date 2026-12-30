// Guided tutorials, milestone 5: the author catalog view (see catalogview.h).
#include "theme.h"
#include "tutorial/catalogview.h"
#include "tutorial/lesson.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
QTableWidget *table(const QString &name, const QStringList &headers, const QList<QStringList> &rows)
{
    auto t = new QTableWidget(rows.size(), headers.size());
    t->setObjectName(name);
    t->setHorizontalHeaderLabels(headers);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setWordWrap(true);
    t->verticalHeader()->hide();
    t->horizontalHeader()->setStretchLastSection(true);
    for (int r = 0; r < rows.size(); ++r)
        for (int c = 0; c < headers.size(); ++c) {
            auto item = new QTableWidgetItem(rows[r].value(c));
            item->setToolTip(rows[r].value(c));
            t->setItem(r, c, item);
        }
    t->resizeColumnsToContents();
    t->resizeRowsToContents();
    return t;
}
} // namespace

CatalogView::CatalogView(QWidget *parent) : QDialog(parent)
{
    setObjectName("tutorialCatalog");
    setWindowTitle("Tutorial author catalog");
    auto v = new QVBoxLayout(this);
    auto intro = new QLabel("Stable names a lesson may use. Targets are outlined in their workspace; "
                            "events complete steps; checkers judge exercises and practice. The shipped "
                            "gui/tutorials/tutorial.schema.json is generated from the same list.");
    intro->setWordWrap(true);
    v->addWidget(intro);
    search_ = new QLineEdit;
    search_->setObjectName("tutorialCatalogSearch");
    search_->setPlaceholderText("Filter by id, control, workspace or description");
    search_->setClearButtonEnabled(true);
    v->addWidget(search_);
    QList<QStringList> rows;
    for (const auto &t : Tutorial::targets())
        rows << QStringList{t.id, t.workspace.isEmpty() ? QString("any") : t.workspace, t.objectName, t.label,
                            t.description + (t.dock.isEmpty() ? QString() : " Built while its panel " + t.dock + " is shown.")};
    rows << QStringList{"blank:ID", "Editor", "(the practice copy)", "Blank", "A blank of the step's own exercise; follows typing and scrolling."};
    rows << QStringList{"feature:NAME", "Design", "(the Design view)", "Feature", "A visible point of the named feature of the open design."};
    rows << QStringList{"control:ID", "the control's own", "(from the help catalog)", "Control", "Any control of the help catalog, by its id (format version 3)."};
    targets_ = table("tutorialCatalogTargets", {"Target id", "Workspace", "Control", "Label", "Description"}, rows);
    rows.clear();
    for (const auto &e : Tutorial::events())
        rows << QStringList{e.id, e.needsTarget ? QString("target") : e.needs, e.description};
    events_ = table("tutorialCatalogEvents", {"Event", "Needs", "Completes when"}, rows);
    rows.clear();
    for (const auto &c : Tutorial::checkers()) rows << QStringList{c.id, c.where, c.description};
    checkers_ = table("tutorialCatalogCheckers", {"Checker", "Lesson field", "Judges"}, rows);
    tabs_ = new QTabWidget;
    tabs_->setObjectName("tutorialCatalogTabs");
    tabs_->addTab(targets_, "Targets");
    tabs_->addTab(events_, "Events");
    tabs_->addTab(checkers_, "Checkers");
    v->addWidget(tabs_, 1);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    Theme::styleButtonBox(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);
    connect(search_, &QLineEdit::textChanged, this, [this](const QString &t) { filter(t); });
    resize(900, 560);
}

void CatalogView::filter(const QString &text)
{
    for (auto *t : {targets_, events_, checkers_})
        for (int r = 0; r < t->rowCount(); ++r) {
            bool match = text.isEmpty();
            for (int c = 0; c < t->columnCount() && !match; ++c)
                match = t->item(r, c) && t->item(r, c)->text().contains(text, Qt::CaseInsensitive);
            t->setRowHidden(r, !match);
        }
}

} // namespace Tutorial
