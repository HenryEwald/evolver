#include "help/coveragedialog.h"
#include "help/controlhelp.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

ControlHelpCoverageDialog::ControlHelpCoverageDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName("controlHelpCoverage");
    setWindowTitle("Control help coverage");
    resize(560, 520);
    auto layout = new QVBoxLayout(this);

    const QList<Help::Entry> &catalog = Help::catalog();
    int completeTotal = 0;
    auto tree = new QTreeWidget;
    tree->setObjectName("controlHelpCoverageTree");
    tree->setHeaderLabels({"Workspace / entry", "Complete / total or missing"});
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (const QString &workspace : {"evolve", "design", "editor", "research", "global"}) {
        auto top = new QTreeWidgetItem(tree, {workspace});
        int total = 0, complete = 0;
        for (const Help::Entry &e : catalog) {
            if (e.workspace != workspace) continue;
            ++total;
            const QStringList why = Help::incompleteReasons(e);
            if (why.isEmpty()) ++complete;
            else new QTreeWidgetItem(top, {e.id, why.join(", ")});
        }
        completeTotal += complete;
        top->setText(1, QString("%1 / %2").arg(complete).arg(total));
        top->setData(0, Qt::UserRole, complete);
        top->setData(1, Qt::UserRole, total);
    }

    auto summary = new QLabel(catalog.isEmpty()
        ? QString("The control help catalog did not load.")
        : QString("%1 of %2 entries complete. An entry is complete when what, how and sources "
                  "hold no TODO and its short text is at most %3 characters.")
              .arg(completeTotal).arg(catalog.size()).arg(Help::ShortLimit));
    summary->setObjectName("controlHelpCoverageSummary");
    summary->setWordWrap(true);
    layout->addWidget(summary);
    layout->addWidget(tree, 1);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
