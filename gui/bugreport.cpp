#include "github.h"
#include "help/controlhelp.h"
#include "reportlog.h"
#include "learn/picker.h"
#include "shell.h"

#include <QCheckBox>
#include <QListWidget>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSysInfo>
#include <QTabWidget>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace GitHub {
namespace {
QString controlName(const Help::Entry &entry)
{
    return entry.workspace+" / "+entry.title+" ("+entry.id+")";
}

// Keep the draft intact while its window modality is suspended. Only catalog
// metadata may enter the public draft, never a widget's text or current value.
class FieldPicker final : public QDialog
{
public:
    FieldPicker(Shell *shell,QListWidget *fields)
        : QDialog(shell,Qt::Tool), fields(fields)
    {
        setObjectName("reportPicker");
        Learn::Picker::Host host;
        host.window=shell;
        host.help=shell->controlHelp;
        host.reportBar=this;
        picker=new Learn::Picker(host,this);
        setWindowTitle("Pick fields for report");
        auto layout=new QVBoxLayout(this);
        auto row=new QHBoxLayout;
        picking=new QCheckBox("Pick fields");
        picking->setChecked(true);
        picking->setObjectName("pickingFields");
        row->addWidget(picking);
        row->addStretch();
        auto done=new QPushButton("Done");
        done->setObjectName("finishPicking");
        row->addWidget(done);
        layout->addLayout(row);
        status=new QLabel;
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->setMinimumWidth(300);
        layout->addWidget(status);
        connect(done,&QPushButton::clicked,this,&QDialog::accept);
        connect(picking,&QCheckBox::toggled,this,[this](bool enabled) {
            if(enabled) {
                instructions();
                start();
            }
            else {
                picker->cancel();
                status->setText("Navigate normally. Check Pick fields to resume.");
            }
        });
        connect(this,&QDialog::finished,this,[this] { picker->cancel(); });
        instructions();
    }

    void start()
    {
        picker->start([this](const Learn::Picked &pick) {
            if(!isVisible() || !picking->isChecked()) return;
            if(pick.target.isEmpty()) {
                accept();
                return;
            }
            if(const auto entry=Help::find(pick.target)) {
                const auto name=controlName(*entry);
                const auto matches=fields->findItems(name,Qt::MatchExactly);
                if(matches.isEmpty()) fields->addItem(name);
                fields->setCurrentRow(matches.isEmpty()?fields->count()-1:fields->row(matches.first()));
                status->setText(QString("%1 selected. %2 %3").arg(fields->count())
                    .arg(matches.isEmpty()?"Added":"Already selected",entry->title));
            }
            start();
        });
    }

private:
    void instructions()
    {
        status->setText("Click highlighted controls to add them. Switch tabs or scroll to find more. "
                        "Uncheck Pick fields to use other controls. Esc returns to the draft.");
    }

    Learn::Picker *picker;
    QListWidget *fields;
    QCheckBox *picking;
    QLabel *status;
};
}

