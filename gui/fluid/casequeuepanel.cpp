#include "casequeuepanel.h"
#include "designdockscroll.h"
#include "../appsettings.h"
#include "../automationpreferences.h"
#include "../engine.h"
#include "../mcp/casequeue.h"
#include "../shell.h"
#include "../theme.h"
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {
// The queue's project has its own policy, budget and private engines.
struct Project {
    Mcp::Policy policy;
    Mcp::EnginePool pool;
    Mcp::SessionManager sessions;
    Mcp::JobManager jobs;
    Project(const QString &engine,const QString &root) : pool(engine,root,policy), sessions(pool,policy,root) {
        auto settings=appSettings();
        policy.budget=readAutomationPreferences(settings).budget;
        policy.addRoot(root,true);
        jobs.hourBudget=policy.budget.jobHours;
        // Infinite while an interrupted run is unrecovered (D-228).
        jobs.previousSeconds=Mcp::RunStore(root).recordedSeconds();
        sessions.clientName="Study";
    }
    ~Project() { jobs.cancelAll(); }
};
class QueueHost final : public QObject {
public:
    std::unique_ptr<Project> project;
    QString queue, job, message;
    QJsonObject check;
    double progress=-1;
    // The running case and its attempt and stage, empty between cases.
    int active=-1;
    QString activity,timing;
    int revision=0;
    explicit QueueHost(Shell &s) : QObject(&s) { setObjectName("caseQueueController"); }
    QString refresh() {
        QString why;
        if(project)check=Mcp::checkCaseQueue(project->policy,project->pool,project->sessions.project,queue,Mcp::queueBalance(project->jobs),&why);
        ++revision;
        return why;
    }
    void poll() {
        if(job.isEmpty())return;
        const auto state=project->jobs.status(job);
        if(!state)return;
        message=state->message;
        timing=Mcp::jobTiming(*state);
        if(!Mcp::jobTerminal(state->state)){
            if(state->progress!=progress){progress=state->progress;refresh();}
            const auto now=state->message.section(", ",1);
            const int row=now.startsWith("attempt ")?int(state->progress):-1;
            if(row!=active||now!=activity){active=row;activity=now;++revision;}
            return;
        }
        active=-1;
        activity.clear();
        job.clear();
        progress=-1;
        const auto error=state->result.value("error").toString();
        message=QString("%1 cases ran. %2").arg(state->result.value("ran").toInt())
            .arg(!error.isEmpty()?error:state->state=="done"?QString("The queue is complete."):state->message.startsWith("Cancelled")?QString("Stopped."):QString("Some cases remain."));
        if(const auto why=refresh();!why.isEmpty())message=why;
    }
};
QueueHost *host(Shell &s) {
    if(auto found=s.findChild<QObject *>("caseQueueController",Qt::FindDirectChildrenOnly))return static_cast<QueueHost *>(found);
    return new QueueHost(s);
}
QLabel *text(const char *name) {
    auto label=new QLabel;
    label->setObjectName(name);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}
QLabel *heading(const QString &title) {
    auto label=new QLabel(title);
    auto font=label->font();
    font.setBold(true);
    label->setFont(font);
    label->setContentsMargins(0,5,0,2);
    return label;
}
void callout(QLabel *label) {
    const auto &t=Theme::tokens(Theme::current());
    label->setStyleSheet(QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 6px 10px; }")
        .arg(t.warning.name(),t.raised.name(),t.text.name()));
}
QString minutes(double seconds) { return seconds<60?QString("%1 s").arg(seconds,0,'f',0):QString("%1 min").arg(seconds/60,0,'f',seconds<600?1:0); }
QString joined(const QStringList &names) {
    return names.size()<2?names.join(QString()):names.mid(0,names.size()-1).join(", ")+" and "+names.last();
}
// Action of a case that is not running. A stopped attempt stays visible.
QString actionText(const QJsonObject &row) {
    const auto action=row["action"].toString(),last=row["last_attempt"].toString();
    if(row["state"]=="completed"||row["state"]=="failed"||row["state"]=="result_changed"||last.isEmpty())return action;
    return (last=="cancelled"?QString("Stopped, "):last=="failed"?QString("Failed, "):QString("Interrupted, "))+action.toLower();
}
// What Resume leaves out, and why.
QString heldText(const QJsonArray &rows) {
    QStringList lines;
    for(const auto &v:rows){
        const auto row=v.toObject();
        const auto state=row["state"].toString();
        if(state!="changed"&&state!="failed"&&state!="result_changed")continue;
        QSet<QString> held{row["case"].toString()};
        QStringList names;
        for(const auto &w:rows){
            const auto other=w.toObject();
            if(other["state"]=="blocked"&&held.contains(other["after"].toString())){held.insert(other["case"].toString());names<<other["case"].toString();}
        }
        auto line=QString("Case %1: %2.").arg(row["case"].toString(),row["input_check"].toString());
        if(!names.isEmpty())line+=QString(names.size()==1?" Case %1 depends on it.":" Cases %1 depend on it.").arg(joined(names));
        lines<<line;
    }
    return lines.isEmpty()?QString():lines.join('\n')+"\nResume skips these cases and keeps every completed result.";
}
}

