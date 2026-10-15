#include "../shell.h"
#include "../engine.h"
#include "../actions.h"
#include "sweepplot.h"
#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

QWidget *Shell::buildSweepPanel()
{
    auto panel=new QWidget;auto layout=new QVBoxLayout(panel);
    const bool historical=!fluidSweepHash.isEmpty()&&(fluidSweepHash!=design.sha256Hex()||!engine||fluidSweepSession!=engine->session||fluidSweepGeneration!=engine->stateGeneration);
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
    return engine&&engine->ready&&!engine->busy()&&engine->inputContext().isEmpty()&&!fluidSweepActive&&studyValidation.isNull()&&fluidResultsPending.isEmpty()&&
        Actions::availability(*Actions::find("fluid.sweep"),publishedValues(),haveEngineState()).usable()&&
        generatedStudy&&!design.sweep.body.isEmpty()&&generatedDesignHash==design.sha256Hex()&&
        loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration&&
        generatedStudy->program.variableNamed("fluid_sweep");
}
bool Shell::runFluidSweep()
{
    if(!canRunSweep())return false;
    fluidSweepRows.clear();fluidSweepBuffer.clear();fluidSweepStarted=false;fluidSweepActive=true;
    fluidSweepSession=engine->session;fluidSweepGeneration=engine->stateGeneration;fluidSweepHash=design.sha256Hex();
    fluidSweepToken=QUuid::createUuid().toString(QUuid::Id128);
    // The socket completion can precede pipe output. Delimit the visible
    // request on stdout, rather than dropping the last rows at READY.
    const QString command="{ printf \"SWEEP_BEGIN_"+fluidSweepToken+"\\n\"; "+Actions::find("fluid.sweep")->commandTemplate+"; printf \"SWEEP_END_"+fluidSweepToken+"\\n\"; }";
    if(!dispatch(command,"Fluid Sweep")){fluidSweepActive=false;return false;}
    fluidResultsTab=1;fluidSweepStatus="Sweep running; Stop requests safe cancellation. Values are engine model units; iteration counts do not certify convergence.";
    renderDesignPanels();return true;
}
void Shell::receiveSweepOutput(const QString &text)
{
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
