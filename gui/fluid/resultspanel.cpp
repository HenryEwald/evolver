#include "theme.h"
#include "../commandhistory.h"
#include "../shell.h"
#include "criticalfillpanel.h"
#include "limitsearchpanel.h"
#include "interface.h"
#include "fluidshape.h"
#include "../mcp/interfaceacquire.h"
#include "../engine.h"
#include "../actions.h"
#include "../theme.h"
#include "../responsive.h"
#include "../modelhistory.h"
#include "../historypolicy.h"
#include <QJsonObject>
#include <QApplication>
#include <QClipboard>
#include <QAction>
#include <QKeySequence>
#include <QResizeEvent>
#include <QTimer>
#include <algorithm>
#include <QFile>
#include <QFileDialog>
#include <QSaveFile>
#include "../testwritepolicy.h"
#include "../export/stlexportpanel.h"
#include "../export/sequencepanel.h"
#include <QStatusBar>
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
#include <QEvent>
#include <functional>

// The height for a width comes from the current page alone. QTabWidget takes the
// tallest page, which stretched the Report rows apart (FIX-192).
class CurrentPageTabs : public QTabWidget {
public:
    int heightForWidth(int width) const override {
        const auto page=currentWidget();
        if(!page)return QTabWidget::heightForWidth(width);
        const auto minimum=page->minimumSizeHint();
        const auto frame=minimumSizeHint()-minimum;
        const int inner=qMax(0,width-qMax(0,page->isVisible()?this->width()-page->width():0));
        return frame.height()+qMax(minimum.height(),page->heightForWidth(inner));
    }
};

namespace {
// FIX-083: the History projection plus every published field a report reads
// or that marks its inputs stale. Equality alone never renews a report; it is
// required in addition to a compatible settled command.
QJsonObject resultsSignature(const Engine &engine) {
    auto result=modelStateSignature(engine);
    const auto &v=engine.stateValues;
    for(auto key:{"quantities","values_stale","volumes_current","detail_truncated","solver","constraints",
                  "boundaries","mesh_counts","model_type","representation","everything_quantities"})
        result.insert(key,v.value(key));
    return result;
}
class BuildOnShow : public QObject {
public:
    BuildOnShow(QWidget *page,std::function<void()> build):QObject(page),page(page),build(std::move(build)) {
        page->installEventFilter(this);
    }
    bool eventFilter(QObject *,QEvent *event) override {
        if(event->type()==QEvent::Show) {
            page->removeEventFilter(this);
            build();
            deleteLater();
        }
        return false;
    }
private:
    QWidget *page;
    std::function<void()> build;
};
class ResultsTable : public QTableWidget {
public:
    using QTableWidget::QTableWidget;
    void formatValues() {
        const bool stacked=width()<Responsive::StackWidth;
        setColumnHidden(2,stacked);
        // A long value (the Stability summary with its Ritz values) wraps
        // instead of widening Value until every value scrolls out of view.
        horizontalHeader()->setMaximumSectionSize(qMax(120,viewport()->width()*3/5));
        for(int row=0;row<rowCount();++row) {
            auto value=item(row,1),unit=item(row,2);
            if(!value||!unit)continue;
            // "unavailable" or "not applicable" takes no unit.
            const auto raw=value->data(Qt::UserRole).toString();
            const bool numeric=raw.startsWith("about ")||
                (!raw.isEmpty()&&(raw.front().isDigit()||raw.front()=='-'||raw.front()=='+'||raw.front()=='.'));
            value->setText(Fluid::displayValue(raw)+
                (stacked&&numeric&&!unit->text().isEmpty()?" "+unit->text():QString()));
        }
        resizeRowsToContents();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QTableWidget::resizeEvent(event);
        formatValues();
    }
};
}