QString openCaseQueue(Shell &s,const QString &manifest) {
    auto h=host(s);
    if(!h->job.isEmpty())return "Stop the running queue first.";
    const QFileInfo file(manifest);
    const auto folder=file.absoluteDir();
    QDir root(folder);
    if(!file.isFile()||file.fileName()!="queue.json"||!root.cdUp()||root.dirName()!="runs"||!root.cdUp())
        return "Choose the queue.json file of a saved queue, in runs/<queue>/ of its project.";
    if(!s.engine)return "Engine unavailable.";
    auto next=std::make_unique<Project>(s.engine->executablePath(),root.absolutePath());
    QString why;
    const auto check=Mcp::checkCaseQueue(next->policy,next->pool,root.absolutePath(),folder.dirName(),Mcp::queueBalance(next->jobs),&why);
    if(!why.isEmpty())return why;
    h->project=std::move(next);
    h->queue=folder.dirName();
    h->check=check;
    h->message.clear();
    h->timing.clear();
    ++h->revision;
    return {};
}
QJsonObject caseQueueRecord(Shell &s) {
    auto h=host(s);
    h->poll();
    return {{"queue_id",h->queue},{"running",!h->job.isEmpty()},{"message",h->message},{"timing",h->timing},{"active",h->active},{"check",h->check}};
}
bool Shell::dispatch(const CaseQueueJob &request) {
    auto h=host(*this);
    if(!h->project||!h->job.isEmpty())return false;
    const auto r=Mcp::runCaseQueue(h->project->sessions,h->project->pool,h->project->jobs,h->queue,{request.onFailure,request.retryOnce},{});
    h->job=r.structured["id"].toString();
    h->message=r.summary;
    if(r.isError)h->refresh();
    return !r.isError;
}

