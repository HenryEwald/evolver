#include "theme.h"
#include "../appsettings.h"
#include "criticalfillpanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../responsive.h"
#include "../automation.h"
#include "../automationpreferences.h"
#include "../mcp/studyhost.h"
#include "../mcp/tools_criticalfill.h"
#include "../mcp/sessions.h"
#include "../mcp/jobs.h"
#include "../mcp/runstore.h"
#include "../mcp/tools_study.h"
#include <QSignalBlocker>
#include <QPointer>
#include "../research/project.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

namespace {
class Search:public QObject {
public:
    Shell &shell; Mcp::StudyHost host;   // S4: shared setup and shutdown
    Mcp::Policy &policy=host.policy; Mcp::ToolRegistry &tools=host.tools; Mcp::EnginePool &pool=host.pool;
    Mcp::SessionManager &sessions=host.sessions; Mcp::JobManager &jobs=host.jobs;
    QJsonObject spec,result; QMap<QString,QJsonObject> live; QString job,message,hash,folder,selected; bool preparing=false,cancelPreparation=false;
    Search(Shell &s,QString root,const Mcp::Budget &budget):QObject(&s),shell(s),host(s.engine?s.engine->executablePath():QString(),root,budget) {
        setObjectName("criticalFillSearch");
        spec={{"event","severed"},{"bracket",QJsonArray{0.3,0.9}},{"tolerance",0.0025},{"per_round",2},{"start","cold"},{"schedule","fluid_solve"},{"require_convergence",true}};
    }

