#include "theme.h"
#include "../appsettings.h"
#include "regimepanel.h"
#include "regimesetup.h"
#include "../shell.h"
#include "../help/controlhelp.h"
#include "../engine.h"
#include "../actions.h"
#include "../responsive.h"
#include "../automationpreferences.h"
#include "../mcp/studyhost.h"
#include "../mcp/regimerun.h"
#include "../mcp/sessions.h"
#include "../mcp/jobs.h"
#include <QStandardPaths>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <cmath>

namespace {
// The private stack lives on the Shell, so panel rebuilds keep the run.
class Regime:public QObject {
public:
    Shell &shell; Mcp::StudyHost host;   // S4: shared setup and shutdown
    Mcp::Policy &policy=host.policy; Mcp::ToolRegistry &tools=host.tools; Mcp::EnginePool &pool=host.pool;
    Mcp::SessionManager &sessions=host.sessions; Mcp::JobManager &jobs=host.jobs;
    QString job,message,folder,finished,existence; QStringList failed; int engines=1,budgetPoints=200; bool refreshed=true;
    QVector<Fluid::RegimeProgressRow> rows;
    Regime(Shell &s,QString root,const Mcp::Budget &budget):QObject(&s),shell(s),host(s.engine?s.engine->executablePath():QString(),root,budget) {
        setObjectName("regimeMapRun");
        engines=policy.budget.engines; budgetPoints=policy.budget.sweepPoints;
    }
    bool busy() const { auto r=jobs.status(job); return r&&!Mcp::jobTerminal(r->state); }
    std::optional<QByteArray> read(const QString &path) const { QString why; QFile f(path); if(!policy.canRead(path,&why)||!f.open(QIODevice::ReadOnly)||f.size()>64*1024*1024) return {}; return f.readAll(); }
    // CC-12: the Energy stage needs a complete existence output of this design.
    bool energyReady() const {
        if(existence.isEmpty()) return false;
        const auto hash=Fluid::regimeRunDesign(shell.design).sha256Hex();
        for(const auto &name:{"points.csv.json","boundaries.csv.json"}) { const auto bytes=read(existence+"/"+name); if(!bytes) return false; const auto o=QJsonDocument::fromJson(*bytes).object(); if(o.value("complete")!=QJsonValue(true)||o.value("design_sha256").toString()!=hash) return false; }
        return true;
    }
    void loadTables() {
        const auto points=read(folder+"/points.csv"),boundaries=read(folder+"/boundaries.csv");
        if(points&&boundaries) rows=Fluid::regimeProgressFromTables(Fluid::regimePointsFromCsv(*points),Fluid::regimeBoundariesFromCsv(*boundaries));
    }
    bool run() {
        if(busy()) return false;
        { auto preferences=appSettings(); host.setBudget(readAutomationPreferences(preferences).budget); budgetPoints=policy.budget.sweepPoints; engines=std::clamp(engines,1,policy.budget.engines); }   // preferences may change during a session
        const auto settings=shell.design.regime; const bool energy=settings.stage=="energy";
        if(energy&&!energyReady()) { message="Run the Existence stage of this design to completion first (CC-12)"; return false; }
        double allowed=budgetPoints;
        if(!energy) {
            const auto e=Fluid::regimeRunEstimate(settings,budgetPoints); if(!e.why.isEmpty()) { message=e.why; return false; }
            if(e.overBudget) {
                QMessageBox box(QMessageBox::Question,"Regime map",QString("%1 jobs, about %2 points; the budget is %3 points. Run anyway?").arg(e.jobs).arg(std::ceil(e.points)).arg(budgetPoints),QMessageBox::Yes|QMessageBox::No,&shell);
                box.setObjectName("regimeBudgetConfirm"); if(box.exec()!=QMessageBox::Yes) { message="Not run: over budget"; return false; }
                allowed=std::ceil(e.points);
            }
        }
        policy.budget.sweepPoints=int(allowed);
        const auto output="runs/regime-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz");
        QJsonObject args{{"design",Fluid::regimeRunDesign(shell.design).toJson()},{"settings",settings.toJson()},{"engines",engines}};
        if(energy) args["existence"]=existence; else { args["output"]=output; folder=QDir(sessions.project).filePath(output); rows.clear(); failed.clear(); }
        // S4: the first answer is a typed return, so nothing waits on a
        // reference to this frame.
        const auto start=Mcp::startRegimeMap(tools,sessions,pool,jobs,args,{});
        const auto &r=start.result;
        message=r.summary;
        const bool ok=start.kind==Mcp::RegimeStart::Queued||start.kind==Mcp::RegimeStart::Completed;
        if(!ok) { if(r.structured.contains("error")) message=r.structured.value("error").toString(); }
        else if(start.kind==Mcp::RegimeStart::Completed) { folder=existence; finished=existence; shell.setProperty("regimeResultsFolder",finished); message="Winners written to "+QDir::toNativeSeparators(existence); }
        else { job=start.job; refreshed=false; }
        policy.budget.sweepPoints=budgetPoints;
        if(ok&&energy) open();
        return ok;
    }
    void open() { if(Actions::find("design.show_regime")) shell.runDesignAction("design.show_regime"); }
    void refresh() {
        const auto r=jobs.status(job); if(!r) return;
        message=r->state+": "+r->message+"\n"+Mcp::jobTiming(*r);
        if(!Mcp::jobTerminal(r->state)) { Fluid::regimeProgressUpdate(rows,r->message); return; }
        if(refreshed) return;
        refreshed=true; loadTables();   // partial tables stay after Stop
        const auto failures=r->result.value("failures").toArray(); if(!failures.isEmpty()) { QStringList lines; for(const auto &v:failures) { const auto o=v.toObject(); const auto *f=shell.design.feature(o.value("family").toString()); lines<<QString("%1 theta %2: %3").arg(f?f->name:o.value("family").toString()).arg(o.value("theta").toDouble()).arg(o.value("error").toString()); } failed=lines; }
        if(QFileInfo::exists(folder+"/points.csv")) { finished=folder; shell.setProperty("regimeResultsFolder",folder); if(r->state=="done") { existence=folder; open(); } }
    }
};
Regime *regime(Shell &s) {
    if(auto c=static_cast<Regime *>(s.findChild<QObject *>("regimeMapRun"))) return c;
    // FIX-028: runs go to the application data folder, never beside the design.
    QString parent=s.property("regimeMapDirectory").toString(); if(parent.isEmpty()) parent=QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("regime-map");
    const auto root=QDir(parent).filePath("regime-map-"+QUuid::createUuid().toString(QUuid::Id128));
    QDir().mkpath(root); auto settings=appSettings(); return new Regime(s,root,readAutomationPreferences(settings).budget);
}
}
bool runRegimeMap(Shell &s) { return regime(s)->run(); }
QString regimeResultsFolder(Shell &s) { auto c=regime(s); c->refresh(); return c->finished; }
QString regimeWorkRoot(Shell &s) { auto c=static_cast<Regime *>(s.findChild<QObject *>("regimeMapRun")); return c?c->sessions.project:QString(); }
QString regimeLiveFolder(Shell &s) { auto c=static_cast<Regime *>(s.findChild<QObject *>("regimeMapRun")); return c?c->folder:QString(); }
bool regimeMapRunning(Shell &s) { auto c=static_cast<Regime *>(s.findChild<QObject *>("regimeMapRun")); return c&&c->busy(); }
QWidget *regimePanel(Shell &s)
{
    auto c=regime(s); const auto &settings=s.design.regime;
    auto panel=new QWidget; panel->setObjectName("regimePanel"); auto layout=new QVBoxLayout(panel); layout->setContentsMargins(0,0,0,0);
    auto form=new QFormLayout; form->setRowWrapPolicy(QFormLayout::WrapLongRows); form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow); layout->addLayout(form);
    // Each field is one Undo entry (merged while the same field is edited again).
    auto edit=[&s](const QString &field,const QString &value) {
        auto after=s.design; QString why;
        if(!Fluid::setRegimeField(after.regime,s.design,field,value,&why)) { s.notify(why); s.renderDesignPanels(); return; }
        s.applyDesignEdit(after,"Edit regime "+field.section(':',0,0),s.designFieldId(s.design.id,"regime_"+field));
    };
    const bool scaled=!s.design.reportScales.isDefault(); const QString unit=scaled?"V*":"design units";
    auto families=new QWidget; families->setObjectName("regimeFamilies"); auto familyForm=new QFormLayout(families); familyForm->setContentsMargins(0,0,0,0);
    auto derived=new QWidget; derived->setObjectName("regimeDerived"); auto derivedRows=new QVBoxLayout(derived); derivedRows->setContentsMargins(0,0,0,0);
    for(const auto *f:Fluid::regimeFamilyShapes(s.design)) {
        const auto id=f->id; const bool on=settings.families.contains(id); const auto shape=f->dims.value("shape","drop");
        auto check=new QCheckBox(f->name+" ("+shape+")"); check->setObjectName("regimeFamily_"+id); check->setProperty(Help::HelpObjectProperty,"regimeFamily"); check->setChecked(on);
        auto seeds=new QLineEdit(settings.seedVolumes.value(id)); seeds->setObjectName("regimeSeeds_"+id); seeds->setProperty(Help::HelpObjectProperty,"regimeSeeds"); seeds->setEnabled(on); seeds->setPlaceholderText("seed volumes ["+unit+"]"); seeds->setToolTip("Seed volumes tried in order ["+unit+"]");
        familyForm->addRow(check,seeds);
        QObject::connect(check,&QCheckBox::toggled,panel,[edit,id](bool x){edit("family:"+id,x?"1":"0");});
        QObject::connect(seeds,&QLineEdit::editingFinished,panel,[edit,id,seeds]{edit("seeds:"+id,seeds->text());});
        if(shape=="drop") {
            auto split=new QCheckBox("Split sleeve from "+f->name); split->setObjectName("regimeDerived_"+id); split->setProperty(Help::HelpObjectProperty,"regimeDerived"); split->setChecked(settings.derived.contains(Fluid::regimeDerivedName(id))); split->setEnabled(on);
            derivedRows->addWidget(split); QObject::connect(split,&QCheckBox::toggled,panel,[edit,id](bool x){edit("derived:"+id,x?"1":"0");});
        }
    }
    if(!familyForm->rowCount()) familyForm->addRow(new QLabel("Place a fluid shape on a Tube wall first."));
    form->addRow("Families",families);
    auto stage=new QComboBox; stage->setObjectName("regimeStage"); stage->addItem("Existence","existence"); stage->addItem("Energy","energy"); stage->setCurrentIndex(settings.stage=="energy"?1:0);
    if(auto model=qobject_cast<QStandardItemModel *>(stage->model())) if(auto item=model->item(1)) { item->setEnabled(c->energyReady()); item->setToolTip("Needs a complete existence output of this design"); }
    form->addRow("Stage",stage); QObject::connect(stage,&QComboBox::activated,panel,[edit,stage]{edit("stage",stage->currentData().toString());});
    auto text=[&](const QString &title,const QString &name,const QString &field,const QString &value) {
        auto input=new QLineEdit(value); input->setObjectName(name); form->addRow(title,input);
        QObject::connect(input,&QLineEdit::editingFinished,panel,[edit,field,input]{edit(field,input->text());}); return input;
    };
    text("Contact angles [deg]","regimeAngles","angles",settings.angles)->setToolTip("from:step:to or a list; wetting only, 0 to 90 (U-7)");
    form->addRow("Derived families",derived);
    text("V from ["+unit+"]","regimeVolumeFrom","v_from",settings.vFrom); text("V to ["+unit+"]","regimeVolumeTo","v_to",settings.vTo);
    text("V step ["+unit+"]","regimeVolumeStep","v_step",settings.vStep); text("V min step ["+unit+"]","regimeVolumeMinStep","v_min_step",settings.vMinStep);
    auto parameter=new QComboBox; parameter->setObjectName("regimeGeometryParameter"); parameter->addItem("(none)",QString()); for(const auto &name:Fluid::regimeGeometryCandidates(s.design)) parameter->addItem(name,name);
    parameter->setCurrentIndex(std::max(0,parameter->findData(settings.geometryParameter))); form->addRow("Geometry parameter",parameter);
    QObject::connect(parameter,&QComboBox::activated,panel,[edit,parameter]{edit("geometry_parameter",parameter->currentData().toString());});
    text("Geometry values","regimeGeometryValues","geometry_values",settings.geometryValues)->setEnabled(!settings.geometryParameter.isEmpty());
    text("Tie tolerance [relative]","regimeTie","tie",settings.tie);
    auto events=new QWidget; auto eventRow=new FlowLayout(events); eventRow->setContentsMargins(0,0,0,0);
    for(const auto &name:Fluid::regimeEventNames()) { auto box=new QCheckBox(name); box->setObjectName("regimeEvent_"+name); box->setProperty(Help::HelpObjectProperty,"regimeEvent"); box->setChecked(settings.events.value(name,true)); eventRow->addWidget(box); QObject::connect(box,&QCheckBox::toggled,panel,[edit,name](bool x){edit("event:"+name,x?"1":"0");}); }
    form->addRow("Events",events);
    // Engines are a run setting, not part of the document (MR-7 budget default).
    auto engines=new QLineEdit(QString::number(c->engines)); engines->setObjectName("regimeEngines"); engines->setToolTip(QString("Concurrent -p1 engines; the budget allows %1").arg(c->policy.budget.engines)); form->addRow("Engines",engines);
    QObject::connect(engines,&QLineEdit::editingFinished,panel,[c,engines]{bool ok=false;const int n=engines->text().toInt(&ok);c->engines=ok?std::clamp(n,1,64):c->engines;engines->setText(QString::number(c->engines));});
    auto controls=new QWidget; auto row=new FlowLayout(controls); row->setContentsMargins(0,0,0,0); layout->addWidget(controls);
    auto run=new QPushButton(Actions::find("design.study_run_regime")->title),stop=new QPushButton("Stop"); run->setObjectName("regimeRun"); stop->setObjectName("regimeStop"); Theme::setRole(run,"command","play"); Theme::setRole(stop,"caution","square"); row->addWidget(run); row->addWidget(stop);
    auto estimate=new QLabel; estimate->setObjectName("regimeEstimate"); estimate->setWordWrap(true); layout->addWidget(estimate);
    const auto e=Fluid::regimeRunEstimate(settings,c->budgetPoints);
    estimate->setText(settings.stage=="energy"?QString("Energy stage: no engine runs; reads the last complete existence output."):e.why.isEmpty()?QString("Estimate: %1 jobs, about %2 points (budget %3)").arg(e.jobs).arg(std::ceil(e.points)).arg(c->budgetPoints):e.why);
    QObject::connect(run,&QPushButton::clicked,panel,[&s]{s.runDesignAction("design.study_run_regime");});
    QObject::connect(stop,&QPushButton::clicked,panel,[c]{c->jobs.cancel(c->job);});
    auto status=new QLabel; status->setObjectName("regimeStatus"); status->setTextFormat(Qt::PlainText); status->setWordWrap(true); layout->addWidget(status);
    auto table=new QTableWidget; table->setObjectName("regimeProgress"); table->setColumnCount(6);
    table->setHorizontalHeaderLabels({"Geometry","Family","θ [deg]","V ["+unit+"]","Accepted points","Boundary"}); table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents); table->setMinimumHeight(160); table->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); layout->addWidget(table);
    auto timer=new QTimer(panel);
    auto update=[c,&s,run,stop,status,table,form,stage]{
        c->refresh(); const bool busy=c->busy(); run->setEnabled(!busy); stop->setEnabled(busy);
        if(auto model=qobject_cast<QStandardItemModel *>(stage->model())) if(auto item=model->item(1)) item->setEnabled(c->energyReady());
        for(int i=0;i<form->count();++i) if(auto w=form->itemAt(i)->widget()) w->setEnabled(!busy);
        status->setText(c->message+(c->failed.isEmpty()?QString():"\nFailed jobs:\n"+c->failed.join('\n'))+"\nClasses and events are advisory; energies and volumes come from engine records.");
        QStringList cells; for(const auto &r:c->rows) cells<<r.geometry+"|"+r.family+"|"+QString::number(r.theta)+"|"+QString::number(r.v,'g',17)+"|"+QString::number(r.points)+"|"+QString::number(r.boundaries)+"|"+QString::number(r.done);
        const auto key=cells.join('\n'); if(table->property("rows").toString()==key) return; table->setProperty("rows",key);
        QSignalBlocker blocked(table); table->setRowCount(c->rows.size()); int k=0;
        for(const auto &r:c->rows) {
            const auto *f=s.design.feature(r.family);
            const QStringList values{r.geometry,f?f->name:r.family,QString::number(r.theta),r.haveV?QString::number(r.v,'g',6):QString("-"),QString::number(r.points),r.done?(r.boundaries?QString("found (%1)").arg(r.boundaries):QString("none")):QString("running")};
            for(int col=0;col<values.size();++col) table->setItem(k,col,new QTableWidgetItem(values[col]));
            ++k;
        }
    };
    QObject::connect(timer,&QTimer::timeout,panel,update); timer->start(200); update();
    return panel;
}
