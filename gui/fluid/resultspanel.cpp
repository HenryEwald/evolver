#include "../shell.h"
#include "../engine.h"
#include "../actions.h"
#include <QFile>
#include <QFileDialog>
#include <QSaveFile>
#include <QUuid>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>

QWidget *Shell::buildFluidResults() {
    auto widget=new QWidget;auto layout=new QVBoxLayout(widget);
    auto table=new QTableWidget;table->setObjectName("fluidResultsTable");table->setColumnCount(3);table->setHorizontalHeaderLabels({"Quantity","Value","Unit"});table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    if(fluidResults){const auto rows=Fluid::resultRows(*fluidResults,design.units);table->setRowCount(rows.size());for(int i=0;i<rows.size();++i){table->setItem(i,0,new QTableWidgetItem(rows[i].quantity));table->setItem(i,1,new QTableWidgetItem(rows[i].value));table->setItem(i,2,new QTableWidgetItem(rows[i].unit));}}
    layout->addWidget(table);
    auto label=new QLabel(fluidResultsStatus+(fluidResults?"\n"+fluidResults->warnings.join('\n'):QString()));label->setObjectName("fluidResultsStatus");label->setWordWrap(true);layout->addWidget(label);
    const bool matched=engine&&generatedStudy&&generatedDesignHash==design.sha256Hex()&&loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration;
    auto update=new QPushButton("Update report");update->setObjectName("fluidResultsUpdate");layout->addWidget(update);update->setEnabled(matched&&engine->ready&&!engine->busy()&&fluidResultsPending.isEmpty());update->setToolTip(matched?"Explicit fluid_report() through History":"Apply this design before requesting Results");connect(update,&QPushButton::clicked,this,[this]{updateFluidReport();});
    auto csv=new QPushButton("Export CSV...");csv->setObjectName("fluidResultsCsv");layout->addWidget(csv);csv->setEnabled(fluidResults.has_value());connect(csv,&QPushButton::clicked,this,[this]{const auto file=QFileDialog::getSaveFileName(this,"Export fluid results",{},"CSV (*.csv)");if(!file.isEmpty())exportFluidResults(file);});
    return widget;
}
bool Shell::updateFluidReport() {
    if(!engine||!generatedStudy||generatedDesignHash!=design.sha256Hex()||loadedDesignHash!=generatedDesignHash||loadedDesignGeneration!=engine->stateGeneration||!engine->ready||engine->busy()||!engine->inputContext().isEmpty()||!fluidResultsPending.isEmpty()||!fluidResultsDirectory.isValid())return false;
    fluidResultsPending=fluidResultsDirectory.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".txt");fluidResultsOperation="report";
    fluidResultsGeneration=engine->stateGeneration;fluidResultsSession=engine->session;
    const auto command=Actions::find("fluid.report")->commandTemplate+" >>> "+Actions::quoteString(fluidResultsPending);
    if(!dispatch(command,"Fluid Results")){QFile::remove(fluidResultsPending);fluidResultsPending.clear();return false;}
    fluidResultsStatus="Report requested";return true;
}
bool Shell::exportFluidResults(const QString &path) {
    retireFluidResults();
    if(!fluidResults)return false;
    QSaveFile file(path);const auto bytes=Fluid::toCsv(*fluidResults,design.units);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
void Shell::finishFluidResults(const QString &outcome) {
    if(fluidResultsPending.isEmpty())return;
    QFile file(fluidResultsPending);fluidResults.reset();
    if(outcome=="ok"&&engine&&engine->session==fluidResultsSession&&engine->stateGeneration==fluidResultsGeneration&&generatedStudy&&loadedDesignHash==design.sha256Hex()&&file.open(QIODevice::ReadOnly)) {
        const auto report=Fluid::parseReport(QString::fromUtf8(file.readAll()));
        if(report.errors.isEmpty()&&report.bodies.size()==generatedStudy->bodyNames.size()) {fluidResults=Fluid::toPhysical(*generatedStudy,engine->stateValues,report);fluidResultsRevision=engine->stateRevision;fluidResultsStatus="Explicit report at revision "+QString::number(fluidResultsRevision);}
        else fluidResultsStatus="Report failed: "+report.errors.join("; ");
    }else fluidResultsStatus="Report failed or model changed";
    file.close();QFile::remove(fluidResultsPending);fluidResultsPending.clear();renderDesignTools();
}
void Shell::retireFluidResults() {
    if(fluidResults&&engine&&(fluidResultsGeneration!=engine->stateGeneration||fluidResultsRevision!=engine->stateRevision||loadedDesignHash!=design.sha256Hex())) {fluidResults.reset();fluidResultsStatus="Results cleared after revision; Update report explicitly.";renderDesignTools();}
}
