#include "../atomicwrite.h"
#include "theme.h"
#include "../shell.h"
#include "../criticalpanel.h"
#include "../engine.h"
#include "../actions.h"
#include "sweepplot.h"
#include "seedsweeprunner.h"
#include "seedhistory.h"
#include "seedvariants.h"
#include "../theme.h"
#include "../responsive.h"
#include "../ribbon.h"
#include "lifecycle.h"
#include "../testwritepolicy.h"
#include "../mcp/jobs.h"
#include <QEvent>
#include <QStatusBar>
#include <QComboBox>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
bool incompleteSeamState(const QString &state) {
    return state.startsWith("pending")||state.contains("missing audit")||state.startsWith("stopped");
}
QString auditTip(const Fluid::SweepRow &r)
{
    auto n=[](double v){return QString::number(v,'g',17);};
    QStringList lines{"Run: "+r.runId,"Seed: "+r.seed,"State: "+Fluid::sweepDisplayState(r),
        r.postPush?"Post-push member (only valid audited members enter ranges)":"Baseline; excluded from post-push range"};
    if(!r.audit)return (lines+QStringList{"No audit received; validity is not certified."}).join('\n');
    const auto &a=*r.audit;
    lines<<"Audit seed: "+a.seed<<"Euler: "+n(a.euler)+"; required "+n(r.expectedEuler)
        <<"Topology failed: "+n(a.topologyFailed)+"; required 0"
        <<"Constraint failures: "+n(a.bad)+"; missing tags: "+n(a.missing)+"; required 0 (residual tolerance 1e-8)"
        <<"Degenerate facets: "+n(a.degenerate)+"; required 0 (area threshold 1e-12)"
        <<"Edge ratio: "+n(a.edgeRatio)+"; <= 10"<<"Area ratio: "+n(a.areaRatio)+"; <= 100"
        <<"Volume relative error: "+n(a.volumeError)+"; <= 1e-7"
        <<"Converged: "+n(a.converged)+"; required 1; iterations: "+n(a.iterations)+" (count alone does not certify convergence)"
        <<"Relative energy change: "+n(a.change)
        <<"Wall contacts: "+n(a.wall)+"; collapsed crossings: "+n(a.collapsed)+"; required 0"
        <<"Windows: "+n(a.windows)+"; width: "+n(a.width)+" [model length]"
        <<"Facets: "+n(a.facets)+"; >= 3000 and >= 0.75 * meshTarget ("+n(.75*r.meshTarget)+")"
        <<"Area: "+n(a.area)+" [model length^2]; >= 0.998 * free-sphere area"
        <<"Energy: "+n(r.energy)+" [model energy]";
    return lines.join('\n');
}
// FIX-455: keeps the height of its whole wrapped text, also when a run adds lines.
class StatusLabel : public QLabel {
public:
    using QLabel::QLabel;
    void fitHeight() { const int h=heightForWidth(width());if(h>0&&(minimumHeight()!=h||maximumHeight()!=h))setFixedHeight(h); }
    void show(const QString &text) { setText(text);fitHeight(); }
protected:
    void resizeEvent(QResizeEvent *e) override { QLabel::resizeEvent(e);fitHeight(); }
    void changeEvent(QEvent *e) override { QLabel::changeEvent(e);if(e->type()==QEvent::FontChange||e->type()==QEvent::StyleChange)fitHeight(); }
};
QString sweepProgress(const Shell &shell,bool seam)
{
    const bool historical=shell.property("fluidSeedSweepHistorical").toBool()||(!shell.fluidSweepHash.isEmpty()&&(shell.fluidSweepHash!=shell.design.sha256Hex()||!shell.engine||shell.fluidSweepSession!=shell.engine->session||shell.fluidSweepGeneration!=shell.engine->stateGeneration));
    QString progress=shell.fluidSweepStatus;
    const auto records=shell.seedSweepRunner?shell.seedSweepRunner->records():QVector<Fluid::SeedSweepRecord>{};
    if(seam&&!records.isEmpty()) {
        const auto phase=shell.seedSweepRunner->phase();
        const bool partial=std::any_of(records.cbegin(),records.cend(),[](const auto &r){return !r.outcome.isEmpty()&&r.outcome!="ok";});
        const auto activity=shell.seedSweepRunning()?(phase==Fluid::SeedSweepState::StoppingChild?QString("stopping; partial"):QString("running")):
            partial?QString("finished; partial"):QString("finished");
        progress=QString("Starting shape %1/%2: %3 — %4\n").arg(records.size()).arg(shell.property("fluidSeedSweepCount").toInt()).arg(records.last().seed,activity)+progress;
        // The same lines as every other solve view (B5).
        const auto now=shell.seedSweepRunner->timing();
        Mcp::JobRecord job;job.state=shell.seedSweepRunning()?"running":"done";
        job.stage=now.stage;job.elapsed=now.elapsed;job.idle=now.idle;job.remaining=now.remaining;
        progress+="\n"+Mcp::jobTiming(job);
    }
    if(seam&&shell.property("fluidSeedSweepHasPushes").isValid()&&!shell.property("fluidSeedSweepHasPushes").toBool())
        progress+="\nBaseline-only summary; no pushes requested, no post-push range.";
    if(historical)progress+="\nHistorical snapshot: recorded results from an earlier design or engine model.";
    return progress;
}
bool refreshPrivateSweep(Shell &shell)
{
    auto dock=shell.designResultsDock;
    if(!dock||!dock->isVisible()||!dock->property("designPanelExposed").toBool())return false;
    auto tabs=dock->findChild<QTabWidget *>("fluidResultsTabs");
    if(!tabs||tabs->count()<2||tabs->tabText(1)!="Sweep")return false;
    auto old=tabs->widget(1);
    // Rows are finalized before publication and append-only within one private
    // run. A phase/status change therefore needs only a label update, retaining
    // the table, plot, selection and their layout until another row arrives.
    auto status=dynamic_cast<StatusLabel *>(old->findChild<QLabel *>("fluidSweepStatus"));
    if(!shell.fluidSweepToken.isEmpty()&&old->property("privateSweepToken").toString()==shell.fluidSweepToken&&
       old->property("privateSweepRowCount").toInt()==shell.fluidSweepRows.size()&&
       old->property("privateSweepTheme").toInt()==int(Theme::current())&&status&&status->property("sweepProgress").isValid()) {
        const auto previous=status->property("sweepProgress").toString();
        if(status->text().startsWith(previous)) {
            const auto progress=sweepProgress(shell,true);
            status->show(progress+status->text().mid(previous.size()));
            status->setProperty("sweepProgress",progress);
            return true;
        }
    }
    QElapsedTimer refreshClock;refreshClock.start();
    auto scroll=static_cast<QScrollArea *>(dock->widget());
    const auto view=Responsive::saveView(scroll);
    const bool updates=!scroll->testAttribute(Qt::WA_ForceUpdatesDisabled);   // see renderDesignPanels
    scroll->setUpdatesEnabled(false);
    const QSignalBlocker blocked(tabs);
    const int current=tabs->currentIndex();
    for(auto child:old->findChildren<QObject *>()) {
        QObject::disconnect(child,nullptr,&shell,nullptr);child->setObjectName(QString());
    }
    const auto policy=old->sizePolicy();
    tabs->removeTab(1);old->hide();old->deleteLater();
    auto sweep=shell.buildSweepPanel();Responsive::tame(sweep,scroll->viewport());
    // The other tabs (Report, Export STL, Sequence) keep their place and controls.
    sweep->setSizePolicy(policy);
    tabs->insertTab(1,sweep,"Sweep");tabs->setCurrentIndex(current);
    Responsive::restoreView(scroll,view);scroll->setUpdatesEnabled(updates);
    shell.setProperty("fluidPanelRenderTimings",QString("designResultsDock Sweep %1 ms; Report retained").arg(refreshClock.elapsed()));
    return true;
}
}

