// D-258 Task 10: the Report broken dialog. It writes the same ledger as the
// MCP tool issue_record, with session "user".
#include "assist/reportdialog.h"
#include "assist/fixledger.h"
#include "github.h"
#include "responsive.h"
#include "theme.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

QString reportBroken(QWidget *parent, const QString &target, const QString &title, QString *path)
{
    QDialog dialog(parent);
    dialog.setObjectName("reportBroken");
    dialog.setWindowTitle("Report broken: " + title);
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel("Record saves this report in the local fix ledger.");
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto *form = new QFormLayout;
    auto *control = new QLabel(target);
    control->setTextFormat(Qt::PlainText);
    control->setObjectName("reportTarget");
    form->addRow("Control", control);
    auto *kind = new QComboBox;
    kind->setObjectName("reportKind");
    kind->addItem("It does not work", "broken");
    kind->addItem("It cannot be used", "unusable");
    kind->addItem("Its help is wrong", "wrong-doc");
    form->addRow("Problem", kind);
    auto line = [&](const char *name, const QString &label, const QString &hint) {
        auto *edit = new QLineEdit;
        edit->setObjectName(name);
        edit->setPlaceholderText(hint);
        edit->setMaxLength(2000);
        form->addRow(label, edit);
        return edit;
    };
    auto *tried = line("reportTried", "What you did", "Clicks, values or command");
    auto *observed = new QPlainTextEdit;
    observed->setObjectName("reportObserved");
    observed->setPlaceholderText("What happened, with any message shown");
    observed->setMaximumHeight(90);
    form->addRow("What happened", observed);
    auto *expected = line("reportExpected", "What you expected", "");
    auto *error = line("reportError", "Error message", "Exact text, if any");
    auto *workaround = line("reportWorkaround", "Workaround", "What you used instead, if anything");
    layout->addLayout(form);
    auto *share = new QCheckBox("Also prepare a public GitHub issue for review");
    share->setObjectName("reportGithub");
    layout->addWidget(share);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText("Record");
    ok->setEnabled(false);
    Theme::styleButtonBox(buttons);
    layout->addWidget(buttons);
    QObject::connect(observed, &QPlainTextEdit::textChanged, &dialog,
                     [=] { ok->setEnabled(!observed->toPlainText().trimmed().isEmpty()); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QString id;
    FixLedger ledger(configuredFixLedgerPath());
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        FixEntry e;
        e.target = target; e.kind = kind->currentData().toString(); e.tried = tried->text();
        e.observed = observed->toPlainText().left(2000); e.expected = expected->text();
        e.errorText = error->text(); e.workaround = workaround->text();
        e.build = fixLedgerBuild(); e.session = "user";
        QString why;
        id = ledger.record(e, &why);
        if (id.isEmpty()) { QMessageBox::warning(&dialog, "Report broken", why); return; }
        dialog.accept();
    });
    Responsive::tame(&dialog, &dialog);
    dialog.resize(520, dialog.sizeHint().height());
    // A route's window is off the desktop; keep the dialog beside it.
    if (parent && parent->window()->x() < -1000) dialog.move(parent->window()->pos() + QPoint(24, 24));
    if (dialog.exec() != QDialog::Accepted) return {};
    if (share->isChecked()) {
        QStringList lines{"Control: " + target, "Problem: " + kind->currentText()};
        if (!tried->text().isEmpty()) lines << "Steps: " + tried->text();
        lines << "Observed: " + observed->toPlainText();
        if (!expected->text().isEmpty()) lines << "Expected: " + expected->text();
        if (!error->text().isEmpty()) lines << "Error: " + error->text();
        if (!workaround->text().isEmpty()) lines << "Workaround: " + workaround->text();
        GitHub::report(parent, title + " - " + kind->currentText(), lines.join("\n\n"), target);
    }
    if (path) *path = ledger.path();
    return id;
}
