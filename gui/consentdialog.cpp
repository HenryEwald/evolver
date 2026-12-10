#include "theme.h"
#include "consentdialog.h"
#include "responsive.h"
#include "assist/fixledger.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QSpinBox>
#include <QVBoxLayout>
static QLabel *plain(const QString &text,const char *name={})
{ auto *label=new QLabel(text); label->setTextFormat(Qt::PlainText); label->setWordWrap(true); if(name) label->setObjectName(name); return label; }
static void fit(QDialog &dialog,QWidget *parent,int width,int height)
{
    const auto area=(parent?parent->screen():QGuiApplication::primaryScreen())->availableGeometry();
    dialog.resize(qMin(width,qMax(320,area.width()-64)),qMin(height,qMax(300,area.height()-80)));
    if(parent && parent->window()->x()<-1000) dialog.move(parent->window()->pos()+QPoint(24,24));
}
// D-258 Task 15: the "Agent may" level, stored as explain|ask|edit.
static QComboBox *consentCombo(const char *name,const QString &level)
{
    auto *combo=new QComboBox; combo->setObjectName(name);
    combo->addItem("Only explain","explain"); combo->addItem("Ask before each change","ask"); combo->addItem("Change things this session","edit");
    const int at=combo->findData(level); combo->setCurrentIndex(at<0?1:at);
    combo->setToolTip("Only explain: the agent changes nothing. Ask: the agent changes things only through a plan you approve. Change things: the agent may change things without a plan; each change still shows.");
    return combo;
}
AgentConsent askAgentConsent(QWidget *parent,const QString &client,qint64 pid,const QString &project,std::optional<bool> external,QString *assistConsent)
{
    QDialog dialog(parent); dialog.setObjectName("agentConsent"); dialog.setWindowTitle("Allow agent connection?");
    auto *layout=new QVBoxLayout(&dialog); auto *form=new QFormLayout;
    form->addRow("Client",plain(client,"agentConsentClient"));
    form->addRow("Relay process",plain(pid>0?QString::number(pid):QString("Unknown"),"agentConsentPid"));
    form->addRow("Project",plain(project,"agentConsentProject"));
    QComboBox *level=assistConsent?consentCombo("agentConsentLevel",*assistConsent):nullptr;
    if(level) form->addRow("Agent may",level);
    layout->addLayout(form);
    layout->addWidget(plain("Can run console commands in this window, edit its Design document with Undo, and run private studies inside the project budget. The connection has no Preferences or folder-permission tools."));
    layout->addWidget(plain("Private workers cannot start external programs. This window keeps its current engine permissions."));
    layout->addWidget(plain(!external?"This engine has not published its external-program permission.":*external?"This engine allows external programs in console commands.":"This engine refuses external programs.","agentConsentScope"));
    auto *buttons=new QDialogButtonBox; auto *deny=buttons->addButton("Deny",QDialogButtonBox::RejectRole);
    auto *once=buttons->addButton("Allow once",QDialogButtonBox::AcceptRole); auto *session=buttons->addButton("Allow for this session",QDialogButtonBox::AcceptRole);
    deny->setObjectName("agentConsentDeny"); once->setObjectName("agentConsentOnce"); session->setObjectName("agentConsentSession"); deny->setDefault(true); Theme::styleButtonBox(buttons);
    QObject::connect(deny,&QPushButton::clicked,&dialog,[&] { dialog.done(0); });
    QObject::connect(once,&QPushButton::clicked,&dialog,[&] { dialog.done(1); });
    QObject::connect(session,&QPushButton::clicked,&dialog,[&] { dialog.done(2); });
    layout->addWidget(buttons); Responsive::tame(&dialog,&dialog); fit(dialog,parent,580,level?410:370);
    const auto choice=static_cast<AgentConsent>(dialog.exec());
    if(level && choice!=AgentConsent::Deny) *assistConsent=level->currentData().toString();
    return choice;
}
bool editAutomationPreferences(QWidget *parent,AutomationPreferences *preferences)
{
    QDialog dialog(parent); dialog.setObjectName("automationPreferences"); dialog.setWindowTitle("Automation");
    auto *outer=new QVBoxLayout(&dialog); auto *scroll=new QScrollArea; Responsive::makeVerticalScroll(scroll);
    auto *page=new QWidget; auto *form=new QFormLayout(page); scroll->setWidget(page); outer->addWidget(scroll);
    auto check=[&](const char *id,const QString &label,bool value) { auto *c=new QCheckBox(label); c->setObjectName(id); c->setChecked(value); form->addRow(c); return c; };
    auto *allow=check("automationAllowAttach","Allow agents to attach to this window",preferences->allowAttach);
    auto *askNew=check("automationAskNewClients","Ask before new clients",true); askNew->setEnabled(false); askNew->setToolTip("Named consent is required; Allow for this session can remember a client in this window.");
    auto *folders=new QPlainTextEdit(preferences->projectFolders.join('\n')); folders->setObjectName("automationProjectFolders"); folders->setMaximumHeight(100);
    form->addRow("Project folders",folders); form->addRow(plain("One existing absolute folder per line. The first is the active writable project; remaining folders are read-only."));
    auto *browse=new QPushButton("Add folder..."); form->addRow(browse); Theme::setRole(browse,"command","folder-open");
    QObject::connect(browse,&QPushButton::clicked,&dialog,[&] { const auto path=QFileDialog::getExistingDirectory(&dialog,"Project folder"); if(!path.isEmpty()) folders->appendPlainText(path); });
    auto integer=[&](const char *id,const QString &label,int value,int maximum) { auto *s=new QSpinBox; s->setObjectName(id); s->setRange(1,maximum); s->setValue(value); form->addRow(label,s); return s; };
    auto number=[&](const char *id,const QString &label,double value) { auto *s=new QDoubleSpinBox; s->setObjectName(id); s->setDecimals(3); s->setRange(.001,1000000); s->setValue(value); form->addRow(label,s); return s; };
    auto *engines=integer("automationEngines","Private engines",preferences->budget.engines,64);
    auto *hours=number("automationJobHours","Job hours (total and per-job ceiling)",preferences->budget.jobHours);
    auto *disk=number("automationDiskGb","Disk per project (GB)",preferences->budget.diskGb);
    auto *points=integer("automationSweepPoints","Sweep points without asking",preferences->budget.sweepPoints,1000000);
    auto *overwrite=check("automationAskOverwrite","Ask before explicit overwrite requests",preferences->askOverwrite);
    auto *over=check("automationAskOverBudget","Ask before going over budget",true); over->setEnabled(false); over->setToolTip("Limits remain enforced until you change the budget here.");
    auto *solve=check("automationAskSolve","Ask before each solve, sweep, console command or action",preferences->askSolve);
    auto *consent=consentCombo("automationAssistConsent",preferences->assistConsent); form->addRow("Agent may",consent);
    // D-258 Task 10: where issue_record and Report broken write.
    QString ledger=preferences->fixLedger;
    auto *ledgerPath=plain(QDir::toNativeSeparators(ledger.isEmpty()?defaultFixLedgerPath():ledger),"automationFixLedger");
    auto *ledgerChange=new QPushButton("Change..."); ledgerChange->setObjectName("automationFixLedgerChange"); Theme::setRole(ledgerChange,"command","folder-open");
    auto *ledgerDefault=new QPushButton("Default"); ledgerDefault->setObjectName("automationFixLedgerDefault"); Theme::setRole(ledgerDefault,"command");
    auto *ledgerButtons=new QHBoxLayout; ledgerButtons->addWidget(ledgerChange); ledgerButtons->addWidget(ledgerDefault); ledgerButtons->addStretch();
    form->addRow("Fix ledger",ledgerPath); form->addRow(ledgerButtons);
    QObject::connect(ledgerChange,&QPushButton::clicked,&dialog,[&] {
        const auto path=QFileDialog::getSaveFileName(&dialog,"Fix ledger",ledger.isEmpty()?defaultFixLedgerPath():ledger,"Markdown (*.md)",nullptr,QFileDialog::DontConfirmOverwrite);
        if(!path.isEmpty()) { ledger=path; ledgerPath->setText(QDir::toNativeSeparators(path)); }
    });
    QObject::connect(ledgerDefault,&QPushButton::clicked,&dialog,[&] { ledger.clear(); ledgerPath->setText(QDir::toNativeSeparators(defaultFixLedgerPath())); });
    form->addRow(plain("Private worker engines use the process sandbox. Agents cannot change these preferences or the allowed folders through the tool catalog."));
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel); outer->addWidget(buttons); Theme::styleButtonBox(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        auto next=*preferences; next.allowAttach=allow->isChecked(); next.projectFolders.clear();
        for(auto path:folders->toPlainText().split('\n',Qt::SkipEmptyParts)) { path=path.trimmed(); if(!path.isEmpty()) next.projectFolders.append(path); }
        next.budget.engines=engines->value(); next.budget.jobHours=hours->value(); next.budget.diskGb=disk->value(); next.budget.sweepPoints=points->value();
        next.fixLedger=ledger; next.askOverwrite=overwrite->isChecked(); next.askSolve=solve->isChecked(); next.assistConsent=consent->currentData().toString(); next.askNewClients=true; next.askOverBudget=true;
        QString why; if(!next.validate(&why)) { QMessageBox::warning(&dialog,"Automation",why); return; }
        *preferences=next; dialog.accept();
    });
    Responsive::tame(page,scroll->viewport()); fit(dialog,parent,640,620); return dialog.exec()==QDialog::Accepted;
}