QWidget *Shell::buildFluidResults() {
    auto widget=new QWidget;auto layout=new QVBoxLayout(widget);
    auto page=new QWidget;
    auto reports=new QVBoxLayout(page);
    layout->setContentsMargins(0,0,0,0);
    reports->addWidget(limitSearchResults(*this,widget));
    reports->addWidget(widget);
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
        Theme::setRole(dismiss, "help", "x");
        contents->addWidget(dismiss);
        connect(dismiss, &QPushButton::clicked, this, [this] { fluidHistoricalReport.reset(); refreshDesignPanels(); });
        layout->addWidget(banner);
    }
    auto table=new ResultsTable;
    table->setObjectName("fluidResultsTable");table->setColumnCount(3);
    table->setHorizontalHeaderLabels({"Quantity","Value","Unit"});
    table->horizontalHeaderItem(1)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    table->verticalHeader()->hide();table->setWordWrap(true);
    const auto results = fluidResults ? &*fluidResults : historical ? &fluidHistoricalReport->results : nullptr;
    const auto units = historical ? fluidHistoricalReport->source.units : fluidResultsSource ? fluidResultsSource->units : design.units;
    if(results) {
        const auto rows=Fluid::resultRows(*results,units);table->setRowCount(rows.size());
        for(int i=0;i<rows.size();++i) {
            table->setItem(i,0,new QTableWidgetItem(rows[i].quantity));
            auto value=new QTableWidgetItem(Fluid::displayValue(rows[i].value));
            value->setData(Qt::UserRole,rows[i].value);
            value->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            const bool rounded=value->text()!=rows[i].value;
            value->setToolTip((rounded?QString("<span style='color:%1'>&#8776;</span> ").arg(Theme::tokens(Theme::current()).mutedText.name()):QString())+
                "Exact: "+rows[i].value.toHtmlEscaped());
            table->setItem(i,1,value);table->setItem(i,2,new QTableWidgetItem(rows[i].unit));
        }
    }
    auto copyValue=new QAction("Copy value",table);copyValue->setObjectName("fluidResultsCopyValue");
    connect(copyValue,&QAction::triggered,table,[table] {
        if(auto item=table->item(table->currentRow(),1))QApplication::clipboard()->setText(item->data(Qt::UserRole).toString());
    });
    auto copyRow=new QAction("Copy row",table);copyRow->setObjectName("fluidResultsCopyRow");
    copyRow->setShortcut(QKeySequence::Copy);copyRow->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(copyRow,&QAction::triggered,table,[table] {
        QList<int> rows;
        for(const auto &index:table->selectionModel()->selectedRows())rows.append(index.row());
        if(rows.isEmpty()&&table->currentRow()>=0)rows.append(table->currentRow());
        std::sort(rows.begin(),rows.end());
        QStringList lines;
        for(int row:rows)lines.append(table->item(row,0)->text()+"\t"+table->item(row,1)->data(Qt::UserRole).toString()+"\t"+table->item(row,2)->text());
        QApplication::clipboard()->setText(lines.join('\n'));
    });
    table->addAction(copyValue);table->addAction(copyRow);
    table->setContextMenuPolicy(Qt::ActionsContextMenu);
    table->formatValues();QTimer::singleShot(0,table,[table]{table->formatValues();});
    layout->addWidget(table);
    // Sweep is selected during a private run. Keep the report's value table,
    // and build its auxiliary controls only when the Report page is exposed.
    auto buildControls=[this,widget,layout,historical] {
        layout->addWidget(criticalFillResults(*this));
        const bool applied=engine&&generatedStudy&&generatedDesignHash==design.sha256Hex()&&loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration;
        // An edit note outlives the Apply that answered it; say what applies now.
        const QString idleStatus=applied&&fluidResultsStatus.startsWith("Design changed")?
            QString("This design is applied. Update report reads the engine's current results."):fluidResultsStatus;
        const QString reportStatus=fluidResults&&fluidResultsSource?
            QString::fromUtf8("Explicit report \xc2\xb7 ")+Fluid::provenanceLine(*fluidResultsSource):idleStatus;
        auto label=new QLabel(reportStatus+(fluidResults?"\n"+fluidResults->warnings.join('\n'):QString()));label->setObjectName("fluidResultsStatus");label->setWordWrap(true);layout->addWidget(label);
        const auto capability=Actions::availability(*Actions::find("fluid.report"),publishedValues(),haveEngineState());
        const auto facts=designFacts();
        const bool unknown=capability.state==Actions::Availability::Unknown;
        const QString unknownReason="Engine capability not yet published";
        const bool matched=engine&&generatedStudy&&generatedDesignHash==design.sha256Hex()&&loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration;
        auto update=new QPushButton("Update report");update->setObjectName("fluidResultsUpdate");Theme::setRole(update,"primary","refresh-cw");layout->addWidget(update,0,Qt::AlignLeft);update->setEnabled(fluidReportReady());update->setToolTip(!capability.usable()?capability.explanation:matched?"Explicit fluid_report() through History":"Apply this design before requesting Results");connect(update,&QPushButton::clicked,this,[this]{updateFluidReport();});
        auto csv=new QPushButton("Export CSV...");csv->setObjectName("fluidResultsCsv");Theme::setRole(csv,"command","save");layout->addWidget(csv,0,Qt::AlignLeft);csv->setEnabled((fluidResults&&fluidResultsSource)||historical);if(!csv->isEnabled())csv->setToolTip("No report to export yet: Update report after a solve, or open a saved result");connect(csv,&QPushButton::clicked,this,[this]{
            const Fluid::ReportSource *source = fluidResults && fluidResultsSource ? &*fluidResultsSource : fluidHistoricalReport ? &fluidHistoricalReport->source : nullptr;
            const QString suggested = source ? source->designName + "-report-" + source->made.toString("yyyyMMdd-HHmm") + ".csv" : QString();
            const auto file=QFileDialog::getSaveFileName(this,"Export fluid results",suggested,"CSV (*.csv)");if(!file.isEmpty())exportFluidResults(file);
        });
        auto walls=new QComboBox;walls->setObjectName("fluidResultsWall");if(generatedStudy){QSet<QString> offsets;for(const auto &w:generatedStudy->reportWalls)if(!w.offset.isEmpty()&&!offsets.contains(w.offset)){offsets.insert(w.offset);walls->addItem(w.name,w.offset);}}layout->addWidget(walls);walls->setVisible(walls->count()>0);
        auto vw=new QPushButton("Virtual work...");vw->setObjectName("fluidResultsVirtualWork");vw->setProperty("hasWalls",walls->count()>0);Theme::setRole(vw,"command","move-3d");layout->addWidget(vw,0,Qt::AlignLeft);vw->setEnabled(update->isEnabled()&&walls->count()>0);vw->setToolTip("Moves the wall by +/-h, recalculates and restores; vertices are re-projected. h = 1e-4 in model units.");
        vw->setToolTip(vw->toolTip()+" Fixed-volume pressure work is subtracted (D-167).");vw->setProperty("readyTip",vw->toolTip());update->setProperty("readyTip",QString("Explicit fluid_report() through History"));
        connect(vw,&QPushButton::clicked,this,[this,walls]{runFluidResultsAction("fluid.virtual_work",walls->currentData().toString());});
        auto stability=new QPushButton("Check stability");stability->setObjectName("fluidResultsStability");Theme::setRole(stability,"command","target");layout->addWidget(stability,0,Qt::AlignLeft);stability->setEnabled(update->isEnabled());stability->setToolTip(!capability.usable()?capability.explanation:engine&&(!engine->ready||engine->busy())?"Unavailable while the engine is running":"Explicit eigenprobe -1e-6, then ritz(-1e-3,5); solve first to set pressures");stability->setProperty("readyTip",QString("Explicit eigenprobe -1e-6, then ritz(-1e-3,5); solve first to set pressures"));connect(stability,&QPushButton::clicked,this,[this]{runFluidResultsAction("fluid.stability");});
        // N1 step 4: the initial form, refreshFluidResultsButtons and the
        // click guard share one availability result per operation.
        for(const auto &[button,operation]:{std::pair<QPushButton *,QString>{update,"report"},{stability,"stability"},{vw,"virtual_work"}}) {
            const auto why=fluidResultsUnavailable(operation);
            button->setEnabled(why.isEmpty());button->setProperty("unavailable",why);
            if(!why.isEmpty())button->setToolTip(why);
        }
        const QString reportReason=unknown?unknownReason:Fluid::reportPrerequisite(facts);
        const QString workReason=unknown?unknownReason:Fluid::virtualWorkPrerequisite(facts);
        const QString stabilityReason=unknown?unknownReason:Fluid::stabilityPrerequisite(facts);
        if(!update->isEnabled()&&!reportReason.isEmpty())update->setToolTip(reportReason);
        if(!vw->isEnabled()&&!workReason.isEmpty())vw->setToolTip(workReason);
        if(!stability->isEnabled()&&!stabilityReason.isEmpty())stability->setToolTip(stabilityReason);
        QString reason=historical?(matched?QString("Historical report: Update report reads the open design's own results."):
                                            QString("Historical report: Apply the open design to get its own results.")):
            !reportReason.isEmpty()?reportReason:!workReason.isEmpty()?workReason:stabilityReason;
        auto next=new QLabel(reason);next->setObjectName("fluidResultsNextStep");next->setWordWrap(true);
        next->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));
        next->setVisible(!reason.isEmpty());layout->addWidget(next);
        Responsive::tame(widget,widget);
    };
    if(fluidResultsTab==1)new BuildOnShow(widget,buildControls);
    else buildControls();
    auto tabs=new CurrentPageTabs;tabs->setObjectName("fluidResultsTabs");
    tabs->addTab(page,"Report");tabs->addTab(buildSweepPanel(),"Sweep");
    // FIX-195: a sweep opens and redraws this panel while it runs. Pages that
    // nobody looks at would add to that pause, so each is built when first shown.
    auto addLater=[&](const QString &name,std::function<QWidget *()> build) {
        auto holder=new QWidget;auto inside=new QVBoxLayout(holder);inside->setContentsMargins(0,0,0,0);
        if(tabs->count()==fluidResultsTab)inside->addWidget(build());
        else new BuildOnShow(holder,[holder,inside,build]{inside->addWidget(build());Responsive::tame(holder,holder);});
        tabs->addTab(holder,name);
    };
    addLater("Export STL",[this]{return StlExportController::of(this)->buildView();});   // SE-FIT E1 (D-EXP-2)
    addLater("Sequence",[this]{return SequenceController::of(this)->buildView();});   // SE-FIT E3 (D-EXP-7)
    tabs->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    tabs->setMinimumWidth(0);
    tabs->setCurrentIndex(fluidResultsTab);
    // Hidden pages leave the minimum height too; see CurrentPageTabs.
    auto fitCurrent=[tabs]{
        for(int i=0;i<tabs->count();++i) {
            auto policy=tabs->widget(i)->sizePolicy();
            policy.setVerticalPolicy(i==tabs->currentIndex()?QSizePolicy::Preferred:QSizePolicy::Ignored);
            tabs->widget(i)->setSizePolicy(policy);
        }
    };
    fitCurrent();
    connect(tabs,&QTabWidget::currentChanged,tabs,fitCurrent);
    connect(tabs,&QTabWidget::currentChanged,this,[this](int index){fluidResultsTab=index;});
    return tabs;
}
bool Shell::fluidReportReady() const {
    return fluidResultsUnavailable("report").isEmpty();
}
// The Results controls are built with the panel. A History state dump or an
// Autosave that ends after that build must not leave them disabled.
void Shell::refreshFluidResultsButtons() {
    // N1 step 4: each operation has its own prerequisites, computed by the
    // same function as the initial form and the click guard.
    auto set=[this](const char *name,const QString &operation) {
        auto button=findChild<QPushButton *>(name);
        if(!button)return;
        const auto reason=fluidResultsUnavailable(operation);
        if(button->isEnabled()==reason.isEmpty()&&button->property("unavailable").toString()==reason)return;
        button->setEnabled(reason.isEmpty());
        button->setProperty("unavailable",reason);
        button->setToolTip(reason.isEmpty()?button->property("readyTip").toString():reason);
    };
    set("fluidResultsUpdate","report");
    set("fluidResultsStability","stability");
    set("fluidResultsVirtualWork","virtual_work");
}
QString Shell::fluidResultsUnavailable(const QString &operation) const {
    const auto capability=Actions::availability(*Actions::find("fluid.report"),publishedValues(),haveEngineState());
    if(capability.state==Actions::Availability::Unknown)return "Engine capability not yet published";
    if(!capability.usable())return capability.explanation;
    if(!engine)return "No engine is running";
    if(!engine->ready||engine->busy())return "Unavailable while the engine is running";
    const bool matched=generatedStudy&&generatedDesignHash==design.sha256Hex()&&loadedDesignHash==generatedDesignHash&&loadedDesignGeneration==engine->stateGeneration;
    if(!matched)return "Apply this design before requesting Results";
    if(!fluidResultsPending.isEmpty())return "A Results request is still running";
    if(fluidSweepActive)return "Unavailable while a sweep runs";
    if(operation=="virtual_work") {
        bool walls=false;for(const auto &w:generatedStudy->reportWalls)walls|=!w.offset.isEmpty();
        if(!walls)return "No wall has a variable offset. Turn it on in the wall's Properties.";
    }
    return {};
}
bool Shell::updateFluidReport() {
    return submitFluidResults(Actions::find("fluid.report")->commandTemplate,"report");
}
bool Shell::runFluidResultsAction(const QString &id,const QString &offset) {
    if(id=="fluid.stability") {
        // CC-9 (Task 39): a study with rigid-mode pins probes with them fixed and the gap off.
        // D-243: a gap study with no candidate pins (its axis pin is already
        // fixed) still needs the gap off, or the Hessian stops with error 1604.
        if(generatedStudy) {
            QStringList pins;for(const auto &list:generatedStudy->pinQuantities)pins+=list;
            if(!pins.isEmpty()||generatedStudy->gapConstant!=0)return submitFluidResults(Fluid::stabilityCommand(pins,generatedStudy->gapConstant),"stability");
        }
        return submitFluidResults(Fluid::stabilityCommand(),"stability");
    }
    if(id!="fluid.virtual_work"||!generatedStudy)return false;
    QString parameter=offset;if(parameter.isEmpty())for(const auto &w:generatedStudy->reportWalls)if(!w.offset.isEmpty()){parameter=w.offset;break;}
    bool found=false;for(const auto &w:generatedStudy->reportWalls)found|=w.offset==parameter&&!parameter.isEmpty();if(!found)return false;
    return submitFluidResults(Fluid::virtualWorkCommand(parameter)+"; fluid_report()","virtual_work");
}
bool Shell::submitFluidResults(const QString &command,const QString &operation) {
    if(!fluidResultsUnavailable(operation=="interface"?"report":operation).isEmpty())return false;
    if(!engine||!generatedStudy||generatedDesignHash!=design.sha256Hex()||loadedDesignHash!=generatedDesignHash||loadedDesignGeneration!=engine->stateGeneration||!engine->ready||engine->busy()||!engine->inputContext().isEmpty()||!fluidResultsPending.isEmpty()||!fluidResultsDirectory.isValid())return false;
    fluidResultsPending=fluidResultsDirectory.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".txt");fluidResultsOperation=operation;fluidResultsBase=fluidResults;
    fluidResultsGeneration=engine->stateGeneration;fluidResultsSession=engine->session;
    fluidResultsRequest=FluidResultsRequest{fluidResultsPending,operation,engine->session,design.sha256Hex(),generatedDesignHash,design.id,design.name,engine->stateGeneration,engine->stateRevision,design.units,*generatedStudy};
    // A multi-line command (the gap-aware stability probe converts quantities
    // first) keeps its leading lines outside the redirected block.
    const auto lines=command.split('\n');const QString lead=lines.size()>1?QStringList(lines.mid(0,lines.size()-1)).join('\n')+"\n":QString();
    if(!dispatch(lead+"{ "+lines.last()+"; } >>> "+Actions::quoteString(fluidResultsPending),"Fluid Results")){QFile::remove(fluidResultsPending);fluidResultsPending.clear();fluidResultsBase.reset();fluidResultsRequest.reset();return false;}
    historyRecords[lastAppliedRow].dependency=CommandHistory::Dependency::Results;
    historyRecords[lastAppliedRow].dependencyPath=fluidResultsPending;
    fluidResultsStatus="Explicit "+operation+" requested";return true;
}
bool Shell::exportFluidResults(const QString &path) {
    retireFluidResults();
    QByteArray bytes;
    // FIX-083: a live report whose revision has not been settled yet is not
    // exported as current.
    if (fluidResults && engine && fluidResultsRevision != engine->stateRevision)
        return false;
    if (fluidResults && fluidResultsSource)
        bytes = Fluid::toCsv(*fluidResults, *fluidResultsSource);
    else if (fluidHistoricalReport)
        bytes = Fluid::toCsv(fluidHistoricalReport->results, fluidHistoricalReport->source);
    else
        return false;
    QString refusal;
    if(TestWritePolicy::writeRefused(path,&refusal)) { statusBar()->showMessage(refusal); return false; }
    QSaveFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
QString Shell::fluidResultsRequestMismatch() const {
    if(!fluidResultsRequest||fluidResultsRequest->path!=fluidResultsPending)return "no request record";
    const auto &r=*fluidResultsRequest;
    if(!engine||engine->session!=r.session)return "engine session changed";
    if(engine->stateGeneration!=r.generation)return "model reloaded";
    if(design.sha256Hex()!=r.designHash)return "design edited";
    if(!generatedStudy||generatedDesignHash!=r.generatedHash||generatedDesignHash!=r.designHash)return "study regenerated";
    if(loadedDesignHash!=r.designHash||loadedDesignGeneration!=r.generation)return "applied design changed";
    return {};
}
void Shell::finishFluidResults(const QString &outcome) {
    if(fluidResultsPending.isEmpty())return;
    QFile file(fluidResultsPending);fluidResults.reset();fluidResultsSource.reset();
    const QString mismatch=fluidResultsRequestMismatch();
    if(outcome=="ok"&&mismatch.isEmpty()&&file.open(QIODevice::ReadOnly)) {
        // N1 step 1: convert with the study and units the request was sent against.
        const auto &request=*fluidResultsRequest;const auto &study=request.study;
        const auto text=QString::fromUtf8(file.readAll());
        if(fluidResultsOperation=="stability") {
            const auto stability=Fluid::parseStability(text);
            if(stability.valid&&(stability.values.size()==5||stability.values.size()==6)){fluidResults=fluidResultsBase.value_or(Fluid::toPhysical(study,engine->stateValues,{}));
                fluidResults->stability=Fluid::stabilitySummary(stability);
                QStringList values;for(auto v:stability.values)values<<QString::number(v,'g',17);fluidResults->stability+="; Ritz: "+values.join(", ");fluidResultsStatus=fluidResults->stability;
                fluidResultsSource=Fluid::ReportSource{request.designId, request.designName, request.designHash, request.units, QDateTime::currentDateTime(), request.session, request.generation, engine->stateRevision};
                fluidHistoricalReport.reset();
            }else fluidResultsStatus="Stability failed: incomplete inertia or Ritz output";
        }else if(fluidResultsOperation=="interface") {
            // Task 39: the starting-shape body's advisory class (CC-8), beside the report it follows.
            Fluid::InterfaceInput input;QString why;fluidResults=fluidResultsBase;fluidResultsSource=fluidResultsBaseSource;
            const auto *shape=design.feature(study.bodyFeatures.value(fluidResultsInterfaceBody));
            const auto host=shape?Fluid::fluidShapeHost(design,*shape,&why):std::nullopt;
            if(fluidResults&&host&&Mcp::parseInterfaceFile(text.toUtf8(),input,&why)) {
                input.profile=std::make_shared<Fluid::PrismProfile>(Fluid::scaledPrism(*host,1/study.scales.L0));
                fluidResults->interfaceShape=Fluid::classifyInterface(input).cls;fluidResultsStatus="Explicit report";
            } else if(fluidResults) fluidResults->interfaceShape="unavailable: "+why;
        }else {
            const auto report=Fluid::parseReport(text);
            const auto coverage=Fluid::reportCoverage(report,study);
            if(report.errors.isEmpty()&&coverage.isEmpty()) {
                fluidResults=Fluid::toPhysical(study,engine->stateValues,report);fluidResultsStatus="Explicit report";
                fluidResultsSource=Fluid::ReportSource{request.designId, request.designName, request.designHash, request.units, QDateTime::currentDateTime(), request.session, request.generation, engine->stateRevision};
                fluidHistoricalReport.reset();
                if(fluidResultsOperation=="virtual_work") {
                    const auto m=QRegularExpression("fluid_virtual_work ([A-Za-z_][A-Za-z_0-9]*) ([-+0-9.eE]+)").match(text);bool ok=false;const auto force=m.captured(2).toDouble(&ok);
                    if(m.hasMatch()&&ok&&std::isfinite(force))fluidResults->virtualForces[m.captured(1)]=force*study.scales.sigma0*study.scales.L0;
                    else {fluidResults.reset();fluidResultsSource.reset();fluidResultsStatus="Virtual work failed: missing force";}
                }
            }else fluidResultsStatus="Report failed: "+(report.errors.isEmpty()?coverage:report.errors.join("; "));
        }
        fluidResultsRevision=engine->stateRevision;fluidResultsSignature=resultsSignature(*engine);
    }else fluidResultsStatus=mismatch.isEmpty()?QString("Report failed or model changed"):"Report failed or model changed: "+mismatch;
    const bool chain=fluidResultsOperation=="report"&&fluidResults&&outcome=="ok";
    fluidResultsBase.reset();fluidResultsRequest.reset();file.close();QFile::remove(fluidResultsPending);fluidResultsPending.clear();refreshDesignPanels();
    // Task 39: after a report on a starting-shape study, read the interface once to classify it.
    if(chain&&generatedStudy)for(auto it=generatedStudy->bodyFeatures.cbegin();it!=generatedStudy->bodyFeatures.cend();++it) {
        const auto *f=design.feature(it.value());
        if(!f||f->kind!=Fluid::FeatureKind::FluidShape)continue;
        const QString body=it.key();
        // N1 step 1: the deferred read carries the identity of the report it
        // follows, and is dropped once that report was replaced or retired.
        chainInterfaceRead(body,fluidResultsSession,fluidResultsGeneration,design.sha256Hex(),300);
        break;
    }
}
void Shell::chainInterfaceRead(const QString &body,const QString &session,quint64 generation,const QString &hash,int triesLeft) {
    // FIX-072: the shell may send its own command first (a History
    // checkpoint dump follows the report at once), so the read waits for an
    // idle engine instead of being dropped. It is dropped only once the
    // report it follows is retired: another session, generation or design,
    // or a revision settleFluidResults did not carry the report over.
    QTimer::singleShot(triesLeft==300?0:100,this,[this,body,session,generation,hash,triesLeft] {
        if(!fluidResults||!fluidResultsSource||!engine||engine->session!=session||engine->stateGeneration!=generation||
           design.sha256Hex()!=hash||fluidResultsSession!=session||fluidResultsGeneration!=generation)return;
        const bool idle=engine->ready&&!engine->busy()&&engine->inputContext().isEmpty()&&fluidResultsPending.isEmpty();
        if(idle&&fluidResultsRevision==engine->stateRevision) {
            fluidResultsInterfaceBody=body;fluidResultsBaseSource=fluidResultsSource;
            if(submitFluidResults(Mcp::interfaceListing(body),"interface"))return;
        }
        if(triesLeft>0)chainInterfaceRead(body,session,generation,hash,triesLeft-1);
        else fluidResultsStatus="Explicit report; interface shape not read (engine stayed busy)";
    });
}
void Shell::settleFluidResults(const QList<int> &rows) {
    // FIX-083 (N1 step 2): an explicit report stays current over a settled
    // command only when that command is on the list of proven compatible
    // transitions (a complete dump, display switch, literal report or Results'
    // own read) and the published model, quantities, freshness and solver
    // state are unchanged. Anything else, including an error, a Stop, an
    // unrecorded command or truncated detail, retires the report.
    if(fluidResults&&engine&&fluidResultsRevision!=engine->stateRevision&&fluidResultsSession==engine->session&&
       fluidResultsGeneration==engine->stateGeneration&&rows.size()==1&&rows.first()>=0&&rows.first()<historyRecords.size()&&
       HistoryPolicy::resultsNeutral(historyRecords.at(rows.first()),true)&&
       !fluidResultsSignature.value("detail_truncated").toBool()&&resultsSignature(*engine)==fluidResultsSignature)
        fluidResultsRevision=engine->stateRevision;
    retireFluidResults();
}
void Shell::retireFluidResults() {
    if(fluidSweepActive&&(!engine||engine->session!=fluidSweepSession||engine->stateGeneration!=fluidSweepGeneration||design.sha256Hex()!=fluidSweepHash))finishFluidSweep("model changed");
    // The boundary snapshot of a command arrives before the command settles;
    // settleFluidResults decides then. Until that, the report is not exported.
    if(fluidResults&&engine&&engine->busy()&&fluidResultsSession==engine->session&&
       fluidResultsGeneration==engine->stateGeneration&&loadedDesignHash==design.sha256Hex())return;
    if(fluidResults&&engine&&(fluidResultsSession!=engine->session||fluidResultsGeneration!=engine->stateGeneration||fluidResultsRevision!=engine->stateRevision||loadedDesignHash!=design.sha256Hex())) {fluidResults.reset();fluidResultsSource.reset();fluidResultsStatus="Results cleared after revision; Update report explicitly.";refreshDesignPanels();}
}
