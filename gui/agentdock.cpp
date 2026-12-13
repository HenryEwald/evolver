#include "agentdock.h"
#include "agentlog.h"
#include "automation.h"
#include "automationpreferences.h"
#include "shell.h"
#include "docktitle.h"
#include "theme.h"
#include "assist/agentdrive.h"
#include "assist/agentoverlay.h"
#include "assist/chatpanel.h"
#include "assist/chatqueue.h"
#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

QString assistConsent(const Shell &shell)
{
    const auto level=shell.property("assistConsent").toString();
    if(validAssistConsent(level)) return level;
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    return readAutomationPreferences(settings).assistConsent;
}
bool setAssistConsent(Shell &shell,const QString &level,QString *error)
{
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    auto preferences=readAutomationPreferences(settings); preferences.assistConsent=level;
    if(!writeAutomationPreferences(settings,preferences,error)) return false;
    if(shell.chat && assistConsent(shell)!=level) shell.chat->plans.endChat();
    shell.setProperty("assistConsent",level); return true;
}

void buildAgentDock(Shell &shell)
{
    auto dock=new QDockWidget("Agent",&shell); dock->setObjectName("agentDock");
    // D-258 Task 14: Chat, Activity, Questions and Budget tabs under the
    // client and project lines.
    auto body=new QWidget; auto layout=new QVBoxLayout(body);
    layout->setContentsMargins(12,12,12,0); layout->setSpacing(8);
    auto client=new QLabel; client->setObjectName("agentClient"); client->setWordWrap(true); layout->addWidget(client);
    auto project=new QLabel; project->setObjectName("agentProject"); project->setWordWrap(true); layout->addWidget(project);
    // D-258 Task 15: the consent level, the same preference as Automation's "Agent may".
    auto consent=new QWidget; consent->setObjectName("agentConsentLevel"); auto consentLayout=new QHBoxLayout(consent);
    consentLayout->setContentsMargins(0,0,0,0); consentLayout->setSpacing(4);
    auto consentLabel=new QLabel("Agent may:"); consentLayout->addWidget(consentLabel);
    auto consentGroup=new QButtonGroup(consent); consentGroup->setExclusive(true);
    const struct { const char *level,*name,*text,*tip; } levels[]={
        {"explain","agentConsentExplain","Explain","Only explain: the agent changes nothing"},
        {"ask","agentConsentAsk","Ask","Ask before each change: the agent changes things only through a plan you approve"},
        {"edit","agentConsentEdit","Edit","Change things this session: no plan needed; each change still shows"}};
    for(const auto &l:levels) {
        auto button=new QToolButton; button->setObjectName(l.name); button->setText(l.text); button->setToolTip(l.tip);
        button->setCheckable(true); button->setProperty("level",QString(l.level)); Theme::setRole(button,"segment");
        consentGroup->addButton(button); consentLayout->addWidget(button);
    }
    consentLayout->addStretch(1); layout->addWidget(consent);
    shell.setProperty("assistConsent",assistConsent(shell));
    QObject::connect(consentGroup,&QButtonGroup::buttonClicked,&shell,[&shell,consentGroup](QAbstractButton *button) {
        QString why; const auto level=button->property("level").toString();
        if(setAssistConsent(shell,level,&why)) return;
        // The other Automation preferences failed validation; show the stored level.
        shell.setProperty("automationError",why);
        for(auto b:consentGroup->buttons()) b->setChecked(b->property("level")==assistConsent(shell));
    });
    auto tabs=new QTabWidget; tabs->setObjectName("agentTabs"); tabs->setDocumentMode(true); layout->addWidget(tabs,1);
    tabs->addTab(Assist::buildChatPanel(shell),"Chat");
    auto budgetPage=new QWidget; auto budgetLayout=new QVBoxLayout(budgetPage); budgetLayout->setContentsMargins(0,8,0,0);
    auto tiles=new QHBoxLayout; budgetLayout->addLayout(tiles); budgetLayout->addStretch(1);
    QVector<QLabel *> budgets;
    for(const auto &name:{"Engines","Job hours","Disk GB"}) {
        auto tile=new QLabel; tile->setObjectName("agentBudget"+QString(name).remove(' '));
        tile->setWordWrap(true); tile->setMargin(8); tiles->addWidget(tile,1); budgets.append(tile);
    }
    auto questions=new QWidget; auto form=new QVBoxLayout(questions); form->setContentsMargins(0,8,0,0);
    auto questionPage=new QScrollArea; questionPage->setObjectName("agentQuestions"); questionPage->setWidgetResizable(true);
    questionPage->setFrameShape(QFrame::NoFrame);
    auto questionBody=new QWidget; auto questionLayout=new QVBoxLayout(questionBody); questionLayout->setContentsMargins(0,0,0,0);
    questionLayout->addWidget(questions); questionLayout->addStretch(1); questionPage->setWidget(questionBody);
    auto calls=new QListWidget; calls->setObjectName("agentCalls"); calls->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    calls->setWordWrap(true);
    tabs->addTab(calls,"Activity"); tabs->addTab(questionPage,"Questions"); tabs->addTab(budgetPage,"Budget");
    auto controls=new QHBoxLayout; controls->setContentsMargins(12,8,12,12);
    auto pause=new QPushButton("Pause"); pause->setObjectName("agentPause"); pause->setCheckable(true);
    auto stop=new QPushButton("Stop job"); stop->setObjectName("agentStop");
    auto revoke=new QPushButton("Revoke"); revoke->setObjectName("agentRevoke");
    // D-253: pausing is a command; stopping the job and revoking access discard.
    Theme::setRole(pause,"command","square"); Theme::setRole(stop,"caution","octagon-x"); Theme::setRole(revoke,"caution","x");
    for(auto button:{pause,stop,revoke}) controls->addWidget(button);
    controls->addStretch(1);
    auto frame=new QWidget; auto frameLayout=new QVBoxLayout(frame); frameLayout->setContentsMargins(0,0,0,0);
    frameLayout->addWidget(body,1); frameLayout->addLayout(controls); dock->setWidget(frame);
    DockTitle::install(dock); shell.addDockWidget(Qt::RightDockWidgetArea,dock); dock->hide();
    auto chip=shell.findChild<QToolButton *>("agentChip");
    QObject::connect(chip,&QToolButton::clicked,dock,[dock] { dock->show(); dock->raise(); });
    auto action=[&](const QString &id,const QString &title,std::function<void()> run) {
        auto a=new QAction(title,&shell); a->setObjectName(id); shell.addAction(a);
        QObject::connect(a,&QAction::triggered,&shell,run); return a;
    };
    action("agent.dock","Agent",[dock] { dock->show(); dock->raise(); });
    auto pauseAction=action("agent.pause","Pause agent",[&shell] { if(shell.automation) shell.automation->setPaused(!shell.automation->log().paused); });
    auto stopAction=action("agent.stop","Stop agent job",[&shell] {
        Assist::stopAgentRun(shell,"The user pressed Stop and stopped the plan.");   // D-258 Task 21
        if(shell.automation) shell.automation->stopJob();
    });
    auto revokeAction=action("agent.revoke","Revoke agent",[&shell] {
        Assist::postAutomaticSummary(shell,"Revoke");   // D-258 Task 16
        Assist::stopAgentRun(shell,"The user revoked agent access.");
        if(shell.automation) shell.automation->revoke();
        if(shell.agentOverlay) shell.agentOverlay->clear();
    });
    QObject::connect(pause,&QPushButton::clicked,pauseAction,&QAction::trigger);
    QObject::connect(stop,&QPushButton::clicked,stopAction,&QAction::trigger);
    QObject::connect(revoke,&QPushButton::clicked,revokeAction,&QAction::trigger);
    client->setTextFormat(Qt::PlainText); project->setTextFormat(Qt::PlainText);
    auto rowsKey=std::make_shared<quint64>(~quint64(0));
    auto questionKey=std::make_shared<QJsonArray>();
    auto update=[&shell,dock,client,project,budgets,form,calls,pause,stop,revoke,chip,pauseAction,stopAction,revokeAction,questionKey,rowsKey,tabs,questionPage,consentGroup] {
        const AgentLog empty; const auto &log=shell.automation?shell.automation->log():empty;
        const bool connected=!log.client.isEmpty();
        // D-260: a tool-tip write sends ToolTipChange even when unchanged, and
        // this runs every 200 ms.
        const auto tip=[](QWidget *w,const QString &text) { if(w->toolTip()!=text) w->setToolTip(text); };
        client->setText("Client: "+(connected?log.client:QString("None"))); project->setText("Project: "+log.project);
        const QString agentStatus="Agent · "+(connected?log.client:QString("None"))+" · "+log.status();
        chip->setAccessibleName(agentStatus);
        tip(chip,agentStatus);
        budgets[0]->setText(QString("Engines\n%1 / %2").arg(log.engines).arg(log.engineLimit));
        budgets[1]->setText(QString("Job hours\n%1 / %2").arg(log.hours,0,'g',4).arg(log.hourLimit));
        budgets[2]->setText(QString("Disk GiB\n%1 / %2").arg(log.diskGb,0,'g',4).arg(log.diskLimit));
        const auto &t=Theme::tokens(Theme::current());
        for(auto tile:budgets) tile->setStyleSheet(QString("background:%1;color:%2;border:1px solid %3;border-radius:6px").arg(t.raised.name(),t.text.name(),t.border.name()));
        pause->setEnabled(connected); const bool driving=Assist::agentRunActive(shell);
        stop->setEnabled(connected && (log.jobActive || driving || log.activeCalls>0)); revoke->setEnabled(shell.automation && shell.automation->listening());
        // Disabled controls name their condition (no agent attached, no job, Automation off).
        tip(pause,connected?QString("Pause or resume the attached agent"):QString("No agent is attached"));
        tip(stop,!connected?QString("No agent is attached"):driving?QString("Stop the agent's plan and undo its Design changes"):log.jobActive?QString("Stop the agent's running job"):QString("The agent has no running job"));
        tip(revoke,revoke->isEnabled()?QString("Revoke agent access and stop listening"):QString("Automation is not listening (Preferences > Automation)"));
        pause->setChecked(log.paused); pause->setText(log.paused?"Resume":"Pause");
        const auto level=shell.property("assistConsent").toString();
        for(auto b:consentGroup->buttons()) if(b->property("level")==level && !b->isChecked()) b->setChecked(true);
        pauseAction->setEnabled(connected); stopAction->setEnabled(stop->isEnabled()); revokeAction->setEnabled(revoke->isEnabled());
        if(*rowsKey!=log.rowsRevision) {
        *rowsKey=log.rowsRevision; calls->clear();
        for(const auto &row:log.rows) calls->addItem(row.time.toLocalTime().toString("HH:mm:ss")+"  "+row.tool+"  "+row.arguments+"\n"+row.outcome+"  "+QString::number(row.milliseconds)+" ms");
        }
        if(log.questions==*questionKey) return;
        // A new question shows its tab; the agent waits for the answer.
        if(log.questions.size()>questionKey->size()) tabs->setCurrentWidget(questionPage);
        tabs->setTabText(tabs->indexOf(questionPage),log.questions.isEmpty()?QString("Questions"):QString("Questions (%1)").arg(log.questions.size()));
        *questionKey=log.questions;
        while(auto item=form->takeAt(0)) { if(item->widget()) item->widget()->deleteLater(); delete item; }
        for(const auto &value:log.questions) {
            const auto q=value.toObject(); const auto id=q.value("question_id").toString();
            auto card=new QWidget; card->setObjectName(id); auto content=new QVBoxLayout(card);
            auto title=new QLabel(q.value("question").toString()); title->setWordWrap(true); title->setTextFormat(Qt::PlainText); content->addWidget(title);
            auto fields=new QFormLayout; content->addLayout(fields);
            const auto properties=q.value("requested_schema").toObject().value("properties").toObject();
            QMap<QString,QWidget *> editors;
            for(auto it=properties.begin();it!=properties.end();++it) {
                const auto spec=it.value().toObject(); QWidget *editor=nullptr;
                if(spec.contains("enum")) { auto combo=new QComboBox; for(const auto &v:spec.value("enum").toArray()) combo->addItem(v.toString()); editor=combo; }
                else if(spec.value("type")=="boolean") editor=new QCheckBox("Yes");
                else editor=new QLineEdit;
                editor->setObjectName("agentAnswer_"+it.key()); fields->addRow(spec.value("description").toString(it.key()),editor); editors.insert(it.key(),editor);
            }
            auto error=new QLabel; error->setWordWrap(true); content->addWidget(error);
            auto buttons=new QHBoxLayout; content->addLayout(buttons);
            for(const auto &choice:{"Accept","Decline","Cancel"}) {
                auto button=new QPushButton(choice); button->setObjectName("agentQuestion"+QString(choice)); buttons->addWidget(button);
                Theme::setRole(button,QString(choice)=="Accept"?"primary":QString(choice)=="Decline"?"caution":"command");
                QObject::connect(button,&QPushButton::clicked,&shell,[&shell,id,choice=QString(choice),editors,properties,error] {
                    QJsonObject answer{{"action",choice.toLower()}},values;
                    if(choice=="Accept") for(auto it=editors.begin();it!=editors.end();++it) {
                        if(auto check=qobject_cast<QCheckBox *>(it.value())) values[it.key()]=check->isChecked();
                        else if(auto combo=qobject_cast<QComboBox *>(it.value())) values[it.key()]=combo->currentText();
                        else if(auto line=qobject_cast<QLineEdit *>(it.value())) {
                            const auto type=properties.value(it.key()).toObject().value("type").toString();
                            if(type=="number" || type=="integer") { bool ok=false; const double v=line->text().toDouble(&ok); if(!ok || !std::isfinite(v)) { error->setText("Enter a finite number."); return; } values[it.key()]=v; }
                            else values[it.key()]=line->text();
                        }
                    }
                    answer["content"]=values;
                    if(!shell.automation || !shell.automation->answer(id,answer)) error->setText("Answer is invalid or the question is no longer pending.");
                });
            }
            form->addWidget(card);
        }
    };
    auto timer=new QTimer(dock); timer->setInterval(200);
    QObject::connect(timer,&QTimer::timeout,dock,update); timer->start(); update();
}