QWidget *Shell::buildSweepPanel()
{
    auto panel=new QWidget;auto layout=new QVBoxLayout(panel);
    const bool seam=fluidSweepRows.isEmpty()?(seedSweepRunning()||property("fluidSeedSweepRun").toBool()||(generatedStudy&&generatedStudy->seam.enabled)):
        std::any_of(fluidSweepRows.cbegin(),fluidSweepRows.cend(),[](const auto &r){return r.seam;});
    const auto &tokens=Theme::tokens(Theme::current());
    panel->setProperty("privateSweepToken",fluidSweepToken);
    panel->setProperty("privateSweepRowCount",int(fluidSweepRows.size()));
    panel->setProperty("privateSweepTheme",int(Theme::current()));
    const QString progress=sweepProgress(*this,seam);
    const auto records=seedSweepRunner?seedSweepRunner->records():QVector<Fluid::SeedSweepRecord>{};
    auto status=new StatusLabel(progress);status->setObjectName("fluidSweepStatus");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Maximum);layout->addWidget(status);
    status->setProperty("sweepProgress",progress);
    auto warning=new QLabel;warning->setObjectName("fluidSweepWarning");warning->setWordWrap(true);warning->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
    warning->setTextFormat(Qt::PlainText);
    for(const auto &row:fluidSweepRows) {
        if(row.seam&&Fluid::sweepDisplayState(row)!="valid") { warning->setText("Try another starting shape; invalid states are excluded from the range.");break; }
        if(!row.seam&&row.crossings>0){warning->setText("obstacle crossings: refine or reduce step");break;}
    }
    layout->addWidget(warning);
    auto table=new QTableWidget;table->setObjectName("fluidSweepTable");table->setColumnCount(20);
    table->setAutoScroll(false); // restoring selection must not jump from audit columns to column 0
    table->setHorizontalHeaderLabels({"Value","Bond","Start","Gas volume","Gas x","Gas y","Gas z","Liquid x","Liquid y","Liquid z","Energy","Crossings","Iterations","Seed","State","Chi","Facets","Wall","Collapsed","Volume error"});
    table->setToolTip("Engine output in model length, volume and energy units; Bond, fill and counts are dimensionless. Obstacle volume is ignored in liquid complements.");
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);table->verticalHeader()->setDefaultSectionSize(26);
    const QStringList units{"swept units","1","text","model length^3","model length","model length","model length","model length","model length","model length","model energy","count","count","text","audit status","Euler characteristic","count","count","count","relative error"};
    const auto numericColumn=[](int column) { return column!=2 && column!=13 && column!=14; };
    for(int c=0;c<20;++c) {
        if(numericColumn(c)) table->horizontalHeaderItem(c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        table->setColumnWidth(c,c==14?140:c==13||c==2?96:72);
        table->horizontalHeaderItem(c)->setToolTip(table->horizontalHeaderItem(c)->text()+" ["+units[c]+"]");
    }
    table->setRowCount(fluidSweepRows.size());
    table->setMinimumHeight(200);table->setMaximumHeight(340);
    // CSV and table share the engine's fields; the CSV quotes the start label.
    for(int i=0;i<fluidSweepRows.size();++i) {
        const auto &r=fluidSweepRows[i];auto n=[](double v){return QString::number(v,'g',17);};
        const auto state=Fluid::sweepDisplayState(r);
        QStringList values{n(r.value),n(r.bond),r.start,n(r.vGas),n(r.gasCentroid.x),n(r.gasCentroid.y),n(r.gasCentroid.z),n(r.liquidCentroid.x),n(r.liquidCentroid.y),n(r.liquidCentroid.z),n(r.energy),QString::number(r.crossings),QString::number(r.iterations),r.seed.isEmpty()?QString("—"):r.seed,state.isEmpty()?QString("—"):state};
        if(r.audit)values+=QStringList{n(r.audit->euler),n(r.audit->facets),n(r.audit->wall),n(r.audit->collapsed),n(r.audit->volumeError)};
        else for(int c=0;c<5;++c)values.append("—");
        for(int c=0;c<values.size();++c) {
            auto item=new QTableWidgetItem(values[c]);item->setToolTip(values[c]);
            if(numericColumn(c)) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if(r.seam) {
                const auto tone=state=="valid"?tokens.finish:incompleteSeamState(state)?tokens.warning:tokens.error;
                item->setForeground(tone);if(state!="valid"){auto tint=tone;tint.setAlpha(18);item->setBackground(tint);}
                if(c==14){item->setToolTip(auditTip(r));item->setIcon(Theme::icon(state=="valid"?"circle-dot":incompleteSeamState(state)?"triangle-alert":"octagon-x",tone));}
                if(c==13)for(const auto &record:records)if(record.runId==r.runId)item->setToolTip(r.seed+"\nRun: "+r.runId+"\nSnapshot SHA256: "+record.designHash+"\nSeed SHA256: "+record.generatedHash);
            } else if(r.crossings>0){item->setForeground(QColor(180,0,0));item->setBackground(QColor(255,225,225));}
            table->setItem(i,c,item);
        }
    }
    layout->addWidget(table);
    auto summary=new QLabel;summary->setObjectName("fluidSweepRangeSummary");summary->setTextFormat(Qt::PlainText);summary->setMinimumHeight(36);summary->setWordWrap(true);summary->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Maximum);summary->setVisible(seam);layout->addWidget(summary);
    auto selectFill=[this,status,summary,seam](int row) {
        if(!seam)return;
        const auto progress=status->property("sweepProgress").toString();
        if(row<0||row>=fluidSweepRows.size()){summary->setText("No sweep rows; post-push range unresolved.");return;}
        const auto selected=fluidSweepRows[row];setProperty("fluidSweepSelectedFill",selected.value);setProperty("fluidSweepSelectedBond",selected.bond);
        int count=0;double low=INFINITY,high=-INFINITY;const Fluid::SweepRow *best=nullptr;
        for(const auto &r:fluidSweepRows)if(r.seam&&r.value==selected.value&&r.bond==selected.bond&&r.postPush&&r.audit&&r.state=="valid") {
            ++count;low=qMin(low,r.liquidCentroid.z);high=qMax(high,r.liquidCentroid.z);if(!best||r.energy<best->energy)best=&r;
        }
        const auto fill=QString::number(selected.value,'f',2);
        const auto n=[](double v){return QString::number(v,'g',17);};
        summary->setText(count?QString("f=%1: liquid z %2 .. %3 [model length]; %4 valid post-push states").arg(fill,n(low),n(high)).arg(count):
            "f="+fill+": unresolved; no valid post-push states");
        summary->setToolTip("Bond "+n(selected.bond)+"; only the selected fill/Bond's valid audited post-push states contribute.");
        status->show(progress+(best?"\nExpected state at f="+fill+", Bond="+n(selected.bond)+": "+best->seed+" / "+best->start+"; lowest valid post-push energy "+n(best->energy):
            "\nExpected state at f="+fill+", Bond="+n(selected.bond)+": unresolved."));
    };
    int selectedRow=fluidSweepRows.size()-1;
    if(property("fluidSweepSelectedFill").isValid())for(int i=0;i<fluidSweepRows.size();++i)
        if(fluidSweepRows[i].value==property("fluidSweepSelectedFill").toDouble()&&fluidSweepRows[i].bond==property("fluidSweepSelectedBond").toDouble()){selectedRow=i;break;}
    if(selectedRow>=0)table->setCurrentCell(selectedRow,0);
    selectFill(selectedRow);
    connect(table,&QTableWidget::currentCellChanged,this,[selectFill](int row,int,int,int){selectFill(row);});
    const int scrollX=property("fluidSweepScrollX").toInt();
    connect(table->horizontalScrollBar(),&QScrollBar::valueChanged,this,[this](int x){setProperty("fluidSweepScrollX",x);});
    QTimer::singleShot(0,table,[table,scrollX]{table->horizontalScrollBar()->setValue(scrollX);table->setAutoScroll(true);});
    auto column=new QComboBox;column->setObjectName("fluidSweepColumn");
    column->addItems({"Liquid centroid x","Liquid centroid y","Liquid centroid z","Gas centroid x","Gas centroid y","Gas centroid z","Energy"});column->setCurrentIndex(fluidSweepColumn);layout->addWidget(column);
    auto plot=new Fluid::SweepPlot;if(seam)plot->setLengthUnitLabel(property("fluidSeedSweepLengthUnit").toString());plot->setRows(fluidSweepRows,fluidSweepColumn);layout->addWidget(plot);
    connect(column,&QComboBox::currentIndexChanged,this,[this,plot](int index){fluidSweepColumn=index;plot->setRows(fluidSweepRows,index);});
    auto csv=new QPushButton("Export CSV...");csv->setObjectName("fluidSweepCsv");Theme::setRole(csv,"command","save");csv->setEnabled(!fluidSweepRows.isEmpty());layout->addWidget(csv);
    connect(csv,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getSaveFileName(this,"Export sweep",{},"CSV (*.csv)");if(!path.isEmpty())exportFluidSweep(path);});
    return panel;
}
bool Shell::canRunSweep() const
{
    const bool ready=engine&&engine->ready&&!engine->busy()&&engine->inputContext().isEmpty()&&!fluidSweepActive&&!seedSweepRunning()&&studyValidation.isNull()&&fluidResultsPending.isEmpty()&&
        Actions::availability(*Actions::find("fluid.sweep"),publishedValues(),haveEngineState()).usable()&&
        generatedStudy&&!design.sweep.body.isEmpty()&&generatedDesignHash==design.sha256Hex()&&
        loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration&&
        generatedStudy->program.variableNamed("fluid_sweep");
    if(!ready || !generatedStudy->seam.enabled)return ready;
    const auto body=design.feature(generatedStudy->seam.bodyFeature);
    if(!body)return false;
    const auto variants=Fluid::savedVariants(*body,generatedStudy->seam.set.count);
    return variants.error.isEmpty()&&Fluid::seedSweepProblem(variants.variants,generatedStudy->seam.set.count).isEmpty();
}
bool Shell::seedSweepRunning() const { return seedSweepRunner&&seedSweepRunner->active(); }
void Shell::cancelSeedSweep()
{
    if(!seedSweepRunning())return;
    fluidSweepStatus="Stopping private seed engine; retaining partial rows.";
    seedSweepRunner->cancel();updateWorkflow();
}
bool Shell::runFluidSweep()
{
    if(!canRunSweep())return false;
    setProperty("fluidSeedSweepHistorical",false);
    setProperty("fluidSeedSweepRun",generatedStudy->seam.enabled);
    setProperty("fluidSweepSelectedFill",QVariant());setProperty("fluidSweepSelectedBond",QVariant());
    setProperty("fluidSweepScrollX",0);
    fluidSweepRows.clear();fluidSweepBuffer.clear();fluidSweepStarted=false;fluidSweepActive=true;
    fluidSweepSession=engine->session;fluidSweepGeneration=engine->stateGeneration;fluidSweepHash=design.sha256Hex();
    fluidSweepToken=QUuid::createUuid().toString(QUuid::Id128);
    if(generatedStudy->seam.enabled) {
        if(!property("fluidSeamDefaultColumnSet").toBool()){fluidSweepColumn=2;setProperty("fluidSeamDefaultColumnSet",true);}
        setProperty("fluidSeedSweepLengthUnit",QString(design.units.system=="dimensionless"&&design.units.lengthScale.trimmed()=="RD"?"RD":"model length"));
        setProperty("fluidSeedSweepHasPushes",!design.sweep.pushes.isEmpty());
        if(seedSweepRunner)delete seedSweepRunner.data();
        auto runner=new Fluid::SeedSweepRunner(this);seedSweepRunner=runner;
        runner->childOutput=[this](const QString &seed,const QString &text){Critical::childOutput(*this,"Seed sweep: "+seed,text);};   // D-243
        Fluid::SeedSweepRequest request;request.design=design;request.designHash=fluidSweepHash;
        request.seeds=Fluid::savedVariants(*design.feature(generatedStudy->seam.bodyFeature),generatedStudy->seam.set.count).variants;
        setProperty("fluidSeedSweepCount",int(std::count_if(request.seeds.cbegin(),request.seeds.cend(),[](const auto &s){return s.sweep;})));
        request.executable=engine->executablePath();request.directory=engine->workingDirectory();
        QPointer<Engine> applied=engine;
        const auto pid=engine->childProcessId();const auto session=engine->session;
        const auto generation=engine->stateGeneration,revision=engine->stateRevision;
        const auto state=engine->stateValues;const auto modelBytes=modelLoadBytes;
        const auto loadedHash=loadedDesignHash;
        auto refresh=new QTimer(runner);refresh->setSingleShot(true);refresh->setInterval(100);
        // Private children cannot change the applied report. Retain its form,
        // selection and controls while updating only the sweep's presentation.
        connect(refresh,&QTimer::timeout,this,[this]{if(!refreshPrivateSweep(*this)){refreshDesignPanels();}});
        runner->rowAdded=[this,refresh](const Fluid::SweepRow &row) {
            fluidSweepRows.append(row);if(!refresh->isActive())refresh->start();
        };
        auto seedRows=std::make_shared<Fluid::SeedHistory>(*this,runner);
        auto watch=new QTimer(runner);watch->setInterval(20);
        connect(&designUndo,&QUndoStack::indexChanged,watch,[this,runner,snapshot=design] {
            if(runner->active()&&!design.sameDocument(snapshot)) {
                setProperty("fluidSeedSweepHistorical",true);cancelSeedSweep();
            }
        });
        // E3: the run's snapshot is serialized once, not on every 20 ms tick;
        // the live document is compared by the same bytes sameDocument uses.
        const auto snapshotBytes=design.serialize();const auto snapshotText=design.userText;
        connect(watch,&QTimer::timeout,this,[this,runner,refresh,snapshotBytes,snapshotText] {
            const auto tag=QString::number(runner->phase())+"/"+QString::number(runner->records().size());
            if(runner->active()&&runner->property("uiProgressTag").toString()!=tag) {
                runner->setProperty("uiProgressTag",tag);if(!refresh->isActive())refresh->start();
            }
            // Once a second only the shown status label changes, never a panel.
            const int second=int(runner->timing().elapsed);
            if(runner->active()&&!refresh->isActive()&&runner->property("uiProgressSecond").toInt()!=second) {
                runner->setProperty("uiProgressSecond",second);refreshPrivateSweep(*this);
            }
            if(runner->active()&&(design.userText!=snapshotText||design.serialize()!=snapshotBytes)) {
                setProperty("fluidSeedSweepHistorical",true);
                fluidSweepStatus="Design changed; historical seed results; stopping private run.";runner->cancel();
            }
        });
        runner->finished=[this,seedRows,applied,pid,session,generation,revision,state,modelBytes,loadedHash,refresh,watch,snapshot=design](const QString &summary) {
            QElapsedTimer completionClock;completionClock.start();
            refresh->stop();watch->stop();fluidSweepActive=false;
            seedRows->finish(seedSweepRunner);
            const bool unchanged=applied&&engine==applied.data()&&applied->childProcessId()==pid&&applied->session==session&&
                applied->stateGeneration==generation&&applied->stateRevision==revision&&applied->stateValues==state&&
                modelLoadBytes==modelBytes&&loadedDesignHash==loadedHash;
            fluidSweepStatus=summary+(unchanged?"; applied PID/session/generation/revision/state/model unchanged.":
                "; applied model changed during run; seed results remain historical.");
            if(property("fluidSeedSweepHistorical").toBool()||!design.sameDocument(snapshot))fluidSweepStatus+=" Historical design snapshot.";
            const auto historyMs=completionClock.elapsed();
            // A private child's completion cannot change the applied report.
            // Keep its controls just as during progress; refresh the final rows.
            if(refreshPrivateSweep(*this)) {
                if(ribbon)ribbon->setActionEnabled("design.study_run_sweep",canRunSweep(),"Apply the configured design before Run sweep; wait for the engine to be ready.");
                if(auto stop=findChild<QPushButton *>("designStudy_stop"))stop->setEnabled(designFacts().running);
            } else refreshDesignPanels();
            const auto panelsMs=completionClock.elapsed();
            updateWorkflow();
            setProperty("fluidSweepCompletionTimings",QString("history %1 panels %2 workflow %3 ms")
                .arg(historyMs).arg(panelsMs-historyMs).arg(completionClock.elapsed()-panelsMs));
        };
        fluidResultsTab=1;fluidSweepStatus="Private seed sweep running; Stop cancels only its owned child.";
        watch->start();runner->start(request);refreshDesignPanels();updateWorkflow();return true;
    }
    // The socket completion can precede pipe output. Delimit the visible
    // request on stdout, rather than dropping the last rows at READY.
    const QString command="{ printf \"SWEEP_BEGIN_"+fluidSweepToken+"\\n\"; "+Actions::find("fluid.sweep")->commandTemplate+"; printf \"SWEEP_END_"+fluidSweepToken+"\\n\"; }";
    if(!dispatch(command,"Fluid Sweep")){fluidSweepActive=false;return false;}
    fluidResultsTab=1;fluidSweepStatus="Sweep running; Stop requests safe cancellation. Values are engine model units; iteration counts do not certify convergence.";
    refreshDesignPanels();return true;
}
void Shell::receiveSweepOutput(const QString &text)
{
    if(seedSweepRunning())return;
    if(!fluidSweepActive)return;
    if(!engine||engine->session!=fluidSweepSession||engine->stateGeneration!=fluidSweepGeneration||design.sha256Hex()!=fluidSweepHash) {
        finishFluidSweep("model changed");return;
    }
    fluidSweepBuffer+=text;
    bool changed=false;
    int newline;
    while((newline=fluidSweepBuffer.indexOf('\n'))>=0) {
        const auto line=fluidSweepBuffer.left(newline).trimmed();fluidSweepBuffer.remove(0,newline+1);
        if(line=="SWEEP_BEGIN_"+fluidSweepToken){fluidSweepStarted=true;continue;}
        if(line=="SWEEP_END_"+fluidSweepToken){fluidSweepActive=false;fluidSweepStatus="Sweep finished; "+QString::number(fluidSweepRows.size())+" rows. Iteration counts do not certify convergence.";changed=true;break;}
        if(fluidSweepStarted) { const auto rows=Fluid::parseSweep(line);if(!rows.isEmpty()){fluidSweepRows+=rows;changed=true;} }
    }
    if(fluidSweepBuffer.size()>65536){fluidSweepBuffer.clear();fluidSweepStatus="Sweep output line exceeded limit";fluidSweepActive=false;changed=true;}
    if(changed)QTimer::singleShot(0,this,[this]{refreshDesignPanels();});
}
void Shell::finishFluidSweep(const QString &outcome)
{
    if(seedSweepRunning()) {
        if(design.sha256Hex()!=fluidSweepHash)cancelSeedSweep();
        return; // applied-engine completion/replacement cannot retarget the child
    }
    if(!fluidSweepActive||outcome=="ok")return;
    fluidSweepActive=false;fluidSweepBuffer.clear();
    fluidSweepStatus="Sweep stopped ("+outcome+"); retained rows are partial results.";
    QTimer::singleShot(0,this,[this]{refreshDesignPanels();});
}
bool Shell::exportFluidSweep(const QString &path)
{
    if(fluidSweepRows.isEmpty()) return false;
    QString refusal;
    if(TestWritePolicy::writeRefused(path,&refusal)) { statusBar()->showMessage(refusal); return false; }
    return AtomicWrite::replace(path,Fluid::sweepCsv(fluidSweepRows),&refusal);
}
