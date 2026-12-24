#include <QAccessible>
#include "mcp/runstore.h"
#include "mcp/tools_limitsearch.h"
#include <QCryptographicHash>
#include "fluid/limitfamilytable.h"
#include "fluid/limitfamilyplot.h"
#include "shell.h"
#include "verifyclipboard.h"
#include "engine.h"
#include "theme.h"
#include "ribbon.h"
#include "workspacebar.h"
#include <QMenuBar>
#include "fluid/limitsearch.h"
#include "fluid/casequeuepanel.h"
#include "mcp/casequeue.h"
#include "fluid/limitsearchpanel.h"
#include "fluid/meshtargetpanel.h"
QJsonObject recordLimitFamilyFixture(Shell &,const QJsonArray &,const QByteArray &);
#include <QTime>
#include <QHeaderView>
#include <QFileInfo>
#include <QGuiApplication>
#include <QClipboard>
#include <QScrollArea>
#include <QScrollBar>
#include <QFormLayout>
#include <QApplication>
#include <QKeyEvent>
#include <QDir>
#include <QDirIterator>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFile>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLocale>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScreen>
#include <QStatusBar>
#include <QScopedValueRollback>
#include <cmath>
#include <QTableWidget>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTabBar>
#include <QTextStream>
#include <QtTest/QTest>
#include <QElapsedTimer>

