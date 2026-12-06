#include <QDesktopServices>
#include <QUrl>
#include "regimeview.h"
#include "regimeplot.h"
#include "regimepanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../theme.h"
#include "../automation.h"
#include "../mcp/sessions.h"
#include "../research/project.h"
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QDateTime>
#include <QVBoxLayout>
#include <cmath>
using namespace Fluid;
namespace {
std::optional<QByteArray> read(const QString &path) { QFile f(path); if(!f.open(QIODevice::ReadOnly)||f.size()>64*1024*1024) return {}; return f.readAll(); }
QString project(Shell &s) { auto root=s.property("researchProject").toString(); if(root.isEmpty()&&s.automation) root=s.automation->sessions().project; QString why; return Research::loadProject(root,&why)?root:QString(); }
// E-V branches for one theta: one colour per class, unstable continuation dotted.
class EvPlot:public QWidget {
public:
    QVector<RegimePoint> points; double theta=NAN; int selected=-1;
    EvPlot() { setObjectName("regimeEvPlot"); setMinimumSize(320,200); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const bool dark=Theme::current()==Theme::Scheme::Dark; const auto &t=Theme::tokens(Theme::current());
        p.fillRect(rect(),palette().base()); const QRectF a=QRectF(rect()).adjusted(64,24,-12,-34);
        p.setPen(t.text); p.drawText(QRectF(8,4,width()-16,18),Qt::AlignLeft|Qt::AlignVCenter,std::isfinite(theta)?QString("Energy against V at θ %1° (engine values)").arg(theta):QString("Select a map cell"));
        QMap<QString,QVector<RegimePoint>> branches; double x0=INFINITY,x1=-INFINITY,y0=INFINITY,y1=-INFINITY;
        for(const auto &q:points) if(q.theta==theta) { branches[q.family].append(q); x0=std::min(x0,q.v); x1=std::max(x1,q.v); y0=std::min(y0,q.energy); y1=std::max(y1,q.energy); }
        if(branches.isEmpty()) return;
        if(x1==x0) { x0-=.5; x1+=.5; }
        if(y1==y0) { y0-=.5; y1+=.5; }
        const auto at=[&](double x,double y){ return QPointF(a.left()+a.width()*(x-x0)/(x1-x0),a.bottom()-a.height()*(y-y0)/(y1-y0)); };
        p.setPen(t.mutedText); p.drawRect(a);
        for(auto &branch:branches) {
            std::sort(branch.begin(),branch.end(),[](const auto &u,const auto &v){ return u.v<v.v; });
            for(int k=0;k+1<branch.size();++k) { const auto &u=branch[k],&v=branch[k+1]; p.setPen(QPen(regimeClassColor(u.cls,dark),2,u.negative>0&&v.negative>0?Qt::DotLine:Qt::SolidLine)); p.drawLine(at(u.v,u.energy),at(v.v,v.energy)); }
            for(const auto &u:branch) { p.setPen(QPen(palette().base().color(),2)); p.setBrush(regimeClassColor(u.cls,dark)); p.drawEllipse(at(u.v,u.energy),4,4); }
        }
        if(selected>=0&&selected<points.size()&&points[selected].theta==theta) { p.setBrush(Qt::NoBrush); p.setPen(QPen(t.text,2)); p.drawEllipse(at(points[selected].v,points[selected].energy),7,7); }
        p.setPen(t.text); p.drawText(QRectF(a.left(),a.bottom()+4,a.width(),16),Qt::AlignHCenter,"V*");
        p.drawText(QRectF(2,a.top(),60,16),Qt::AlignRight,QString::number(y1,'g',5)); p.drawText(QRectF(2,a.bottom()-16,60,16),Qt::AlignRight,QString::number(y0,'g',5));
        p.drawText(QRectF(a.left()-30,a.bottom()+4,60,16),Qt::AlignHCenter,QString::number(x0,'g',5)); p.drawText(QRectF(a.right()-30,a.bottom()+4,60,16),Qt::AlignHCenter,QString::number(x1,'g',5));
        p.setPen(t.mutedText); p.drawText(QRectF(a.left(),a.bottom()+18,a.width(),14),Qt::AlignRight,"dotted: negative eigenvalues (unstable)");
    }
};
// One view per Shell; data reloads from the last finished output on show.
class View:public QWidget {
public:
    Shell &shell; QString folder; QVector<RegimePoint> points; QVector<RegimeBoundary> boundaries; QVector<RegimeWinner> winners;
    QComboBox *geometry,*trace,*colourBy; RegimePlot *map; EvPlot *ev; QTableWidget *table; QLabel *inspector,*status; QPushButton *load,*exporter; int point=-1;
    // D-243: while shown, the map refreshes when the running map's points change (file reads only).
    QTimer *live; QString signature; bool liveRun=false;
    explicit View(Shell &s):shell(s) {
        setObjectName("regimeMapView"); auto layout=new QVBoxLayout(this);
        auto top=new QHBoxLayout; layout->addLayout(top);
        geometry=new QComboBox; geometry->setObjectName("regimeGeometryValue"); top->addWidget(new QLabel("Geometry")); top->addWidget(geometry,1);
        trace=new QComboBox; trace->setObjectName("regimeCompareTrace"); top->addWidget(new QLabel("Compare")); top->addWidget(trace,1);
        colourBy=new QComboBox; colourBy->setObjectName("regimeColourBy"); colourBy->addItems({"Least-energy class","Point type"}); top->addWidget(new QLabel("Colour by")); top->addWidget(colourBy);
        colourBy->setToolTip("Point type colours each point by its own Hessian record: minimum, saddle (negative eigenvalues) or marginal (a zero mode)");
        exporter=new QPushButton("Export…"); exporter->setObjectName("regimeExport"); Theme::setRole(exporter,"command","save"); top->addWidget(exporter);
        status=new QLabel; status->setObjectName("regimeMapStatus"); status->setWordWrap(true); status->setTextFormat(Qt::PlainText); layout->addWidget(status);
        map=new RegimePlot; map->setMinimumHeight(320); layout->addWidget(map,2);
        ev=new EvPlot; layout->addWidget(ev,1);
        table=new QTableWidget; table->setObjectName("regimeExistenceTable"); table->setColumnCount(6); table->setHorizontalHeaderLabels({"Family","θ [deg]","V* low","Cause low","V* high","Cause high"});
        table->setEditTriggers(QAbstractItemView::NoEditTriggers); table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents); table->setMinimumHeight(140); layout->addWidget(table,1);
        auto box=new QGroupBox("Point"); box->setObjectName("regimePointInspector"); auto bl=new QVBoxLayout(box); inspector=new QLabel("Select a map cell"); inspector->setTextFormat(Qt::PlainText); inspector->setWordWrap(true); inspector->setTextInteractionFlags(Qt::TextSelectableByMouse); bl->addWidget(inspector);
        load=new QPushButton("Load state into the engine"); load->setObjectName("regimeLoadState"); Theme::setRole(load,"primary","play"); bl->addWidget(load,0,Qt::AlignLeft); layout->addWidget(box);
        connect(geometry,&QComboBox::activated,this,[this]{ refreshGeometry(); });
        connect(trace,&QComboBox::activated,this,[this]{ overlay(); });
        connect(load,&QPushButton::clicked,this,[this]{ loadState(); });
        connect(exporter,&QPushButton::clicked,this,[this]{ exportFiles(); });
        map->onSelect=[this](RegimeHit h){ pick(h); };
        connect(colourBy,&QComboBox::activated,this,[this]{ map->setColouring(colourBy->currentIndex()==1?RegimePlot::Colouring::PointType:RegimePlot::Colouring::Class); });
        live=new QTimer(this); live->setInterval(2000);
        connect(live,&QTimer::timeout,this,[this]{ if(liveSignature()!=signature) reload(); });
    }
    void showEvent(QShowEvent *e) override { QWidget::showEvent(e); live->start(); }
    void hideEvent(QHideEvent *e) override { QWidget::hideEvent(e); live->stop(); }
    // The running output's tables, by modification time; never creates the regime stack.
    QString liveSignature() const {
        QStringList parts; for(const auto &dir:{regimeLiveFolder(shell),shell.property("regimeResultsFolder").toString()}) {
            parts<<dir; if(dir.isEmpty()) continue;
            for(const auto &f:{"points.csv","live-points.csv","winners.csv"}) { const QFileInfo info(QDir(dir).filePath(f)); parts<<(info.exists()?info.lastModified().toString(Qt::ISODateWithMs)+QString::number(info.size()):QString()); }
        }
        return parts.join('|');
    }
    QString name(const QString &id) const { const auto *f=shell.design.feature(id); return f?f->name:id; }
    void reload() {
        folder=regimeResultsFolder(shell); if(folder.isEmpty()) folder=shell.property("regimeResultsFolder").toString();
        // D-243: a running existence stage has only live-points.csv until it ends.
        const auto running=regimeLiveFolder(shell); liveRun=false;
        if(!running.isEmpty()&&!QFileInfo::exists(running+"/points.csv")&&QFileInfo::exists(running+"/live-points.csv")) { folder=running; liveRun=true; }
        signature=liveSignature();
        points.clear(); boundaries.clear(); winners.clear();
        const auto table=[&](const QString &file){ return read(folder+"/"+file); };
        for(const auto &f:{"points.csv","derived-points.csv"}) if(auto b=table(f)) points+=regimePointsFromCsv(*b);
        if(liveRun) if(auto b=table("live-points.csv")) points+=regimePointsFromCsv(*b);
        for(const auto &f:{"boundaries.csv","derived-boundaries.csv"}) if(auto b=table(f)) boundaries+=regimeBoundariesFromCsv(*b);
        winners.clear(); if(auto b=table("winners.csv")) winners=regimeWinnersFromCsv(*b);
        bool complete=false; if(auto b=table("points.csv.json")) complete=QJsonDocument::fromJson(*b).object().value("complete")==QJsonValue(true);
        status->setText(folder.isEmpty()?QString("No regime map yet: run one from STUDY > MAP > Regime map."):liveRun?QString("%1\nRunning: %2 points so far. The map fills in as each family and angle finishes; colour by point type to see each point's Hessian type.").arg(QDir::toNativeSeparators(folder)).arg(points.size()):QString("%1\n%2 points, %3 boundaries, %4 winner cells%5. Classes are advisory; energies come from engine records.").arg(QDir::toNativeSeparators(folder)).arg(points.size()).arg(boundaries.size()).arg(winners.size()).arg(complete?QString():QString(" (partial)")));
        const auto previous=geometry->currentText(); geometry->clear(); for(const auto &g:regimeGeometryValues(points,boundaries,winners)) geometry->addItem(g.isEmpty()?QString("(design value)"):g,g);
        geometry->setCurrentIndex(std::max(0,geometry->findText(previous))); geometry->setEnabled(geometry->count()>1);
        QMap<QString,QString> names; for(const auto &p:points) names[p.family]=name(p.family); for(const auto &b:boundaries) names[b.family]=name(b.family); map->setFamilyNames(names);
        fillTraces(); refreshGeometry(); exporter->setEnabled(!folder.isEmpty());
    }
    QString currentGeometry() const { return geometry->currentData().toString(); }
    void refreshGeometry() {
        map->setData(points,boundaries,winners,currentGeometry()); ev->points.clear(); for(const auto &p:points) if(p.geometry==currentGeometry()) ev->points.append(p); ev->theta=NAN; ev->update();
        const auto rows=regimeExistenceRows(points,boundaries,currentGeometry()); table->setRowCount(rows.size());
        for(int r=0;r<rows.size();++r) { const auto &x=rows[r]; const QStringList cells{name(x.family),QString::number(x.theta),x.exists?QString::number(x.vLow,'g',6):QString("-"),x.lowCause,x.exists?QString::number(x.vHigh,'g',6):QString("-"),x.highCause};
            for(int c=0;c<cells.size();++c) table->setItem(r,c,new QTableWidgetItem(cells[c])); }
        point=-1; showPoint(); overlay();
    }
    void pick(RegimeHit h) {
        const auto &m=map->model(); const auto d=map->clickedData(); QString family; double theta=d.y(),v=d.x();
        if(h.cell>=0) { family=m.cells[h.cell].family; theta=m.cells[h.cell].theta; v=m.cells[h.cell].v; }
        else if(h.band>=0) { family=m.bands[h.band].family; theta=m.bands[h.band].theta; }
        else if(h.boundary>=0) { family=m.boundaries[h.boundary].family; }
        else return;
        // Winner cells name a derived family whose points are in derived-points.csv; fall back to any family.
        point=regimeNearestPoint(points,currentGeometry(),family,theta,v); if(point<0) point=regimeNearestPoint(points,currentGeometry(),{},theta,v);
        ev->theta=point>=0?points[point].theta:theta; showPoint();
    }
    void showPoint() {
        ev->selected=-1; if(point>=0) for(int i=0;i<ev->points.size();++i) if(ev->points[i].dump==points[point].dump&&ev->points[i].family==points[point].family&&ev->points[i].v==points[point].v) ev->selected=i;
        ev->update(); load->setEnabled(point>=0&&QFileInfo::exists(dumpPath()));
        if(point<0) { inspector->setText("Select a map cell"); return; }
        const auto &p=points[point];
        inspector->setText(QString("Family %1, θ %2°, V* %3\nClass %4 (advisory); signature %5\nEnergy %6, free area %7, wetted area %8, pressure %9\nλ_min %10; negative %11, neutral %12\nEvents: %13\nRun %14\nDump %15")
            .arg(name(p.family)).arg(p.theta).arg(p.v,0,'g',10).arg(p.cls,p.signature.isEmpty()?QString("-"):p.signature).arg(p.energy,0,'g',12).arg(p.freeArea,0,'g',10).arg(p.wettedArea,0,'g',10).arg(p.pressure,0,'g',10)
            .arg(p.lambdaMin,0,'g',6).arg(p.negative).arg(p.neutral).arg(p.events.isEmpty()?QString("none"):p.events.join(", "),p.runId.isEmpty()?QString("-"):p.runId,QDir::toNativeSeparators(dumpPath())));
    }
    QString dumpPath() const { if(point<0) return {}; const auto d=points[point].dump; return QFileInfo(d).isAbsolute()?d:QDir(folder).filePath(d); }
    void loadState() {
        const auto path=dumpPath(); if(!QFileInfo::exists(path)) return;
        QMessageBox box(QMessageBox::Question,"Load regime state","Replace the current model with this state?",QMessageBox::Yes|QMessageBox::No,&shell); box.setObjectName("regimeLoadConfirm");
        if(box.exec()!=QMessageBox::Yes) return;
        if(!shell.engine||shell.engine->busy()) { shell.notify("The engine is busy; try again when it is ready"); return; }
        if(!shell.openModel(path)) shell.notify("The engine would not take the load command"); else shell.notify("Loaded "+QDir::toNativeSeparators(path),5000);
    }
    void exportFiles() {
        auto target=shell.property("regimeExportDirectory").toString();
        if(target.isEmpty()) target=QFileDialog::getExistingDirectory(&shell,"Export regime map",folder);
        if(target.isEmpty()) return;
        QDir().mkpath(target); int copied=0; QStringList failed;
        for(const auto &f:QDir(folder).entryInfoList({"*.csv","*.csv.json"},QDir::Files)) { const auto to=QDir(target).filePath(f.fileName()); QFile::remove(to); if(QFile::copy(f.absoluteFilePath(),to)) ++copied; else failed<<f.fileName(); }
        const auto png=QDir(target).filePath("regime-map.png"); if(!map->grab().save(png)) failed<<"regime-map.png";
        shell.notify(failed.isEmpty()?QString("Exported %1 tables and the map PNG to %2").arg(copied).arg(QDir::toNativeSeparators(target)):"Export failed: "+failed.join(", "),
                     0,0,failed.isEmpty()?QString("Open folder"):QString(),[target] { QDesktopServices::openUrl(QUrl::fromLocalFile(target)); });
    }
    void fillTraces() {
        const auto previous=trace->currentData().toString(); trace->clear(); trace->addItem("(no trace)",QString());
        const auto root=project(shell); QString why;
        if(!root.isEmpty()) if(const auto p=Research::loadProject(root,&why)) for(const auto &t:p->targets)
            if(!t.trace.value("approved_by").toString().trimmed().isEmpty()&&QFileInfo::exists(QDir(root).filePath("figures/"+t.id+"/trace.csv"))) trace->addItem(t.id,QDir(root).filePath("figures/"+t.id+"/trace.csv"));
        trace->setCurrentIndex(std::max(0,trace->findData(previous))); trace->setEnabled(trace->count()>1);
        trace->setToolTip(trace->count()>1?QString("Approved research traces (RESEARCH > Figures)"):QString("No approved trace in the open research project"));
    }
    void overlay() {
        const auto path=trace->currentData().toString(); if(path.isEmpty()) { map->setOverlay({},{}); return; }
        const auto bytes=read(path); const auto t=bytes?regimeTraceFromCsv(*bytes):RegimeTrace{{},"Cannot read "+path};
        if(!t.why.isEmpty()) shell.notify(t.why);
        map->setOverlay(t.lines,trace->currentText());
    }
};
}
bool showRegimeMap(Shell &s)
{
    if(!s.browser) s.buildDesignWorkspace();
    auto dock=s.findChild<QDockWidget *>("regimeMapDock");
    if(!dock) {
        dock=new QDockWidget("Map",&s); dock->setObjectName("regimeMapDock");
        auto scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setWidget(new View(s)); dock->setWidget(scroll);
        s.addDockWidget(Qt::RightDockWidgetArea,dock); if(s.propertiesDock) s.tabifyDockWidget(s.propertiesDock,dock);
    }
    if(auto view=static_cast<View *>(dock->findChild<QWidget *>("regimeMapView"))) view->reload();
    dock->show(); dock->raise(); return true;
}