QWidget *caseQueuePanel(Shell &s) {
    auto h=host(s);
    auto panel=new QWidget;
    panel->setObjectName("caseQueuePanel");
    auto form=new QFormLayout(panel);
    form->setContentsMargins(0,0,0,0);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto open=new QPushButton("Open saved queue...");
    open->setObjectName("caseQueueOpen");
    open->setToolTip("Choose runs/<queue>/queue.json in the project that holds the queue");
    Theme::setRole(open,"command","folder-open");
    form->addRow(open);
    auto title=heading("Preflight");
    title->setObjectName("caseQueuePreflight");
    form->addRow(title);
    auto facts=new QWidget;
    auto factRows=new QFormLayout(facts);
    factRows->setContentsMargins(0,0,0,0);
    factRows->setVerticalSpacing(5);
    // One line per fact: a wrapped value is clipped at the row height.
    factRows->setRowWrapPolicy(QFormLayout::DontWrapRows);
    factRows->setProperty("compactNumericRows",true);
    form->setProperty("compactNumericRows",true);
    form->addRow(facts);
    form->addRow(heading("Independent cases"));
    auto policy=new QComboBox;
    policy->setObjectName("caseQueueOnFailure");
    policy->setAccessibleName("On failure");
    policy->addItem("Stop","0 stop");
    policy->addItem("Retry once, then stop","1 stop");
    policy->addItem("Skip","0 skip");
    policy->addItem("Retry once, then skip","1 skip");
    policy->setToolTip("Only a lost worker is retried. Skip continues with the other cases. Cases that depend on a failed case never run.");
    form->addRow("On failure",policy);
    auto remaining=text("caseQueueRemaining"),reserved=text("caseQueueReserved"),status=text("caseQueueStatus");
    form->addRow("Remaining budget",remaining);
    form->addRow("Reserved",reserved);
    auto note=text("caseQueueNote");
    note->setText("Only private workers start. Stop cancels the queue and any pending retry. The live model is not changed.");
    form->addRow(note);
    form->addRow(status);
    auto footer=new QWidget;
    footer->setObjectName("caseQueueFooter");
    auto actions=new QHBoxLayout(footer);
    actions->setContentsMargins(0,0,0,0);
    actions->addStretch(1);
    auto review=new QPushButton("Review changes"),stop=new QPushButton("Stop"),resume=new QPushButton("Resume");
    review->setObjectName("caseQueueReview");
    review->setToolTip("Read every input again and select the next held case");
    stop->setObjectName("caseQueueStop");
    resume->setObjectName("caseQueueResume");
    Theme::setRole(review,"command");
    Theme::setRole(resume,"primary");
    for(auto button:{review,stop,resume})actions->addWidget(button);
    if(auto pinned=s.designStudyDock?dynamic_cast<DesignDockScroll *>(s.designStudyDock->widget()):nullptr)pinned->addFooter(footer,panel);
    else form->addRow(footer);

    // The table covers the viewport area while this mode is open, as the
    // other study reports do. The viewport keeps its parent.
    auto report=new QWidget(s.viewportCentre);
    report->setObjectName("caseQueueReport");
    report->setAutoFillBackground(true);
    report->hide();
    QObject::connect(panel,&QObject::destroyed,report,&QWidget::deleteLater);
    auto layout=new QVBoxLayout(report);
    layout->setContentsMargins(16,14,16,14);
    auto top=new QHBoxLayout;
    auto name=heading("Resume saved queue");
    auto font=name->font();
    font.setPointSizeF(font.pointSizeF()+2);
    name->setFont(font);
    auto manifest=new QPushButton("Open manifest");
    manifest->setObjectName("caseQueueManifest");
    manifest->setToolTip("Open the approved queue file");
    top->addWidget(name,1);
    top->addWidget(manifest);
    layout->addLayout(top);
    auto counts=text("caseQueueCounts");
    layout->addWidget(counts);
    auto table=new QTableWidget(0,6);
    table->setObjectName("caseQueueTable");
    table->setAccessibleName("Queue cases");
    table->setHorizontalHeaderLabels({"Case","Source","Label","Start","Input check","Action"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setTabKeyNavigation(false);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    table->setWordWrap(false);
    layout->addWidget(table,1);
    auto held=text("caseQueueHeld");
    layout->addWidget(held);

    const auto showCase=[=]{
        while(factRows->rowCount())factRows->removeRow(0);
        const int index=table->currentRow();
        const auto row=h->check.value("rows").toArray().at(qMax(0,index)).toObject();
        title->setText(index<0?QString("Preflight"):"Preflight / Case "+row["case"].toString());
        if(index<0)return;
        const auto &t=Theme::tokens(Theme::current());
        const auto add=[&](const QString &label,const QString &value,const QColor &color,const QString &tip){
            auto field=text("caseQueueFact");
            field->setWordWrap(false);
            field->setText(value);
            field->setToolTip(tip);
            field->setStyleSheet("color: "+color.name());
            factRows->addRow(label,field);
        };
        for(const auto &v:row["checks"].toArray()){
            const auto check=v.toObject();
            const bool ok=check["state"]=="verified";
            add(check["name"].toString(),check["detail"].toString(),ok?t.finish:t.warning,check["path"].toString());
            if(ok||check["current"].toString().isEmpty())continue;
            add("Approved hash",check["approved"].toString().left(12)+"...",t.text,check["approved"].toString());
            add("Current hash",check["current"].toString().left(12)+"...",t.text,check["current"].toString());
        }
        if(row["checks"].toArray().isEmpty())add("Result",row["input_check"].toString(),row["state"]=="completed"?t.finish:t.warning,{});
        if(!row["after"].toString().isEmpty())add("Follows",row["state"]=="blocked"?QString("Case %1, which is held").arg(row["after"].toString()):"Case "+row["after"].toString(),t.text,{});
        if(!row["run_id"].toString().isEmpty())add("Run",row["run_id"].toString(),t.text,{});
        if(!row["energy"].toString().isEmpty())add("Energy",row["energy"].toString(),t.text,"Engine energy");
        const auto last=row["last_attempt"].toString();
        add("Attempts",QString::number(row["attempts"].toInt())+(last.isEmpty()||index==h->active?QString():", last "+(last=="ok"?QString("completed"):last)),t.text,{});
    };
    QObject::connect(table,&QTableWidget::currentCellChanged,panel,[showCase](int now,int,int before,int){if(now!=before)showCase();});
    const auto update=[=,&s]{
        h->poll();
        const bool busy=!h->job.isEmpty(),loaded=!h->queue.isEmpty();
        const auto theme=int(Theme::current());
        if(panel->property("shown").toInt()!=h->revision||panel->property("theme").toInt()!=theme){
            const bool fresh=panel->property("queue").toString()!=h->queue;
            panel->setProperty("shown",h->revision);
            panel->setProperty("theme",theme);
            panel->setProperty("queue",h->queue);
            const auto rows=h->check.value("rows").toArray();
            const auto &t=Theme::tokens(Theme::current());
            int selected=table->currentRow();
            {
                QSignalBlocker block(table);
                table->setRowCount(rows.size());
                for(int i=0;i<rows.size();++i){
                    const auto row=rows[i].toObject();
                    const auto state=row["state"].toString();
                    const auto start=row["start"].toString();
                    const QStringList cells{row["case"].toString(),row["source"].toString(),row["label"].toString(),start.left(1).toUpper()+start.mid(1),row["input_check"].toString(),
                        i==h->active?h->activity.left(1).toUpper()+h->activity.mid(1):busy&&state=="ready"?QString("Waiting"):actionText(row)};
                    for(int c=0;c<cells.size();++c){
                        auto item=new QTableWidgetItem(cells[c]);
                        item->setToolTip(cells[c]);
                        if(c==5&&state=="ready")item->setForeground(t.finish);
                        if(c==4&&state!="ready"&&state!="completed")item->setForeground(t.warning);
                        table->setItem(i,c,item);
                    }
                    if(fresh&&selected<0&&row["action"]=="Hold")selected=i;
                }
                if(fresh){
                    const auto saved=QString(h->check.value("retry_once").toBool()?"1 ":"0 ")+h->check.value("on_failure").toString();
                    policy->setCurrentIndex(qMax(0,policy->findData(saved)));
                    selected=-1;
                    for(int i=0;i<rows.size()&&selected<0;++i)if(rows[i].toObject()["action"]=="Hold")selected=i;
                }
                if(!rows.isEmpty())table->selectRow(qBound(0,selected,int(rows.size())-1));
            }
            showCase();
            counts->setText(QString("%1   ·   %2 approved cases   ·   %3 completed   ·   %4 ready   ·   %5 held").arg(h->check.value("title").toString()).arg(rows.size())
                .arg(h->check.value("completed").toInt()).arg(h->check.value("ready").toInt()).arg(h->check.value("held").toInt()));
            held->setText(heldText(rows));
            held->setVisible(!held->text().isEmpty());
            callout(held);
            remaining->setText(!loaded?QString():h->check.value("remaining_s").isNull()?QString("Unknown"):minutes(h->check.value("remaining_s").toDouble()));
            reserved->setText(loaded?minutes(h->check.value("reserved_s").toDouble()):QString());
        }
        const int ready=h->check.value("ready").toInt();
        resume->setText(loaded?QString(ready==1?"Resume %1 case":"Resume %1 cases").arg(ready):QString("Resume"));
        resume->setEnabled(!busy&&h->check.value("can_resume").toBool());
        resume->setToolTip(h->check.value("refusal").toString());
        review->setEnabled(loaded&&!busy);
        open->setEnabled(!busy);
        policy->setEnabled(loaded&&!busy);
        stop->setVisible(busy);
        resume->setVisible(!busy);
        QStringList lines;
        if(!h->message.isEmpty())lines<<h->message;
        if(!h->timing.isEmpty())lines<<h->timing;
        if(!loaded)lines<<"Open a saved queue to check its inputs. An agent saves one with case_queue_create.";
        else if(!busy&&!h->check.value("refusal").toString().isEmpty())lines<<h->check.value("refusal").toString().replace("over_budget:","Not enough time:")+".";
        status->setText(lines.join('\n'));
        const bool shown=loaded&&s.designMode&&s.property("designSweepMode").toInt()==5&&s.designStudyDock&&s.designStudyDock->property("designPanelExposed").toBool();
        if(shown){report->setGeometry(s.viewportCentre->rect());report->raise();}
        report->setVisible(shown);
    };
    QObject::connect(open,&QPushButton::clicked,panel,[=,&s]{
        const auto file=QFileDialog::getOpenFileName(panel,"Open saved queue",{},"Saved queue (queue.json)");
        if(file.isEmpty())return;
        if(const auto why=openCaseQueue(s,file);!why.isEmpty())h->message=why;
        update();
    });
    QObject::connect(review,&QPushButton::clicked,panel,[=]{
        if(const auto why=h->refresh();!why.isEmpty())h->message=why;
        update();
        const auto rows=h->check.value("rows").toArray();
        for(int i=1;i<=rows.size();++i){
            const int next=(table->currentRow()+i)%rows.size();
            if(rows[next].toObject()["action"]=="Hold"){table->selectRow(next);break;}
        }
    });
    QObject::connect(resume,&QPushButton::clicked,panel,[=,&s]{
        const auto choice=policy->currentData().toString().split(' ');
        s.dispatch(CaseQueueJob{choice.last(),choice.first()=="1"});
        update();
    });
    QObject::connect(stop,&QPushButton::clicked,panel,[h]{if(h->project)h->project->jobs.cancel(h->job);});
    QObject::connect(manifest,&QPushButton::clicked,panel,[h]{
        if(h->project)QDesktopServices::openUrl(QUrl::fromLocalFile(Mcp::RunStore(h->project->sessions.project).artifactPath(h->queue,"queue.json")));
    });
    auto timer=new QTimer(panel);
    QObject::connect(timer,&QTimer::timeout,panel,update);
    timer->start(250);
    QTimer::singleShot(0,panel,update);
    return panel;
}
