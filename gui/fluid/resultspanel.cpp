#include "../shell.h"
#include "../engine.h"
#include "../actions.h"
#include "../theme.h"
#include <QFile>
#include <QFileDialog>
#include <QSaveFile>
#include <QUuid>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QRegularExpression>
#include <QTabWidget>
#include <QFrame>

QWidget *Shell::buildFluidResults() {
    auto widget=new QWidget;auto layout=new QVBoxLayout(widget);
    const bool historical = !fluidResults && fluidHistoricalReport.has_value();
    if (historical) {
        const auto &t = Theme::tokens(Theme::current());
        auto banner = new QFrame;
        banner->setObjectName("fluidResultsHistorical");
        banner->setStyleSheet(QString("QFrame#fluidResultsHistorical { background: %1; border: 1px solid %2; border-radius: 6px; }").arg(t.raised.name(), t.warning.name()));
        auto contents = new QVBoxLayout(banner);
        contents->setContentsMargins(12, 8, 12, 8);
        auto title = new QLabel("Historical report");
        auto font = title->font();
        font.setBold(true);
        title->setFont(font);
        contents->addWidget(title);
        auto from = new QLabel("From: " + Fluid::provenanceLine(fluidHistoricalReport->source));
        from->setWordWrap(true);
        contents->addWidget(from);
        auto reason = new QLabel("Not the open design. Values use the report's own units.");
        reason->setWordWrap(true);
        contents->addWidget(reason);
        auto dismiss = new QPushButton("Dismiss");
        dismiss->setObjectName("fluidResultsDismiss");
        dismiss->setFlat(true);
        contents->addWidget(dismiss);
        connect(dismiss, &QPushButton::clicked, this, [this] { fluidHistoricalReport.reset(); renderDesignPanels(); });
        layout->addWidget(banner);
    }
    auto table=new QTableWidget;table->setObjectName("fluidResultsTable");table->setColumnCount(3);table->setHorizontalHeaderLabels({"Quantity","Value","Unit"});table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    const auto results = fluidResults ? &*fluidResults : historical ? &fluidHistoricalReport->results : nullptr;
    const auto units = historical ? fluidHistoricalReport->source.units : fluidResultsSource ? fluidResultsSource->units : design.units;
    if(results){const auto rows=Fluid::resultRows(*results,units);table->setRowCount(rows.size());for(int i=0;i<rows.size();++i){table->setItem(i,0,new QTableWidgetItem(rows[i].quantity));table->setItem(i,1,new QTableWidgetItem(rows[i].value));table->setItem(i,2,new QTableWidgetItem(rows[i].unit));}}
    layout->addWidget(table);
    auto label=new QLabel(fluidResultsStatus+(fluidResults?"\n"+fluidResults->warnings.join('\n'):QString()));label->setObjectName("fluidResultsStatus");label->setWordWrap(true);layout->addWidget(label);
    const auto capability=Actions::availability(*Actions::find("fluid.report"),publishedValues(),haveEngineState());
    bool threaded=false;if(engine)for(const auto &option:engine->options)threaded|=option.startsWith("-p");
    const QString threadReason="Fluid stability requires Restart engine without -p: threaded constrained Hessian incompatibility (D-170).";
    const bool matched=engine&&generatedStudy&&generatedDesignHash==design.sha256Hex()&&loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration;
    auto update=new QPushButton("Update report");update->setObjectName("fluidResultsUpdate");layout->addWidget(update);update->setEnabled(!historical&&capability.usable()&&matched&&engine->ready&&!engine->busy()&&fluidResultsPending.isEmpty());update->setToolTip(!capability.usable()?capability.explanation:matched?"Explicit fluid_report() through History":"Apply this design before requesting Results");connect(update,&QPushButton::clicked,this,[this]{updateFluidReport();});
    auto csv=new QPushButton("Export CSV...");csv->setObjectName("fluidResultsCsv");layout->addWidget(csv);csv->setEnabled((fluidResults&&fluidResultsSource)||historical);connect(csv,&QPushButton::clicked,this,[this]{
        const Fluid::ReportSource *source = fluidResults && fluidResultsSource ? &*fluidResultsSource : fluidHistoricalReport ? &fluidHistoricalReport->source : nullptr;
        const QString suggested = source ? source->designName + "-report-" + source->made.toString("yyyyMMdd-HHmm") + ".csv" : QString();
        const auto file=QFileDialog::getSaveFileName(this,"Export fluid results",suggested,"CSV (*.csv)");if(!file.isEmpty())exportFluidResults(file);
    });
    auto walls=new QComboBox;walls->setObjectName("fluidResultsWall");if(generatedStudy){QSet<QString> offsets;for(const auto &w:generatedStudy->reportWalls)if(!w.offset.isEmpty()&&!offsets.contains(w.offset)){offsets.insert(w.offset);walls->addItem(w.name,w.offset);}}layout->addWidget(walls);
    auto vw=new QPushButton("Virtual work...");vw->setObjectName("fluidResultsVirtualWork");layout->addWidget(vw);vw->setEnabled(update->isEnabled()&&walls->count()>0);vw->setToolTip("Moves the wall by +/-h, recalculates and restores; vertices are re-projected. h = 1e-4 in model units.");
    vw->setToolTip(vw->toolTip()+" Fixed-volume pressure work is subtracted (D-167).");
    connect(vw,&QPushButton::clicked,this,[this,walls]{runFluidResultsAction("fluid.virtual_work",walls->currentData().toString());});
    auto stability=new QPushButton("Check stability");stability->setObjectName("fluidResultsStability");layout->addWidget(stability);stability->setEnabled(update->isEnabled()&&!threaded);stability->setToolTip(!capability.usable()?capability.explanation:engine&&(!engine->ready||engine->busy())?"Unavailable while the engine is running":threaded?threadReason:"Explicit eigenprobe -1e-6, then ritz(-1e-3,5); solve first to set pressures");connect(stability,&QPushButton::clicked,this,[this]{runFluidResultsAction("fluid.stability");});
    auto tabs=new QTabWidget;tabs->setObjectName("fluidResultsTabs");
    tabs->addTab(widget,"Report");tabs->addTab(buildSweepPanel(),"Sweep");
    tabs->setCurrentIndex(fluidResultsTab);
    connect(tabs,&QTabWidget::currentChanged,this,[this](int index){fluidResultsTab=index;});
    return tabs;
}
bool Shell::updateFluidReport() {
    return submitFluidResults(Actions::find("fluid.report")->commandTemplate,"report");
}
bool Shell::runFluidResultsAction(const QString &id,const QString &offset) {
    if(id=="fluid.stability") {
        if(engine&&engine->ready&&!engine->busy())for(const auto &option:engine->options)if(option.startsWith("-p")){fluidResultsStatus="Fluid stability requires Restart engine without -p: threaded constrained Hessian incompatibility (D-170).";renderDesignPanels();return false;}
        return submitFluidResults(Fluid::stabilityCommand(),"stability");
    }
    if(id!="fluid.virtual_work"||!generatedStudy)return false;
    QString parameter=offset;if(parameter.isEmpty())for(const auto &w:generatedStudy->reportWalls)if(!w.offset.isEmpty()){parameter=w.offset;break;}
    bool found=false;for(const auto &w:generatedStudy->reportWalls)found|=w.offset==parameter&&!parameter.isEmpty();if(!found)return false;
    return submitFluidResults(Fluid::virtualWorkCommand(parameter)+"; fluid_report()","virtual_work");
}
bool Shell::submitFluidResults(const QString &command,const QString &operation) {
    if(!Actions::availability(*Actions::find("fluid.report"),publishedValues(),haveEngineState()).usable())return false;
    if(!engine||!generatedStudy||generatedDesignHash!=design.sha256Hex()||loadedDesignHash!=generatedDesignHash||loadedDesignGeneration!=engine->stateGeneration||!engine->ready||engine->busy()||!engine->inputContext().isEmpty()||!fluidResultsPending.isEmpty()||!fluidResultsDirectory.isValid())return false;
    fluidResultsPending=fluidResultsDirectory.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".txt");fluidResultsOperation=operation;fluidResultsBase=fluidResults;
    fluidResultsGeneration=engine->stateGeneration;fluidResultsSession=engine->session;
    if(!dispatch("{ "+command+"; } >>> "+Actions::quoteString(fluidResultsPending),"Fluid Results")){QFile::remove(fluidResultsPending);fluidResultsPending.clear();fluidResultsBase.reset();return false;}
    fluidResultsStatus="Explicit "+operation+" requested";return true;
}
bool Shell::exportFluidResults(const QString &path) {
    retireFluidResults();
    QByteArray bytes;
    if (fluidResults && fluidResultsSource)
        bytes = Fluid::toCsv(*fluidResults, *fluidResultsSource);
    else if (fluidHistoricalReport)
        bytes = Fluid::toCsv(fluidHistoricalReport->results, fluidHistoricalReport->source);
    else
        return false;
    QSaveFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
void Shell::finishFluidResults(const QString &outcome) {
    if(fluidResultsPending.isEmpty())return;
    QFile file(fluidResultsPending);fluidResults.reset();fluidResultsSource.reset();
    if(outcome=="ok"&&engine&&engine->session==fluidResultsSession&&engine->stateGeneration==fluidResultsGeneration&&generatedStudy&&loadedDesignHash==design.sha256Hex()&&file.open(QIODevice::ReadOnly)) {
        const auto text=QString::fromUtf8(file.readAll());
        if(fluidResultsOperation=="stability") {
            const auto stability=Fluid::parseStability(text);
            if(stability.valid&&stability.values.size()==5){fluidResults=fluidResultsBase.value_or(Fluid::toPhysical(*generatedStudy,engine->stateValues,{}));
                fluidResults->stability=stability.negative?QString("Unstable: %1 negative eigenvalue(s)").arg(stability.negative):"Stable: no negative eigenvalues";
                QStringList values;for(auto v:stability.values)values<<QString::number(v,'g',17);fluidResults->stability+="; Ritz: "+values.join(", ");fluidResultsStatus=fluidResults->stability;
                fluidResultsSource=Fluid::ReportSource{design.id, design.name, design.sha256Hex(), design.units, QDateTime::currentDateTime(), engine->session, engine->stateGeneration, engine->stateRevision};
                fluidHistoricalReport.reset();
            }else fluidResultsStatus="Stability failed: incomplete inertia or Ritz output";
        }else {
            const auto report=Fluid::parseReport(text);
            if(report.errors.isEmpty()&&report.bodies.size()==generatedStudy->bodyNames.size()) {
                fluidResults=Fluid::toPhysical(*generatedStudy,engine->stateValues,report);fluidResultsStatus="Explicit report";
                fluidResultsSource=Fluid::ReportSource{design.id, design.name, design.sha256Hex(), design.units, QDateTime::currentDateTime(), engine->session, engine->stateGeneration, engine->stateRevision};
                fluidHistoricalReport.reset();
                if(fluidResultsOperation=="virtual_work") {
                    const auto m=QRegularExpression("fluid_virtual_work ([A-Za-z_][A-Za-z_0-9]*) ([-+0-9.eE]+)").match(text);bool ok=false;const auto force=m.captured(2).toDouble(&ok);
                    if(m.hasMatch()&&ok&&std::isfinite(force))fluidResults->virtualForces[m.captured(1)]=force*generatedStudy->scales.sigma0*generatedStudy->scales.L0;
                    else {fluidResults.reset();fluidResultsSource.reset();fluidResultsStatus="Virtual work failed: missing force";}
                }
            }else fluidResultsStatus="Report failed: "+report.errors.join("; ");
        }
        fluidResultsRevision=engine->stateRevision;
    }else fluidResultsStatus="Report failed or model changed";
    fluidResultsBase.reset();file.close();QFile::remove(fluidResultsPending);fluidResultsPending.clear();renderDesignPanels();
}
void Shell::retireFluidResults() {
    if(fluidSweepActive&&(!engine||engine->session!=fluidSweepSession||engine->stateGeneration!=fluidSweepGeneration||design.sha256Hex()!=fluidSweepHash))finishFluidSweep("model changed");
    if(fluidResults&&engine&&(fluidResultsSession!=engine->session||fluidResultsGeneration!=engine->stateGeneration||fluidResultsRevision!=engine->stateRevision||loadedDesignHash!=design.sha256Hex())) {fluidResults.reset();fluidResultsSource.reset();fluidResultsStatus="Results cleared after revision; Update report explicitly.";renderDesignPanels();}
}