void report(QWidget *window,const QString &summary,const QString &description,const QString &target)
{
    if(auto picker=window->findChild<QDialog *>("reportPicker");picker && picker->isVisible() && target.isEmpty()) {
        picker->raise();
        picker->activateWindow();
        return;
    }
    auto dialog=new QDialog(window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("githubReport");
    dialog->setWindowTitle("Report a Bug");
    auto layout=new QVBoxLayout(dialog);
    auto notice=new QLabel("Reports are public. Remove private information before opening GitHub. "
                           "Review the draft in your browser and sign in to submit.");
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto title=new QLineEdit(summary);
    title->setObjectName("reportSummary");
    title->setPlaceholderText("Summarize the problem");
    title->setMaxLength(150);
    layout->addWidget(title);
    auto tabs=new QTabWidget;
    layout->addWidget(tabs,1);
    auto page=new QWidget;
    auto form=new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    tabs->addTab(page,"Problem");
    auto feature=new QComboBox;
    feature->setObjectName("reportFeature");
    feature->setEditable(true);
    feature->setInsertPolicy(QComboBox::NoInsert);
    feature->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    feature->lineEdit()->setPlaceholderText("Search by name, workspace or control ID");
    feature->addItem("");
    for(const auto &entry:Help::catalog())
        feature->addItem(controlName(entry),entry.id);
    feature->completer()->setFilterMode(Qt::MatchContains);
    feature->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    form->addRow("Feature",feature);
    auto field=new QComboBox;
    field->setObjectName("reportField");
    field->setEditable(true);
    field->setInsertPolicy(QComboBox::NoInsert);
    field->lineEdit()->setPlaceholderText("Select an input or type the field name");
    auto fieldRow=new QHBoxLayout;
    fieldRow->addWidget(field,1);
    auto pick=new QPushButton("Pick from window...");
    pick->setObjectName("pickReportFields");
    pick->setAutoDefault(false);
    fieldRow->addWidget(pick);
    form->addRow("Field",fieldRow);
    auto selected=new QWidget;
    auto selectedRow=new QHBoxLayout(selected);
    selectedRow->setContentsMargins(0,0,0,0);
    auto fields=new QListWidget;
    fields->setObjectName("pickedFields");
    fields->setMaximumHeight(fields->fontMetrics().height()*5);
    selectedRow->addWidget(fields);
    auto remove=new QPushButton("Remove");
    remove->setObjectName("removeReportField");
    remove->setAutoDefault(false);
    selectedRow->addWidget(remove);
    form->addRow("Picked fields",selected);
    form->setRowVisible(selected,false);
    QObject::connect(remove,&QPushButton::clicked,dialog,[=] {
        delete fields->takeItem(fields->currentRow());
    });
    auto shell=dynamic_cast<Shell *>(window);
    pick->setEnabled(shell && shell->controlHelp);
    QObject::connect(pick,&QPushButton::clicked,dialog,[=] {
        auto picker=new FieldPicker(shell,fields);
        QObject::connect(picker,&QDialog::finished,dialog,[=] {
            picker->deleteLater();
            dialog->open();
            dialog->raise();
            dialog->activateWindow();
        });
        dialog->hide();
        picker->adjustSize();
        picker->move(shell->mapToGlobal(QPoint(shell->width()-picker->width()-32,64)));
        picker->show();
        picker->start();
    });
    QObject::connect(feature,&QComboBox::currentTextChanged,dialog,[=](const QString &name) {
        field->clear();
        field->addItem("");
        const int index=feature->findText(name);
        if(index>0)
            if(auto entry=Help::find(feature->itemData(index).toString()))
                for(const auto &input:entry->inputs) field->addItem(input.name);
    });
    if(!target.isEmpty()) {
        const int index=feature->findData(target);
        if(index>0) feature->setCurrentIndex(index);
        else feature->setEditText(target);
    }
    auto frequency=new QComboBox;
    frequency->setObjectName("reportFrequency");
    frequency->addItems({"Not sure","Every time","Sometimes","Once"});
    form->addRow("How often",frequency);
    auto details=new QPlainTextEdit(description);
    details->setObjectName("reportDetails");
    details->setPlaceholderText("Steps to reproduce\n\nExpected result\n\nActual result and any error message");
    form->addRow("Details",details);
    auto logs=new QWidget;
    tabs->addTab(logs,"Optional logs");
    auto logLayout=new QVBoxLayout(logs);
    auto hint=new QLabel("Add only what helps. Edit or delete lines below before sharing. "
                         "Logs contain event times, control IDs and status codes. No model or memory dump is attached.");
    hint->setWordWrap(true);
    logLayout->addWidget(hint);
    auto choices=new QHBoxLayout;
    logLayout->addLayout(choices);
    auto extra=new QPlainTextEdit;
    extra->setObjectName("reportLogs");
    extra->setPlaceholderText("No diagnostics included.");
    logLayout->addWidget(extra,1);
    auto option=[&](QString label,QString name,QString text) {
        auto add=new QPushButton(label);
        add->setObjectName(name);
        add->setEnabled(!text.isEmpty());
        add->setAutoDefault(false);
        choices->addWidget(add);
        QObject::connect(add,&QPushButton::clicked,dialog,[=] {
            extra->appendPlainText(text);
            extra->setFocus();
        });
    };
    option("Add session log","addSession",ReportLog::session());
    const auto failure=ReportLog::lastFailure();
    option(failure.isEmpty()?"No crash log":"Add crash log","addCrash",failure);
    option("Add system info","addSystem",QSysInfo::prettyProductName()+" / "+QSysInfo::currentCpuArchitecture()+
           " / Qt "+QString::fromLatin1(qVersion()));
    auto warning=new QLabel;
    warning->setWordWrap(true);
    layout->addWidget(warning);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto send=buttons->addButton("Review on GitHub...",QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    auto body=[=] {
        QStringList lines;
        if(!feature->currentText().trimmed().isEmpty()) lines<<"Feature: "+feature->currentText().trimmed();
        if(!field->currentText().trimmed().isEmpty()) lines<<"Field: "+field->currentText().trimmed();
        for(int i=0;i<fields->count();++i) lines<<"Field: "+fields->item(i)->text();
        if(frequency->currentIndex()) lines<<"Frequency: "+frequency->currentText();
        lines<<details->toPlainText().trimmed();
        const auto log=extra->toPlainText().trimmed();
        if(!log.isEmpty()) lines<<"### Diagnostics\n\n    "+QString(log).replace("\n","\n    ");
        return lines.join("\n\n");
    };
    auto validate=[=] {
        const auto text=body();
        const bool copy=issueUrl(title->text(),text).toEncoded().size()>2000;
        const bool tooLong=text.size()>64000;
        send->setText(copy?"Copy and open GitHub...":"Review on GitHub...");
        warning->setText(tooLong?"Shorten the report to 64,000 characters.":
            copy?"Long report. This copies the full body to your clipboard. Paste it into the GitHub issue with Ctrl+V.":
                 "Your summary, report and desktop version will appear in the browser URL.");
        send->setEnabled(!tooLong && !title->text().trimmed().isEmpty() && !details->toPlainText().trimmed().isEmpty());
    };
    auto updateFields=[=] {
        form->setRowVisible(selected,fields->count()>0);
        validate();
    };
    QObject::connect(fields->model(),&QAbstractItemModel::rowsInserted,dialog,updateFields);
    QObject::connect(fields->model(),&QAbstractItemModel::rowsRemoved,dialog,updateFields);
    QObject::connect(title,&QLineEdit::textChanged,dialog,validate);
    for(auto edit:{details,extra}) QObject::connect(edit,&QPlainTextEdit::textChanged,dialog,validate);
    for(auto box:{feature,field,frequency}) QObject::connect(box,&QComboBox::currentTextChanged,dialog,validate);
    QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    QObject::connect(send,&QPushButton::clicked,dialog,[=] {
        const auto text=body();
        auto url=issueUrl(title->text(),text);
        const bool copy=url.toEncoded().size()>2000;
        if(copy) {
            QApplication::clipboard()->setText("Desktop v"+qApp->applicationVersion()+"\n\n"+text);
            QUrlQuery query(url);
            query.removeAllQueryItems("body");
            url.setQuery(query);
        }
        if(!QDesktopServices::openUrl(url)) warning->setText("Could not open the browser. Your draft is still here.");
        else if(copy) warning->setText("Paste the copied report into the issue body with Ctrl+V. Close this draft when done.");
        else dialog->accept();
    });
    validate();
    dialog->resize(600,560);
    dialog->open();
}
}
