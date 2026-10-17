#include "../shell.h"
#include "../engine.h"
#include "../actions.h"
#include "sweepplot.h"
#include "seedsweeprunner.h"
#include "seedvariants.h"
#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

QWidget *Shell::buildSweepPanel()
{
    auto panel=new QWidget;auto layout=new QVBoxLayout(panel);
    const bool historical=property("fluidSeedSweepHistorical").toBool()||(!fluidSweepHash.isEmpty()&&(fluidSweepHash!=design.sha256Hex()||!engine||fluidSweepSession!=engine->session||fluidSweepGeneration!=engine->stateGeneration));
    auto status=new QLabel(fluidSweepStatus+(historical?"\nRecorded results from an earlier design or engine model.":QString()));status->setObjectName("fluidSweepStatus");status->setWordWrap(true);status->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);layout->addWidget(status);
    auto warning=new QLabel;warning->setObjectName("fluidSweepWarning");warning->setWordWrap(true);warning->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
    for(const auto &row:fluidSweepRows)if(row.crossings>0){warning->setText("obstacle crossings: refine or reduce step");break;}
    layout->addWidget(warning);
    auto table=new QTableWidget;table->setObjectName("fluidSweepTable");table->setColumnCount(13);
    table->setHorizontalHeaderLabels({"Value","Bond","Start","Gas volume","Gas x","Gas y","Gas z","Liquid x","Liquid y","Liquid z","Energy","Crossings","Iterations"});
    table->setToolTip("Engine output in model length, volume and energy units; Bond, fill and counts are dimensionless. Obstacle volume is ignored in liquid complements.");
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->setRowCount(fluidSweepRows.size());
    table->setMinimumHeight(160);table->setMaximumHeight(300);
    // CSV and table share the engine's fields; the CSV quotes the start label.
    for(int i=0;i<fluidSweepRows.size();++i) {
        const auto &r=fluidSweepRows[i];auto n=[](double v){return QString::number(v,'g',17);};
        const QStringList values{n(r.value),n(r.bond),r.start,n(r.vGas),n(r.gasCentroid.x),n(r.gasCentroid.y),n(r.gasCentroid.z),n(r.liquidCentroid.x),n(r.liquidCentroid.y),n(r.liquidCentroid.z),n(r.energy),QString::number(r.crossings),QString::number(r.iterations)};
        for(int c=0;c<values.size();++c){auto item=new QTableWidgetItem(values[c]);if(r.crossings>0){item->setForeground(QColor(180,0,0));item->setBackground(QColor(255,225,225));}table->setItem(i,c,item);}
    }
    layout->addWidget(table);
    auto column=new QComboBox;column->setObjectName("fluidSweepColumn");
    column->addItems({"Liquid centroid x","Liquid centroid y","Liquid centroid z","Gas centroid x","Gas centroid y","Gas centroid z","Energy"});column->setCurrentIndex(fluidSweepColumn);layout->addWidget(column);
    auto plot=new Fluid::SweepPlot;plot->setRows(fluidSweepRows,fluidSweepColumn);layout->addWidget(plot);
    connect(column,&QComboBox::currentIndexChanged,this,[this,plot](int index){fluidSweepColumn=index;plot->setRows(fluidSweepRows,index);});
    auto csv=new QPushButton("Export CSV...");csv->setObjectName("fluidSweepCsv");csv->setEnabled(!fluidSweepRows.isEmpty());layout->addWidget(csv);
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
    fluidSweepRows.clear();fluidSweepBuffer.clear();fluidSweepStarted=false;fluidSweepActive=true;
    fluidSweepSession=engine->session;fluidSweepGeneration=engine->stateGeneration;fluidSweepHash=design.sha256Hex();
    fluidSweepToken=QUuid::createUuid().toString(QUuid::Id128);
    if(generatedStudy->seam.enabled) {
        if(seedSweepRunner)delete seedSweepRunner.data();
        auto runner=new Fluid::SeedSweepRunner(this);seedSweepRunner=runner;
        Fluid::SeedSweepRequest request;request.design=design;request.designHash=fluidSweepHash;
        request.seeds=Fluid::savedVariants(*design.feature(generatedStudy->seam.bodyFeature),generatedStudy->seam.set.count).variants;
        request.executable=engine->executablePath();request.directory=engine->workingDirectory();
        QPointer<Engine> applied=engine;
        const auto pid=engine->childProcessId();const auto session=engine->session;
        const auto generation=engine->stateGeneration,revision=engine->stateRevision;
        const auto state=engine->stateValues;const auto modelBytes=modelLoadBytes;
        const auto loadedHash=loadedDesignHash;
        auto refresh=new QTimer(runner);refresh->setSingleShot(true);refresh->setInterval(100);
        connect(refresh,&QTimer::timeout,this,[this]{renderDesignPanels();});
        runner->rowAdded=[this,refresh](const Fluid::SweepRow &row) {
            fluidSweepRows.append(row);if(!refresh->isActive())refresh->start();
        };
        runner->historyCommand=[this](const QString &command,const QString &origin) {
            // Keep the exact private command in History, with no applied replay
            // role and no applied-engine pending execution index.
            historyRecords.append({command,origin,"private child",true});
            if(historyList) {
                auto item=new QListWidgetItem("["+origin+"] "+command+" — private engine",historyList);
                item->setData(historyRecordRole,int(historyRecords.size())-1);
                item->setToolTip("Recorded private seed command; replay on the applied model is disabled.");
                historyList->scrollToBottom();
            }
        };
        auto watch=new QTimer(runner);watch->setInterval(20);
        connect(&designUndo,&QUndoStack::indexChanged,watch,[this,runner,snapshot=design] {
            if(runner->active()&&!design.sameDocument(snapshot)) {
                setProperty("fluidSeedSweepHistorical",true);cancelSeedSweep();
            }
        });
        connect(watch,&QTimer::timeout,this,[this,runner,snapshot=design] {
            if(runner->active()&&!design.sameDocument(snapshot)) {
                setProperty("fluidSeedSweepHistorical",true);
                fluidSweepStatus="Design changed; historical seed results; stopping private run.";runner->cancel();
            }
        });
        runner->finished=[this,applied,pid,session,generation,revision,state,modelBytes,loadedHash,refresh,watch,snapshot=design](const QString &summary) {
            refresh->stop();watch->stop();fluidSweepActive=false;
            for(const auto &seed:seedSweepRunner->records())for(int i=0;i<historyRecords.size();++i) {
                auto &h=historyRecords[i];
                if(!h.disposable||!h.origin.endsWith(seed.runId))continue;
                h.outcome=seed.outcome;
                if(historyList)for(int k=0;k<historyList->count();++k) {
                    auto item=historyList->item(k);
                    if(item->data(historyRecordRole).isValid()&&item->data(historyRecordRole).toInt()==i)
                        item->setText("["+h.origin+"] "+h.command+" — private engine: "+h.outcome);
                }
            }
            const bool unchanged=applied&&engine==applied.data()&&applied->childProcessId()==pid&&applied->session==session&&
                applied->stateGeneration==generation&&applied->stateRevision==revision&&applied->stateValues==state&&
                modelLoadBytes==modelBytes&&loadedDesignHash==loadedHash;
            fluidSweepStatus=summary+(unchanged?"; applied PID/session/generation/revision/state/model unchanged.":
                "; applied model changed during run; seed results remain historical.");
            if(property("fluidSeedSweepHistorical").toBool()||!design.sameDocument(snapshot))fluidSweepStatus+=" Historical design snapshot.";
            renderDesignPanels();updateWorkflow();
        };
        fluidResultsTab=1;fluidSweepStatus="Private seed sweep running; Stop cancels only its owned child.";
        watch->start();runner->start(request);renderDesignPanels();updateWorkflow();return true;
    }
    // The socket completion can precede pipe output. Delimit the visible
    // request on stdout, rather than dropping the last rows at READY.
    const QString command="{ printf \"SWEEP_BEGIN_"+fluidSweepToken+"\\n\"; "+Actions::find("fluid.sweep")->commandTemplate+"; printf \"SWEEP_END_"+fluidSweepToken+"\\n\"; }";
    if(!dispatch(command,"Fluid Sweep")){fluidSweepActive=false;return false;}
    fluidResultsTab=1;fluidSweepStatus="Sweep running; Stop requests safe cancellation. Values are engine model units; iteration counts do not certify convergence.";
    renderDesignPanels();return true;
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
    if(changed)QTimer::singleShot(0,this,[this]{renderDesignPanels();});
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
    QTimer::singleShot(0,this,[this]{renderDesignPanels();});
}
bool Shell::exportFluidSweep(const QString &path)
{
    if(fluidSweepRows.isEmpty())return false;
    QSaveFile file(path);const auto bytes=Fluid::sweepCsv(fluidSweepRows);
    return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