    bool busy() const { auto r=jobs.status(job);return preparing||(r&&!Mcp::jobTerminal(r->state)); }
    void run() {
        if(busy())return;
        result={};job.clear();folder.clear();live.clear();selected.clear();hash=shell.design.sha256Hex();preparing=true;cancelPreparation=false;message="Preparing immutable design; Stop remains available";
        auto args=spec;args["design"]=shell.design.toJson();Mcp::ToolContext ctx;
        // S4: a typed first answer. Design generation may finish after this
        // call returns, so the continuation holds a guarded pointer, not this frame.
        QPointer<Search> self(this);ctx.cancelled=[self]{return !self||self->cancelPreparation;};
        Mcp::startCriticalFill(tools,sessions,pool,jobs,args,ctx,[self](Mcp::CriticalFillStart s) {
            if(!self)return;
            self->preparing=false;self->message=s.result.summary;
            if(s.kind==Mcp::CriticalFillStart::Queued)self->job=s.job;else self->result=s.result.structured;
        });
    }
    void refresh() {
        auto r=jobs.status(job);if(!r)return;message=r->state+": "+r->message+"\n"+Mcp::jobTiming(*r);
        if(!Mcp::jobTerminal(r->state)) {
            Mcp::RunStore store(sessions.project);// S4 step 4: a row belongs to this search only when it names this job as
            // its parent; start time no longer decides membership.
            for(const auto &row:store.query({},"critical_fill_probe",policy.budget.sweepPoints)){if(live.contains(row.id))continue;const auto params=QJsonDocument::fromJson(row.paramsJson.toUtf8()).object();if(params.value("parent_job").toString()!=job)continue;if(auto data=store.readJson(row.id,"results.json")){data->remove("engine_state");(*data)["run_id"]=row.id;(*data)["energy"]=row.energy;(*data)["fill"]=params.value("fill");live[row.id]=*data;}}
            return;
        }
        if(!result.isEmpty())return;
        result=r->result;
        for(auto v:result["artifacts"].toArray()) {
            const auto path=QUrl(v.toObject()["uri"].toString()).toLocalFile();QFile f(path);QString why;
            if(policy.canRead(path,&why)&&f.open(QIODevice::ReadOnly)&&f.size()<16*1024*1024){auto full=QJsonDocument::fromJson(f.readAll()).object();if(!full.isEmpty()){result=full;folder=QFileInfo(path).absolutePath();}}
        }
    }
};
Search *search(Shell &s) {
    if(auto c=static_cast<Search *>(s.findChild<QObject *>("criticalFillSearch")))return c;
    // FIX-028: runs go to the user's application data, never beside the
    // design (a sample in fe/ collected 103 run folders there).
    QString parent=s.property("criticalFillDirectory").toString();
    if(parent.isEmpty())parent=QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("critical-fill");
    const auto root=QDir(parent).filePath("critical-fill-"+QUuid::createUuid().toString(QUuid::Id128));
    QDir().mkpath(root);auto settings=appSettings();return new Search(s,root,readAutomationPreferences(settings).budget);
}
QString project(Shell &s) { auto root=s.property("researchProject").toString();if(root.isEmpty()&&s.automation)root=s.automation->sessions().project;QString why;return Research::loadProject(root,&why)?root:QString(); }
void attach(Search &c) {
    QString why;auto p=Research::loadProject(project(c.shell),&why);if(!p){c.message=why;return;}
    QStringList ids;for(const auto &t:p->targets)ids<<t.id;bool ok=false;const auto id=QInputDialog::getItem(&c.shell,"Attach evidence","Target",ids,0,false,&ok);if(!ok)return;
    const auto relative="evidence/critical-fill-"+QUuid::createUuid().toString(QUuid::Id128)+".json";const auto path=QDir(p->directory).filePath(relative);
    Mcp::Policy policy;policy.addRoot(p->directory,true);if(!policy.canWrite(path,&why)||!policy.canWrite(QDir(p->directory).filePath("research.json"),&why)){c.message=why;return;}
    auto evidence=c.result;evidence["design_sha256"]=c.hash;evidence["run_project"]=c.sessions.project;
    for(auto &t:p->targets)if(t.id==id){auto a=t.original["evidence"].toArray();a.append(relative);t.original["evidence"]=a;}
    const auto manifest=QDir(p->directory).filePath("research.json");QFile current(manifest);if(!current.open(QIODevice::ReadOnly)||current.readAll()!=p->originalBytes){c.message="Project changed; reload before attaching";return;}
    current.close();
    c.policy.addRoot(p->directory,true);const double before=c.policy.budget.diskGb;c.policy.budget.diskGb=std::min(before,p->budget.value("disk_gb").toDouble(before));
    const bool saved=Mcp::writeStudyFile(c.sessions,path,QJsonDocument(evidence).toJson(),false,&why,p->directory)&&Mcp::writeStudyFile(c.sessions,manifest,Research::projectBytes(*p),true,&why,p->directory);c.policy.budget.diskGb=before;
    c.message=saved?"Evidence attached to "+id+"; target status unchanged":why;

}
}
QJsonObject criticalFillResult(Shell &s) {auto c=search(s);c->refresh();return c->result;}
QWidget *criticalFillPanel(Shell &s)
{
    auto c=search(s);auto panel=new QWidget;panel->setObjectName("criticalFillPanel");auto layout=new QVBoxLayout(panel);auto form=new QFormLayout;form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);layout->addLayout(form);
    auto gas=new QComboBox;gas->setObjectName("criticalGas");for(const auto &f:s.design.features)if(f.role==Fluid::Role::Gas)gas->addItem(f.name,f.id);
    if(c->spec.contains("gas"))gas->setCurrentIndex(gas->findData(c->spec.value("gas").toString()));else if(gas->count())c->spec["gas"]=gas->currentData().toString();form->addRow("Gas body",gas);
    QObject::connect(gas,&QComboBox::activated,panel,[c,gas]{c->spec["gas"]=gas->currentData().toString();});
    auto combo=[&](QString title,QString key,QStringList values){auto input=new QComboBox;input->setObjectName("critical_"+key);input->addItems(values);input->setCurrentText(c->spec.value(key).toString());form->addRow(title,input);if(auto label=qobject_cast<QLabel *>(form->labelForField(input)))label->setWordWrap(true);QObject::connect(input,&QComboBox::activated,panel,[c,input,key]{c->spec[key]=input->currentText();});};
    combo("Event","event",{"severed","touches_wall","touches_feature","centroid_shift"});combo("Start shape / lane","start",{"cold","warm"});
    auto text=[&](QString title,QString key,QString value){auto input=new QLineEdit(value);input->setObjectName("critical_"+key);form->addRow(title,input);if(auto label=qobject_cast<QLabel *>(form->labelForField(input)))label->setWordWrap(true);QObject::connect(input,&QLineEdit::editingFinished,panel,[c,input,key]{
        if(key=="feature"||key=="schedule")c->spec[key]=input->text().trimmed();else if(key=="bracket"){QJsonArray a;for(const auto &x:input->text().split(',')){bool ok=false;double n=x.toDouble(&ok);if(ok&&std::isfinite(n))a.append(n);}c->spec[key]=a;}
        else if(input->text().trimmed().isEmpty())c->spec.remove(key);else {bool ok=false;double n=input->text().toDouble(&ok);c->spec[key]=ok&&std::isfinite(n)?QJsonValue(n):QJsonValue(input->text());}
    });};
    const auto bracket=c->spec.value("bracket").toArray();text("Fill bracket (lo, hi)","bracket",bracket.size()==2?QString::number(bracket[0].toDouble())+", "+QString::number(bracket[1].toDouble()):QString());
    text("Fill tolerance","tolerance",QString::number(c->spec.value("tolerance").toDouble()));text("Engines in parallel","per_round",QString::number(c->spec.value("per_round").toInt()));
    text("Feature (touch event)","feature",c->spec.value("feature").toString());text("Event distance [model length]","distance",c->spec.contains("distance")?QString::number(c->spec.value("distance").toDouble()):QString());
    text("Contact tolerance [model length; empty = auto]","contact_tolerance",c->spec.contains("contact_tolerance")?QString::number(c->spec.value("contact_tolerance").toDouble()):QString());text("Convergence schedule","schedule",c->spec.value("schedule").toString());
    auto convergence=new QCheckBox("Require schedule convergence");convergence->setObjectName("criticalConvergence");convergence->setChecked(c->spec.value("require_convergence").toBool());form->addRow(convergence);QObject::connect(convergence,&QCheckBox::toggled,panel,[c](bool on){c->spec["require_convergence"]=on;});
    auto controls=new QWidget;auto row=new FlowLayout(controls);row->setContentsMargins(0,0,0,0);layout->insertWidget(0,controls);
    auto run=new QPushButton("Run"),stop=new QPushButton("Stop"),copy=new QPushButton("Copy as JSON"),open=new QPushButton("Open folder");run->setObjectName("criticalRun");stop->setObjectName("criticalStop");copy->setObjectName("criticalCopy");open->setObjectName("criticalOpen");Theme::setRole(run,"command","play");Theme::setRole(stop,"caution","square");Theme::setRole(copy,"command","copy");Theme::setRole(open,"command","folder-open");for(auto b:{run,stop,copy,open})row->addWidget(b);
    QObject::connect(run,&QPushButton::clicked,panel,[c]{c->run();});QObject::connect(stop,&QPushButton::clicked,panel,[c]{c->cancelPreparation=true;c->jobs.cancel(c->job);});
    QObject::connect(copy,&QPushButton::clicked,panel,[c]{auto a=c->spec;a["design"]=c->shell.design.toJson();QApplication::clipboard()->setText(QJsonDocument(a).toJson());});QObject::connect(open,&QPushButton::clicked,panel,[c]{QDesktopServices::openUrl(QUrl::fromLocalFile(c->folder.isEmpty()?c->sessions.project:c->folder));});
    auto status=new QLabel;status->setObjectName("criticalStatus");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->insertWidget(1,status);
    auto strip=new QProgressBar;strip->setObjectName("criticalBracket");strip->setRange(0,10000);layout->insertWidget(2,strip);
    auto table=new QTableWidget;table->setObjectName("criticalProbes");table->setColumnCount(5);table->setHorizontalHeaderLabels({"Fill [1]","Event","Run","Energy [engine]","Converged"});table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table->setMinimumHeight(180);table->setMinimumWidth(0);table->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(table);
    QObject::connect(table,&QTableWidget::currentCellChanged,panel,[c,table](int r,int,int,int){if(auto cell=table->item(r,2))c->selected=cell->text();});
    auto timer=new QTimer(panel);auto update=[c,run,stop,status,strip,table,form]{c->refresh();run->setEnabled(!c->busy());stop->setEnabled(c->busy());stop->setToolTip(c->busy()?QString("Stop the running search"):QString("No search is running"));for(int i=0;i<form->count();++i)if(auto w=form->itemAt(i)->widget())w->setEnabled(!c->busy());
        status->setText(c->message+(c->hash.isEmpty()||c->hash==c->shell.design.sha256Hex()?QString():"\nHistorical: design has changed.")+"\nTopology and fill bracket are advisory; volumes and energy come from engine records.");
        const auto b=(c->result.isEmpty()?c->spec:c->result).value("bracket").toArray();if(b.size()==2){double lo=b[0].toDouble(),hi=b[1].toDouble();strip->setValue(qRound((hi-lo)*10000));strip->setFormat(QString("[%1, %2]; width %3").arg(lo,0,'g',10).arg(hi,0,'g',10).arg(hi-lo,0,'g',10));}
        auto probes=c->result.value("probes").toArray();if(c->result.isEmpty())for(auto row:c->live)probes.append(row);const auto bytes=QJsonDocument(probes).toJson(QJsonDocument::Compact);if(table->property("probes").toByteArray()==bytes)return;table->setProperty("probes",bytes);QSignalBlocker blocked(table);table->setRowCount(probes.size());int r=0;for(auto v:probes){auto p=v.toObject();QStringList cells{QString::number(p["fill"].toDouble(),'g',17),p["event"].isBool()?(p["event"].toBool()?"yes":"no"):"unknown",p["run_id"].toString(),p["energy"].toString(),p["convergence_known"].toBool()?(p["converged"].toBool()?"yes":"no"):"unknown"};for(int col=0;col<cells.size();++col)table->setItem(r,col,new QTableWidgetItem(cells[col]));++r;}
    };QObject::connect(timer,&QTimer::timeout,panel,update);timer->start(200);update();return panel;
}
QWidget *criticalFillResults(Shell &s)
{
    auto c=search(s);auto widget=new QWidget;auto layout=new QVBoxLayout(widget);
    auto topology=new QGroupBox("Topology");topology->setObjectName("criticalTopologyCard");auto tl=new QVBoxLayout(topology);auto label=new QLabel;label->setObjectName("criticalTopologyValues");label->setTextFormat(Qt::PlainText);label->setWordWrap(true);tl->addWidget(label);layout->addWidget(topology);
    auto moments=new QGroupBox("Volume moments");moments->setObjectName("criticalMomentsCard");auto ml=new QVBoxLayout(moments);auto values=new QLabel;values->setObjectName("criticalMomentsValues");values->setTextFormat(Qt::PlainText);values->setWordWrap(true);ml->addWidget(values);layout->addWidget(moments);
    auto attachButton=new QPushButton("Attach to target evidence");attachButton->setObjectName("criticalAttach");Theme::setRole(attachButton,"command","pin");layout->addWidget(attachButton,0,Qt::AlignLeft);QObject::connect(attachButton,&QPushButton::clicked,widget,[c]{attach(*c);});
    auto timer=new QTimer(widget);auto update=[c,label,values,attachButton]{c->refresh();const auto probes=c->result.value("probes").toArray();QJsonObject p;for(auto v:probes)if(v.toObject()["run_id"]==c->selected)p=v.toObject();if(p.isEmpty()&&!probes.isEmpty())p=probes.last().toObject();
        label->setText("Advisory voxel connectivity; convergence is separate.\nRun: "+p["run_id"].toString()+"\nEvent: "+(p["event"].isBool()?(p["event"].toBool()?"yes":"no"):"unknown")+"; regions: "+QString::number(p["regions"].toArray().size())+"; voxel size: "+p["voxel_size"].toString()+" [model length]"+(c->hash==c->shell.design.sha256Hex()?QString():"\nHistorical design"));
        QStringList lines{"Engine body volumes [model length^3] and first volume moments [model length^4]."};const auto id=p["run_id"].toString();QString why;const auto path=QDir(c->sessions.project).filePath("runs/"+id+"/results.json");QFile file(path);
        if(!id.isEmpty()&&c->policy.canRead(path,&why)&&file.open(QIODevice::ReadOnly)&&file.size()<4*1024*1024){auto state=QJsonDocument::fromJson(file.readAll()).object()["engine_state"].toObject();for(auto v:state["bodies"].toArray()){auto b=v.toObject();lines<<"Body "+b["ordinal"].toString()+": volume "+b["volume"].toString();}for(auto v:state["quantities"].toArray()){auto q=v.toObject();if(q["name"].toString().startsWith("moment_")&&!q["stale"].toBool())lines<<q["name"].toString()+": "+q["value"].toString();}}
        else lines<<"Select a completed probe to read its recorded engine state.";
        values->setText(lines.join('\n'));attachButton->setVisible(!project(c->shell).isEmpty());attachButton->setEnabled(!c->result.isEmpty()&&!c->busy());
    };QObject::connect(timer,&QTimer::timeout,widget,update);timer->start(500);update();return widget;
}