int verifyLimitSearch(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QFile file(directory+"/checks.txt");
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);
    bool pass=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();pass&=ok;return ok;};
    QScopedValueRollback<bool> autosave(shell.autosaveEnabled,false);
    if(!check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software"),"native hardware OpenGL"))return 1;
    shell.viewport->setPresentation(ViewPresentation::legacy());
    log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<" Qt "<<qVersion()<<'\n';
    shell.setProperty("limitSearchDirectory",QDir(directory).absolutePath());
    // Windows can clamp a resizable off-desktop window to the monitor at 150%.
    const QSize client(1440,900);
    shell.setFixedSize(client);
    const auto saved=qEnvironmentVariable("EVOLVER_VERIFY_LIMIT_RECORD");
    const auto retryMode=qEnvironmentVariable("EVOLVER_VERIFY_LIMIT_RETRY");
    const bool finishedRetry=retryMode=="finish";
    if(!saved.isEmpty()&&!check(loadLimitSearchVerificationRecord(shell,saved,
        qEnvironmentVariable("EVOLVER_VERIFY_LIMIT_SHA256")),"verified saved report and artifacts"))return 1;
    // G-2 pilot inputs, independent of the approved illustrative screens.
    auto d = FluidDesign::empty(); d.units.system = "dimensionless"; d.fluids[0].density = "1"; d.fluids[1].density = "0"; d.fluids[1].tension = "1";
    d.gravity.enabled = true; d.gravity.bond = "0"; d.gravity.direction = {"0", "0", "-1"}; d.acceleration.model = "both"; d.acceleration.omega = "2";
    d.mesh.targetLength = "0.4"; d.study.refinements = 1; d.study.iterations = 2000; d.study.tolerance = "1e-7"; d.study.convergenceIterations = 5000;
    Feature tank; tank.id = "tank"; tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall; tank.dims = {{"radius", "1"}, {"length", "0"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "0"}};
    Feature gas; gas.id = "gas"; gas.name = "Gas"; gas.kind = FeatureKind::Sphere; gas.role = Role::Gas; gas.fluid = d.fluids[1].id; gas.dims = {{"radius", "0.4"}};
    d.features={tank,gas};
    shell.applyDesignEdit(d,"G-2 signed load");
    shell.runDesignAction("design.limit_search");
    QTest::qWait(600);
    auto capturePreview=[&](QString name) {
        auto view=shell.viewport;
        auto frame=view->grabFramebuffer();
        const auto background=Theme::current()==Theme::Scheme::Light
            ?Theme::tokens(Theme::Scheme::Light).viewportTop
            :QColor::fromRgbF(Viewport::designClear[0],Viewport::designClear[1],Viewport::designClear[2]);
        // Sample across the scene so axes and the view cube can move during orbit.
        int clear=0,total=0;
        for(int y=0;y<frame.height();y+=16)
            for(int x=0;x<frame.width();x+=16){
                ++total;
                // GL and QColor can round a half-step in opposite directions.
                const auto pixel=frame.pixelColor(x,y);
                if(qAbs(pixel.red()-background.red())<=1&&qAbs(pixel.green()-background.green())<=1
                   &&qAbs(pixel.blue()-background.blue())<=1)++clear;
            }
        check(total>0&&clear>total/10,name+" Study background matches theme");
        check(view->isVisible()&&view->cameraMode==CameraMode::Local
              &&frame.size()==view->size()*view->devicePixelRatioF()
              &&frame.save(directory+"/"+name+"-gpu.png"),name+" Design framebuffer");
    };
    auto button=[&](QString name){return shell.findChild<QPushButton *>(name);};
    auto review=[&](QString name,QJsonObject bracket) {
        auto click=[&](QString id) {
            auto control=button(id);
            if(!check(control&&control->isEnabled()&&control->isVisible()
                      &&QRegion(control->rect()).subtracted(control->visibleRegion()).isEmpty()
                      &&shell.childAt(control->mapTo(&shell,control->rect().center()))==control,
                      name+" accessible "+id))return false;
            QTest::mouseClick(control,Qt::LeftButton);
            QTest::qWait(100);
            return true;
        };
        auto status=shell.findChild<QLabel *>("limitVerification");
        if(status)status->clear();
        if(!click("limitReload"))return;
        check(status&&status->text()=="Recorded evidence, inputs and commands verified.",
              name+" verified reload");
        auto report=shell.findChild<QWidget *>("limitReport");
        auto table=shell.findChild<QWidget *>("fluidResultsTable");
        check(report&&report->isVisible()&&table&&!table->isVisible(),
              name+" centre report hides ordinary Results table");
        {
            auto summary=shell.findChild<QLabel *>("limitDockSummary");
            auto event=shell.findChild<QLabel *>("limitDockEvent");
            check(summary&&event&&!summary->isVisible()&&!event->isVisible()
                  &&summary->text().contains("Geometric crossing"),
                  name+" dock omits the outcome and event the centre header shows");
        }
        // Reference 03: success-tone interpretation and a centre Search history
        // line counted from the recorded attempts.
        {
            const auto rows=limitSearchEvidence(shell)["probes"].toArray();
            int accepted=0,exits=0,retries=0;
            QMap<QString,int> perProbe;
            for(auto value:rows){
                const auto row=value.toObject();
                const auto attempt=row["attempt_id"].toString();
                ++perProbe[attempt.section('.',0,0)];
                if(!row["side"].toString().isEmpty()){++accepted;if(!attempt.endsWith(".a1"))++retries;}
                if(row["failure"].toString().startsWith("worker_exit")||row["verdict"]=="worker_exit")++exits;
            }
            QString expected=QString("Search history   ·   %1 accepted probes   ·   %2   ·   %3")
                .arg(accepted).arg(exits==1?QString("1 worker exit"):QString("%1 worker exits").arg(exits))
                .arg(retries==1?QString("1 successful retry"):QString("%1 successful retries").arg(retries));
            if(perProbe.value("p03")==2)expected+="   ·   Inspect both attempts at probe p03";
            auto history=report?report->findChild<QLabel *>("limitHistorySummary"):nullptr;
            auto info=report?report->findChild<QLabel *>("limitInterpretation"):nullptr;
            const auto shownHistory=history?QTextDocumentFragment::fromHtml(history->text()).toPlainText()
                .replace(QChar(0xa0),' '):QString();
            const bool historyFits=history&&history->isVisible()&&history->heightForWidth(history->width())<=history->height()
                &&report->rect().contains(history->geometry());
            check(historyFits&&shownHistory==expected&&(finishedRetry?exits==1&&retries==1:exits==0&&retries==0),
                  name+" search history "+expected+(historyFits?"":" [not visible or clipped]")
                  +(shownHistory==expected?"":" [shown: "+shownHistory+"]"));
            check(info&&info->property("tone")=="ok"&&info->styleSheet().contains(Theme::tokens(Theme::current()).finish.name())
                  &&info->text().startsWith("The bubble crossed the selected plane. This measurement does not establish a loss of stability."),
                  name+" success-tone interpretation");
        }
        auto grid=report?report->findChild<QTableView *>():nullptr;
        auto interval=report?report->findChild<QWidget *>("limitInterval"):nullptr;
        auto precision=report?report->findChild<QLabel *>("limitPrecision"):nullptr;
        check(precision&&precision->isVisible()&&precision->text()==
              "Interval width 0.0625   /   Target width 0.0625",
              name+" recorded width and target");
        check(interval&&interval->isVisible()&&interval->visibleRegion().contains(interval->rect())
              &&interval->accessibleDescription()==bracket["lower"].toString()+" to "+bracket["upper"].toString(),
              name+" reloaded signed interval visible");
        // Approved 03 header: one title row with Open folder and Export CSV
        // (never clicked here: Open folder starts Explorer, Export CSV a dialog).
        if(auto heading=report?report->findChild<QLabel *>("limitHeading"):nullptr){
            auto folder=report->findChild<QPushButton *>("limitReportOpenFolder");
            auto csv=report->findChild<QPushButton *>("limitExportCsv");
            const int y=heading->mapTo(report,QPoint(0,heading->height()/2)).y();
            auto onRow=[&](QWidget *w){return w&&w->isVisible()&&w->isEnabled()
                &&w->visibleRegion().contains(w->rect().adjusted(2,2,-2,-2))
                &&qAbs(w->mapTo(report,QPoint(0,w->height()/2)).y()-y)<=4;};
            check(heading->text()=="Geometric crossing"&&onRow(folder)&&onRow(csv)
                  &&heading->toolTip().contains("Bo ["+bracket["lower"].toString()),
                  name+" one-line header with Open folder and Export CSV");
        } else check(false,name+" one-line header with Open folder and Export CSV");
        {
            const auto csv=limitSearchCsv(shell).split('\n',Qt::SkipEmptyParts);
            const auto recorded=limitSearchEvidence(shell)["probes"].toArray();
            bool rows=csv.size()==recorded.size()+1&&csv.value(0).startsWith("search_id,attempt_id,probe,signed_bo");
            for(int i=0;rows&&i<recorded.size();++i)
                rows=csv[i+1].endsWith(","+recorded[i].toObject()["run_id"].toString())
                    &&csv[i+1].contains(","+recorded[i].toObject()["bond"].toString()+",");
            check(rows,name+" Export CSV rows match recorded attempts ("+QString::number(recorded.size())+")");
        }
        QImage upper;
        const auto probes=limitSearchEvidence(shell)["probes"].toArray();
        for(auto value:probes){
            const auto row=value.toObject();
            QStringList stages;
            double previous=0;
            bool ordered=true;
            for(auto entry:row["stage_log"].toArray()){
                const auto event=entry.toObject();
                stages<<event["stage"].toString();
                const double elapsed=event["elapsed_s"].toDouble(-1);
                ordered &= elapsed>=previous && elapsed<=row["seconds"].toDouble();
                previous=elapsed;
            }
            const bool exited=finishedRetry&&row["attempt_id"]=="p03.a1";
            const QString expected=exited?"prepare,load,solve":"prepare,load,solve,measure,dump,publish";
            check(ordered&&stages.join(",")==expected,
                  name+" ordered stages "+row["attempt_id"].toString());
        }
        // Selected run Facts (reference 03): endpoint, solver evidence, retained files.
        auto runFact=[&](QString name){auto l=shell.findChild<QLabel *>(name);return l&&l->isVisible()?l->text():QString();};
        auto runTip=[&](QString name){auto l=shell.findChild<QLabel *>(name);return l?l->toolTip():QString();};
        // Displayed lengths are one decimal finer than the recorded event
        // tolerance (reference 03); the recorded decimal stays in the tooltip.
        const double tolerance=limitSearchEvidence(shell)["spec"].toObject()["tolerance"].toString().toDouble();
        auto shown=[&](QString decimal){
            return QString::number(decimal.toDouble(),'f',int(std::ceil(-std::log10(tolerance)-1e-9))+1);
        };
        {
            auto attempts=shell.findChild<QTableWidget *>("limitProbes");
            bool precise=attempts&&attempts->rowCount()==probes.size()&&tolerance>0;
            for(int i=0;precise&&i<probes.size();++i){
                const auto extreme=probes[i].toObject()["extreme"].toString();
                auto item=attempts->item(i,2);
                precise=item&&item->text()==shown(extreme)&&item->toolTip().startsWith(extreme+" L0");
            }
            check(precise,name+" extreme shown at tolerance precision, recorded value in tooltip");
        }
        auto verifyDetails=[&](QString id){
            auto label=shell.findChild<QWidget *>("limitRunDetails");
            QJsonObject p;
            for(auto value:probes)
                if(value.toObject()["run_id"].toString()==id)p=value.toObject();
            const auto side=p["side"].toString();
            auto info=report->findChild<QLabel *>("limitInterpretation");
            check(info&&info->isVisible()&&info->text().contains("Selected run "+id+"   /   Solver convergence Met")
                  &&info->text().contains("Energy "+p["energy"].toString())
                  &&info->text().contains("Mesh resolution untested   /   Hessian stability untested"),
                  name+" separate selected evidence "+id);
            check(!id.isEmpty()&&p["convergence_known"].toBool()&&p["converged"].toBool()
                  &&!p["energy"].toString().isEmpty()&&!p["signed_distance"].toString().isEmpty()
                  &&runFact("limitRunEndpoint_heading")==(id==bracket["lower_run"].toString()?QString("Lower endpoint")
                      :id==bracket["upper_run"].toString()?QString("Upper endpoint"):"Probe "+p["probe"].toString())+"   /   "+id
                  &&runFact("limitRunEndpoint_attempt")==p["attempt_id"].toString()
                  &&runFact("limitRunEndpoint_start")=="Cold   /   independent"
                  &&runFact("limitRunSolver_convergence")=="Met"
                  &&runFact("limitRunSolver_energy")==p["energy"].toString()
                  &&runFact("limitRunSolver_mesh")=="Not requested"&&runFact("limitRunSolver_hessian")=="Not run"
                  &&runFact("limitRunEndpoint_distance")==shown(p["signed_distance"].toString())+" L0"
                  &&runFact("limitRunEndpoint_extreme")==shown(p["extreme"].toString())+" L0"
                  &&runTip("limitRunEndpoint_distance")==p["signed_distance"].toString()+" L0"
                  &&runTip("limitRunEndpoint_extreme")==p["extreme"].toString()+" L0"
                  &&runFact("limitRunEndpoint_bond")==p["bond"].toString()
                  &&runFact("limitRunEndpoint_event")==side.left(1).toUpper()+side.mid(1)+" plane"
                  &&runFact("limitRunFiles_heading")=="Retained files",
                  name+" recorded details "+id);
            bool fits=label&&label->isVisible()&&QRegion(label->rect()).subtracted(label->visibleRegion()).isEmpty();
            for(auto value:label?label->findChildren<QLabel *>():QList<QLabel *>{})
                if(value->isVisible()&&value->hasHeightForWidth())fits=fits&&value->heightForWidth(value->width())<=value->height();
            check(fits,name+" details fit dock "+id);
            {
                auto endpointGroup=shell.findChild<QWidget *>("limitRunEndpoint");
                auto solverGroup=shell.findChild<QWidget *>("limitRunSolver");
                auto filesGroup=shell.findChild<QWidget *>("limitRunFiles");
                check(endpointGroup&&solverGroup&&filesGroup&&endpointGroup->isVisible()&&solverGroup->isVisible()
                      &&endpointGroup->y()<solverGroup->y()&&solverGroup->y()<filesGroup->y(),
                      name+" dock groups in reference order "+id);
            }
        };
        QSet<QString> viewed;
        // Reference 03 dock starts at the facts: with the centre report open,
        // the centre Endpoints rows (not dock buttons) select the bounds.
        for(auto key:{"lower","upper"}){
            auto dockButton=button(QString("limit_")+key+"_run");
            check(dockButton&&!dockButton->isVisible(),name+" dock omits "+key+" endpoint button");
        }
        {
            // Nor the viewport return or a one-entry search chooser: those
            // sit in the centre report header.
            auto report=shell.findChild<QWidget *>("limitReport");
            auto results=shell.findChild<QWidget *>("limitResults");
            auto toggle=button("limitToggleReport");
            auto history=shell.findChild<QComboBox *>("limitHistory");
            check(report&&results&&toggle&&history&&report->isAncestorOf(toggle)&&toggle->isVisible()
                  &&toggle->text()=="Return to viewport"&&report->isAncestorOf(history)&&!results->isAncestorOf(history)
                  &&history->isVisible()==(history->count()>1),name+" report header holds viewport return and chooser");
        }
        for(auto key:{"upper","lower","upper"}) {
            const auto id=bracket[QString(key)+"_run"].toString();
            QModelIndex row;
            for(int i=0;grid&&i<grid->model()->rowCount();++i)
                if(grid->model()->index(i,0).data(Qt::UserRole).toString()==id)row=grid->model()->index(i,1);
            if(!check(row.isValid()&&!grid->isRowHidden(row.row())&&grid->viewport()->rect().contains(
                          grid->visualRect(row).center()),name+" centre endpoint row "+key))continue;
            QTest::mouseClick(grid->viewport(),Qt::LeftButton,Qt::NoModifier,grid->visualRect(row).center());
            QTest::qWait(100);
            verifyDetails(id);
            if(!viewed.contains(id)){
                viewed.insert(id);
                for(QString action:{"limitInput","limitDump","limitLog"}){
                    if(!click(action))continue;
                    auto view=shell.findChild<QPlainTextEdit *>("limitPreview");
                    const QString fileName=action=="limitInput"?"model.fe":action=="limitLog"?"transcript.txt":"solved.dmp";
                    check(view&&view->isVisible()&&view->isReadOnly()&&!view->toPlainText().isEmpty()
                          &&view->windowTitle()==id+" / "+fileName+" (read only)"
                          &&status&&status->text()==fileName+" verified for "+id,
                          name+" verified read-only "+fileName+" "+id);
                    if(view)view->close();
                    QTest::qWait(100);
                }
            }
            auto index=grid?grid->currentIndex().siblingAtColumn(1):QModelIndex();
            check(index.isValid()&&index.data().toString()==bracket[key].toString()
                  &&grid->selectionModel()->isRowSelected(index.row(),{})
                  &&grid->isVisible()&&grid->viewport()->rect().contains(grid->visualRect(index))
                  &&grid->visualRect(index).isValid(),
                  name+" selected "+key+" Bo visible in centre report");
            if(interval) {
                auto frame=interval->grab().toImage();
                if(upper.isNull())upper=frame;
                else check((frame==upper)==(QString(key)=="upper"),name+" interval tracks "+key);
            }
        }
        auto tabs=report?report->findChild<QTabBar *>("limitProbeTabs"):nullptr;
        if(!check(grid&&tabs&&tabs->isVisible()&&tabs->count()==4
                  &&tabs->tabText(3)=="Worker log",name+" probe tabs visible"))return;
        auto visible=[&]{
            QStringList ids;
            for(int i=0;i<grid->model()->rowCount();++i)
                if(!grid->isRowHidden(i))ids<<grid->model()->index(i,0).data(Qt::UserRole).toString();
            return ids;
        };
        auto selected=[&]{return grid->currentIndex().siblingAtColumn(0).data(Qt::UserRole).toString();};
        auto tab=[&](int index){
            QTest::mouseClick(tabs,Qt::LeftButton,Qt::NoModifier,tabs->tabRect(index).center());
            QTest::qWait(100);
        };
        const auto lower=bracket["lower_run"].toString(),upperId=bracket["upper_run"].toString();
        const auto bounds=visible();
        check(tabs->currentIndex()==0&&bounds.size()==2&&bounds.contains(lower)&&bounds.contains(upperId),
              name+" only linked endpoints");
        // Reference 03 tabs. All probes: one row per probe, its accepted attempt.
        tab(1);
        QStringList ids,accepted;
        for(auto p:limitSearchEvidence(shell)["probes"].toArray()){
            ids<<p.toObject()["run_id"].toString();
            if(!p.toObject()["side"].toString().isEmpty())accepted<<p.toObject()["run_id"].toString();
        }
        const int count=finishedRetry?8:7;
        check(tabs->tabText(1)=="All probes (7)"&&accepted.size()==7&&visible()==accepted&&selected()==upperId,
              name+" all probes list accepted attempts [shown: "+tabs->tabText(1)+"]");
        tab(2);
        check(tabs->tabText(2)==QString("Attempts (%1)").arg(count)
              &&ids.size()==count&&visible()==ids&&selected()==upperId,name+" attempts retain upper run");
        tab(0);
        check(selected()==upperId&&visible()==bounds,name+" endpoints retain upper run");
        // Worker log tab: verified tail of the selected attempt replaces the grid.
        tab(3);
        {
            auto log=report->findChild<QPlainTextEdit *>("limitReportLog");
            QString path;
            QDirIterator files(directory,{"transcript.txt"},QDir::Files,QDirIterator::Subdirectories);
            while(files.hasNext()){
                const auto next=files.next();
                if(QFileInfo(next).dir().dirName()==upperId)path=next;
            }
            QFile source(path);
            const auto tail=!path.isEmpty()&&source.open(QIODevice::ReadOnly)?
                QString::fromUtf8(source.readAll().right(65536)).replace("\r\n","\n"):QString();
            check(log&&log->isVisible()&&log->isReadOnly()&&!grid->isVisible()&&selected()==upperId
                  &&!tail.isEmpty()&&log->toPlainText().startsWith("SHA-256 verified")
                  &&log->toPlainText().section('\n',1)==tail&&!log->accessibleName().isEmpty(),
                  name+" worker log tab shows verified "+upperId);
            grid->selectRow(ids.indexOf(lower));
            QTest::qWait(100);
            check(log&&log->isVisible()&&tabs->currentIndex()==3&&log->property("source").toString()==lower
                  &&log->toPlainText().startsWith("SHA-256 verified"),name+" worker log follows selection "+lower);
            grid->selectRow(ids.indexOf(upperId));
        }
        tab(2);
        check(grid->isVisible()&&visible()==ids,name+" attempts grid returns after worker log");
        grid->selectRow(0);
        QTest::qWait(100);
        verifyDetails(ids.value(0));
        if(!click("limitReload"))return;
        check(!ids.isEmpty()&&selected()==ids.first()&&!bounds.contains(selected())&&visible()==ids
              &&status&&status->text()=="Recorded evidence, inputs and commands verified.",
              name+" reload preserves non-endpoint run");
        int interior=-1;
        for(int i=0;i<probes.size();++i)
            if(probes.at(i).toObject()["bond"].toString()=="0.25")interior=i;
        if(check(interior>=0,name+" interior Bo 0.25 recorded")){
            grid->selectRow(interior);
            QTest::qWait(100);
            check(selected()==ids.value(interior),name+" interior run selected");
            verifyDetails(ids.value(interior));
        }
        tab(0);
        check(selected()==lower&&visible()==bounds,name+" hidden selection returns to lower run");
    };
    auto keyboard=[&](QString name,QJsonObject bracket){
        auto report=shell.findChild<QWidget *>("limitReport");
        auto tabs=report?report->findChild<QTabBar *>("limitProbeTabs"):nullptr;
        auto grid=report?report->findChild<QTableView *>():nullptr;
        if(!check(grid&&tabs&&!grid->accessibleName().isEmpty()&&!tabs->accessibleName().isEmpty(),
                  name+" named probe filter and grid"))return;
        auto info=report->findChild<QLabel *>("limitInterpretation");
        int spare=grid->viewport()->height();
        for(int i=0;i<grid->model()->rowCount();++i)
            if(!grid->isRowHidden(i))spare-=grid->rowHeight(i);
        log<<name<<" spare "<<spare<<" interpretation "<<(info?info->mapTo(&shell,QPoint()).y():-1)<<'\n';
        check(info&&info->isVisible()&&info->heightForWidth(info->width())<=info->height()
              &&report->rect().contains(info->geometry())&&spare>=0&&spare<=grid->fontMetrics().height(),
              name+" compact endpoint interpretation");
        log<<name<<" top "<<report->mapTo(&shell,QPoint()).y()<<" dock "
           <<shell.designResultsDock->mapTo(&shell,QPoint()).x()<<" status "
           <<shell.statusBar()->mapTo(&shell,QPoint()).y()<<'\n';
        auto focused=[&](QWidget *w,QString id){
            auto surface=w==grid?grid->viewport():w;
            auto current=shell.focusWidget();
            return check(w&&current==w&&w->isVisible()&&w->isEnabled()
                         &&QRegion(surface->rect()).subtracted(surface->visibleRegion()).isEmpty(),
                         name+" focus "+id+" actual "+(current?QString(current->metaObject()->className())+
                         " "+current->objectName():"none"));
        };
        auto toggle=button("limitToggleReport");
        if(!check(toggle!=nullptr,name+" report toggle"))return;
        toggle->setFocus(Qt::TabFocusReason);
        QTest::keyClick(toggle,Qt::Key_Tab);
        if(!focused(tabs,"filter"))return;
        QTest::keyClick(tabs,Qt::Key_Right);
        check(tabs->currentIndex()==1,name+" keyboard all probes");
        QTest::keyClick(tabs,Qt::Key_Left);
        QTest::keyClick(tabs,Qt::Key_Tab);
        if(!focused(grid,"grid"))return;
        for(auto key:{Qt::Key_Down,Qt::Key_Up}){
            QTest::keyClick(grid,key);
            const auto id=grid->currentIndex().siblingAtColumn(0).data(Qt::UserRole).toString();
            check(tabs->currentIndex()==0&&id==bracket[key==Qt::Key_Down?"upper_run":"lower_run"].toString()
                  &&grid->viewport()->rect().contains(grid->visualRect(grid->currentIndex())),
                  name+" keyboard endpoint "+id);
        }
        for(auto id:{"limitInput","limitDump","limitLog","limitRunFolder","limitReload"}){
            QTest::keyClick(shell.focusWidget(),Qt::Key_Tab);
            QTest::qWait(80);
            if(!focused(button(id),id))return;
        }
        auto status=shell.findChild<QLabel *>("limitVerification");
        if(status)status->clear();
        QTest::keyClick(button("limitReload"),Qt::Key_Space);
        check(status&&status->text()=="Recorded evidence, inputs and commands verified.",name+" Space reload");
    };
    auto capture=[&](QString screen,QJsonObject bracket=QJsonObject{}) {
        for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            // Redraw the Design scene and Browser as a real theme change does (FIX-182, FIX-183).
            if(screen=="01"){
                shell.renderDesign();
                QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            }
            QTest::qWait(250);
            auto name=screen+(scheme==Theme::Scheme::Dark?"-dark":"-light");
            if(screen.startsWith("03")){
                review(name,bracket);
                for(auto size:{QSize(1280,800),QSize(1000,768),client}){
                    shell.setFixedSize(size);
                    QTest::qWait(450);
                    auto tag=name+"-"+QString::number(size.width());
                    keyboard(tag,bracket);
                    if(size!=client)check(shell.size()==size&&shell.screen()->grabWindow(shell.winId()).save(
                        directory+"/"+tag+".png"),tag+" small client");
                }
            }
            // QWidget::grab omits the OpenGL painter overlays on Windows.
            auto image=shell.screen()->grabWindow(shell.winId());
            // Row pitch at capture time (the theme switch relayouts the dock):
            // a one-line value row is one text line tall and 4 px from the next.
            // The first live 02 capture precedes any selected attempt.
            if(auto x=shell.findChild<QLabel *>("limitSelectedAttempt_attempt");screen=="02"&&x&&x->isVisible()){
                auto y=shell.findChild<QLabel *>("limitSelectedAttempt_run");
                const int pitch=y?y->mapTo(&shell,QPoint(0,0)).y()-x->mapTo(&shell,QPoint(0,0)).y():999;
                const int line=x->fontMetrics().lineSpacing();
                check(y&&y->isVisible()&&pitch>0&&pitch<=line+12,
                      name+" dock fact row pitch "+QString::number(pitch)+" px (line "+QString::number(line)+")");
            }
            // GATES.md landmarks (reference 1440 x 900: content top 165,
            // dock x 1046, status top 872), logged from widget geometry so the
            // top and dock offsets can be attributed to shared chrome.
            if(auto central=shell.centralWidget()){
                auto top=[&](QWidget *w){return w&&w->isVisible()?w->mapTo(&shell,QPoint(0,0)).y():-1;};
                auto height=[&](QWidget *w){return w&&w->isVisible()?w->height():-1;};
                const auto origin=central->mapTo(&shell,QPoint(0,0));
                int dockX=-1;
                for(auto dock:shell.findChildren<QDockWidget *>())
                    if(dock->isVisible()&&!dock->isFloating()&&shell.dockWidgetArea(dock)==Qt::RightDockWidgetArea)
                        dockX=dockX<0?dock->mapTo(&shell,QPoint(0,0)).x():qMin(dockX,dock->mapTo(&shell,QPoint(0,0)).x());
                log<<"INFO "<<name<<" landmarks content top "<<origin.y()<<" dock x "<<dockX
                   <<" status top "<<top(shell.statusBar())<<" central right "<<origin.x()+central->width()
                   <<" header "<<height(shell.menuWidget())<<" menu "<<height(shell.menuBar())
                   <<" workspace bar "<<height(shell.workspaceBar)
                   <<" ribbon "<<height(shell.ribbon)<<" ribbon top "<<top(shell.ribbon)<<'\n';
                log.flush();
            }
            if(screen=="04")
                for(auto size:{QSize(1280,800),QSize(1000,768)}){
                    shell.setFixedSize(size);
                    QTest::qWait(450);
                    auto tag=name+"-"+QString::number(size.width());
                    auto note=shell.findChild<QLabel *>("limitFamilyPreview");
                    check(shell.size()==size&&note&&note->isVisible()&&shell.screen()->grabWindow(shell.winId()).save(
                        directory+"/"+tag+".png"),tag+" small client");
                    shell.setFixedSize(client);
                    QTest::qWait(450);
                }
            if(screen=="01")capturePreview(name);
            check(image.save(directory+"/"+name+".png")&&shell.size()==client
                  &&image.size()==client*shell.devicePixelRatioF(),
                  name+" client capture "+QString::number(image.width())+"x"+QString::number(image.height()));
            if(screen=="01"){
                for(auto id:{"limit_gas","limit_axis","limit_plane","limitCopySpec","limitRun","limitStop"}){
                    auto control=shell.findChild<QWidget *>(id);
                    check(control&&control->isVisible()&&control->visibleRegion().contains(control->rect().adjusted(2,2,-2,-2))
                          &&shell.childAt(control->mapTo(&shell,control->rect().center()))==control,
                          name+" visible and unobstructed "+id);
                }
            }
        }
    };
    if(!saved.isEmpty()){
        shell.setProperty("limitReportOpen",true);
        shell.fluidResultsTab=0;
        shell.showDesignPanel("Results");
        QTest::qWait(800);
        const auto record=limitSearchEvidence(shell);
        const bool qualified=record["qualified"].toBool();
        if(finishedRetry&&!check(qualified,"finished replacement qualified"))return 1;
        if(qualified)capture("03",record["bracket"].toObject());
        if(!qualified||finishedRetry){
            auto report=shell.findChild<QWidget *>("limitReport");
            auto grid=report?report->findChild<QTableView *>():nullptr;
            auto tabs=shell.findChild<QTabBar *>("limitProbeTabs");
            auto details=shell.findChild<QWidget *>("limitRunDetails");
            auto status=shell.findChild<QLabel *>("limitVerification");
            if(!check(grid&&grid->isVisible()&&tabs&&details&&status,"replacement report visible"))return 1;
            if(qualified){
                if(!check(tabs->currentIndex()==0&&tabs->isTabEnabled(0),"replacement endpoints active"))return 1;
                QTest::mouseClick(tabs,Qt::LeftButton,Qt::NoModifier,tabs->tabRect(2).center());
            }else if(!check(tabs->currentIndex()==2&&!tabs->isTabEnabled(0)
                            &&tabs->tabText(1)=="All probes (5)"&&tabs->tabText(2)=="Attempts (6)",
                            "stopped replacement counts and filter"))return 1;
            const auto rows=record["probes"].toArray();
            QSet<QString> runs;
            for(int i=0;i<rows.size();++i){
                const auto row=rows[i].toObject();
                if(row["probe"]!="p03")continue;
                const auto attempt=row["attempt_id"].toString(),id=row["run_id"].toString();
                const bool failed=attempt=="p03.a1";
                check(failed?row["failure"].toString().startsWith("worker_exit"):
                      attempt=="p03.a2"&&row["side"]=="above",attempt+" outcome");
                runs.insert(id);
                grid->selectRow(i);
                for(bool reload:{false,true}){
                    if(reload){
                        if(!check(button("limitReload")&&button("limitReload")->isEnabled(),"reload enabled"))return 1;
                        button("limitReload")->click();
                        check(status->text()=="Recorded evidence, inputs and commands verified.",attempt+" reload");
                    }
                    QTest::qWait(100);
                    check(button("limitDump")&&button("limitDump")->isEnabled()==!failed
                          &&button("limitInput")&&button("limitInput")->isEnabled()==!failed,
                          attempt+" artifact availability");
                    auto index=grid->currentIndex().siblingAtColumn(0);
                    auto heading=shell.findChild<QLabel *>("limitRunEndpoint_heading");
                    auto attemptFact=shell.findChild<QLabel *>("limitRunEndpoint_attempt");
                    check(index.data()==attempt&&index.data(Qt::UserRole)==id&&tabs->currentIndex()==2
                          &&heading&&heading->text().endsWith("   /   "+id)&&attemptFact&&attemptFact->text()==attempt,
                          attempt+" selected "+id);
                    auto action=button("limitLog");
                    if(!check(action&&action->isEnabled()&&action->isVisible(),attempt+" log available"))return 1;
                    QTest::mouseClick(action,Qt::LeftButton);
                    QTest::qWait(100);
                    auto view=shell.findChild<QPlainTextEdit *>("limitPreview");
                    const QString fileName=failed?"attempt-log.txt":"transcript.txt";
                    QFile source(QFileInfo(saved).absolutePath()+"/../"+id+"/"+fileName);
                    if(!check(source.open(QIODevice::ReadOnly),attempt+" log source"))return 1;
                    const auto tail=QString::fromUtf8(source.readAll().right(65536)).replace("\r\n","\n");
                    check(view&&view->isVisible()&&view->isReadOnly()&&!tail.isEmpty()
                          &&view->toPlainText().section('\n',1)==tail
                          &&view->windowTitle()==id+" / "+fileName+" (read only)"
                          &&status->text()==fileName+" verified for "+id,attempt+" verified "+fileName+" "+id);
                    if(view)view->close();
                    QTest::qWait(100);
                }
            }
            check(runs.size()==2,"distinct probe 03 runs");
            if(qualified){
                QTest::mouseClick(tabs,Qt::LeftButton,Qt::NoModifier,tabs->tabRect(0).center());
                const auto bracket=record["bracket"].toObject();
                QSet<QString> endpoints;
                for(int i=0;i<grid->model()->rowCount();++i)
                    if(!grid->isRowHidden(i))endpoints.insert(grid->model()->index(i,0).data(Qt::UserRole).toString());
                check(tabs->currentIndex()==0&&endpoints.size()==2&&!endpoints.intersects(runs)
                      &&endpoints.contains(bracket["lower_run"].toString())
                      &&endpoints.contains(bracket["upper_run"].toString()),
                      "endpoint filter excludes both interior p03 attempts after reload");
            }
        }
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    auto set=[&](QString key,QString value){
        if(auto e=shell.findChild<QLineEdit *>("limit_"+key))e->setText(value);
        else check(false,"missing "+key);
    };
    if(!check(button("limitRun")&&button("limitRun")->isVisible(),"Study opens Limit search"))return 1;
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==6){
        // SE-FIT C1, screen 08: each rule on its own, the cap, exact limits, an
        // empty selection and a later mesh change, on the loaded coarse cube.
        shell.showDesignPanel("Mesh");
        QTest::qWait(500);
        auto field=[&](const char *name){return shell.findChild<QLineEdit *>(name);};
        auto label=[&](const char *name){auto l=shell.findChild<QLabel *>(name);return l?l->text():QString("missing");};
        auto until=[&](auto ready,int limit){QElapsedTimer clock;clock.start();while(!ready()&&clock.elapsed()<limit)QTest::qWait(50);return ready();};
        auto idle=[&]{return engine.ready&&!engine.busy()&&engine.inputContext().isEmpty();};
        auto command=[&](const QString &text){if(!until(idle,20000)||!shell.dispatch(text,"Verify"))return false;QTest::qWait(150);return until(idle,20000);};
        auto measure=[&](int rule,const QString &target,const QString &cap){
            auto rules=shell.findChild<QComboBox *>("meshTargetRule");
            if(!rules||!until(idle,20000))return QJsonObject();
            rules->setCurrentIndex(rule);Q_EMIT rules->activated(rule);
            field("meshTargetValue")->setText(target);field("meshTargetCap")->setText(cap);
            if(!until([&]{auto b=button("meshTargetCheck");return b&&b->isEnabled();},10000))return QJsonObject();
            button("meshTargetCheck")->click();QTest::qWait(100);
            until([&]{auto b=button("meshTargetCheck");return b&&b->isEnabled()&&b->text()=="Check mesh target";},60000);
            QTest::qWait(200);return meshTargetRecord(shell);
        };
        auto shot=[&](const QString &name){
            for(auto scheme:{Theme::Scheme::Light,Theme::Scheme::Dark}){
                Theme::setOverride(scheme);Theme::apply(*qApp);shell.refreshDesignPanels();QTest::qWait(400);
                if(auto area=qobject_cast<QScrollArea *>(shell.designMeshDock->widget()))if(auto n=shell.findChild<QLabel *>("meshTargetNotice"))area->ensureWidgetVisible(n);
                QTest::qWait(200);
                check(shell.screen()->grabWindow(shell.winId()).save(directory+"/"+name+(scheme==Theme::Scheme::Dark?"-dark.png":"-light.png")),name+" capture");
            }
        };
        if(!check(button("meshTargetCheck")&&field("meshTargetValue")&&field("meshTargetCap"),"08 mesh target controls"))return 1;
        check(label("meshTargetEnergy")=="Not checked"&&label("meshTargetResolution")=="Not checked","08 nothing shown before a check");
        auto r=measure(0,"0.2","100000");
        check(r["outcome"]=="incomplete"&&r["cause"]=="resolution"&&r["energy"].toObject()["result"]=="pass"&&label("meshTargetResolution").contains(" > 0.2"),"08 coarse cube misses the edge target: "+label("meshTargetResolution"));
        check(command("m 0"),"zero motion");
        r=measure(0,"0.2","100000");
        const auto actual=r["resolution"].toObject()["actual"].toString();const int facets=r["facet_cap"].toObject()["facets"].toInt(),count=r["selection"].toObject()["free_vertices"].toInt();
        check(measure(0,actual,"100000")["outcome"]=="complete"&&label("meshTargetNotice").startsWith("Complete."),"08 exact edge limit passes: "+actual);
        const auto exact=measure(1,QString::number(count),"100000");
        check(exact["outcome"]=="complete"&&label("meshTargetResolution")==QString("%1 \u2265 %1").arg(count),"08 exact vertex limit passes: "+label("meshTargetResolution"));
        check(button("meshTargetCheck")->width()>=button("meshTargetCheck")->sizeHint().width(),"08 the check button shows its whole label");
        check(measure(1,QString::number(count+1),"100000")["cause"]=="resolution","08 one vertex short is incomplete");
        r=measure(0,"0.2",QString::number(4*facets-1));
        check(r["energy"].toObject()["result"]=="pass"&&r["outcome"]=="incomplete"&&r["cause"]=="facet_cap"&&label("meshTargetNotice")=="Incomplete. Refining again would exceed the facet cap.","08 hard cap is incomplete with converged energy");
        check(label("meshTargetFacets")==QString("%1 of at most %2").arg(facets).arg(4*facets-1),"08 cap shown apart: "+label("meshTargetFacets"));
        // SE-FIT C5: the distribution of the same state, on bins that stay put.
        auto dist=[&](const char *when,const char *quantity){return meshTargetRecord(shell)[QLatin1String(when)].toObject()[QLatin1String(quantity)].toObject();};
        auto edgesOf=[](const QJsonObject &d){return d["bins"].toObject()["edges"].toArray();};
        auto counted=[&](const QJsonObject &d,const QString &elements,const QString &value){
            // The engine counts every bin again with its own selection.
            const auto e=edgesOf(d);const auto counts=d["bins"].toObject()["counts"].toArray();const QString path=directory+"/bins.txt";QFile::remove(path);
            QStringList parts;const auto n=[&](int i){return QString::number(e[i].toDouble(),'g',17);};
            for(int i=0;i+1<e.size();++i)parts<<QString("printf \"IND %d\\n\", sum(%1, %2 >= %3 and %2 %4 %5)").arg(elements,value,n(i),i+2==e.size()?"<=":"<",n(i+1));
            if(e.isEmpty()||!command("{ "+parts.join("; ")+" } >>> \""+QString(path).replace('\\','/')+"\""))return false;
            QFile f(path);if(!f.open(QIODevice::ReadOnly))return false;
            QStringList engineCounts,shownCounts;for(const auto &l:QString::fromUtf8(f.readAll()).split('\n'))if(l.trimmed().startsWith("IND "))engineCounts<<l.trimmed().mid(4);
            for(const auto &c:counts)shownCounts<<QString::number(c.toInt());
            log<<"bins "<<shownCounts.join(' ')<<" engine "<<engineCounts.join(' ')<<'\n';return engineCounts==shownCounts;
        };
        const auto firstEdges=dist("distribution","free_edge_length");
        check(firstEdges["total"]==firstEdges["selected"]&&firstEdges["total"].toInt()>0&&meshTargetRecord(shell)["distribution"].toObject()["current"].toBool(),"08 distribution is current and holds every free edge");
        check(label("meshDistributionSummary").startsWith("After: ")&&label("meshDistributionSummary").contains("Before: "),"08 before and after named: "+label("meshDistributionSummary"));
        shot("08-cap");
        check(counted(firstEdges,"edge","length")&&counted(dist("distribution","free_facet_area"),"facet","area"),"08 every bin equals the engine's selection");
        check(command("r")&&until([&]{return label("meshTargetNotice")=="The model changed after this check. Check again.";},5000)&&meshTargetRecord(shell)["stale"].toBool(),"08 a later refinement marks the check stale");
        check(!meshTargetRecord(shell)["distribution"].toObject()["current"].toBool()&&label("meshDistributionSummary").startsWith("Outdated: "),"08 the distribution is marked outdated");
        check(!button("meshDistributionFit")->isEnabled(),"08 bins cannot be fitted to an outdated check");
        shell.refreshDesignPanels();QTest::qWait(300);
        if(auto p=shell.findChild<QWidget *>("meshDistributionPlot")) {
            const auto l=shell.findChild<QLabel *>("meshDistributionSummary");
            check(p->height()==130&&l->y()>p->geometry().bottom(),QString("08 the summary is below the plot: %1 after %2").arg(l->y()).arg(p->geometry().bottom()));
            check(l->height()>=l->heightForWidth(l->width())&&l->geometry().bottom()<button("meshDistributionFit")->y(),QString("08 the summary is whole and clear of the button: %1 of %2 high, to %3, button from %4").arg(l->height()).arg(l->heightForWidth(l->width())).arg(l->geometry().bottom()).arg(button("meshDistributionFit")->y()));
        }
        shot("08-outdated");
        measure(0,"0.2","100000");
        const auto fine=dist("distribution","free_edge_length");
        check(edgesOf(fine)==edgesOf(firstEdges)&&edgesOf(dist("before","free_edge_length"))==edgesOf(firstEdges)&&dist("before","free_edge_length")["bins"]==firstEdges["bins"]&&fine["selected"].toInt()>firstEdges["selected"].toInt(),"08 the refined mesh uses the same bins and keeps the earlier counts");
        shot("08-compare");
        // Same energy and counts, another shape record: only the revision shows it.
        const auto settledAt=meshTargetRecord(shell)["distribution"].toObject()["state_revision"].toString();
        check(command("print total_energy")&&!meshTargetRecord(shell)["stale"].toBool(),"08 a report leaves the check current, measured at "+settledAt);
        const auto energyBefore=shell.publishedValues()["total_energy"].toString();
        check(command("fix vertex[1]")&&shell.publishedValues()["total_energy"].toString()==energyBefore&&meshTargetRecord(shell)["stale"].toBool()&&label("meshTargetNotice")=="A later command may have changed the model. Check again.","08 an edit that keeps the energy and counts still ends the check: "+label("meshTargetNotice"));
        check(command("unfix vertex[1]"),"vertex free again");
        measure(0,"0.2","100000");
        button("meshDistributionFit")->click();
        check(edgesOf(dist("distribution","free_edge_length"))!=edgesOf(firstEdges)&&edgesOf(dist("before","free_edge_length"))==edgesOf(dist("distribution","free_edge_length")),"08 fitted bins apply to both checks");
        field("meshTargetValue")->setText("abc");
        check(!button("meshTargetCheck")->isEnabled(),"08 an invalid target cannot start");
        check(command("set facet fixed"),"no free facets");
        r=measure(0,"0.2","100000");
        check(r["outcome"]=="unknown"&&r["cause"]=="empty_selection"&&label("meshTargetResolution")=="Unknown","08 empty selection is unknown");
        check(dist("distribution","free_edge_length")["total"].toInt()==0&&label("meshDistributionSummary").contains("0 edges"),"08 empty distribution: "+label("meshDistributionSummary"));
        shot("08-unknown");
        // An applied millimetre design: the target and actual use its unit.
        auto metric=d;
        metric.units.system="si";metric.units.length="mm";metric.fluids[0].density="1000";metric.fluids[1].tension="72";
        metric.gravity=decltype(metric.gravity)();metric.gravity.enabled=false;metric.acceleration=decltype(metric.acceleration)();metric.study.refinements=0;
        shell.applyDesignEdit(metric,"Millimetre design");
        QString saved;
        check(shell.saveDesign(directory+"/metric.fe",&saved)&&shell.runDesignAction("design.study_apply")&&until([&]{return shell.loadedDesignHash==shell.design.sha256Hex()&&shell.loadedDesignGeneration==engine.stateGeneration&&idle();},60000),"millimetre design applied "+saved);
        QTest::qWait(500);
        r=measure(0,"0.05","100000");
        const double scale=shell.generatedStudy?shell.generatedStudy->scales.L0*1000:0;
        const double model=r["resolution"].toObject()["actual"].toString().toDouble(),requested=r["resolution"].toObject()["requested"].toString().toDouble();
        log<<"L0 "<<scale<<" mm, actual "<<model<<" model lengths, "<<label("meshTargetResolution")<<", "<<r["reason"].toString()<<'\n';
        check(scale>0&&scale!=1&&std::abs(requested*scale-0.05)<1e-15&&label("meshTargetResolution")==QString("%1 mm > 0.05 mm").arg(model*scale,0,'g',4),"08 target and actual in millimetres");
        check(r["selection"].toObject()["free_facets"].toInt()>0&&r["energy"].toObject()["result"]=="pass","08 the gas surface against a one-sided wall is free");
        shot("08-mm");
        Theme::setOverride(std::nullopt);
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==5){
        // SE-FIT B4, screen 07: ten approved cases, Stop during case 5, a
        // changed include, Resume of 8-10 and a budget below the reserve.
        const auto root=directory+"/queue-project";
        QDir(root).removeRecursively();
        QDir().mkpath(root);
        QFile cube("fe/cube.fe");
        if(!check(cube.open(QIODevice::ReadOnly),"cube source"))return 1;
        const auto model=cube.readAll();
        auto put=[&](const QString &name,const QByteArray &bytes){QFile f(root+"/"+name);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
        bool made=true;
        for(const auto &tank:{"a","b","c"}){
            made=made&&put(QString("loads-%1.inc").arg(tank),QByteArray("PARAMETER load = 1 // ")+tank+"\n");
            made=made&&put(QString("tank-%1.fe").arg(tank),QByteArray("#include \"loads-")+tank+".inc\"\n"+model);
        }
        QJsonArray cases;
        for(int i=1;i<=10;++i){
            QJsonObject one{{"label",QString::number((i-1)%4*15)+QChar(0xb0)},{"commands",i==5?QString("r 4; g 400"):QString("g %1").arg(i)}};
            if(i==6||i==7)one["after"]=QString::number(i-1);else one["file"]=QString("tank-%1.fe").arg(i<5?"a":i==5?"b":"c");
            cases.append(one);
        }
        QString id;
        {
            Mcp::Policy access;access.addRoot(root,true);
            Mcp::EnginePool pool(engine.executablePath(),root,access);
            Mcp::SessionManager sessions(pool,access,root);
            id=Mcp::createCaseQueue(sessions,pool,{{"title","Tank 01"},{"cases",cases},{"time_s",60},{"on_failure","skip"},{"retry_once",true}}).structured["queue_id"].toString();
        }
        const auto file=root+"/runs/"+id+"/queue.json";
        if(!check(made&&!id.isEmpty()&&QFileInfo::exists(file),"queue saved"))return 1;
        auto mode=shell.findChild<QComboBox *>("designSweepMode");
        if(!check(mode&&mode->findText("Case queue")==5,"Case queue mode"))return 1;
        mode->setCurrentIndex(5);
        Q_EMIT mode->activated(5);
        QTest::qWait(400);
        auto table=shell.findChild<QTableWidget *>("caseQueueTable");
        auto report=shell.findChild<QWidget *>("caseQueueReport");
        auto resume=button("caseQueueResume"),stop=button("caseQueueStop"),review=button("caseQueueReview");
        auto policy=shell.findChild<QComboBox *>("caseQueueOnFailure");
        auto status=shell.findChild<QLabel *>("caseQueueStatus"),held=shell.findChild<QLabel *>("caseQueueHeld");
        if(!check(table&&report&&resume&&stop&&review&&policy&&status&&held,"queue controls"))return 1;
        check(!resume->isEnabled()&&!report->isVisible(),"07 nothing to resume before a queue is open");
        check(!openCaseQueue(shell,root+"/tank-a.fe").isEmpty(),"07 another file is refused");
        check(openCaseQueue(shell,file).isEmpty(),"07 queue opened");
        QTest::qWait(500);
        check(report->isVisible()&&table->rowCount()==10&&resume->isEnabled()&&resume->text()=="Resume 10 cases"&&policy->currentText()=="Retry once, then skip","07 ten ready cases and the saved policy");
        const auto revision=engine.stateRevision;
        auto until=[&](auto ready,int limit){QElapsedTimer clock;clock.start();while(!ready()&&clock.elapsed()<limit)QTest::qWait(50);return ready();};
        auto record=[&]{return caseQueueRecord(shell);};
        resume->click();
        check(until([&]{return QFileInfo::exists(root+"/runs/"+id+"/attempt-5-1.json");},60000),"07 case 5 started");
        QTest::qWait(300);
        check(stop->isVisible()&&!resume->isVisible()&&!review->isEnabled(),"07 Stop replaces Resume while a queue runs");
        // SE-FIT B5: the live row, stage, elapsed time, last progress and the
        // estimate, which exists because the queue has a known number of cases.
        auto cell=[&](int row,int column){return table->item(row,column)->text();};
        check(until([&]{return cell(4,5)=="Attempt 1: solving";},10000),"07 live row shows attempt and stage: "+cell(4,5));
        check(cell(7,5)=="Waiting"&&cell(0,5)=="Keep result","07 later cases wait while a case runs");
        QTest::qWait(1300);
        const auto live=status->text();
        check(live.contains("Case 5, attempt 1: solving")&&live.contains("Elapsed: ")&&live.contains("Last progress: ")&&live.contains("Estimated time left: about ")&&!live.contains('%'),"07 live status: "+live);
        check(status->height()>=status->heightForWidth(status->width()),"07 live status is not clipped");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/07-live.png"),"live capture");
        stop->click();
        check(until([&]{return !record()["running"].toBool();},30000),"07 Stop ends the queue");
        QTest::qWait(400);
        const auto ended=status->text();
        check(ended.contains("Stopped.")&&ended.contains("Elapsed: ")&&!ended.contains("Last progress")&&!ended.contains("left"),"07 stopped status: "+ended);
        check(cell(4,5)=="Stopped, resume"&&cell(5,5)=="Resume","07 the stopped row reads Stopped: "+cell(4,5));
        check(openCaseQueue(shell,file).isEmpty(),"07 reopened after Stop");
        QTest::qWait(400);
        check(cell(4,5)=="Stopped, resume"&&record()["check"].toObject()["rows"].toArray()[4].toObject()["last_attempt"]=="cancelled"&&!status->text().contains("Elapsed"),"07 the stopped row stays Stopped after reopen");
        check(record()["check"].toObject()["completed"]==4&&resume->text()=="Resume 6 cases"&&!QFileInfo::exists(root+"/runs/"+id+"/attempt-6-1.json"),"07 four results kept, six can resume");
        auto frozen=[&]{
            QMap<QString,QString> files;
            const auto runs=root+"/runs/";
            for(int i=1;i<=4;++i){
                const auto receipt=runs+id+QString("/case-%1.json").arg(i);
                QFile f(receipt);
                if(!f.open(QIODevice::ReadOnly))return QMap<QString,QString>{};
                QStringList paths{receipt};
                const QDir run(runs+QJsonDocument::fromJson(f.readAll()).object()["run_id"].toString());
                for(const auto &name:run.entryList(QDir::Files))paths<<run.filePath(name);
                for(const auto &path:paths){
                    QFile one(path);
                    if(!one.open(QIODevice::ReadOnly))return QMap<QString,QString>{};
                    files[path]=QString::fromLatin1(QCryptographicHash::hash(one.readAll(),QCryptographicHash::Sha256).toHex())+" "+QFileInfo(path).lastModified().toString(Qt::ISODateWithMs);
                }
            }
            return files;
        };
        const auto before=frozen();
        put("loads-b.inc","PARAMETER load = 2 // b\n");
        table->selectRow(0);
        review->click();
        QTest::qWait(300);
        check(cell(4,4)=="Changed include"&&cell(4,5)=="Stopped, hold"&&cell(5,4)=="Blocked predecessor"&&cell(6,5)=="Hold"&&cell(7,5)=="Resume"&&cell(0,5)=="Keep result","07 case 5 held with 6 and 7");
        check(table->currentRow()==4&&resume->text()=="Resume 3 cases"&&held->text().contains("Cases 6 and 7 depend on it"),"07 Review selects the held case");
        QStringList facts;
        bool clipped=false;
        for(auto label:shell.findChildren<QLabel *>("caseQueueFact")){facts<<label->text();clipped=clipped||label->height()<label->fontMetrics().height()||label->width()<label->fontMetrics().horizontalAdvance(label->text());}
        check(!clipped,"07 preflight values are not clipped");
        check(facts.contains("Changed")&&facts.count("Verified")==3,"07 preflight names the changed include: "+facts.join(" | "));
        for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light})for(auto size:{client,QSize(1280,800),QSize(1000,768)}){
            Theme::setOverride(scheme);Theme::apply(*qApp);
            shell.setFixedSize(size);
            QTest::qWait(500);
            const QString tag=QString("07-queue-%1-%2").arg(scheme==Theme::Scheme::Dark?"dark":"light").arg(size.width());
            check(QRegion(resume->rect()).subtracted(resume->visibleRegion()).isEmpty()&&shell.screen()->grabWindow(shell.winId()).save(directory+"/"+tag+".png"),tag+" Resume visible");
        }
        shell.setFixedSize(client);
        QTest::qWait(300);
        resume->click();
        QTest::qWait(300);
        check(until([&]{return !record()["running"].toBool();},60000),"07 three cases finish");
        QTest::qWait(400);
        const auto after=record()["check"].toObject();
        check(after["completed"]==7&&after["held"]==3&&!resume->isEnabled()&&!QFileInfo::exists(root+"/runs/"+id+"/attempt-5-2.json")&&QFileInfo::exists(root+"/runs/"+id+"/case-10.json"),"07 only 8 to 10 ran");
        check(!before.isEmpty()&&frozen()==before,"07 the four completed results keep their hashes and times");
        check(engine.stateRevision==revision,"07 the live model is unchanged");
        // Use up the project time, then restore the include: ready, but refused.
        put("loads-b.inc","PARAMETER load = 1 // b\n");
        QString why;
        check(Mcp::RunStore(root).appendUsage("fixture","fixture",1e8,&why)&&openCaseQueue(shell,file).isEmpty(),"07 reopened without time left "+why);
        QTest::qWait(500);
        check(resume->text()=="Resume 3 cases"&&!resume->isEnabled()&&status->text().contains("Not enough time"),"07 Resume is disabled below the reserve: "+status->text());
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/07-budget.png"),"budget capture");
        mode->setCurrentIndex(4);
        Q_EMIT mode->activated(4);
        QTest::qWait(400);
        check(!report->isVisible(),"07 the table closes with the mode");
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==4){
        // SE-FIT B3: a real family gap after two lost workers, then an explicit
        // cold branch. Same coarse tank as check-predict.py.
        auto coarse=d;
        coarse.study.refinements=0;coarse.study.conjugateGradient=true;coarse.study.tolerance="1e-6";
        for(auto &f:coarse.features)if(f.id=="gas")f.dims["radius"]="0.7";
        shell.applyDesignEdit(coarse,"Coarse family");
        shell.runDesignAction("design.limit_search");
        QTest::qWait(600);
        auto scope=shell.findChild<QComboBox *>("limit_scope"),policy=shell.findChild<QComboBox *>("limit_family_on_failure");
        auto retry=shell.findChild<QCheckBox *>("limit_retries");
        if(!check(scope&&policy&&retry,"failure policy controls"))return 1;
        check(retry->isVisible()&&!policy->isVisible(),"a single search keeps the retry check box");
        scope->setCurrentIndex(scope->findData("family"));
        policy->setCurrentIndex(policy->findText("Retry once, then skip"));
        set("lower","1");set("upper","9");set("width","4");set("plane","0.8");set("tolerance","0.0001");
        set("family_angles","0, 10");set("silence_s","150");set("attempt_s","200");
        QTest::qWait(600);
        check(policy->isVisible()&&!retry->isVisible(),"07 a family shows one failure choice");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/07-policy.png"),"policy capture");
        auto run=button("limitRun"),stop=button("limitStop");
        if(!check(run&&run->isEnabled(),"family enabled"))return 1;
        run->click();
        QElapsedTimer clock;
        // The first case is forward 0 deg. Lose both workers of its first probe.
        qint64 last=0;
        for(int i=0;i<2;++i){
            Engine *worker=nullptr;
            clock.start();
            while(clock.elapsed()<60000&&!(worker&&worker->childProcessId()>0&&worker->childProcessId()!=last)){
                QTest::qWait(50);
                worker=limitSearchVerificationWorker(shell);
            }
            if(!check(worker&&worker!=&engine&&worker->childProcessId()!=last,"private worker "+QString::number(i+1)))return 1;
            last=worker->childProcessId();
            worker->terminateOwnedProcess("Verification loss "+QString::number(i+1));
        }
        auto finish=[&](int limit){
            clock.start();
            while(limitFamilyRecord(shell)["running"].toBool()&&clock.elapsed()<limit)QTest::qWait(200);
            QTest::qWait(600);
            return limitFamilyRecord(shell)["result"].toObject();
        };
        const auto first=finish(300000);
        const auto rows=first["rows"].toArray();
        auto cell=[&rows](int i,const char *key){return rows.at(i).toObject().value(QLatin1String(key));};
        for(const auto &v:rows)log<<v.toObject()["case"].toString()<<" "<<v.toObject()["status"].toString()<<" "<<v.toObject()["branch"].toString()<<" "<<v.toObject()["reason"].toString()<<'\n';
        if(!check(rows.size()==4&&cell(0,"status")=="unresolved"&&cell(0,"lower").isNull()&&cell(1,"status")=="done"
              &&cell(1,"branch")=="cold-1"&&cell(2,"status")=="done"&&cell(3,"status")=="done"
              &&cell(2,"branch")=="cold-0","06 gap kept, next case on its own branch, reverse complete"))return 1;
        auto view=shell.findChild<QTableView *>("limitFamilyResults");
        auto failures=shell.findChild<QComboBox *>("limitFamilyFailures");
        auto gap=shell.findChild<QLabel *>("limitGapStatus");
        auto branch=button("limitColdBranch");
        if(!check(view&&failures&&gap&&branch,"gap controls"))return 1;
        view->selectRow(1);
        QTest::qWait(400);
        check(!branch->isVisible(),"06 no cold branch from a qualified case");
        view->selectRow(0);
        QTest::qWait(400);
        check(failures->isVisible()&&failures->count()==2,"06 both failed attempts have logs");
        check(branch->isVisible()&&branch->isEnabled()&&branch->toolTip().contains("1 case ")&&branch->toolTip().contains("cold-2"),
              "06 cold branch names its scope ("+branch->toolTip()+")");
        for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light})for(auto size:{QSize(1000,768),client}){
            Theme::setOverride(scheme);Theme::apply(*qApp);
            shell.setFixedSize(size);
            QTest::qWait(450);
            if(auto area=qobject_cast<QScrollArea *>(shell.designStudyDock->widget()))area->ensureWidgetVisible(branch);
            QTest::qWait(150);
            const QString tag=QString("06-gap-%1-%2").arg(scheme==Theme::Scheme::Dark?"dark":"light").arg(size.width());
            check(QRegion(branch->rect()).subtracted(branch->visibleRegion()).isEmpty()
                  &&shell.screen()->grabWindow(shell.winId()).save(directory+"/"+tag+".png"),tag+" cold branch visible");
        }
        const auto revision=engine.stateRevision;
        branch->click();
        QTest::qWait(500);
        check(limitFamilyRecord(shell)["running"].toBool()&&stop->isEnabled(),"06 cold branch runs as a new family");
        const auto second=finish(200000);
        const auto parent=second["parent"].toObject();
        const auto made=second["rows"].toArray();
        check(made.size()==1&&made.first().toObject()["status"]=="done"&&made.first().toObject()["branch"]=="cold-2"&&parent["family_id"]==first["family_id"]
              &&parent["case"]==cell(0,"case")&&parent["attempts"]==cell(0,"attempts"),"06 branch qualified and records its parent");
        check(gap->isVisible()&&gap->text().contains(first["family_id"].toString()),"06 branch shows where it came from");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/06-branch.png"),"branch capture");
        auto history=shell.findChild<QComboBox *>("limitFamilyHistory");
        if(history)history->setCurrentIndex(history->findData(first["family_id"].toString()));
        QTest::qWait(450);
        check(limitFamilyRecord(shell)["result"].toObject()["rows"].toArray()==rows&&engine.stateRevision==revision,
              "06 the first family keeps its gap; the live model is unchanged");
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==3){
        // SE-FIT A2: one runtime parameter search from the form to Results. The
        // parameter is the bubble radius, so every probe regenerates the sphere.
        auto coarse=d;
        coarse.study.refinements=0;
        coarse.parameters.append({"size","bubble_r","0.4",true});
        for(auto &f:coarse.features)if(f.id=="gas")f.dims["radius"]="bubble_r";
        shell.applyDesignEdit(coarse,"Coarse runtime search");
        shell.runDesignAction("design.limit_search");
        QTest::qWait(600);
        auto parameter=shell.findChild<QComboBox *>("limit_parameter"),unit=shell.findChild<QComboBox *>("limit_runtime_unit");
        if(!check(parameter&&unit,"runtime controls"))return 1;
        parameter->setCurrentIndex(parameter->findData("runtime_parameter"));
        unit->setCurrentIndex(unit->findData("L0"));
        set("legal_lower","0.1");set("legal_upper","0.6");
        set("lower","0.36");set("upper","0.44");set("width","0.02");set("plane","0.381");set("tolerance","0.0001");
        QTest::qWait(500);
        if(!check(button("limitRun")->isEnabled(),"runtime job enabled"))return 1;
        button("limitRun")->click();
        auto attempts=shell.findChild<QTableWidget *>("limitAttempts");
        QElapsedTimer clock;clock.start();
        while(clock.elapsed()<60000&&attempts&&attempts->rowCount()<2)QTest::qWait(100);
        check(attempts&&attempts->rowCount()==2&&attempts->horizontalHeaderItem(1)->text()=="bubble_r (L0)","live attempts name the parameter and unit");
        while(clock.elapsed()<300000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
        const auto result=limitSearchEvidence(shell);
        const auto b=result["bracket"].toObject();
        const double low=b["lower"].toString().toDouble(),high=b["upper"].toString().toDouble();
        log<<"job "<<result["state"].toString()<<" "<<result["reason"].toString()<<" "<<result["error"].toString()<<" ["<<low<<", "<<high<<"]\n";
        if(!check(result["qualified"].toBool()&&result["parameter"]=="runtime_parameter"&&low>=0.36&&high<=0.44&&high>low&&high-low<=0.02,"runtime search from the form is qualified"))return 1;
        shell.setProperty("limitReportOpen",true);
        shell.fluidResultsTab=0;
        shell.showDesignPanel("Results");
        QTest::qWait(800);
        auto probes=shell.findChild<QTableWidget *>("limitProbes");
        auto interval=shell.findChild<QWidget *>("limitInterval");
        check(probes&&probes->horizontalHeaderItem(1)->text()=="bubble_r (L0)"&&probes->rowCount()==result["probes"].toArray().size(),"Results lists the parameter");
        check(interval&&interval->isVisible()&&interval->accessibleName()=="Final interval / bubble_r (L0)","Results interval names the parameter");
        const auto csv=limitSearchCsv(shell).split('\n');
        check(csv[0].startsWith("search_id,attempt_id,probe,bubble_r (L0),")&&csv.size()==result["probes"].toArray().size()+2
              &&!csv[1].section(',',3,3).isEmpty(),"CSV names and lists the parameter");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/runtime-results.png"),"runtime Results capture");
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==2){
        // SE-FIT A2: one gas volume search from the form to Results, without
        // refinement so that each private solve is short.
        auto coarse=d;
        coarse.study.refinements=0;
        shell.applyDesignEdit(coarse,"Coarse volume search");
        shell.runDesignAction("design.limit_search");
        QTest::qWait(600);
        auto parameter=shell.findChild<QComboBox *>("limit_parameter");
        if(!check(parameter,"parameter control"))return 1;
        parameter->setCurrentIndex(parameter->findData("gas_volume"));
        set("lower","0.2");set("upper","0.35");set("width","0.05");set("plane","0.381");set("tolerance","0.0001");
        QTest::qWait(500);
        if(!check(button("limitRun")->isEnabled(),"volume job enabled"))return 1;
        button("limitRun")->click();
        auto attempts=shell.findChild<QTableWidget *>("limitAttempts");
        auto live=shell.findChild<QWidget *>("limitLiveGraphic");
        QElapsedTimer clock;clock.start();
        while(clock.elapsed()<60000&&attempts&&attempts->rowCount()<2)QTest::qWait(100);
        check(attempts&&attempts->rowCount()==2&&attempts->horizontalHeaderItem(1)->text()=="Gas volume (L0^3)"
              &&QSet<double>{attempts->item(0,1)->text().toDouble(),attempts->item(1,1)->text().toDouble()}==QSet<double>{0.2,0.35},
              "live attempts list requested volumes");
        check(live&&live->accessibleName()=="Supported interval / gas volume (L0^3)","live interval names gas volume");
        while(clock.elapsed()<300000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
        const auto result=limitSearchEvidence(shell);
        const auto b=result["bracket"].toObject();
        const double low=b["lower"].toString().toDouble(),high=b["upper"].toString().toDouble();
        log<<"job "<<result["state"].toString()<<" "<<result["reason"].toString()<<" "<<result["error"].toString()<<" ["<<low<<", "<<high<<"]\n";
        if(!check(result["qualified"].toBool()&&result["parameter"]=="gas_volume"&&low>=0.2&&high<=0.35&&high>low&&high-low<=0.05,"volume search from the form is qualified"))return 1;
        shell.setProperty("limitReportOpen",true);
        shell.fluidResultsTab=0;
        shell.showDesignPanel("Results");
        QTest::qWait(800);
        auto probes=shell.findChild<QTableWidget *>("limitProbes");
        auto interval=shell.findChild<QWidget *>("limitInterval");
        check(probes&&probes->horizontalHeaderItem(1)->text()=="Gas volume (L0^3)"&&probes->rowCount()==result["probes"].toArray().size(),"Results lists gas volumes");
        check(interval&&interval->isVisible()&&interval->accessibleName()=="Final interval / gas volume (L0^3)","Results interval names gas volume");
        const auto csv=limitSearchCsv(shell).split('\n');
        check(csv[0].startsWith("search_id,attempt_id,probe,gas_volume,")&&csv.size()==result["probes"].toArray().size()+2
              &&!csv[1].section(',',3,3).isEmpty(),"CSV names and lists gas volumes");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/volume-results.png"),"volume Results capture");
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    set("lower","-1");set("upper","1");set("width","0.0625");set("plane","nan");set("tolerance","0.001");
    QTest::qWait(450);
    check(!button("limitRun")->isEnabled(),"nonfinite plane rejected");
    auto preview=[&]{return shell.viewport->property("limitPreview").toMap();};
    check(preview().isEmpty(),"nonfinite plane clears preview input");
    set("plane","-0.413");
    QTest::qWait(450);
    check(preview().value("coordinate").toDouble()==-0.413,"negative plane retains sign in preview input");
    set("plane","0.413");
    QTest::qWait(450);
    capture("01");
    {
        // Reference 01: Copy as JSON and Run are pinned at the dock foot, out
        // of the scrolling form, and stay in view at either scroll end.
        auto scroll=shell.designStudyDock?qobject_cast<QScrollArea *>(shell.designStudyDock->widget()):nullptr;
        auto copy=button("limitCopySpec"),run=button("limitRun");
        auto inView=[&](QPushButton *b){
            return b&&b->isVisible()&&b->visibleRegion().contains(b->rect().adjusted(2,2,-2,-2))
                &&shell.childAt(b->mapTo(&shell,b->rect().center()))==b;
        };
        bool pinned=scroll&&copy&&run&&!scroll->viewport()->isAncestorOf(run)&&!scroll->viewport()->isAncestorOf(copy)
            &&scroll->isAncestorOf(run)&&run->mapTo(scroll,QPoint(0,0)).y()>=scroll->viewport()->geometry().bottom()
            &&copy->geometry().right()<run->geometry().left();
        if(pinned){
            auto bar=scroll->verticalScrollBar();
            const int saved=bar->value();
            for(int value:{bar->minimum(),bar->maximum()}){
                bar->setValue(value);
                QTest::qWait(50);
                pinned=pinned&&inView(copy)&&inView(run);
            }
            bar->setValue(saved);
            QTest::qWait(50);
        }
        check(pinned,"01 Copy as JSON and Run pinned at the Study dock foot");
        if(copy&&copy->isEnabled()){
            auto clipboard=QGuiApplication::clipboard();
            const auto saved=clipboard->text();
            const auto spec=QJsonDocument::fromJson(Verify::copiedText([&] { copy->click(); }).toUtf8()).object();
            clipboard->setText(saved);
            check(spec["design"].toObject()==shell.design.toJson()&&spec["gas"]==QJsonValue("gas")
                  &&spec["plane"].toDouble()==0.413&&spec["bracket"].toArray().size()==2,
                  "01 Copy as JSON gives the job specification");
        } else check(false,"01 Copy as JSON enabled for a valid setup");
    }
    {
        // Screen 04 (A3 A4 A5): family setup and its preview, before any engine starts.
        auto scope=shell.findChild<QComboBox *>("limit_scope");
        auto familyBox=shell.findChild<QWidget *>("limitFamilySetup");
        auto note=shell.findChild<QLabel *>("limitFamilyPreview");
        auto run=button("limitRun");
        check(scope&&familyBox&&note&&run&&!familyBox->isVisible()&&run->text()=="Run search","04 family setup hidden for a single search");
        if(scope&&familyBox&&note&&run){
            scope->setCurrentIndex(scope->findData("family"));
            set("family_angles","0, 15, 30, 45, 60, 75, 90");
            QTest::qWait(450);
            check(familyBox->isVisible()&&run->text()=="Run family"&&note->text().startsWith("14 searches")&&note->text().contains("2 cold starts"),
                  "04 preview: 14 independent trace positions and two cold starts ("+note->text()+")");
            {
                const auto &tk=Theme::tokens(Theme::current());
                check(note->styleSheet().contains("solid "+tk.accent.name())&&!note->styleSheet().contains("solid "+tk.finish.name()),
                      "04 preview callout uses the accent bar, not the success tone");
                // Gap (c): units sit in the values, not in the row labels.
                QStringList bad;
                for(auto [key,unit]:{std::pair{"span_absolute","L0"},{"span_relative","%"},{"span_floor","L0"},{"family_total_min","min"}}) {
                    auto e=shell.findChild<QLineEdit *>(QString("limit_")+key);
                    auto u=e?e->findChild<QLabel *>("unit"):nullptr;
                    if(!u||u->text()!=unit||!u->isVisible()||e->textMargins().right()<u->width())bad<<key;
                }
                for(auto l:familyBox->findChildren<QLabel *>())
                    if(l->text().endsWith("(L0)")||l->text().endsWith("(%)")||l->text().endsWith("(min)"))bad<<l->text();
                check(bad.isEmpty(),"04 span and time units shown in the values, not the labels ("+bad.join(", ")+")");
            }
            set("span_relative","10");set("span_floor","0");
            QTest::qWait(450);
            check(note->text().contains("span floor must be positive")&&!run->isEnabled(),"04 invalid scale floor refused before launch ("+note->text()+")");
            set("span_floor","0.1");set("family_total_min","1e9");
            QTest::qWait(450);
            check(note->text().contains("exceeds the project budget")&&!run->isEnabled(),"04 total time over the job budget refused before launch ("+note->text()+")");
            set("family_total_min","60");
            QTest::qWait(450);
            auto copy=button("limitCopySpec");
            if(copy&&copy->isEnabled()){
                auto clipboard=QGuiApplication::clipboard();
                const auto saved=clipboard->text();
                const auto spec=QJsonDocument::fromJson(Verify::copiedText([&] { copy->click(); }).toUtf8()).object();
                clipboard->setText(saved);
                check(spec["angles"].toArray().size()==7&&spec["traces"]=="both"&&spec["predict"].toBool()&&spec["span_relative"].toDouble()==0.1
                      &&spec["span_floor"].toDouble()==0.1&&spec["total_s"].toDouble()==3600&&spec["design"].toObject()==shell.design.toJson(),
                      "04 Copy as JSON gives the limit_family_find arguments");
            } else check(false,"04 Copy as JSON enabled for a valid family");
            capture("04");
            auto angles=shell.findChild<QLineEdit *>("limit_family_angles");
            check(angles&&angles->accessibleName()==QString("Orientation (")+QChar(0x00B0)+")",
                  "04 orientation label carries the degree sign");
            // Run family starts the real limit_family_find job; Stop cancels it
            // during the first window and the family ends cancelled, not done.
            // Exceed the 20-row inline limit so the panel must reload family.json.
            set("family_angles","0, 9, 18, 27, 36, 45, 54, 63, 72, 81, 90");
            auto stop=button("limitStop");
            check(run->isEnabled()&&stop&&!stop->isEnabled(),"04 Run family enabled when the preview is ready");
            if(run->isEnabled()&&stop){
                run->click();
                QTest::qWait(400);
                const bool started=limitFamilyRecord(shell)["running"].toBool()&&stop->isEnabled()&&!run->isVisible();
                check(started,"04 Run family starts a family job ("+limitFamilyRecord(shell)["status"].toString()+")");
                if(started)stop->click();
                QElapsedTimer waited;waited.start();
                while(limitFamilyRecord(shell)["running"].toBool()&&waited.elapsed()<120000)QTest::qWait(200);
                QTest::qWait(400);
                const auto record=limitFamilyRecord(shell);
                const auto r=record["result"].toObject();
                auto view=shell.findChild<QTableView *>("limitFamilyResults");
                const auto rows=r["rows"].toArray();
                bool loaded=r["rows_in_file"].toBool()&&rows.size()==22;
                for(int i=0;loaded&&i<22;++i)
                    loaded=rows.at(i)["angle"].toString()==QString::number(9*(i<11?i:21-i))
                        &&rows.at(i)["trace"].toString()==(i<11?"forward":"reverse");
                check(loaded,"05 family.json reload restores all 22 scheduled angles in trace order");
                bool selected=view&&view->isVisible()&&view->editTriggers()==QAbstractItemView::NoEditTriggers
                    &&rows.size()>1&&view->model()&&view->model()->rowCount()==rows.size();
                if(selected){
                    view->selectRow(1);
                    QTest::qWait(450);
                    selected=view->selectionModel()->selectedRows().size()==1
                        &&view->currentIndex().data(Qt::UserRole).toJsonObject()==rows.at(1).toObject();
                }
                auto compare=shell.findChild<QPushButton *>("limitCompareTraces");
                bool restored=false;
                if(selected&&compare){
                    compare->click();
                    const bool closed=!view->isVisible();
                    compare->click();
                    restored=closed&&view->isVisible()&&view->currentIndex().data(Qt::UserRole).toJsonObject()==rows.at(1).toObject();
                }
                check(restored,"05 Compare traces returns to viewport and restores selected case");
                check(selected,"05 read-only family selection retains source row across refresh ("+QString::number(rows.size())+" rows)");
                auto eventLabel=shell.findChild<QLabel *>("limitFamilyEvent");
                check(eventLabel&&eventLabel->isVisible()&&!r["event_definition"].toString().isEmpty()
                      &&eventLabel->toolTip()=="Event: "+r["event_definition"].toString(),
                      "05 plot names the recorded event ("+r["event_definition"].toString()+")");
                auto previewCsv=shell.findChild<QPushButton *>("limitFamilyPreviewCsv");
                auto saveCsv=shell.findChild<QPushButton *>("limitFamilyExportCsv");
                auto csvView=shell.findChild<QPlainTextEdit *>("limitFamilyCsv");
                QFile artifact(QUrl(r["csv"].toString()).toLocalFile());
                if(previewCsv)previewCsv->click();
                check(selected&&csvView&&csvView->isVisible()&&csvView->isReadOnly()
                      &&saveCsv&&saveCsv->isVisible()&&saveCsv->isEnabled()
                      &&artifact.open(QIODevice::ReadOnly)&&artifact.size()>0
                      &&csvView->toPlainText()==QString::fromUtf8(artifact.readAll()).replace("\r\n","\n")
                      &&view->currentIndex().row()==1,"05 preview complete cancelled family CSV without changing selection");
                if(previewCsv)previewCsv->click();
                auto evidence=shell.findChild<QPlainTextEdit *>("limitFamilyEvidence");
                bool exact=selected&&evidence&&evidence->isReadOnly();
                if(exact){
                    auto matches=[&](int i){
                        return evidence->isVisible()&&QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==rows.at(i).toObject();
                    };
                    const int last=int(rows.size())-1;
                    exact=matches(1)&&rows.at(1)["trace"]!=rows.at(last)["trace"];
                    view->selectRow(last);
                    exact=exact&&matches(last);
                    auto plot=shell.findChild<QWidget *>("limitFamilyPlot");
                    bool linked=plot&&plot->isVisible()&&plot->focusPolicy()==Qt::StrongFocus;
                    if(linked){
                        QKeyEvent key(QEvent::KeyPress,Qt::Key_Left,Qt::NoModifier);
                        QApplication::sendEvent(plot,&key);
                        linked=matches(last-1)&&view->currentIndex().row()==last-1;
                    }
                    check(linked,"05 plot keyboard follows table selection and updates evidence");
                    view->clearSelection();
                    exact=exact&&evidence->toPlainText().isEmpty();
                }
                check(exact,"05 selected evidence follows both traces exactly and clears on deselection");
                check(started&&!record["running"].toBool()&&r["job_state"]=="cancelled"&&run->isVisible()&&run->isEnabled()&&!stop->isEnabled(),
                      "04 Stop cancels the family job and restores Run family ("+r["job_state"].toString()+", "+r["reason"].toString()+")");
                // Presentation fixture only. Keep the real job and family.json untouched.
                auto table=view?dynamic_cast<Fluid::LimitFamilyTable *>(view->model()):nullptr;
                auto chart=shell.findChild<QWidget *>("limitFamilyPlot");
                bool qualified=false;
                auto savePrediction=[](Mcp::RunStore &store,const QString &id,const QJsonObject &spec){
                    const auto parameter=spec["parameter"].toObject();
                    const auto low=parameter["lower"].toString();
                    QJsonArray probes,attempts;
                    for(QString bond:{low,parameter["upper"].toString()}){
                        attempts.append(QJsonObject{{"attempt_id",bond},{"status","completed"}});
                        probes.append(QJsonObject{{"attempt_id",bond},{"run_id","initial-"+bond},{"bond",bond},
                            {"side",bond==low?"below":"above"},{"delivery","accepted"},
                            {"convergence_known",true},{"converged",true}});
                    }
                    QJsonObject search{{"search_id",id},{"spec",spec},{"probes",probes},{"attempts",attempts}};
                    return store.writeArtifact(id,"limit-search.json",QJsonDocument(search).toJson());
                };
                if(table&&chart&&evidence){
                    QJsonArray sample;
                    for(int i=0;i<14;++i){
                        const bool reverse=i>=7;
                        const int step=reverse?13-i:i;
                        const int lo=10+step+(reverse?4:0);
                        const QString id="fixture-"+QString::number(i);
                        sample.append(QJsonObject{{"case",id},{"geometry","fixture"},{"angle",QString::number(step*15)},
                            {"trace",reverse?"reverse":"forward"},{"branch",reverse?"r":"f"},{"status","done"},
                            {"lower",QString::number(lo)},{"upper",QString::number(lo+1)},
                            {"lower_run",id+"-lo"},{"upper_run",id+"-hi"}});
                    }
                    table->setRows(sample);
                    view->selectRow(2);
                    const auto plain=chart->grab().toImage();
                    auto guideAt=[&](const QImage &image,int step){
                        const auto scale=image.devicePixelRatio();
                        const int x=qRound((66+(chart->width()-92)*step/6.)*scale);
                        for(int y=qRound(140*scale);y<qRound(162*scale);++y){
                            bool visible=false;
                            for(int dx=-2;dx<=2;++dx)
                                visible |= Theme::contrast(image.pixelColor(x+dx,y),image.pixelColor(x+10,y))>1.08;
                            if(!visible)return false;
                        }
                        return true;
                    };
                    view->selectRow(3);
                    const auto moved=chart->grab().toImage();
                    view->clearSelection();
                    const auto cleared=chart->grab().toImage();
                    check(guideAt(plain,2) && !guideAt(plain,3) && guideAt(moved,3)
                          && !guideAt(moved,2) && !guideAt(cleared,3),
                          "solid angle guide moves and clears independently of dashed spans");
                    view->selectRow(2);
                    auto flagged=sample.at(2).toObject();
                    flagged["span_step"]=QJsonObject{{"from_run","fixture-1-lo"},{"previous","2"},
                        {"change","1"},{"flags",QJsonArray{"absolute"}}};
                    sample[2]=flagged;
                    table->setRows(sample);
                    auto warning=shell.findChild<QLabel *>("limitTraceWarning");
                    check(warning && warning->isVisible(),"05 disjoint traces show warning");
                    auto bounds=shell.findChild<QLabel *>("limitSelectedBounds");
                    auto showsBounds=[&](QString trace, QString lower, QString upper){
                        return bounds && bounds->isVisible() && bounds->text()==trace+" 30 deg | Bo (dimensionless)\nLower "+lower+"\nUpper "+upper;
                    };
                    auto pair=shell.findChild<QLabel *>("limitFlaggedPair");
                    auto fullyVisible=[](QLabel *label){
                        return label->isVisible() && (QRegion(label->rect())-label->visibleRegion()).isEmpty()
                            && label->height()>=label->heightForWidth(label->width());
                    };
                    view->selectRow(2);
                    check(showsBounds("forward","12   fixture-2-lo","13   fixture-2-hi"),"05 forward bound run IDs");
                    check(pair && pair->isVisible() && pair->text().contains("fixture-1-lo")
                          && pair->text().contains("fixture-2-hi") && pair->text().contains("absolute")
                          && view->currentIndex().row()==2,"05 inspect flagged pair without moving selection");
                    view->selectRow(11);
                    check(showsBounds("reverse","16   fixture-11-lo","17   fixture-11-hi"),"05 reverse bound run IDs");
                    check(pair && pair->isHidden(),"05 reverse selection clears flagged pair");
                    auto comparison=shell.findChild<QLabel *>("limitTraceComparison");
                    view->clearSelection();
                    check(comparison && comparison->isHidden() && comparison->text().isEmpty(),"05 deselection clears trace comparison");
                    {
                        auto touching=sample;
                        auto forward=touching.at(2).toObject();
                        auto reverse=touching.at(11).toObject();
                        forward["lower"]="12.00";
                        forward["upper"]="13.0";
                        reverse["lower"]="13.000";
                        reverse["upper"]="14.00";
                        touching[2]=forward;
                        touching[11]=reverse;
                        table->setRows(touching);
                        for(int row : {2,11}){
                            view->selectRow(row);
                            const QString tag=QString("05 touching row %1 ").arg(row);
                            check(comparison && comparison->isVisible()
                                  && comparison->text()==(row==2 ? "Overlap at 30 deg vs Reverse row 12 (done)\n> Forward f [12.00, 13.0]\nReverse r [13.000, 14.00]\nOther lower fixture-11-lo\nOther upper fixture-11-hi\nFlagged span change (absolute): 1"
                                                                     : "Overlap at 30 deg vs Forward row 3 (done)\nForward f [12.00, 13.0]\n> Reverse r [13.000, 14.00]\nOther lower fixture-2-lo\nOther upper fixture-2-hi"),
                                  tag+"preserves both saved intervals");
                            check(warning && warning->isVisible(),tag+"keeps disagreement at other angles visible");
                        }
                        reverse["case"]="fixture-extra";
                        reverse["branch"]="r2";
                        touching.append(reverse);
                        table->setRows(touching);
                        view->selectRow(2);
                        check(view->currentIndex().row()==2 && comparison && comparison->isHidden()
                              && comparison->text().isEmpty(),"05 ambiguous reverse clears selected comparison");
                        table->setRows(sample);
                    }
                    view->selectRow(11);
                    auto reverseFlagged=sample;
                    auto reverseRow=sample.at(11).toObject();
                    reverseRow["span_step"]=QJsonObject{{"from_run","fixture-10-lo"},{"previous","2"},
                        {"change","1"},{"flags",QJsonArray{"absolute"}}};
                    reverseFlagged[11]=reverseRow;
                    auto predicted=sample;
                    auto checkSource=[&](int index,QString source,QString expected){
                        auto item=sample.at(index).toObject();
                        QJsonObject decision{{"step","predicted"}};
                        if(!source.isEmpty())decision["source_case"]=source;
                        item["decisions"]=QJsonArray{decision,QJsonObject{{"step","fallback"}}};
                        predicted[index]=item;
                        table->setRows(predicted);
                        view->selectRow(index);
                        check(bounds && bounds->isVisible() && (expected.isEmpty()
                            ? !bounds->text().contains("Predicted from")
                            : bounds->text().contains("Predicted from "+expected+" deg")),
                            "05 prediction source "+item["trace"].toString()+" "+(source.isEmpty()?QString("legacy"):source));
                    };
                    checkSource(2,"fixture-1","15");
                    checkSource(11,"fixture-10","45");
                    checkSource(11,"fixture-1","");
                    checkSource(2,"","");
                    auto gap=sample;
                    gap[1]=QJsonObject{{"geometry","fixture"},{"trace","forward"},{"angle","15"},{"status","failed"}};
                    auto failed=gap.at(1).toObject();
                    failed["decisions"]=QJsonArray{
                        QJsonObject{{"step","predicted"},{"lower","2"},{"upper","3"}},
                        QJsonObject{{"step","fallback"},{"lower","-1"},{"upper","7"},{"reason","Endpoint side unavailable"}},
                        QJsonObject{{"step","unresolved"},{"reason","Cold search failed"}}};
                    gap[1]=failed;
                    table->setRows(gap);
                    view->selectRow(1);
                    check(bounds && bounds->isVisible() && bounds->text()=="forward 15 deg | Gap (failed)","05 gap replaces selected bounds");
                    auto fallbackNote=shell.findChild<QLabel *>("limitFallback");
                    check(fallbackNote && fallbackNote->isVisible() && fallbackNote->text().contains("[-1, 7]")
                          && fallbackNote->text().contains("Endpoint side unavailable") && view->currentIndex().row()==1,
                          "05 inspect cold fallback on unresolved row");
                    view->selectRow(2);
                    check(pair && pair->isHidden(),"05 no flagged pair across gap");
                    check(fallbackNote && fallbackNote->isHidden(),"05 clear fallback on selection change");
                    auto coincident=sample;
                    for(int i=0;i<7;++i){
                        auto reverse=sample.at(13-i).toObject();
                        for(auto key:{"lower","upper"}) reverse[key]=sample.at(i).toObject().value(key);
                        coincident[13-i]=reverse;
                    }
                    table->setRows(coincident);
                    check(warning && warning->isHidden(),"05 coincident traces clear warning");
                    table->setRows(sample);
                    qualified=true;
                    for(int index:{2,11}){
                        view->selectRow(index);
                        const auto image=chart->grab().toImage();
                        const auto row=sample.at(index).toObject();
                        const auto prefix=QDir(directory).filePath("05-fixture-"+row["trace"].toString());
                        qualified&=image.save(prefix+"-plot.png")&&view->grab().save(prefix+"-table.png")
                            &&evidence->grab().save(prefix+"-evidence.png")
                            &&QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==row
                            &&table->index(index,Fluid::LimitFamilyTable::Lower).data().toString()==(index==2?"12":"16")
                            &&(index!=2||image!=plain);
                    }
                    auto interrupted=sample;
                    interrupted[4]=QJsonObject{{"case","fixture-4"},{"geometry","fixture"},{"angle","60"},
                        {"trace","forward"},{"branch","f"},{"status","failed"},{"reason","Upper probe failed twice"}};
                    const auto fixtureCsv=[](const QJsonArray &cases){
                        std::vector<Limit::FamilyRow> records;
                        for(const auto &value:cases){
                            const auto row=value.toObject();
                            auto field=[&](QString key){return row[key].toString().toStdString();};
                            Limit::FamilyRow item;
                            item.geometry=field("geometry");
                            item.angle=row["angle"].toString().toDouble();
                            item.trace=field("trace");
                            item.branch=field("branch");
                            item.event="plane";
                            item.parameter="Bo";
                            item.parameterUnit="dimensionless";
                            item.status=field("status");
                            item.reason=field("reason");
                            if(item.status=="done"){
                                item.lo=row["lower"].toString().toDouble();
                                item.hi=row["upper"].toString().toDouble();
                                item.loRun=field("lower_run");
                                item.hiRun=field("upper_run");
                            }
                            for(const auto &ref:row["attempts"].toArray())item.attempts.push_back(ref.toString().toStdString());
                            records.push_back(item);
                        }
                        return QByteArray::fromStdString(Limit::familyCsv(records));
                    };
                    const auto combinedCsv=fixtureCsv(interrupted);
                    const QString forwardPair="Flagged span change (absolute): 1\n15 deg [11, 12]  fixture-1-lo / fixture-1-hi  to  30 deg [12, 13]  fixture-2-lo / fixture-2-hi";
                    const QString reversePair="Flagged span change (absolute): 1\n45 deg [17, 18]  fixture-10-lo / fixture-10-hi  to  30 deg [16, 17]  fixture-11-lo / fixture-11-hi";
                    const auto reverseRecord=recordLimitFamilyFixture(shell,reverseFlagged,fixtureCsv(reverseFlagged));
                    const auto combined=recordLimitFamilyFixture(shell,interrupted,combinedCsv);
                    auto chooser=shell.findChild<QComboBox *>("limitFamilyHistory");
                    QTest::qWait(450);
                    if(chooser)chooser->setCurrentIndex(chooser->findData(combined["family_id"].toString()));
                    QTest::qWait(450);
                    const auto points=Fluid::familyPlot(interrupted);
                    check(points.size()==14 && !points[4].bounds && points[4].previousRow==-1
                          && points[5].bounds && points[5].previousRow==-1 && points[6].previousRow==5
                          && points[9].bounds && points[9].angle==60 && points[9].previousRow==8
                          && points[10].previousRow==9,"05 forward gap at 60 breaks segment and retains reverse");
                    auto area=qobject_cast<QScrollArea *>(shell.designStudyDock->widget());
                    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}){
                        Theme::setOverride(scheme);
                        Theme::apply(*qApp);
                        for(auto size:{QSize(1000,768),QSize(1280,800),client}){
                            shell.setFixedSize(size);
                            QTest::qWait(350); // Allow the centre view to resize before measuring columns.
                            QImage forwardPlot;
                            if(size==QSize(1000,768)){
                                auto precise=sample;
                                for(int row:{2,11}){
                                    auto entry=precise.at(row).toObject();
                                    entry["lower"]=row==2?"12.123456789012345":"16.123456789012345";
                                    entry["upper"]=row==2?"13.987654321098765":"17.987654321098765";
                                    precise[row]=entry;
                                }
                                table->setRows(precise);
                                for(int row:{2,11}){
                                    view->selectRow(row);
                                    // Flush layout without letting a controller refresh replace the fixture.
                                    QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                    if(area && bounds)area->verticalScrollBar()->setValue(bounds->mapTo(area->widget(),QPoint()).y()-4);
                                    const QString tag=QString("05-precision-%1-%2")
                                        .arg(scheme==Theme::Scheme::Dark?"dark":"light").arg(row);
                                    const QString expected=QString("Disagreement at 30 deg vs %3\n%1Forward f [12.123456789012345, 13.987654321098765]\n%2Reverse r [16.123456789012345, 17.987654321098765]\nOther lower fixture-%4-lo\nOther upper fixture-%4-hi")
                                        .arg(row==2?"> ":"",row==11?"> ":"",row==2?"Reverse row 12 (done)":"Forward row 3 (done)").arg(row==2?11:2)+(row==2?"\nFlagged span change (absolute): 1":"");
                                    check(comparison && comparison->text()==expected
                                          && fullyVisible(comparison) && comparison->wordWrap()
                                          && comparison->height()>3*comparison->fontMetrics().lineSpacing(),
                                          tag+" exact wrapped intervals");
                                    for(QString name:{"limitFamilyLower","limitFamilyUpper"}){
                                        auto control=button(name);
                                        check(control && control->isVisible()
                                              && (QRegion(control->rect())-control->visibleRegion()).isEmpty(),
                                              tag+" visible "+name);
                                    }
                                    check(shell.designStudyDock->grab().save(directory+"/"+tag+".png"),
                                          tag+" Study capture");
                                }
                            }
                            table->setRows(interrupted);
                            for(int step:{2,11,-2,4,9}){
                                const int index=qAbs(step);
                                const bool atGap=index==4||index==9;
                                if(step<0){
                                    for(int target=10;target>=2;--target){
                                        QKeyEvent left(QEvent::KeyPress,Qt::Key_Left,Qt::NoModifier);
                                        QApplication::sendEvent(chart,&left);
                                        check(view->currentIndex().row()==target,
                                              QString("05 Left returns through row %1").arg(target));
                                    }
                                }else if(atGap){
                                    for(int target=view->currentIndex().row()+1;target<=index;++target){
                                        QKeyEvent right(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);
                                        QApplication::sendEvent(chart,&right);
                                        check(view->currentIndex().row()==target,
                                              QString("05 Right advances through row %1").arg(target));
                                    }
                                }else view->selectRow(index);
                                if(atGap && size.width()==1000){
                                    auto iface=QAccessible::queryAccessibleInterface(view);
                                    auto grid=iface?iface->tableInterface():nullptr;
                                    // Without an active accessibility client Qt skips model reset
                                    // notifications. Drop cached cells from the previous fixture.
                                    if(grid && !QAccessible::isActive()){
                                        QAccessibleTableModelChangeEvent reset(view,QAccessibleTableModelChangeEvent::ModelReset);
                                        grid->modelChange(&reset);
                                    }
                                    auto reason=grid?grid->cellAt(4,Fluid::LimitFamilyTable::Reason):nullptr;
                                    check((chart->focusPolicy()&Qt::TabFocus) && view->currentIndex().row()==index
                                          && reason && reason->text(QAccessible::Name)=="Upper probe failed twice",
                                          QString("05 compact keyboard row %1 exposes forward failure through accessible table").arg(index));
                                }
                                QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                view->scrollTo(view->currentIndex(),QAbstractItemView::PositionAtCenter);
                                if(area)area->verticalScrollBar()->setValue(evidence->mapTo(area->widget(),QPoint()).y());
                                const auto row=interrupted.at(index).toObject();
                                const auto tag=QString(step<0?"05-return-%1-%2-%3":atGap?"05-gap-%1-%2-%3":"05-fixture-%1-%2-%3").arg(row["trace"].toString(),
                                    scheme==Theme::Scheme::Dark?"dark":"light").arg(size.width());
                                auto jsonScroll=evidence->verticalScrollBar();
                                QTextCursor end(evidence->document());
                                end.movePosition(QTextCursor::End);
                                const auto visibleCursor=[&](const QTextCursor &cursor){
                                    return (QRegion(evidence->cursorRect(cursor))-evidence->viewport()->visibleRegion()).isEmpty();
                                };
                                if(size.width()==1000){
                                    // Inspect Tab traversal without activating the verification window.
                                    auto neighbor=[&](bool forward)->QWidget *{
                                        QWidget *w=evidence;
                                        for(;;){
                                            w=forward?w->nextInFocusChain():w->previousInFocusChain();
                                            if(w==evidence)return nullptr;
                                            if(w->isVisible() && w->isEnabled() && (w->focusPolicy()&Qt::TabFocus)
                                               && !w->focusProxy())return w;
                                        }
                                    };
                                    auto before=neighbor(false),after=neighbor(true);
                                    auto describe=[](QWidget *w){
                                        return w?QString("%1/%2").arg(w->metaObject()->className(),w->objectName()):QString("none");
                                    };
                                    log<<tag<<" JSON previous="<<describe(before)<<" next="<<describe(after)
                                       <<" readOnly="<<int(evidence->isReadOnly())
                                       <<" tabChangesFocus="<<int(evidence->tabChangesFocus())<<"\n";
                                    check((evidence->focusPolicy()&Qt::TabFocus)
                                          && (evidence->isReadOnly() || evidence->tabChangesFocus())
                                          && before && after && !evidence->isAncestorOf(before) && !evidence->isAncestorOf(after),
                                          tag+" JSON has external Tab stops in both directions");
                                    if(area){
                                        auto outer=area->verticalScrollBar();
                                        const int savedOuter=outer->value(),savedJson=jsonScroll->value();
                                        for(auto key:{Qt::Key_End,Qt::Key_Home}){
                                            outer->setValue(savedOuter);
                                            jsonScroll->setValue(key==Qt::Key_End?0:jsonScroll->maximum());
                                            const int before=jsonScroll->value();
                                            QKeyEvent press(QEvent::KeyPress,key,Qt::ControlModifier);
                                            QApplication::sendEvent(evidence,&press);
                                            log<<tag<<(key==Qt::Key_End?" Ctrl+End":" Ctrl+Home")
                                               <<" accepted="<<int(press.isAccepted())
                                               <<" visible="<<int(visibleCursor(key==Qt::Key_End?end:QTextCursor(evidence->document())))
                                               <<" JSON="<<before<<"->"<<jsonScroll->value()
                                               <<" Study="<<savedOuter<<"->"<<outer->value()<<'\n';
                                        }
                                        outer->setValue(savedOuter);
                                        jsonScroll->setValue(savedJson);
                                    }
                                    const auto navigate=[&](Qt::Key key,const QTextCursor &target){
                                        if(jsonScroll->maximum()==0)return visibleCursor(target);
                                        for(int line=0;line<=jsonScroll->maximum();++line){
                                            const int before=jsonScroll->value();
                                            QKeyEvent press(QEvent::KeyPress,key,Qt::NoModifier);
                                            QApplication::sendEvent(evidence,&press);
                                            if(jsonScroll->value()==before)break;
                                            if(visibleCursor(target))return true;
                                        }
                                        return false;
                                    };
                                    check(evidence->focusPolicy()&Qt::TabFocus,tag+" JSON accepts Tab focus");
                                    check(navigate(Qt::Key_Down,end),tag+" JSON end reachable with Down or already fits");
                                    check(navigate(Qt::Key_Up,QTextCursor(evidence->document())),
                                          tag+" JSON start reachable with Up or already fits");
                                }
                                jsonScroll->setValue(jsonScroll->maximum());
                                check(visibleCursor(end),tag+" JSON end reachable");
                                jsonScroll->setValue(jsonScroll->minimum());
                                // Leave a small margin above the summary for the capture.
                                if(area && bounds)area->verticalScrollBar()->setValue(bounds->mapTo(area->widget(),QPoint()).y()-4);
                                check(bounds && bounds->isVisible() && (QRegion(bounds->rect())-bounds->visibleRegion()).isEmpty()
                                      && visibleCursor(QTextCursor(evidence->document())),
                                      tag+" full bounds and JSON start visible");
                                if(index==2 && pair && bounds){
                                    check(pair->text()==forwardPair
                                          && fullyVisible(pair) && fullyVisible(bounds),
                                          tag+" flagged pair and bounds fully visible together");
                                }else check(pair && pair->isHidden() && index!=2,tag+" no stale flagged pair");
                                shell.repaint();
                                QApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);
                                if(!atGap && size.width()==1440){
                                    const auto plotImage=chart->grab().toImage();
                                    const auto background=plotImage.pixelColor(5,5);
                                    const int split=qRound(30*plotImage.devicePixelRatio());
                                    int legendPixels=0,tracePixels=0;
                                    for(int y=0;y<plotImage.height();++y)
                                        for(int x=0;x<plotImage.width();++x){
                                            const auto c=plotImage.pixelColor(x,y);
                                            if(c.hsvHue()<30 || c.hsvHue()>45 || c.hsvSaturation()<160)continue;
                                            if(y<split && Theme::contrast(c,background)>=4.5)++legendPixels;
                                            if(y>=split && Theme::contrast(c,background)>=3.0)++tracePixels;
                                        }
                                    check(legendPixels>=10 && tracePixels>=50,tag+" amber legend 4.5 and trace 3.0 contrast");
                                }
                                auto axis=chart->findChild<QLabel *>("limitFamilyAxis");
                                check(axis && axis->isVisible() && axis->text()=="Signed Bo: interval midpoints"
                                      && axis->width()>=axis->sizeHint().width()
                                      && axis->height()>=axis->sizeHint().height()
                                      && axis->x()>=10+chart->fontMetrics().horizontalAdvance(
                                          QStringLiteral("\u25cb Forward    \u25a1 Reverse    \u00d7 Gap"))
                                      && chart->rect().contains(axis->geometry()) && axis->geometry().bottom()<32,
                                      tag+" signed Bo midpoint key fits beside legend");
                                auto flag=chart->findChild<QLabel *>("limitFamilyFlag");
                                check(flag && flag->isVisible() && flag->text()=="Flagged span"
                                      && flag->width()>=flag->sizeHint().width()
                                      && flag->x()>=46+chart->fontMetrics().horizontalAdvance(
                                          QStringLiteral("\u25cb Forward    \u25a1 Reverse    \u00d7 Gap"))
                                      && axis && flag->geometry().right()+6<axis->x()
                                      && chart->rect().contains(flag->geometry()) && flag->geometry().bottom()<32,
                                      tag+" dashed flagged span key fits between legend and signed Bo");
                                const auto ticks=chart->grab().toImage();
                                const auto scale=ticks.devicePixelRatio();
                                bool readable=true;
                                for(int k=0;k<=6;++k){
                                    const int x=qRound((66+(chart->width()-92)*k/6.)*scale);
                                    int pixels=0;
                                    for(int xx=x-qRound(10*scale);xx<=x+qRound(10*scale);++xx)
                                        for(int yy=qRound(172*scale);yy<qRound(188*scale);++yy)
                                            if(Theme::contrast(ticks.pixelColor(xx,yy),ticks.pixelColor(qRound(4*scale),yy))>=3.0)++pixels;
                                    readable &= pixels>=5;
                                }
                                check(readable,tag+" seven orientation labels below markers");
                                auto gapLabel=chart->findChild<QLabel *>("limitGapLabel");
                                check(gapLabel && (atGap
                                      ? gapLabel->isVisible() && gapLabel->text()=="Forward gap at 60 deg"
                                        && gapLabel->y()>=188 && chart->rect().contains(gapLabel->geometry())
                                        && gapLabel->width()>=gapLabel->sizeHint().width()
                                      : gapLabel->isHidden()),tag+" gap label below both traces only at affected angle");
                                auto eventLabel=chart->findChild<QLabel *>("limitFamilyEvent");
                                check(eventLabel && eventLabel->isVisible() && eventLabel->text()=="Event: Gas max z rising through 12 L0 +/- 0.0001"
                                      && eventLabel->width()>=eventLabel->sizeHint().width() && chart->rect().contains(eventLabel->geometry())
                                      && (!atGap || eventLabel->geometry().right()<gapLabel->geometry().right()-gapLabel->sizeHint().width()),
                                      tag+" full event between the angle range and the gap label");
                                if(atGap && size.width()==1000){
                                    const auto cell=view->visualRect(table->index(4,Fluid::LimitFamilyTable::Reason));
                                    check(view->viewport()->rect().contains(cell)
                                          && cell.width()>=view->fontMetrics().horizontalAdvance("Upper probe failed twice")+6,
                                          tag+" full forward failure reason visible");
                                }
                                check(comparison && (atGap
                                      ? comparison->isHidden() && comparison->text().isEmpty()
                                      : comparison->isVisible() && comparison->text()==(index==2 ? "Disagreement at 30 deg vs Reverse row 12 (done)\n> Forward f [12, 13]\nReverse r [16, 17]\nOther lower fixture-11-lo\nOther upper fixture-11-hi\nFlagged span change (absolute): 1"
                                                                                                   : "Disagreement at 30 deg vs Forward row 3 (done)\nForward f [12, 13]\n> Reverse r [16, 17]\nOther lower fixture-2-lo\nOther upper fixture-2-hi")),
                                      tag+" selected trace comparison or cleared gap");
                                auto gapStatus=shell.findChild<QLabel *>("limitGapStatus");
                                check(gapStatus && (atGap
                                      ? fullyVisible(gapStatus) && gapStatus->text()==(index==4
                                          ? "Other: Reverse row 10 (done)" : "Other: Forward row 5 (failed)")
                                      : gapStatus->isHidden() && gapStatus->text().isEmpty()),
                                      tag+" opposite status only at gap");
                                if(!atGap){
                                    if(step==2)forwardPlot=ticks;
                                    check(index==2
                                          ? ticks==forwardPlot && showsBounds("forward","12   fixture-2-lo","13   fixture-2-hi")
                                          : ticks!=forwardPlot && showsBounds("reverse","16   fixture-11-lo","17   fixture-11-hi"),
                                          tag+" selected plot and 30 degree bounds");
                                }else{
                                    check(bounds && bounds->text()==(index==4
                                          ? "forward 60 deg | Gap (failed)"
                                          : "reverse 60 deg | Bo (dimensionless)\nLower 18   fixture-9-lo\nUpper 19   fixture-9-hi"),
                                          tag+" exact gap or intact reverse bounds");
                                }
                                const auto expected=QString::fromUtf8(combinedCsv).replace("\r\n","\n");
                                check(limitFamilyRecord(shell)["result"].toObject()==combined
                                      && table->sourceRows()==interrupted && warning && warning->isVisible()
                                      && csvView && csvView->toPlainText()==expected && !expected.isEmpty()
                                      && saveCsv && saveCsv->isEnabled() && saveCsv->isVisible()
                                      && (QRegion(saveCsv->rect())-saveCsv->visibleRegion()).isEmpty(),
                                      tag+" forward gap with disagreement and visible enabled Export CSV");
                                const auto frame=shell.screen()->grabWindow(shell.winId());
                                check(frame.save(directory+"/"+tag+".png")&&frame.size()==size*shell.devicePixelRatioF()
                                      &&shell.size()==size&&view->currentIndex().row()==index
                                      &&view->viewport()->width()>=500&&chart->width()>=500
                                      &&view->columnViewportPosition(Fluid::LimitFamilyTable::UpperRun)
                                        +view->columnWidth(Fluid::LimitFamilyTable::UpperRun)<=view->viewport()->width()
                                      &&!chart->visibleRegion().isEmpty()&&!view->visibleRegion().isEmpty()
                                      &&!evidence->visibleRegion().isEmpty()
                                      &&QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==row,
                                      tag+(index==4?" client with selected gap and evidence":" client with selected interval and evidence"));
                                if(index==9){
                                    check(chooser && chooser->isVisible() && previewCsv && csvView,tag+" history controls");
                                    if(!chooser || !previewCsv || !csvView)continue;
                                    previewCsv->click();
                                    check(csvView->isVisible() && view->currentIndex().row()==9,
                                          tag+" preview on reverse 60");
                                    chooser->setCurrentIndex(chooser->findData(r["family_id"].toString()));
                                    QTest::qWait(450);
                                    check(limitFamilyRecord(shell)["result"].toObject()==r
                                          && !previewCsv->isChecked() && csvView->isHidden(),
                                          tag+" switching to cancelled family closes preview");
                                    chooser->setCurrentIndex(chooser->findData(combined["family_id"].toString()));
                                    QTest::qWait(450);
                                    check(limitFamilyRecord(shell)["result"].toObject()==combined
                                          && table->sourceRows()==interrupted && view->currentIndex().row()==0
                                          && bounds && bounds->text()=="forward 0 deg | Bo (dimensionless)\nLower 10   fixture-0-lo\nUpper 11   fixture-0-hi"
                                          && gapLabel && gapLabel->isHidden()
                                          && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==interrupted.first().toObject()
                                          && !previewCsv->isChecked() && csvView->isHidden()
                                          && csvView->toPlainText()==expected,
                                          tag+" history returns to first forward case with matching CSV and evidence");
                                }
                            }
                            if(area && pair && bounds && chooser && chart){
                                // Keep the selected family stable across controller refreshes.
                                chooser->setCurrentIndex(chooser->findData(reverseRecord["family_id"].toString()));
                                QTest::qWait(450);
                                for(int step=0;step<11;++step){
                                    QKeyEvent right(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);
                                    QApplication::sendEvent(chart,&right);
                                    QTest::qWait(20);
                                }
                                QTest::qWait(100);
                                area->verticalScrollBar()->setValue(bounds->mapTo(area->widget(),QPoint()).y()-4);
                                const auto tag=QString("05-reverse-flag-%1-%2")
                                    .arg(scheme==Theme::Scheme::Dark?"dark":"light").arg(size.width());
                                const auto selectedCell=view->visualRect(view->currentIndex());
                                check(table->sourceRows()==reverseFlagged && view->currentIndex().row()==11 && selectedCell.isValid()
                                      && view->viewport()->rect().contains(selectedCell),
                                      tag+QString(" plot selection y=%1..%2 of %3").arg(selectedCell.top())
                                          .arg(selectedCell.bottom()).arg(view->viewport()->height()));
                                check(view->currentIndex().row()==11
                                      && showsBounds("reverse","16   fixture-11-lo","17   fixture-11-hi")
                                      && pair->text()==reversePair
                                      && fullyVisible(pair) && fullyVisible(bounds),
                                      tag+" flagged pair and bounds fully visible together");
                                check(shell.grab().save(directory+"/"+tag+".png"),tag+" capture");
                                chooser->setCurrentIndex(chooser->findData(combined["family_id"].toString()));
                                QTest::qWait(450);
                                table->setRows(sample);
                            }else check(false,"05 reverse flagged pair widgets");
                            if(size.width()==1000){
                                check(area && fallbackNote && bounds,"05 compact fallback widgets");
                                if(!area || !fallbackNote || !bounds)continue;
                                table->setRows(sample);
                                view->selectRow(6);
                                auto checkTurn=[&](int index,QString action){
                                    QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                    const auto expected=index==6
                                        ? "forward 90 deg | Bo (dimensionless)\nLower 16   fixture-6-lo\nUpper 17   fixture-6-hi"
                                        : "reverse 90 deg | Bo (dimensionless)\nLower 20   fixture-7-lo\nUpper 21   fixture-7-hi";
                                    check(view->currentIndex().row()==index && bounds->isVisible() && bounds->text()==expected
                                          && evidence->isVisible()
                                          && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==sample.at(index).toObject(),
                                          QString("05 compact 90 deg ")+(scheme==Theme::Scheme::Dark?"dark ":"light ")
                                              +action+" bounds, run IDs and JSON");
                                };
                                checkTurn(6,"forward");
                                for(int target:{7,6}){
                                    QKeyEvent arrow(QEvent::KeyPress,target==7?Qt::Key_Right:Qt::Key_Left,Qt::NoModifier);
                                    QApplication::sendEvent(chart,&arrow);
                                    checkTurn(target,target==7?"Right to reverse":"Left to forward");
                                }
                            }
                            if(size.width()!=1000)check(area && fallbackNote && bounds,"05 wide fallback widgets");
                            if(area && fallbackNote && bounds){
                                for(bool reverse:{false,true}){
                                    const int start=reverse?12:1, adjacent=reverse?11:2;
                                    const QString trace=reverse?"reverse":"forward";
                                    auto fixture=sample;
                                    const QString tag=(reverse?QString("05-reverse-fallback-"):QString("05-fallback-"))+(scheme==Theme::Scheme::Dark?"dark-":"light-")+QString::number(size.width());
                                    if(size.width()==1000){
                                        auto failure=failed;
                                        failure["trace"]=trace;
                                        fixture[start]=failure;
                                        table->setRows(fixture);
                                        view->selectRow(start);
                                        QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                        view->scrollTo(view->currentIndex(),QAbstractItemView::PositionAtCenter);
                                        area->verticalScrollBar()->setValue(bounds->mapTo(area->widget(),QPoint()).y()-4);
                                        shell.repaint();
                                        QApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);

                                        const auto frame=shell.screen()->grabWindow(shell.winId());
                                        check(frame.save(directory+"/"+tag+".png") && frame.size()==size*shell.devicePixelRatioF()
                                              && view->currentIndex().row()==start && bounds->text()==trace+" 15 deg | Gap (failed)"
                                              && (QRegion(bounds->rect())-bounds->visibleRegion()).isEmpty()
                                              && (QRegion(evidence->cursorRect(QTextCursor(evidence->document())))
                                                  -evidence->viewport()->visibleRegion()).isEmpty()
                                              && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==failure,
                                              tag+" unresolved "+trace+" selection");
                                        check(fallbackNote->text()=="Cold fallback [-1, 7]: Endpoint side unavailable"
                                              && fallbackNote->height()>=fallbackNote->heightForWidth(fallbackNote->width())
                                              && (QRegion(fallbackNote->rect())-fallbackNote->visibleRegion()).isEmpty(),
                                              tag+" full centre fallback note");
                                        const auto noteText=fallbackNote->text();
                                        for(int target:{adjacent,start}){
                                            QKeyEvent arrow(QEvent::KeyPress,target>view->currentIndex().row()?Qt::Key_Right:Qt::Key_Left,Qt::NoModifier);
                                            QApplication::sendEvent(chart,&arrow);
                                            QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                            check(view->currentIndex().row()==target && evidence->isVisible()
                                                  && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==fixture.at(target).toObject()
                                                  && (target==adjacent ? fallbackNote->isHidden()
                                                                : fallbackNote->isVisible() && fallbackNote->text()==noteText),
                                                  tag+(target==adjacent?" plot to "+trace+" 30 clears fallback and updates JSON"
                                                                :" plot to "+trace+" 15 restores fallback and JSON"));
                                        }
                                    }
                                    // Keep the source qualified in this separate 30 degree fixture.
                                    fixture=sample;
                                    auto selected=fixture.at(adjacent).toObject();
                                    const int sourceIndex=reverse?10:1;
                                    auto source=fixture.at(sourceIndex).toObject();
                                    for(auto row:{&source,&selected}){
                                        (*row)["lower"]="0.375";
                                        (*row)["upper"]="0.4375";
                                    }
                                    source["branch"]="cold-0";
                                    fixture[sourceIndex]=source;
                                    selected["branch"]="cold-1";
                                    selected.remove("span_step");
                                    const QJsonObject prediction{{"step","predicted"},{"source_case",source["case"]},
                                        {"lower","0.3125"},{"upper","0.5"}};
                                    const QJsonObject fallback{{"step","fallback"},{"lower","-1"},{"upper","1"},
                                        {"reason","Window search ended indeterminate: Probe p02 extreme lies inside the tolerance band"}};
                                    selected["decisions"]=QJsonArray{prediction,fallback,QJsonObject{{"step","accepted"},
                                        {"lower","0.375"},{"upper","0.4375"},{"reason","Bracket qualified"}}};
                                    QDirIterator roots(directory,{"limit-search-*"},QDir::Dirs|QDir::NoDotAndDotDot);
                                    if(!roots.hasNext()){check(false,tag+" private root");continue;}
                                    Mcp::RunStore store(roots.next());
                                    QJsonArray refs;
                                    auto saveWindow=[&](QJsonObject window,QStringList bonds,QStringList sides){
                                        QString folder;
                                        const auto id=store.create("limit_search",&folder);
                                        const bool cold=window["step"]=="fallback";
                                        QJsonObject family{{"family_sha256","fixture-digest"},{"search",cold?2:1},
                                            {"window",cold?"cold":"predicted"}};
                                        for(auto field:{"case","angle","trace"})family[field]=selected.value(field);
                                        QJsonObject spec{{"family",family},{"parameter",window}};
                                        QJsonArray probes,attempts;
                                        for(int i=0;i<bonds.size();++i){
                                            const auto probe=QString("p0%1").arg(i);
                                            const auto attempt=probe+".a1";
                                            refs.append(id+"/"+attempt);
                                            const auto run=cold && i>=5 ? selected[i==5?"lower_run":"upper_run"].toString()
                                                : id+"-"+probe;
                                            attempts.append(QJsonObject{{"attempt_id",attempt},{"status","completed"}});
                                            probes.append(QJsonObject{{"probe",probe},{"attempt_id",attempt},{"run_id",run},
                                                {"bond",bonds[i]},{"side",sides[i]},{"delivery","accepted"},
                                                {"convergence_known",true},{"converged",true}});
                                        }
                                        QJsonObject search{{"search_id",id},{"spec",spec},{"probes",probes},{"attempts",attempts}};
                                        return store.writeArtifact(id,"limit-search.json",QJsonDocument(search).toJson())
                                            && store.writeArtifact(id,"spec.json",QJsonDocument(spec).toJson());
                                    };
                                    check(saveWindow(prediction,{"0.3125","0.5","0.40625"},{"below","above","indeterminate"})
                                          && saveWindow(fallback,{"-1","1","0","0.5","0.25","0.375","0.4375"},
                                              {"below","above","below","above","below","below","above"}),
                                          tag+" save midpoint failure and cold probes");
                                    selected["attempts"]=refs;
                                    selected["searches"]=2;
                                    selected["probes"]=refs.size();
                                    fixture[adjacent]=selected;
                                    table->setRows(fixture);
                                    view->selectRow(adjacent);
                                    QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                                    const auto shown=QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object();
                                    check(!fixture.at(adjacent).toObject().contains("span_step")
                                          && shown==selected && !shown.contains("span_step")
                                          && pair && pair->isHidden(),
                                          tag+" midpoint fallback has no inherited span flag");
                                    area->verticalScrollBar()->setValue(bounds->mapTo(area->widget(),QPoint()).y()-4);
                                    const auto fullLabel=[](QLabel *label){
                                        return label->isVisible() && label->height()>=label->heightForWidth(label->width())
                                            && (QRegion(label->rect())-label->visibleRegion()).isEmpty();
                                    };
                                    check(bounds->text().endsWith(QString(reverse?"Predicted from 45 deg":"Predicted from 15 deg")
                                          +"\nInitial sides (low/high): below/above")
                                          && bounds->text().contains("Lower 0.375   "+selected["lower_run"].toString())
                                          && bounds->text().contains("Upper 0.4375   "+selected["upper_run"].toString())
                                          && fallbackNote->text()=="Cold fallback [-1, 1]: Window search ended indeterminate: "
                                              "Probe p02 extreme lies inside the tolerance band"
                                          && fullLabel(bounds) && fullLabel(fallbackNote)
                                          && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==selected
                                          && bounds->grab().save(directory+"/"+tag+"-prediction.png")
                                          && fallbackNote->grab().save(directory+"/"+tag+"-reason.png"),
                                          tag+" qualified 30 source and fallback visible together");
                                    const auto top=bounds->mapTo(area->viewport(),QPoint()).y();
                                    const auto inClient=[&shell](QLabel *label){
                                        return shell.rect().contains(QRect(label->mapTo(&shell,QPoint()),label->size()));
                                    };
                                    // The fallback lives in the comparison panel, beside the Study dock.
                                    const auto clientFrame=shell.grab();
                                    // Taller clients can reach the end of Study before the requested inset.
                                    const auto atEnd=area->verticalScrollBar()->value()==area->verticalScrollBar()->maximum();
                                    const bool aligned=top>=0 && (top<=4 || (size==client && atEnd));
                                    check(aligned && inClient(bounds) && inClient(fallbackNote)
                                          && clientFrame.size()==size*shell.devicePixelRatioF()
                                          && clientFrame.save(directory+"/"+tag+"-study.png"),
                                          tag+" qualified Study viewport bounds y="+QString::number(top));
                                    {
                                        const auto saved=recordLimitFamilyFixture(shell,fixture,fixtureCsv(fixture));
                                        auto recall=[&](const QJsonObject &record){
                                            QTest::qWait(450);
                                            if(chooser)chooser->setCurrentIndex(chooser->findData(record["family_id"].toString()));
                                            QTest::qWait(450);
                                            return !record.isEmpty() && limitFamilyRecord(shell)["result"].toObject()==record;
                                        };
                                        const auto expectedBounds=bounds->text();
                                        const auto expectedFallback=fallbackNote->text();
                                        check(recall(saved) && table->sourceRows()==fixture,tag+" recall recorded midpoint");
                                        view->selectRow(adjacent);
                                        if(previewCsv)previewCsv->click();
                                        std::string error;
                                        const auto parsed=Limit::parseFamilyCsv(csvView?csvView->toPlainText().toStdString():"",error);
                                        bool matches=error.empty() && parsed.size()==size_t(fixture.size());
                                        if(matches){
                                            const auto &row=parsed[adjacent];
                                            matches=row.angle==30 && row.trace==trace.toStdString() && row.branch=="cold-1"
                                                && row.lo==0.375 && row.hi==0.4375 && row.status=="done" && row.reason.empty()
                                                && row.loRun==selected["lower_run"].toString().toStdString()
                                                && row.hiRun==selected["upper_run"].toString().toStdString()
                                                && row.attempts.size()==10 && refs.size()==10;
                                            for(int i=0;matches && i<10;++i)matches=row.attempts[i]==refs.at(i).toString().toStdString();
                                        }
                                        check(matches && csvView && csvView->isVisible() && csvView->isReadOnly(),
                                              tag+" midpoint CSV endpoints and ten ordered attempts "+QString::fromStdString(error));
                                        if(matches && csvView){
                                            QTest::qWait(150); // Let the preview and both scroll bars finish layout.
                                            const int top=view->rowViewportPosition(adjacent);
                                            check(top>=0 && top+view->rowHeight(adjacent)<=view->viewport()->height(),
                                                  tag+" selected midpoint fully visible during CSV preview");
                                            auto panel=csvView->parentWidget();
                                            const auto prefix=directory+"/"+tag+"-csv";
                                            check(panel->grab().save(prefix+"-start.png"),tag+" CSV initial view");
                                            const auto original=csvView->textCursor();
                                            auto line=csvView->document()->findBlockByNumber(adjacent+1);
                                            const auto last=refs.at(9).toString();
                                            const int pos=line.text().lastIndexOf(last);
                                            if(pos>=0){
                                                QTextCursor tail(line);
                                                tail.setPosition(line.position()+pos+last.size());
                                                csvView->setTextCursor(tail);
                                                csvView->ensureCursorVisible();
                                            }
                                            check(pos>=0 && !last.isEmpty() && csvView->horizontalScrollBar()->value()>0
                                                  && csvView->viewport()->visibleRegion().contains(csvView->cursorRect().center())
                                                  && panel->grab().save(prefix+"-tail.png"),tag+" CSV tenth attempt reachable");
                                            csvView->setTextCursor(original);
                                            csvView->horizontalScrollBar()->setValue(0);
                                        }
                                        const auto json=QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object();
                                        check(view->currentIndex().row()==adjacent && json==selected && !json.contains("span_step")
                                              && source["angle"]==(reverse?"45":"15") && source["trace"]==trace
                                              && json["decisions"].toArray().at(0)==prediction && json["decisions"].toArray().at(1)==fallback,
                                              tag+" preview retains selection, prediction source and fallback");
                                        if(previewCsv && previewCsv->isChecked())previewCsv->click();
                                        if(chart && pair){
                                            for(int visit=0;visit<3;++visit){
                                                const bool cold=visit==1;
                                                const auto &rows=cold?fixture:(reverse?reverseFlagged:interrupted);
                                                const auto stepTag=tag+" "+trace+" history "+QString::number(visit+1);
                                                check(recall(cold?saved:(reverse?reverseRecord:combined)) && table->sourceRows()==rows
                                                      && view->currentIndex().row()==0,stepTag+" reset");
                                                for(int k=0;k<adjacent;++k){
                                                    QKeyEvent right(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);
                                                    QApplication::sendEvent(chart,&right);
                                                }
                                                QTest::qWait(100);
                                                const auto plot=Fluid::familyPlot(table->sourceRows());
                                                check(view->currentIndex().row()==adjacent && plot.size()==14
                                                      && plot[adjacent].previousRow==(cold?-1:adjacent-1)
                                                      && QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==rows.at(adjacent).toObject(),
                                                      stepTag+" plot link and selected evidence");
                                                QString expectedComparison=reverse
                                                    ? "Disagreement at 30 deg vs Forward row 3 (done)\nForward f [12, 13]\n> Reverse %1\nOther lower fixture-2-lo\nOther upper fixture-2-hi"
                                                    : "Disagreement at 30 deg vs Reverse row 12 (done)\n> Forward %1\nReverse r [16, 17]\nOther lower fixture-11-lo\nOther upper fixture-11-hi";
                                                expectedComparison=expectedComparison.arg(cold?"cold-1 [0.375, 0.4375]"
                                                    :(reverse?"r [16, 17]":"f [12, 13]"));
                                                if(!cold) expectedComparison+="\nFlagged span change (absolute): 1";
                                                check(comparison && comparison->isVisible() && comparison->text()==expectedComparison,
                                                      stepTag+" Study comparison refresh");
                                                check(cold ? pair->isHidden() && bounds->isVisible() && bounds->text()==expectedBounds
                                                             && fallbackNote->isVisible() && fallbackNote->text()==expectedFallback
                                                           : pair->isVisible() && pair->text()==(reverse?reversePair:forwardPair) && fallbackNote->isHidden()
                                                             && (reverse ? showsBounds(trace,"16   fixture-11-lo","17   fixture-11-hi")
                                                                         : showsBounds(trace,"12   fixture-2-lo","13   fixture-2-hi")),
                                                      stepTag+" pair, bounds and fallback");
                                                if(previewCsv && !previewCsv->isChecked())previewCsv->click();
                                                std::string csvError;
                                                const auto preview=Limit::parseFamilyCsv(csvView?csvView->toPlainText().toStdString():"",csvError);
                                                bool refreshed=csvError.empty() && preview.size()==size_t(rows.size());
                                                if(refreshed){
                                                    const auto &item=preview[adjacent];
                                                    const auto target=rows.at(adjacent).toObject();
                                                    refreshed=item.angle==30 && item.trace==trace.toStdString()
                                                        && item.branch==target["branch"].toString().toStdString()
                                                        && item.lo==target["lower"].toString().toDouble()
                                                        && item.hi==target["upper"].toString().toDouble()
                                                        && item.loRun==target["lower_run"].toString().toStdString()
                                                        && item.hiRun==target["upper_run"].toString().toStdString();
                                                }
                                                check(refreshed && csvView && csvView->isVisible() && view->currentIndex().row()==adjacent,
                                                      stepTag+" CSV preview refresh "+QString::fromStdString(csvError));
                                                const auto expectedRefs=rows.at(adjacent).toObject()["attempts"].toArray();
                                                bool ordered=csvError.empty() && preview.size()==size_t(rows.size());
                                                if(ordered){
                                                    const auto &actual=preview[adjacent].attempts;
                                                    ordered=actual.size()==size_t(expectedRefs.size());
                                                    for(int i=0;ordered && i<expectedRefs.size();++i)
                                                        ordered=actual[i]==expectedRefs.at(i).toString().toStdString();
                                                }
                                                check(ordered,stepTag+" CSV ordered attempt references");
                                                bool metadata=csvError.empty() && preview.size()==size_t(rows.size());
                                                if(metadata){
                                                    const auto &item=preview[adjacent];
                                                    const auto target=rows.at(adjacent).toObject();
                                                    metadata=item.geometry==target["geometry"].toString().toStdString()
                                                        && item.angleUnit=="deg" && item.event=="plane"
                                                        && item.parameter=="Bo" && item.parameterUnit=="dimensionless"
                                                        && item.status==target["status"].toString().toStdString()
                                                        && item.reason==target["reason"].toString().toStdString();
                                                }
                                                check(metadata,stepTag+" CSV case metadata");
                                                if(previewCsv && previewCsv->isChecked())previewCsv->click();
                                            }
                                        }
                                        check(recall(combined) && table->sourceRows()==interrupted,tag+" restore gap history");
                                    }
                                }
                            }
                        }
                    }
                    table->setRows(rows);
                    view->clearSelection();
                    if(chooser)chooser->setCurrentIndex(chooser->findData(r["family_id"].toString()));
                }
                check(qualified,"05 qualified fixture distinguishes both 30 degree intervals and renders flagged pair");
                set("family_angles","0, 45, 90");
                QTest::qWait(450);
                run->click();
                QTest::qWait(400);
                if(stop->isEnabled())stop->click();
                waited.restart();
                while(limitFamilyRecord(shell)["running"].toBool()&&waited.elapsed()<120000)QTest::qWait(200);
                QTest::qWait(450);
                const auto second=limitFamilyRecord(shell)["result"].toObject();
                auto history=shell.findChild<QComboBox *>("limitFamilyHistory");
                auto recall=[&](const QJsonObject &expected){
                    if(!history||!history->isVisible()||!table||!evidence||!previewCsv||!csvView)return false;
                    history->setCurrentIndex(history->findData(expected["family_id"].toString()));
                    QTest::qWait(450);
                    const auto cases=expected["rows"].toArray();
                    if(cases.isEmpty()||table->sourceRows()!=cases||previewCsv->isChecked())return false;
                    view->selectRow(0);
                    QFile csv(QUrl(expected["csv"].toString()).toLocalFile());
                    previewCsv->click();
                    return csvView->isVisible()&&csv.open(QIODevice::ReadOnly)&&csv.size()>0
                        &&csvView->toPlainText()==QString::fromUtf8(csv.readAll()).replace("\r\n","\n")
                        &&QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==cases.first().toObject();
                };
                check(second["family_id"]!=r["family_id"]&&second["rows"].toArray().size()==6&&recall(r)&&recall(second),
                      "05 family history restores overlapping cases, evidence and CSV A then B");
                auto attemptPath=[](QString id){
                    return "file:///C:/Study/"+QString("long evidence directory/").repeated(9)+id+"/attempt-log.txt";
                };
                auto fixture=[&](QString tag,int lo,int width=1){
                    const auto lower=tag+"-lo",upper=tag+"-hi";
                    Limit::FamilyRow item{"fixture",30,"deg","forward","f","plane","Bo","dimensionless",
                        double(lo),double(lo+width),lower.toStdString(),upper.toStdString(),"done","",
                        {lower.toStdString(),upper.toStdString()}};
                    QJsonObject row{{"case","same-case"},{"geometry","fixture"},{"angle","30"},
                        {"trace","forward"},{"branch","f"},{"status","done"},
                        {"lower",QString::number(lo)},{"upper",QString::number(lo+width)},
                        {"lower_run",lower},{"upper_run",upper}};
                    if(tag.startsWith("history-")){
                        row["attempts"]=QJsonArray{attemptPath(tag)};
                        item.attempts={attemptPath(tag).toStdString()};
                    }
                    return recordLimitFamilyFixture(shell,{row},QByteArray::fromStdString(Limit::familyCsv({item})));
                };
                const auto negative=fixture("negative",-13),crossing=fixture("cross",-1,2);
                const auto a=fixture("history-a",12),b=fixture("history-b",26);
                const auto empty=recordLimitFamilyFixture(shell,{},QByteArray::fromStdString(Limit::familyCsv({})));
                QTest::qWait(450);
                auto inspectPrediction=[&]{
                    auto label=shell.findChild<QLabel *>("limitSelectedBounds");
                    QDirIterator roots(directory,{"limit-search-*"},QDir::Dirs|QDir::NoDotAndDotDot);
                    if(!label||!roots.hasNext())return false;
                    Mcp::RunStore store(roots.next());
                    QString folder;
                    const auto id=store.create("limit_search",&folder);
                    QJsonObject window{{"lower","0"},{"upper","1"},{"step","predicted"}};
                    QJsonObject family{{"case","same-case"},{"trace","forward"},{"angle","30"},
                        {"family_sha256","fixture-digest"},{"search",1},{"window","predicted"}};
                    QJsonObject spec{{"family",family},{"parameter",window}};
                    if(!savePrediction(store,id,spec))return false;
                    auto row=a["rows"].toArray().first().toObject();
                    row["attempts"]=QJsonArray{id+"/0",id+"/1","cold/0"};
                    row["decisions"]=QJsonArray{window,QJsonObject{{"step","fallback"}}};
                    auto missing=row;
                    missing["attempts"]=QJsonArray{"missing/0"};
                    auto record=recordLimitFamilyFixture(shell,{row,missing},"fixture");
                    QTest::qWait(450);
                    if(!recall(record)||label->text().contains("Initial sides"))return false;
                    auto refresh=[&](QJsonObject saved){
                        if(!store.writeArtifact(id,"spec.json",QJsonDocument(saved).toJson(),true))return false;
                        view->selectRow(1);
                        if(label->text().contains("Initial sides"))return false;
                        view->selectRow(0);
                        return true;
                    };
                    return refresh(spec)&&label->text().contains("Initial sides (low/high): below/above")
                        &&refresh(family)&&!label->text().contains("Initial sides");
                };
                check(inspectPrediction(),"05 initial sides survive fallback only with matching saved spec");
                auto inspectEndpoints=[&, &routeLog=log]{
                    auto low=button("limitFamilyLower"),high=button("limitFamilyUpper");
                    auto log=shell.findChild<QPlainTextEdit *>("limitFamilyLog");
                    if(!low||!high||!log||!log->isReadOnly())return false;
                    QDirIterator roots(directory,{"limit-search-*"},QDir::Dirs|QDir::NoDotAndDotDot);
                    if(!roots.hasNext())return false;
                    Mcp::RunStore store(roots.next());
                    QString folder;
                    const auto search=store.create("limit_search",&folder);
                    QJsonArray probes,refs;
                    auto transcriptBytes=[](const QByteArray &key){
                        return key+" start\n"+(key+" worker output\n").repeated(4200)+key+" transcript";
                    };
                    for(QString key:{"low","high"}){
                        const auto id=store.create("limit_probe",&folder);
                        const auto bytes=transcriptBytes(key.toUtf8());
                        if(!store.writeArtifact(id,"transcript.txt",bytes))return false;
                        probes.append(QJsonObject{{"attempt_id",key},{"run_id",id},
                            {"transcript_sha256",QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())}});
                        refs.append(search+"/"+key);
                    }
                    if(!store.writeArtifact(search,"limit-search.json",QJsonDocument(QJsonObject{{"probes",probes}}).toJson()))return false;
                    auto row=a["rows"].toArray().first().toObject();
                    row["attempts"]=refs;
                    row["lower_run"]=probes.first().toObject()["run_id"];
                    row["upper_run"]=probes.last().toObject()["run_id"];
                    auto gap=row;
                    gap["status"]="failed";
                    auto record=recordLimitFamilyFixture(shell,{row,gap},"fixture");
                    QTest::qWait(450);
                    if(!recall(record))return false;
                    low->click();
                    if(!log->isVisible()||!log->toPlainText().endsWith("low transcript"))return false;
                    high->click();
                    if(!log->toPlainText().endsWith("high transcript"))return false;
                    auto area=qobject_cast<QScrollArea *>(shell.designStudyDock->widget());
                    if(!area||!evidence)return false;
                    auto nextTab=[](QWidget *from){
                        auto w=from;
                        do w=w->nextInFocusChain();
                        while(w!=from&&(!w->isVisible()||!w->isEnabled()||!(w->focusPolicy()&Qt::TabFocus)));
                        return w;
                    };
                    shell.setFixedSize(1000,768);
                    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}){
                        Theme::setOverride(scheme);
                        Theme::apply(*qApp);
                        view->selectRow(1);
                        view->selectRow(0);
                        for(auto target:{low,high}){
                            const QString tag=QString("05-endpoint-%1-%2").arg(scheme==Theme::Scheme::Dark?"dark":"light",
                                target==low?"lower":"upper");
                            QTest::keyClick(target,Qt::Key_Space);
                            QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                            auto visible=[&](QWidget *w){
                                auto port=area->viewport();
                                return w->isVisible()&&port->rect().contains(QRect(w->mapTo(port,QPoint()),w->size()));
                            };
                            auto bar=area->verticalScrollBar();
                            while(!visible(log)&&bar->value()<bar->maximum()){
                                const int before=bar->value();
                                QTest::keyClick(bar,Qt::Key_Down);
                                if(bar->value()<=before)break;
                            }
                            routeLog<<tag<<" tab successors "<<nextTab(evidence)->objectName()<<" "
                                    <<nextTab(low)->objectName()<<" "<<nextTab(high)->objectName()
                                    <<" visible "<<visible(low)<<visible(high)<<visible(log)<<"\n";
                            const auto capture=area->viewport()->grab();
                            check(capture.save(directory+"/"+tag+".png")&&shell.size()==QSize(1000,768)
                                &&nextTab(evidence)==low&&nextTab(low)==high&&nextTab(high)==log
                                &&visible(low)&&visible(high)&&visible(log)
                                &&log->toPlainText().endsWith(target==low?"low transcript":"high transcript"),
                                tag+" compact JSON tab order, Space and visible worker log");
                            const auto bytes=transcriptBytes(target==low?"low":"high");
                            const auto id=row[target==low?"lower_run":"upper_run"].toString();
                            check(log->toPlainText()==id+" | SHA-256 verified (last 64 KiB)\n"
                                +QString::fromUtf8(bytes.right(65536))&&log->textCursor().atStart(),
                                tag+" exact verified tail replaces previous endpoint and resets cursor");
                            // Read-only navigation can scroll without moving the insertion cursor.
                            QTextCursor last(log->document());
                            last.movePosition(QTextCursor::End);
                            auto scroll=log->verticalScrollBar();
                            auto finalVisible=[&]{return log->viewport()->rect().contains(log->cursorRect(last));};
                            const int start=scroll->value();
                            while(!finalVisible()&&scroll->value()<scroll->maximum()){
                                const int before=scroll->value();
                                QKeyEvent down(QEvent::KeyPress,Qt::Key_PageDown,Qt::NoModifier);
                                QApplication::sendEvent(log,&down);
                                if(scroll->value()<=before)break;
                            }
                            check(start==0&&scroll->value()>0&&finalVisible()&&visible(log),
                                tag+" Page Down reaches visible final line");
                        }
                    }
                    // Change only a byte outside the displayed tail after both logs verified.
                    const auto lowerId=row["lower_run"].toString();
                    const auto upperId=row["upper_run"].toString();
                    const auto original=transcriptBytes("low");
                    if(original.size()<=65536)return false;
                    auto changed=original;
                    changed[0]='X';
                    if(!store.writeArtifact(lowerId,"transcript.txt",changed,true))return false;
                    QTest::keyClick(low,Qt::Key_Space);
                    check(log->isVisible()&&log->toPlainText()==lowerId+" | Worker log verification failed.",
                        "05 changed prefix rejects unchanged lower tail and clears upper log");
                    QTest::keyClick(high,Qt::Key_Space);
                    check(log->isVisible()&&log->toPlainText()==upperId+" | SHA-256 verified (last 64 KiB)\n"
                        +QString::fromUtf8(transcriptBytes("high").right(65536)),
                        "05 intact upper tail reopens after lower verification failure");
                    if(!store.writeArtifact(lowerId,"transcript.txt",original,true))return false;
                    auto replaceProbes=[&](const QJsonArray &entries){
                        return store.writeArtifact(search,"limit-search.json",
                            QJsonDocument(QJsonObject{{"probes",entries}}).toJson(),true);
                    };
                    auto mismatched=probes.first().toObject();
                    mismatched["run_id"]=upperId;
                    if(!replaceProbes({mismatched,probes.last()}))return false;
                    QTest::keyClick(low,Qt::Key_Space);
                    check(log->isVisible()&&log->toPlainText()==lowerId+" | Worker log unavailable.",
                        "05 matching attempt with wrong run clears previous log");
                    QTest::keyClick(high,Qt::Key_Space);
                    check(log->isVisible()&&log->toPlainText()==upperId+" | SHA-256 verified (last 64 KiB)\n"
                        +QString::fromUtf8(transcriptBytes("high").right(65536)),
                        "05 upper log still verifies with duplicate run in wrong attempt");
                    if(!replaceProbes(probes))return false;
                    auto cleared=[&]{return log->isHidden()&&log->toPlainText().isEmpty()&&!low->isEnabled()&&!high->isEnabled();};
                    view->selectRow(1);
                    if(!cleared())return false;
                    view->selectRow(0);
                    low->click();
                    view->clearSelection();
                    if(!cleared())return false;
                    view->selectRow(0);
                    high->click();
                    if(!recall(b)||!log->toPlainText().isEmpty())return false;
                    low->click();
                    return log->toPlainText().contains("history-b-lo")&&!log->toPlainText().contains("transcript");
                };
                check(inspectEndpoints(),"05 verified endpoint logs follow selection and clear on gap, deselection and history");
                auto inspectFailures=[&](bool unresolved){
                    QDirIterator roots(directory,{"limit-search-*"},QDir::Dirs|QDir::NoDotAndDotDot);
                    if(!roots.hasNext())return false;
                    Mcp::RunStore store(roots.next());
                    QString folder;
                    const auto search=store.create("limit_search",&folder);
                    QJsonArray probes,attempts,refs;
                    QStringList expected;
                    if(unresolved){
                        const auto id=store.create("limit_probe",&folder);
                        probes.append(QJsonObject{{"attempt_id","lower-1"},{"run_id",id},{"side","lower"}});
                        attempts.append(QJsonObject{{"attempt_id","lower-1"},{"probe","lower"},{"status","completed"}});
                        refs.append(search+"/lower-1");
                    }
                    for(QString key:{"upper-1","upper-2"}){
                        const auto id=store.create("limit_probe",&folder);
                        const auto bytes=key.toUtf8()+" failed";
                        if(!store.writeArtifact(id,"attempt-log.txt",bytes))return false;
                        probes.append(QJsonObject{{"attempt_id",key},{"run_id",id},
                            {"attempt_log_sha256",QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())}});
                        attempts.append(QJsonObject{{"attempt_id",key},{"probe","upper"},{"status","failed"}});
                        refs.append(search+"/"+key);
                        expected<<id+" | SHA-256 verified\n"+QString::fromUtf8(bytes);
                    }
                    if(!store.writeArtifact(search,"limit-search.json",QJsonDocument(QJsonObject{
                        {"probes",probes},{"attempts",attempts}}).toJson()))return false;
                    QJsonObject gap{{"case","forward60"},{"trace","forward"},{"angle","60"},{"status","failed"},{"attempts",refs}};
                    if(unresolved)gap["status"]="unresolved";
                    auto reverse=a["rows"].toArray().first().toObject();
                    reverse["trace"]="reverse";
                    reverse["angle"]="60";
                    const QJsonObject emptyGap{{"case","forward90"},{"trace","forward"},{"angle","90"},{"status","failed"}};
                    const auto record=recordLimitFamilyFixture(shell,{gap,reverse,emptyGap},"fixture");
                    if(unresolved){
                        const auto id=probes.last().toObject()["run_id"].toString();
                        if(!store.writeArtifact(id,"attempt-log.txt","changed after save",true))return false;
                        expected[1]=id+" | Worker log verification failed.";
                    }
                    QTest::qWait(450);
                    if(!recall(record))return false;
                    auto failures=shell.findChild<QComboBox *>("limitFamilyFailures");
                    auto log=shell.findChild<QPlainTextEdit *>("limitFamilyLog");
                    auto low=button("limitFamilyLower"),high=button("limitFamilyUpper");
                    if(!failures||!failures->isVisible()||failures->count()!=2||!log||!low||!high)return false;
                    for(int step=0;step<(unresolved?3:2);++step){
                        const int i=step%2;
                        failures->setCurrentIndex(i);
                        if(!log->isVisible()||log->toPlainText()!=expected[i]||low->isEnabled()||high->isEnabled())return false;
                    }
                    view->selectRow(2);
                    return failures->isHidden()&&!failures->count()&&log->isHidden()&&log->toPlainText().isEmpty()
                        &&!low->isEnabled()&&!high->isEnabled()&&table->sourceRows().at(1).toObject()==reverse;
                };
                check(inspectFailures(false),"06 recalled gap verifies both upper failures and clears links on unreferenced gap");
                check(inspectFailures(true),"06 unresolved gap excludes completed probe, clears stale log on tampering and reopens intact sibling");
                auto qualifiedRecall=[&](const QJsonObject &record,QString expected){
                    if(!recall(record))return false;
                    const auto row=record["rows"].toArray().first().toObject();
                    auto label=shell.findChild<QLabel *>("limitSelectedBounds");
                    return label&&label->isVisible()&&label->text()=="forward 30 deg | Bo (dimensionless)\n"+expected
                        &&csvView->toPlainText().contains(row["lower_run"].toString())
                        &&csvView->toPlainText().contains(row["upper_run"].toString());
                };
                auto readPath=[&](QString current,QString previous){
                    auto area=qobject_cast<QScrollArea *>(shell.designStudyDock->widget());
                    if(!area||!evidence||!previewCsv||!previewCsv->isChecked())return false;
                    previewCsv->click();
                    QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                    area->ensureWidgetVisible(evidence,0,4);
                    const auto json=evidence->toPlainText(),path=attemptPath(current);
                    const int start=json.indexOf(path);
                    if(start<0||json.contains(attemptPath(previous))||!(evidence->focusPolicy()&Qt::TabFocus))return false;
                    // Follow the wrapped value without activating the window or using the clipboard.
                    auto bar=evidence->verticalScrollBar();
                    QTextCursor cursor(evidence->document());
                    for(int i=0;i<path.size();++i){
                        cursor.setPosition(start+i);
                        while(!(QRegion(evidence->cursorRect(cursor))-evidence->viewport()->visibleRegion()).isEmpty()){
                            const int before=bar->value();
                            QKeyEvent down(QEvent::KeyPress,Qt::Key_Down,Qt::NoModifier);
                            QApplication::sendEvent(evidence,&down);
                            if(bar->value()<=before)return false;
                        }
                    }
                    return true;
                };
                auto captureHistory=[&](QString tag){
                    auto bounds=shell.findChild<QLabel *>("limitSelectedBounds");
                    auto area=qobject_cast<QScrollArea *>(shell.designStudyDock->widget());
                    if(!bounds||!area||!history||!csvView)return false;
                    QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                    area->ensureWidgetVisible(bounds,0,4);
                    shell.repaint();
                    const auto frame=shell.screen()->grabWindow(shell.winId());
                    const auto pos=[&](QWidget *w){return w->mapTo(&shell,QPoint());};
                    qInfo()<<tag<<pos(history)<<history->size()<<history->currentText()
                           <<history->fontMetrics().horizontalAdvance(history->currentText())
                           <<pos(csvView)<<csvView->size()<<pos(bounds)<<bounds->size()<<bounds->sizeHint();
                    return frame.save(directory+"/"+tag+".png")&&frame.size()==shell.size()*shell.devicePixelRatioF()
                        &&history->visibleRegion().contains(history->rect().center())
                        &&csvView->viewport()->visibleRegion().contains(csvView->viewport()->rect().center())
                        &&bounds->visibleRegion().contains(bounds->rect().center());
                };
                for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}){
                    Theme::setOverride(scheme);
                    Theme::apply(*qApp);
                    for(auto size:{QSize(1000,768),QSize(1280,800),client}){
                        shell.setFixedSize(size);
                        const auto tag=QString("05-history-%1-%2").arg(scheme==Theme::Scheme::Dark?"dark":"light").arg(size.width());
                        check(qualifiedRecall(a,"Lower 12   history-a-lo\nUpper 13   history-a-hi")&&shell.size()==size&&captureHistory(tag+"-A"),
                              tag+" qualified history A restores 30 degree bounds, run IDs, JSON and CSV");
                        if(size.width()==1000)check(readPath("history-a","history-b"),tag+" full history A path by keyboard");
                        check(qualifiedRecall(b,"Lower 26   history-b-lo\nUpper 27   history-b-hi")&&shell.size()==size&&captureHistory(tag+"-B"),
                              tag+" qualified history B restores 30 degree bounds, run IDs, JSON and CSV");
                        if(size.width()==1000)check(readPath("history-b","history-a"),tag+" full history B path by keyboard");
                        if(size.width()==1000&&history&&table&&evidence&&view&&compare){
                            // History is local. Exercise the absent engine synchronously, outside the event loop.
                            auto live=shell.engine;
                            shell.engine=nullptr;
                            history->setCurrentIndex(history->findData(a["family_id"].toString()));
                            view->selectRow(0);
                            bool reason=false;
                            for(auto label:shell.findChildren<QLabel *>())
                                if(label->text().startsWith("Engine unavailable."))reason=true;
                            const auto rows=a["rows"].toArray();
                            const bool readable=reason&&!run->isEnabled()&&compare->isChecked()&&history->isVisible()
                                &&table->sourceRows()==rows&&evidence->isVisible()
                                &&QJsonDocument::fromJson(evidence->toPlainText().toUtf8()).object()==rows.first().toObject();
                            shell.engine=live;
                            check(readable,tag+" engine unavailable blocks Run and preserves selected history A");
                            check(qualifiedRecall(b,"Lower 26   history-b-lo\nUpper 27   history-b-hi"),
                                  tag+" history B after engine restoration");
                        }
                        auto signedInterval=[&](const QJsonObject &record,int lo,int hi,QString id){
                            const auto expected=QString("Lower %1   %3-lo\nUpper %2   %3-hi").arg(lo).arg(hi).arg(id);
                            if(!qualifiedRecall(record,expected))return false;
                            std::string error;
                            const auto rows=Limit::parseFamilyCsv(csvView->toPlainText().toStdString(),error);
                            auto plot=shell.findChild<QWidget *>("limitFamilyPlot");
                            auto bounds=shell.findChild<QLabel *>("limitSelectedBounds");
                            return error.empty()&&rows.size()==1&&rows.front().lo==lo&&rows.front().hi==hi
                                &&plot&&plot->isVisible()&&captureHistory(tag+"-"+id)
                                &&QRegion(bounds->contentsRect()).subtracted(bounds->visibleRegion()).isEmpty()
                                &&bounds->height()>=bounds->heightForWidth(bounds->width())
                                &&bounds->contentsRect().width()>=bounds->fontMetrics().horizontalAdvance(expected.section('\n',0,0))
                                &&bounds->contentsRect().width()>=bounds->fontMetrics().horizontalAdvance(expected.section('\n',1,1));
                        };
                        check(signedInterval(negative,-13,-12,"negative"),tag+" negative Bo interval");
                        check(signedInterval(crossing,-1,1,"cross"),tag+" Bo interval across zero");
                    }
                    auto plot=shell.findChild<QWidget *>("limitFamilyPlot");
                    auto bounds=shell.findChild<QLabel *>("limitSelectedBounds");
                    const int index=history?history->findData(empty["family_id"].toString()):-1;
                    const bool populated=index>=0&&plot&&plot->isVisible()&&view&&view->isVisible()
                        &&bounds&&bounds->isVisible()&&csvView&&csvView->isVisible()&&previewCsv&&previewCsv->isChecked();
                    if(populated)history->setCurrentIndex(index);
                    QTest::qWait(450);
                    check(populated&&table&&table->rowCount()==0&&!view->currentIndex().isValid()
                          &&!view->isVisible()&&!plot->isVisible()
                          &&!bounds->isVisible()&&bounds->text().isEmpty()
                          &&evidence&&!evidence->isVisible()&&evidence->toPlainText().isEmpty()
                          &&!csvView->isVisible()&&csvView->toPlainText().isEmpty()
                          &&!previewCsv->isChecked()&&!previewCsv->isEnabled()&&saveCsv&&!saveCsv->isEnabled(),
                          QString("05 empty family clears comparison and CSV ")+(scheme==Theme::Scheme::Dark?"dark":"light"));
                    // Empty results hide the comparison, including its history chooser.
                    if(history)history->setCurrentIndex(history->findData(b["family_id"].toString()));
                }
            }
            set("span_relative","");set("span_floor","");
            scope->setCurrentIndex(scope->findData("single"));
            QTest::qWait(450);
            check(!familyBox->isVisible()&&run->text()=="Run search","04 single search restored");
        }
    }
    const auto initialPreview=preview();
    check(shell.designStudyDock&&shell.designStudyDock->property("designPanelExposed").toBool()
          &&initialPreview.value("axis").toString()=="z"&&initialPreview.value("gas").toString()=="gas"
          &&initialPreview.value("coordinate").toDouble()==0.413,"Study exposes G-2 gas and plane preview inputs");
    auto revision=engine.stateRevision;
    if(qEnvironmentVariableIntValue("EVOLVER_VERIFY_LIMIT_SETUP")==1){
        // The route edits the design outside an event handler, so Qt keeps the
        // replaced panel until the next wait ends. Delete it now, as after a click.
        auto settle=[](int ms){
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            QTest::qWait(ms);
        };
        // FIX-185: the whole reason stays in view wherever the form is scrolled.
        auto blocked=[&](QString reason){
            settle(500);
            auto run=button("limitRun");
            auto scroll=shell.designStudyDock?qobject_cast<QScrollArea *>(shell.designStudyDock->widget()):nullptr;
            auto visible=[&]{
                for(auto label:shell.findChildren<QLabel *>())
                    if(label->text()==reason&&label->isVisible()&&label->visibleRegion().contains(label->rect())
                       &&label->heightForWidth(label->width())<=label->height())return true;
                return false;
            };
            QStringList hidden;
            if(!visible())hidden<<"as shown";
            if(scroll){
                auto bar=scroll->verticalScrollBar();
                const int saved=bar->value();
                for(int value:{bar->minimum(),bar->maximum()}){
                    bar->setValue(value);
                    QTest::qWait(50);
                    if(!visible())hidden<<(value==bar->minimum()?"at the top":"at the end");
                }
                bar->setValue(saved);
                QTest::qWait(50);
            }
            check(run&&run->isVisible()&&!run->isEnabled(),"Run is off: "+reason);
            check(scroll&&hidden.isEmpty(),"blocked with visible reason "+reason+(hidden.isEmpty()?QString():" Hidden "+hidden.join(", ")));
            check(run&&run->toolTip()==reason,"Run's tooltip gives the reason: "+reason);
        };
        auto axis=shell.findChild<QComboBox *>("limit_axis");
        if(!check(axis&&axis->isVisible()&&!axis->accessibleName().isEmpty(),"named axis control"))return 1;
        for(QString direction:{"x","y","z"}){
            axis->setCurrentIndex(axis->findData(direction));
            QTest::qWait(450);
            auto expected=initialPreview;
            expected["axis"]=direction;
            check(preview()==expected&&button("limitRun")->isEnabled(),"model axis "+direction+" retains gas and plane");
        }
        set("lower","nan");
        blocked("Enter finite values in every field.");
        set("lower","1");
        blocked("Order the bounds and use a positive width and nonnegative tolerance.");
        set("lower","-1");
        set("attempt_s","599");
        blocked("Check the attempt budget and worker limits. Silence must fit within the deadline.");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/blocked-setup.png"),"blocked setup capture");
        set("attempt_s","3600");
        QTest::qWait(500);
        check(button("limitRun")->isEnabled()&&button("limitRun")->toolTip().isEmpty(),"valid limits enable Run and drop the reason");
        // SE-FIT A2: gas volume uses the same form, range fields and preview.
        auto parameter=shell.findChild<QComboBox *>("limit_parameter");
        auto lowerField=shell.findChild<QLineEdit *>("limit_lower");
        if(!check(parameter&&lowerField&&parameter->isVisible()&&parameter->currentData()=="signed_bond","named parameter control defaults to signed Bo"))return 1;
        parameter->setCurrentIndex(parameter->findData("gas_volume"));
        blocked("Enter positive gas volumes.");
        check(lowerField->accessibleName()=="Lower volume (L0^3)","volume bounds name their unit");
        set("lower","0.2");set("upper","0.35");set("width","0.02");
        auto weightless=shell.design;
        weightless.gravity.enabled=false;
        shell.applyDesignEdit(weightless,"Disable gravity for setup verification");
        settle(500);
        check(button("limitRun")->isEnabled(),"volume search needs no uniform gravity");
        const auto copied=QJsonDocument::fromJson(Verify::copiedText([&] { button("limitCopySpec")->click(); }).toUtf8()).object();
        QString copyWhy;
        const auto request=Mcp::parseLimitSearch(copied,&copyWhy);
        check(request&&request->gasVolume()&&request->spec.lo==0.2&&request->spec.hi==0.35,"copied volume specification passes the shared MCP validation "+copyWhy);
        shell.designUndo.undo();
        shell.runDesignAction("design.limit_search");   // Undo rebuilds the Study panel
        settle(600);
        // SE-FIT A2: a design parameter marked runtime, with its unit and legal range.
        parameter=shell.findChild<QComboBox *>("limit_parameter");
        if(!check(parameter,"parameter control after Undo"))return 1;
        parameter->setCurrentIndex(parameter->findData("runtime_parameter"));
        set("lower","-1");set("upper","1");
        blocked("Mark a design parameter as runtime first.");
        parameter->setCurrentIndex(parameter->findData("gas_volume"));
        auto writable=shell.design;
        writable.parameters.append({"load","load_bo","0.25",false});
        writable.gravity.bond="load_bo";
        shell.applyDesignEdit(writable,"Add load parameter for setup verification");
        shell.designSelection="load";
        shell.renderDesign();
        shell.showDesignPanel("Properties");
        settle(500);
        auto mark=shell.findChild<QCheckBox *>("designParameterRuntime");
        if(!check(mark&&!mark->isChecked(),"parameter properties offer the runtime mark"))return 1;
        mark->click();
        settle(500);
        check(!shell.design.parameters.isEmpty()&&shell.design.parameters.last().runtime,"runtime mark edits the design");
        shell.runDesignAction("design.limit_search");
        settle(600);
        parameter=shell.findChild<QComboBox *>("limit_parameter");
        if(!check(parameter,"parameter control for the marked design"))return 1;
        parameter->setCurrentIndex(parameter->findData("runtime_parameter"));
        auto name=shell.findChild<QComboBox *>("limit_runtime_name"),unit=shell.findChild<QComboBox *>("limit_runtime_unit");
        if(!check(name&&unit&&name->currentData()=="load_bo"&&unit->currentIndex()<0,"one marked parameter is chosen, its unit is not assumed"))return 1;
        set("lower","-1");set("upper","1");set("legal_lower","-0.5");set("legal_upper","0.5");
        QTest::qWait(500);
        check(!button("limitRun")->isEnabled(),"undeclared unit blocks the search");
        unit->setCurrentIndex(unit->findData("1"));
        blocked("Keep the bounds inside the legal range.");
        set("legal_lower","-2");set("legal_upper","2");
        QTest::qWait(500);
        check(button("limitRun")->isEnabled()&&unit->isVisible(),"runtime parameter setup accepted");
        check(shell.screen()->grabWindow(shell.winId()).save(directory+"/runtime-setup.png"),"runtime setup capture");
        const auto runtimeRequest=Mcp::parseLimitSearch(QJsonDocument::fromJson(Verify::copiedText([&] { button("limitCopySpec")->click(); }).toUtf8()).object(),&copyWhy);
        check(runtimeRequest&&runtimeRequest->runtime&&runtimeRequest->runtime->name=="load_bo"&&runtimeRequest->runtime->lo==-2&&runtimeRequest->spec.lo==-1,"copied runtime specification passes the shared MCP validation "+copyWhy);
        parameter->setCurrentIndex(parameter->findData("gas_volume"));
        QTest::qWait(500);
        check(!unit->isVisible(),"runtime rows hide for a gas volume");
        set("lower","0.2");set("upper","0.35");
        shell.designUndo.undo();
        shell.designUndo.undo();
        shell.runDesignAction("design.limit_search");
        settle(600);
        parameter=shell.findChild<QComboBox *>("limit_parameter");
        lowerField=shell.findChild<QLineEdit *>("limit_lower");
        if(!check(parameter&&lowerField&&parameter->currentData()=="gas_volume"&&lowerField->text()=="0.2","rebuilt panel keeps the volume search"))return 1;
        if(auto scope=shell.findChild<QComboBox *>("limit_scope")){
            scope->setCurrentIndex(scope->findData("family"));
            QTest::qWait(500);
            check(!parameter->isVisible()&&lowerField->accessibleName()=="Lower Bo","a family searches signed Bo only");
            scope->setCurrentIndex(scope->findData("single"));
        }
        parameter->setCurrentIndex(parameter->findData("signed_bond"));
        set("lower","-1");set("upper","1");set("width","0.0625");
        QTest::qWait(500);
        check(parameter->isVisible()&&lowerField->accessibleName()=="Lower Bo"&&button("limitRun")->isEnabled(),"signed Bo setup restored");
        auto missing=d;
        missing.features.last().suppressed=true;
        shell.applyDesignEdit(missing,"Suppress gas for setup verification");
        shell.runDesignAction("design.limit_search");
        blocked("Select an active gas body.");
        auto gasBox=shell.findChild<QComboBox *>("limit_gas");
        check(gasBox&&gasBox->count()==0&&preview()["gas"].toString().isEmpty(),"suppressed gas absent");
        shell.designUndo.undo();
        shell.runDesignAction("design.limit_search");
        settle(600);
        check(button("limitRun")&&button("limitRun")->isEnabled()&&preview()==initialPreview,
              "undo restores gas and valid setup");
        check(engine.stateRevision==revision&&limitSearchEvidence(shell).isEmpty(),"setup dispatches no solve");
        log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
        return pass?0:1;
    }
    if(retryMode=="1"||finishedRetry){
        auto retries=shell.findChild<QCheckBox *>("limit_retries");
        auto table=shell.findChild<QTableWidget *>("limitAttempts");
        auto transcript=shell.findChild<QPlainTextEdit *>("limitWorkerLog");
        auto details=shell.findChild<QLabel *>("limitLiveDetails");
        auto interval=shell.findChild<QWidget *>("limitLiveGraphic");
        auto liveTitle=shell.findChild<QLabel *>("limitLiveTitle");
        auto liveSubtitle=shell.findChild<QLabel *>("limitLiveSubtitle");
        auto fact=[&](QString name){auto l=shell.findChild<QLabel *>(name);return l&&l->isVisible()?l->text():QString();};
        if(!check(retries&&table&&transcript&&details&&interval&&!retries->isChecked()
                  &&retries->text()=="Retry once from verified input","replacement disabled by default"))return 1;
        retries->setChecked(true);
        button("limitRun")->click();
        auto index=[&](QString id){
            for(int i=0;i<table->rowCount();++i)if(table->item(i,0)->text()==id)return i;
            return -1;
        };
        auto solving=[&](QString id){
            int i=index(id);
            return i>=0&&table->item(i,2)->text()=="solve"&&table->item(i,3)->text()=="Running";
        };
        auto waitSolve=[&](QString id){
            QElapsedTimer clock;clock.start();
            while(!solving(id)&&clock.elapsed()<600000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
            return check(table->isVisible()&&solving(id),"active solve "+id);
        };
        if(!waitSolve("p03.a1"))return 1;
        auto worker=limitSearchVerificationWorker(shell);
        if(!check(worker&&worker!=&engine&&worker->childProcessId()>0,"isolated midpoint worker"))return 1;
        worker->terminateOwnedProcess("Verification exit at probe 03");
        if(!waitSolve("p04.a1"))return 1;
        {
            // SE-FIT B5: an adaptive search states times but no estimate.
            QTest::qWait(400);
            const auto live=fact("limitActivity_state");
            check(live.contains("Elapsed: ")&&live.contains("Last progress: ")&&!live.contains("left")&&!live.contains('%')
                  &&fact("limitActivity_stage")=="solve"&&fact("limitActivity_progress").contains(" s ago")
                  &&fact("limitActivity_budget").contains(" s   /   "),"02 live stage, elapsed time and last progress without an estimate: "+live);
        }
        check(interval->isVisible()&&interval->accessibleDescription().startsWith("0 to 0.5, Width 0.5")
              &&table->rowCount()==6,"supported interval after one replacement");
        check(liveTitle&&liveTitle->isVisible()&&liveTitle->text()=="Limit search"&&liveSubtitle
              &&liveSubtitle->text().contains("Model frame")&&liveSubtitle->text().contains("Cold starts"),
              "live heading with event subtitle");
        QStringList runs;
        for(QString id:{"p03.a1","p03.a2"}){
            const int i=index(id);
            if(!check(i>=0,"retained "+id))return 1;
            table->selectRow(i);
            auto row=table->item(i,0)->data(Qt::UserRole).toJsonObject();
            const auto run=row["run_id"].toString();
            check(!run.isEmpty()&&!runs.contains(run)&&details->text().contains(run)
                  &&transcript->isReadOnly()&&transcript->toPlainText().startsWith("SHA-256 verified"),
                  "selected verified log "+id+" "+run);
            runs.append(run);
            check(id=="p03.a1"?row["verdict"]=="worker_exit":row["retry_verified"].toBool()&&row["side"]=="above",
                  "worker verdict "+id);
        }
        // Worker log is an event timeline; the verified transcript sits behind Show log.
        {
            const auto events=limitTimeline(shell);
            int exited=-1,restarted=-1,verified=-1,published=-1;bool timed=true;
            for(int i=0;i<events.size();++i){
                const auto e=events.at(i).toObject();
                timed&=QTime::fromString(e["time"].toString(),"HH:mm:ss").isValid();
                if(e["attempt_id"]=="p03.a1"&&e["event"]=="Worker exited")exited=i;
                if(e["attempt_id"]=="p03.a2"&&e["event"]=="Started a replacement private worker.")restarted=i;
                if(e["attempt_id"]=="p03.a2"&&e["event"]=="Verified inputs (engine, model, commands).")verified=i;
                if(e["attempt_id"]=="p03.a2"&&e["event"].toString().startsWith("Published"))published=i;
            }
            auto timeline=shell.findChild<QTableWidget *>("limitTimeline");
            auto showLog=button("limitShowLog");
            check(timed&&exited>=0&&restarted>exited&&verified>restarted&&published>verified&&timeline&&timeline->isVisible()&&timeline->rowCount()==events.size()
                  &&!transcript->isVisible(),"worker events timeline orders exit, replacement, verified inputs");
            if(timeline&&showLog&&exited>=0){
                timeline->cellClicked(exited,0);
                QTest::qWait(50);
                const bool linked=table->currentRow()==index("p03.a1");
                showLog->click();
                QTest::qWait(50);
                const bool reachable=transcript->isVisible()&&!timeline->isVisible()
                    &&transcript->toPlainText().startsWith("SHA-256 verified");
                showLog->click();
                QTest::qWait(50);
                check(linked&&reachable&&timeline->isVisible()&&!transcript->isVisible(),
                      "timeline event opens its attempt and verified log");
            }
            table->selectRow(index("p03.a2"));
            QTest::qWait(50);
        }
        check(fact("limitSelectedAttempt_heading")=="Selected probe   /   p03"
              &&fact("limitSelectedAttempt_attempt")=="p03.a2"&&fact("limitSelectedAttempt_run")==runs.last()
              &&fact("limitSelectedAttempt_convergence")=="Met"&&fact("limitSelectedAttempt_event")=="Above plane"
              &&fact("limitSelectedAttempt_inputs").startsWith("Verified")
              &&fact("limitActivity_probe").startsWith("p04.a1")&&fact("limitActivity_budget").endsWith("/   3600 s")
              &&button("limitStop")->isVisible(),"selected convergence and live time budget");
        // Dock facts keep each label beside its value (Responsive::tame
        // stacks narrow forms unless they opt out with compactNumericRows).
        auto besideLabel=[&](QString name){
            auto value=shell.findChild<QLabel *>(name);
            auto form=value?qobject_cast<QFormLayout *>(value->parentWidget()->layout()):nullptr;
            auto label=form?form->labelForField(value):nullptr;
            if(!label||!label->isVisible())return false;
            const auto a=label->geometry(),b=value->geometry();
            return b.left()>=a.right()&&b.top()<a.bottom()&&a.top()<b.bottom();
        };
        auto shown=[&](QString name){auto w=shell.findChild<QWidget *>(name);return w&&w->isVisible();};
        check(!shown("designStudy_generate")&&!shown("designSweepMode")&&!shown("designStudy_solve")&&shown("limitStop"),
              "dock hides generic Study controls during the search");
        check(besideLabel("limitSelectedAttempt_attempt")&&besideLabel("limitActivity_probe"),
              "dock facts label beside value");
        // Screen 02 dock: the selected probe lists every attempt (Attempt /
        // Worker / Evidence); Open run sits beside Stop for the selected run.
        {
            auto sub=shell.findChild<QTableWidget *>("limitProbeAttempts");
            auto cell=[&](int r,int c){return sub&&sub->item(r,c)?sub->item(r,c)->text():QString();};
            const auto firstRun=table->item(index("p03.a1"),6)?table->item(index("p03.a1"),6)->text():QString();
            check(sub&&sub->isVisible()&&sub->rowCount()==2&&cell(0,0)=="p03.a1"&&cell(0,1)=="Exited"
                  &&cell(0,2)==firstRun&&!firstRun.isEmpty()&&cell(1,0)=="p03.a2"&&cell(1,1)=="Completed"
                  &&cell(1,2)==runs.last()&&sub->currentRow()==1,
                  "dock lists the selected probe's attempts");
            check(sub&&sub->viewport()->visibleRegion().contains(sub->viewport()->rect())&&sub->horizontalHeader()->isVisible(),"dock attempt table fully visible");
            auto rowGap=[&](QString a,QString b){
                auto x=shell.findChild<QLabel *>(a),y=shell.findChild<QLabel *>(b);
                return x&&y?y->mapTo(&shell,QPoint(0,0)).y()-x->mapTo(&shell,QPoint(0,0)).y()-x->height():999;
            };
            const int gap=rowGap("limitSelectedAttempt_attempt","limitSelectedAttempt_run");
            // Facts rows use 4 px spacing; allow twice that.
            check(gap>=0&&gap<=8,
                  "dock fact rows stay compact under the attempt table");
            check(fact("limitProbeNote").startsWith("All 2 attempts of this probe are retained."),
                  "dock notes retained attempts");
            auto open=button("limitOpenRun"),stop=button("limitStop");
            const auto folder=open?open->property("folder").toString():QString();
            check(open&&stop&&open->isVisible()&&open->isEnabled()&&QFileInfo(folder).isDir()
                  &&QFileInfo(folder).fileName()==runs.last()&&open->geometry().right()<stop->geometry().left()
                  &&qAbs(open->geometry().center().y()-stop->geometry().center().y())<=2,
                  "Open run beside Stop targets the selected run");
            if(sub){
                sub->cellClicked(0,0);
                QTest::qWait(50);
                check(table->currentRow()==index("p03.a1")&&fact("limitSelectedAttempt_attempt")=="p03.a1"
                      &&sub->currentRow()==0&&QFileInfo(button("limitOpenRun")->property("folder").toString()).fileName()==firstRun,
                      "dock attempt row selects its attempt");
                table->selectRow(index("p03.a2"));
                QTest::qWait(50);
            }
        }
        // Header actions. Open folder is not clicked (Explorer would take focus);
        // Copy as JSON is clicked and the user clipboard restored afterwards.
        auto openFolder=button("limitOpenFolder"),copyJson=button("limitCopyJson");
        if(check(openFolder&&copyJson,"monitor header actions exist")){
            const auto folder=openFolder->property("folder").toString();
            check(openFolder->isVisible()&&openFolder->isEnabled()&&QFileInfo(folder).isDir()
                  &&QDir(folder).exists("runs"),"open folder targets the private search folder");
            auto clipboard=QGuiApplication::clipboard();
            const auto saved=clipboard->text();
            const auto copied=QJsonDocument::fromJson(Verify::copiedText([&] { copyJson->click(); }).toUtf8()).object();
            clipboard->setText(saved);
            const auto rows=copied["attempts"].toArray();
            check(copyJson->isVisible()&&copied==limitLiveRecord(shell)&&rows.size()==table->rowCount()
                  &&copied["search"].toObject()["start"]=="cold","copy as JSON carries the live record");
        }
        capture("02");
        if(finishedRetry){
            QElapsedTimer clock;clock.start();
            while(clock.elapsed()<1200000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
            const auto record=limitSearchEvidence(shell);
            const auto bracket=record["bracket"].toObject();
            const auto rows=record["probes"].toArray();
            QSet<QString> probes,accepted;
            for(auto value:rows){
                const auto row=value.toObject();
                probes.insert(row["probe"].toString());
                if(!row["side"].toString().isEmpty())accepted.insert(row["run_id"].toString());
            }
            check(record["qualified"].toBool()&&rows.size()==8&&probes.size()==7
                  &&accepted.size()==7&&!accepted.contains(runs.first())&&accepted.contains(runs.last()),
                  "seven successful probes after one worker exit");
            check(bracket["lower"].toString().toDouble()==0.375&&bracket["upper"].toString().toDouble()==0.4375
                  &&accepted.contains(bracket["lower_run"].toString())&&accepted.contains(bracket["upper_run"].toString()),
                  "G-2 bounds link successful runs");
            // Reference 03 Search history after a replacement: counts include the
            // worker exit and retry, and the link selects the first p03 attempt.
            shell.setProperty("limitReportOpen",true);
            shell.fluidResultsTab=0;
            shell.showDesignPanel("Results");
            QTest::qWait(800);
            {
                auto report=shell.findChild<QWidget *>("limitReport");
                auto history=report?report->findChild<QLabel *>("limitHistorySummary"):nullptr;
                auto tabs=shell.findChild<QTabBar *>("limitProbeTabs");
                auto probesTable=shell.findChild<QTableWidget *>("limitProbes");
                const auto shownHistory=history?QTextDocumentFragment::fromHtml(history->text()).toPlainText()
                    .replace(QChar(0xa0),' '):QString();
                check(history&&history->isVisible()&&shownHistory=="Search history   ·   7 accepted probes   ·   1 worker exit"
                      "   ·   1 successful retry   ·   Inspect both attempts at probe p03",
                      "finished search history counts the exit and retry [shown: "+shownHistory+"]");
                if(tabs)tabs->setCurrentIndex(0);
                if(history)emit history->linkActivated("#p03");
                QTest::qWait(100);
                const auto first=probesTable?probesTable->currentRow():-1;
                check(history&&tabs&&tabs->currentIndex()==2&&first>=0
                      &&rows.at(first).toObject()["attempt_id"]=="p03.a1",
                      "search history link selects the first p03 attempt");
            }
            check(engine.stateRevision==revision,"completed retry leaves live design unchanged");
            log<<(pass?"RESULT PASS":"RESULT FAIL")<<'\n';
            return pass?0:1;
        }
        // The screen 04 Stop check leaves a cancelled family attempt's log in the
        // same private root, so look for the log of the failed probe's run.
        QDirIterator logs(directory,{"attempt-log.txt"},QDir::Files,QDirIterator::Subdirectories);
        QString path;
        while(logs.hasNext()&&path.isEmpty()){
            const auto next=logs.next();
            if(QFileInfo(next).dir().dirName()==runs.first())path=next;
        }
        if(!check(!path.isEmpty(),"failure log located"))return 1;
        QFile original(path);
        if(!check(QFileInfo(path).dir().dirName()==runs.first()&&original.rename(path+".held"),"withhold private failure log"))return 1;
        table->selectRow(index("p03.a1"));
        check(transcript->toPlainText()=="Worker log unavailable.","missing log clears previous verified text");
        table->selectRow(index("p03.a2"));
        QFile altered(path);
        const bool created=altered.open(QIODevice::WriteOnly|QIODevice::NewOnly);
        if(created){altered.write("changed");altered.close();}
        table->selectRow(index("p03.a1"));
        check(created&&transcript->toPlainText()=="Worker log verification failed.","changed log refused without displaying bytes");
        if(created)altered.remove();
        if(!check(original.rename(path),"restore original failure log"))return 1;
        check(solving("p04.a1")&&button("limitStop")->isEnabled(),"next solve active through inspection");
        button("limitStop")->click();
        QElapsedTimer clock;clock.start();
        while(clock.elapsed()<30000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
        check(!limitSearchEvidence(shell).isEmpty()&&!limitSearchEvidence(shell)["qualified"].toBool()
              &&engine.stateRevision==revision,"Stop leaves live design unchanged");
        {
            // SE-FIT B5: the stopped row stays stopped in the saved report.
            const auto saved=limitSearchEvidence(shell);
            const auto last=saved["probes"].toArray().last().toObject();
            QFile state(QFileInfo(path).dir().absoluteFilePath("../"+last["run_id"].toString()+"/status.json"));
            check(last["attempt_id"]=="p04.a1"&&last["verdict"]=="stopped"&&state.open(QIODevice::ReadOnly)
                  &&QJsonDocument::fromJson(state.readAll()).object()["status"]=="cancelled","02 the stopped attempt is recorded as stopped and cancelled");
        }
        QTest::qWait(600);
        check(shown("designStudy_generate")&&shown("designSweepMode")&&!button("limitStop")->isEnabled(),"Study controls return after the search");
        return pass?0:1;
    }
    auto run=[&](bool captureLive){
        QTest::qWait(400);
        auto b=button("limitRun");
        if(!check(b&&b->isEnabled(),"valid job enabled"))return QJsonObject{};
        b->click();
        if(captureLive){
            capture("02");
            // Reference 02: the waiting axis is the search bracket with
            // labelled end ticks, not an empty line.
            auto graphic=shell.findChild<QWidget *>("limitLiveGraphic");
            auto field=[&](QString key){auto e=shell.findChild<QLineEdit *>("limit_"+key);return e?e->text():QString();};
            const auto ends=QStringList{QString::number(field("lower").toDouble(),'g',QLocale::FloatingPointShortest),
                                        QString::number(field("upper").toDouble(),'g',QLocale::FloatingPointShortest)};
            if(graphic)graphic->repaint();
            check(graphic&&graphic->isVisible()&&graphic->property("limitAxisPainted").toStringList()==ends,
                  "02 interval axis labels the search bracket ends "+ends.join(" / "));
        }
        QElapsedTimer clock;clock.start();
        while(clock.elapsed()<1200000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
        const auto result=limitSearchEvidence(shell);
        log<<"job "<<result["state"].toString()<<" "<<result["reason"].toString()<<" "<<result["error"].toString()<<'\n';
        return result;
    };
    auto result=run(true);
    QFile output(directory+"/g2.json");
    if(output.open(QIODevice::WriteOnly))output.write(QJsonDocument(result).toJson());
    auto b=result["bracket"].toObject();
    if(!check(result["qualified"].toBool()&&b["lower"].toString().toDouble()==0.375&&b["upper"].toString().toDouble()==0.4375,"G-2 crossing"))return 1;
    QTest::qWait(400);
    if(!check(button("limitReview")&&button("limitReview")->isVisible(),"Review available"))return 1;
    button("limitReview")->click();
    QTest::qWait(800);
    capture("03",b);
    if(!check(button("limitToggleReport")!=nullptr,"viewport toggle available"))return 1;
    button("limitToggleReport")->click();
    QTest::qWait(500);
    auto ordinary=shell.findChild<QWidget *>("fluidResultsTable");
    auto centre=shell.findChild<QWidget *>("limitReport");
    check(ordinary&&ordinary->isVisible()&&centre&&!centre->isVisible(),
          "viewport return restores ordinary Results table");
    {
        auto results=shell.findChild<QWidget *>("limitResults");
        auto toggle=button("limitToggleReport");
        auto history=shell.findChild<QComboBox *>("limitHistory");
        check(results&&toggle&&history&&results->isAncestorOf(toggle)&&results->isAncestorOf(history)
              &&toggle->isVisible()&&history->isVisible()&&toggle->text()=="Show probe table in centre",
              "viewport return moves toggle and chooser back to the dock");
    }
    {
        auto summary=shell.findChild<QLabel *>("limitDockSummary");
        auto event=shell.findChild<QLabel *>("limitDockEvent");
        check(summary&&event&&summary->isVisible()&&event->isVisible()
              &&summary->text().contains("Geometric crossing")&&event->text().contains("Model frame"),
              "viewport return shows outcome and event in the dock");
    }
    // The route changes panels outside an event handler, so Qt keeps the replaced
    // panel and report until the next wait ends. Delete them now, as after a click.
    auto settle=[](int ms){
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QTest::qWait(ms);
    };
    // Results covers Study. Re-expose its model-frame preview before orbit.
    shell.showDesignPanel("Study");
    settle(600);
    check(QTest::qWaitFor([&]{return preview()==initialPreview;},5000),"Study restores preview after review");
    auto camera=shell.viewport->camera.view;
    shell.viewport->orbit(90,30);
    QTest::qWait(300);
    check(camera!=shell.viewport->camera.view,"camera actually moved");
    capturePreview("orbit");
    check(preview()==initialPreview,"orbit preserves model-frame preview inputs");
    set("lower",b["lower"].toString());set("upper",b["upper"].toString());
    auto repeat=run(false);
    auto extent=[](QJsonObject r,QString value){
        for(auto v:r["probes"].toArray())if(v.toObject()["bond"].toString()==value)return v.toObject()["extreme"].toString();
        return QString();
    };
    for(auto key:{"lower","upper"}) {
        auto value=b[key].toString();
        auto z=extent(result,value);
        check(!z.isEmpty()&&extent(repeat,value)==z,"fresh model-frame extreme unchanged after orbit at Bo "+value);
    }
    QTest::qWait(400);
    check(repeat["qualified"].toBool()&&repeat["probes"].toArray().size()==2,"two-probe replay qualified");
    if(!check(button("limitReview")&&button("limitReview")->isVisible(),"replay review available"))return 1;
    button("limitReview")->click();
    settle(800);
    auto history=shell.findChild<QComboBox *>("limitHistory");
    auto status=shell.findChild<QLabel *>("limitVerification");
    auto heading=shell.findChild<QLabel *>("limitHeading");
    const auto first=result["search_id"].toString();
    if(!check(history&&history->isVisible()&&status&&heading&&history->count()==2
              &&history->currentData().toString()==repeat["search_id"].toString()
              &&history->itemData(1).toString()==first,"history lists replay then original"))return 1;
    {
        auto report=shell.findChild<QWidget *>("limitReport");
        check(report&&report->isVisible()&&report->isAncestorOf(history),"two-search chooser in report header");
        // An overlay layout pass must not ask for another frame.
        const int before=shell.viewport->frames;
        QTest::qWait(1000);
        const int drawn=shell.viewport->frames-before;
        check(drawn<=10,QString("idle Results leaves the viewport still (%1 frames in 1 s)").arg(drawn));
    }
    // Change only private artifacts generated inside this verification directory.
    QDirIterator roots(directory,QStringList{"limit-search-*"},QDir::Dirs|QDir::NoDotAndDotDot);
    QString runs;
    while(roots.hasNext()){
        auto path=roots.next()+"/runs/";
        if(QFile::exists(path+first+"/limit-search.json"))runs=path;
    }
    if(!check(!runs.isEmpty(),"private evidence located"))return 1;
    const auto runId=b["lower_run"].toString();
    for(auto relative:{first+"/limit-search.json",runId+"/model.fe",runId+"/run.cmd",runId+"/solved.dmp"}){
        QFile artifact(runs+relative);
        if(!check(artifact.open(QIODevice::ReadWrite),"open private "+relative))return 1;
        const auto size=artifact.size();
        if(!check(artifact.seek(size)&&artifact.write(" ")==1&&artifact.flush(),"append to "+relative))return 1;
        artifact.close();
        history->setCurrentIndex(1);
        check(history->currentIndex()==0&&limitSearchEvidence(shell)==repeat
              &&status->text().contains("Retained"),"changed "+relative+" keeps replay visible");
        if(!check(artifact.resize(size),"restore "+relative))return 1;
    }
    history->setCurrentIndex(1);
    auto restored=limitSearchEvidence(shell);
    check(history->currentIndex()==1&&restored["search_id"]==first
          &&restored["probes"]==result["probes"]&&restored["probes"].toArray().size()==7
          &&status->text().contains("verified")&&!heading->text().contains("Historical"),
          "verified original seven probes on current design");
    capture("03-reopened",b);
    button("limit_lower_run")->click();
    for(QString fileName:{"model.fe","solved.dmp"}){
        const auto path=runs+runId+"/"+fileName;
        QFile artifact(path);
        if(!check(artifact.rename(path+".missing"),"withhold private "+fileName))return 1;
        button(fileName=="model.fe"?"limitInput":"limitDump")->click();
        const bool refused=status->text()==fileName+" unavailable for "+runId
            &&!shell.findChild<QPlainTextEdit *>("limitPreview");
        if(!check(artifact.rename(path),"restore private "+fileName))return 1;
        check(refused,"missing "+fileName+" refused on use");
    }
    QFile savedLog(runs+runId+"/transcript.txt");
    const auto original=savedLog.fileName();
    if(!check(savedLog.rename(original+".held"),"withhold private transcript"))return 1;
    auto refusedLog=[&](QString reason){
        button("limitLog")->click();
        check(status->text()==reason+" Run "+runId&&!shell.findChild<QPlainTextEdit *>("limitPreview"),reason);
    };
    refusedLog("Worker log unavailable.");
    QFile changedLog(original);
    const bool created=changedLog.open(QIODevice::NewOnly|QIODevice::WriteOnly);
    const bool written=created&&changedLog.write("changed")==7;
    changedLog.close();
    if(written)refusedLog("Worker log verification failed.");
    const bool restoredLog=(!created||changedLog.remove())&&savedLog.rename(original);
    if(!check(written&&restoredLog,"restore private transcript"))return 1;
    auto changed=shell.design;
    changed.features[1].name="Renamed gas";
    shell.applyDesignEdit(changed,"History design label");
    settle(700);
    auto historical=[&]{
        auto label=shell.findChild<QLabel *>("limitHeading");
        return label&&label->isVisible()&&label->text().contains("Historical design");
    };
    check(historical()&&limitSearchEvidence(shell)==restored,"edit marks unchanged report historical");
    shell.designUndo.undo();
    settle(700);
    auto currentHeading=shell.findChild<QLabel *>("limitHeading");
    check(currentHeading&&currentHeading->isVisible()&&!historical()
          &&shell.design.sha256Hex()==d.sha256Hex(),"undo restores current design");
    check(engine.stateRevision==revision,"no live model revision change");
    return pass?0:1;
}
