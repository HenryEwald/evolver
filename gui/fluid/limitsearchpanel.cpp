#include "../atomicwrite.h"
#include "limitsearchpanel.h"
#include "limitfamilytable.h"
#include "limitfamilyplot.h"
#include "limitprediction.h"
#include <QKeyEvent>
#include <QTableView>
#include "designdockscroll.h"
#include "evaluator.h"
#include "limitadapter.h"
#include "../theme.h"
#include <QDockWidget>
#include <cmath>
#include <QPainter>
#include <QJsonDocument>
#include <QPointer>
#include "../shell.h"
#include "../engine.h"
#include "../appsettings.h"
#include "../automationpreferences.h"
#include "../mcp/jobs.h"
#include "../mcp/sessions.h"
#include "../mcp/runstore.h"
#include "../mcp/tools_limitsearch.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QFile>
#include <QSet>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLocale>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTabBar>
#include <QSignalBlocker>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <cmath>

namespace {
class FamilyPlotView final : public QWidget {
    QTableView *table;
    QList<Fluid::FamilyPlotPoint> points;
    QLabel *gapLabel=new QLabel(this);
    QLabel *eventLabel=new QLabel(this);
    QString event;
    QLabel *axis=new QLabel("Signed Bo: interval midpoints",this);
    QLabel *flag=new QLabel("Flagged span",this);
public:
    explicit FamilyPlotView(QTableView *view):table(view) {
        setObjectName("limitFamilyPlot");
        axis->setObjectName("limitFamilyAxis");
        axis->setAttribute(Qt::WA_TransparentForMouseEvents);
        axis->hide();
        flag->setObjectName("limitFamilyFlag");
        flag->setAttribute(Qt::WA_TransparentForMouseEvents);
        flag->hide();
        setAccessibleName("Family intervals by angle");
        setToolTip("Ticks show scheduled angles in degrees. Closely spaced labels are omitted. A muted vertical line marks the selected angle across both traces. The ring marks the selected case. Circles mark forward intervals. Amber squares mark reverse intervals. Left and Right select scheduled cases and show any cold fallback. Select the later case of a dashed segment to inspect the flagged span change.");
        setToolTip(axis->text()+". Crosses mark gaps without bounds. "+toolTip());
        setAccessibleDescription(toolTip());
        setFocusPolicy(Qt::StrongFocus);
        setFixedHeight(214);
        gapLabel->setObjectName("limitGapLabel");
        gapLabel->hide();
        eventLabel->setObjectName("limitFamilyEvent");
        eventLabel->setTextFormat(Qt::PlainText);
        eventLabel->hide();
        connect(table->selectionModel(),&QItemSelectionModel::selectionChanged,this,[this]{ refreshGap(); });
    }
    // The recorded family's event, not the editable setup.
    void setEvent(const QString &text) {
        if(text==event)return;
        event=text;
        placeEvent();
    }
    // Between the angle range and the gap label.
    void placeEvent() {
        eventLabel->setVisible(!event.isEmpty()&&!points.isEmpty());
        if(eventLabel->isHidden())return;
        const int x=8+fontMetrics().horizontalAdvance(range())+16;
        const int end=width()-8-(gapLabel->isHidden()?0:gapLabel->sizeHint().width()+16);
        const QString full="Event: "+event;
        eventLabel->setText(fontMetrics().elidedText(full,Qt::ElideRight,qMax(0,end-x-4)));
        eventLabel->setToolTip(full);
        eventLabel->setAccessibleName(full);
        eventLabel->setGeometry(x,188,qMax(0,end-x),24);
        eventLabel->raise();
    }
    QString range() const {
        double left=points.first().angle,right=left;
        for(const auto &v:points){
            left=qMin(left,v.angle);
            right=qMax(right,v.angle);
        }
        return QString("%1 to %2 deg").arg(left).arg(right);
    }
    void setRows(const QJsonArray &rows) {
        points=Fluid::familyPlot(rows);
        axis->setVisible(!points.isEmpty());
        flag->setVisible(!points.isEmpty());
        refreshGap();
    }
    void resizeEvent(QResizeEvent *) override {
        gapLabel->setGeometry(width()/3,188,width()-width()/3-8,24);
        axis->adjustSize();
        axis->move(width()-10-axis->width(),15-axis->height()/2);
        flag->adjustSize();
        const int legendEnd=10+fontMetrics().horizontalAdvance(
            QStringLiteral("\u25cb Forward    \u25a1 Reverse    \u00d7 Gap"));
        flag->move((legendEnd+30+axis->x()-flag->width())/2,15-flag->height()/2);
        placeEvent();
    }
    void refreshGap() {
        refreshGapLabel();
        placeEvent();
    }
    void refreshGapLabel() {
        update();
        gapLabel->hide();
        const auto selected=table->selectionModel()->selectedRows();
        if(selected.isEmpty())return;
        for(const auto &current:points){
            if(current.row!=selected.first().row())continue;
            bool forward=false,reverse=false;
            for(const auto &v:points){
                if(v.bounds || v.geometry!=current.geometry || v.angle!=current.angle)continue;
                if(v.trace=="reverse")reverse=true;
                else forward=true;
            }
            if(!forward&&!reverse)return;
            const QString trace=forward&&reverse?"Forward and reverse gaps":forward?"Forward gap":"Reverse gap";
            gapLabel->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
            gapLabel->setText(QString("%1 at %2 deg").arg(trace,QString::number(current.angle,'g',15)));
            gapLabel->show();
            return;
        }
    }
    QString flaggedPair(int index,const QJsonArray &rows,QString &summary) const {
        for(const auto &point:points){
            if(point.row!=index || !point.flagged) continue;
            const auto previous=rows.at(point.previousRow).toObject();
            const auto current=rows.at(index).toObject();
            const auto step=current["span_step"].toObject();
            if(step["from_run"]!=previous["lower_run"]) return {};
            QStringList flags;
            for(const auto flag:step["flags"].toArray()) flags.append(flag.toString());
            auto endpoint=[](const QJsonObject &row){
                return QString("%1 deg [%2, %3]  %4 / %5").arg(row["angle"].toString(),
                    row["lower"].toString(),row["upper"].toString(),
                    row["lower_run"].toString(),row["upper_run"].toString());
            };
            summary=QString("Flagged span change (%1): %2").arg(flags.join(", "),
                step["change"].toString());
            return summary+"\n"+endpoint(previous)+"  to  "+endpoint(current);
        }
        return {};
    }
    bool hasDisagreement() const {
        using Key = QPair<QString,double>;
        QMap<Key,Fluid::FamilyPlotPoint::Bounds> forward;
        for(const auto &point:points)
            if(point.bounds && point.trace=="forward")
                forward.insert({point.geometry,point.angle},*point.bounds);
        for(const auto &point:points){
            if(!point.bounds || point.trace!="reverse") continue;
            const auto match=forward.constFind({point.geometry,point.angle});
            if(match!=forward.cend() && (match->upper<point.bounds->lower
                                      || point.bounds->upper<match->lower)) return true;
        }
        return false;
    }
    void keyPressEvent(QKeyEvent *event) override {
        int step=event->key()==Qt::Key_Left?-1:event->key()==Qt::Key_Right?1:0;
        if(!step) return QWidget::keyPressEvent(event);
        int row=table->currentIndex().row()+step;
        if(row>=0&&row<table->model()->rowCount())table->selectRow(row);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto ink=palette().text().color(), accent=palette().highlight().color();
        p.setPen(hasFocus()?accent:palette().mid().color());
        p.drawRect(rect().adjusted(1,1,-2,-2));
        if(points.isEmpty())return;
        double left=points.first().angle,right=left,low=0,high=0;
        bool valid=false;
        for(const auto &v:points){
            left=qMin(left,v.angle);
            right=qMax(right,v.angle);
            if(!v.bounds)continue;
            low=valid?qMin(low,v.bounds->lower):v.bounds->lower;
            high=valid?qMax(high,v.bounds->upper):v.bounds->upper;
            valid=true;
        }
        const QRectF area(66,38,qMax(1,width()-92),98);
        p.setPen(ink);
        const auto scheme=Theme::current();
        auto amber=Theme::tokens(scheme).warning;
        if(scheme==Theme::Scheme::Light)amber=amber.darker(120);
        const auto forwardKey=QStringLiteral("\u25cb Forward    ");
        const auto reverseKey=QStringLiteral("\u25a1 Reverse    ");
        const int reverseX=10+p.fontMetrics().horizontalAdvance(forwardKey);
        p.drawText(10,20,forwardKey);
        p.setPen(amber);
        p.drawText(reverseX,20,reverseKey);
        p.setPen(ink);
        p.drawText(reverseX+p.fontMetrics().horizontalAdvance(reverseKey),20,QStringLiteral("\u00d7 Gap"));
        p.setPen(QPen(ink,1.6,Qt::DashLine));
        p.drawLine(flag->x()-30,15,flag->x()-6,15);
        p.setPen(ink);
        auto angleX=[&](double angle){
            return left==right?area.center().x():area.left()+area.width()*((angle-left)/(right-left));
        };
        QMap<double,QString> labels;
        for(const auto &point:points)
            labels.insert(point.angle,QString::number(point.angle,'g',15));
        int next=4;
        for(auto it=labels.cbegin();it!=labels.cend();++it){
            const int x=qRound(angleX(it.key()));
            p.drawLine(x,165,x,169);
            const int w=p.fontMetrics().horizontalAdvance(it.value())+4;
            const int start=x-w/2;
            if(start<next || start+w>width()-4)continue;
            p.drawText(QRect(start,169,w,20),Qt::AlignCenter,it.value());
            next=start+w+6;
        }
        p.drawText(8,205,range());
        if(valid){
            p.drawText(4,42,QString::number(high,'g',4));
            if(low!=high)p.drawText(4,140,QString::number(low,'g',4));
        }
        auto y=[&](double value){
            return high==low?area.center().y():area.bottom()-area.height()*((value-low)/(high-low));
        };
        const auto selected=table->selectionModel()->selectedRows();
        for(const auto &v:points){
            if(selected.isEmpty() || selected.first().row()!=v.row)continue;
            QColor guide=ink;
            guide.setAlphaF(0.32);
            p.setPen(QPen(guide,1.5));
            const double x=angleX(v.angle);
            p.drawLine(QPointF(x,area.top()),QPointF(x,165));
            break;
        }
        QMap<int,QPointF> positions;
        for(const auto &v:points){
            const bool reverse=v.trace=="reverse";
            const double x=angleX(v.angle);
            QPointF mark(x,154);
            const QColor color=reverse?amber:accent;
            p.setPen(QPen(color,1.6));
            if(v.bounds){
                const double a=y(v.bounds->lower),b=y(v.bounds->upper);
                mark.setY((a+b)/2);
                positions.insert(v.row,mark);
                if(v.previousRow>=0){
                    p.setPen(QPen(color,1.6,v.flagged?Qt::DashLine:Qt::SolidLine));
                    p.drawLine(positions.value(v.previousRow),mark);
                }
                p.setPen(QPen(color,1.6));
                p.drawLine(QPointF(x,a),QPointF(x,b));
                if(reverse)p.drawRect(QRectF(mark-QPointF(5,5),QSizeF(10,10)));
                else p.drawEllipse(mark,3,3);
            }else{
                p.drawLine(mark-QPointF(3,3),mark+QPointF(3,3));
                p.drawLine(mark-QPointF(3,-3),mark+QPointF(3,-3));
            }
            if(!selected.isEmpty()&&selected.first().row()==v.row){
                p.setPen(QPen(ink,2));
                p.drawEllipse(mark,9,9);
            }
        }
    }
};
QString shortest(const QString &decimal);
// Report mode reads endpoint labels from the probe grid. Live mode takes the
// supported interval JSON and the attempt rows the search has recorded.
// SE-FIT A2: a frozen spec names its searched parameter; signed Bo by default.
// A runtime parameter is shown by its design name and declared unit.
QString parameterText(const QJsonObject &spec,const QString &bond,const QString &volume,bool unit) {
    const auto p=spec["parameter"].toObject();
    if(p["name"]=="gas_volume")return volume;
    if(p["name"]!="runtime_parameter")return bond;
    return p["runtime_parameter"].toString()+(unit?" ("+p["unit"].toString()+")":QString());
}
QString parameterLabel(const QJsonObject &spec) { return parameterText(spec,"Signed Bo","Gas volume (L0^3)",true); }
QString parameterSymbol(const QJsonObject &spec) { return parameterText(spec,"Bo","V",false); }
QString intervalLabel(const QString &kind,const QJsonObject &spec) {
    return kind+" / "+parameterText(spec,"signed Bond number","gas volume (L0^3)",true);
}
// The searched value of a probe row; "gas_volume" in a row is the solved volume.
QJsonValue rowParameter(const QJsonObject &row) { return row.contains("value")?row["value"]:row["bond"]; }

class BondInterval final : public QWidget {
    QTableView *grid=nullptr;
    int endpoints[2]={-1,-1};
    QStringList live[2];
    QString range[2];
    QString corner;
public:
    explicit BondInterval(QTableView *view):grid(view) {
        setObjectName(view?"limitInterval":"limitLiveGraphic");
        setFixedHeight(5*fontMetrics().height()+36);
        if(grid)connect(grid->selectionModel(),&QItemSelectionModel::currentRowChanged,this,
                [this]{update();});
    }
    void loadLive(const QJsonObject &bounds,const QJsonArray &rows,const QString &target,
                  const QString &lower,const QString &upper,const QJsonObject &spec) {
        range[0]=lower;
        range[1]=upper;
        setAccessibleName(intervalLabel("Supported interval",spec));
        for(int i=0;i<2;++i) {
            const auto value=bounds[i?"upper":"lower"].toString();
            QString side, run;
            for(auto v:rows) {
                const auto r=v.toObject();
                if(!value.isEmpty()&&rowParameter(r).toString()==value&&r.contains("side")) {
                    side=r["side"].toString();
                    side=side.left(1).toUpper()+side.mid(1);
                    run=r["run_id"].toString();
                }
            }
            live[i]={side,value.isEmpty()?QString():shortest(value),run};
        }
        corner=bounds.isEmpty()?tr("Waiting for opposite sides")
            :tr("Width %1   /   target %2").arg(shortest(bounds["width"].toString()),target);
        setAccessibleDescription(bounds.isEmpty()?corner:bounds["lower"].toString()+" to "
            +bounds["upper"].toString()+", "+corner);
        update();
    }
    void load(const QJsonObject &result,const QMap<QString,int> &indexes) {
        const auto b=result["bracket"].toObject();
        endpoints[0]=indexes.value(b["lower_run"].toString(),-1);
        endpoints[1]=indexes.value(b["upper_run"].toString(),-1);
        setAccessibleName(intervalLabel("Final interval",result["spec"].toObject()));
        setAccessibleDescription(b["lower"].toString()+" to "+b["upper"].toString());
        setVisible(result["qualified"].toBool()&&endpoints[0]>=0&&endpoints[1]>=0);
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        // The probe model belongs to the dock and can go before this report.
        if(grid&&!grid->model())return;
        QPainter p(this);
        const auto &t=Theme::tokens(Theme::current());
        const int h=fontMetrics().height(),y=2*h+16,a=width()/4,b=width()-a;
        p.setPen(t.text);
        if(!grid) {
            p.drawText(rect().adjusted(8,0,-8,0),Qt::AlignTop|Qt::AlignLeft,accessibleName());
            p.drawText(rect().adjusted(8,0,-8,0),Qt::AlignTop|Qt::AlignRight,corner);
        } else p.drawText(rect(),Qt::AlignTop|Qt::AlignHCenter,accessibleName());
        const int x0=a/3,x1=width()-a/3;
        p.setPen(palette().mid().color());
        p.drawLine(x0,y,x1,y);
        // Reference 02: the live axis spans the search bracket with labelled
        // end ticks, and the supported interval sits at its parameter values.
        bool okLow=false,okHigh=false;
        const double low=range[0].toDouble(&okLow),high=range[1].toDouble(&okHigh);
        const bool scaled=!grid&&okLow&&okHigh&&std::isfinite(low)&&std::isfinite(high)&&high>low;
        auto at=[&](const QString &value,int fallback){
            bool ok=false;
            const double v=value.toDouble(&ok);
            if(!scaled||!ok||!std::isfinite(v))return fallback;
            return x0+int(std::lround((qBound(low,v,high)-low)/(high-low)*(x1-x0)));
        };
        // Only live mode carries live[] rows; the 03 grid keeps fixed quarters.
        const bool hasLive=!grid&&live[0].size()>1&&live[1].size()>1;
        const bool bounded=grid||(hasLive&&!live[0][1].isEmpty());
        const int xs[2]={hasLive?at(live[0][1],a):a,hasLive?at(live[1][1],b):b};
        QStringList painted;
        if(scaled) {
            for(int i=0;i<2;++i) {
                const int x=i?x1:x0;
                const auto text=shortest(range[i]);
                p.setPen(palette().mid().color());
                p.drawLine(x,y-6,x,y+6);
                // A bound at (or beside) the end already names the value there.
                const int half=fontMetrics().horizontalAdvance(text)/2+4;
                if(hasLive&&bounded&&qAbs(xs[i]-x)<half+fontMetrics().horizontalAdvance(live[i][1])/2+8)continue;
                p.setPen(t.text);
                QRect box(x-half,y+12,2*half,h);
                if(box.left()<0)box.moveLeft(0);
                if(box.right()>=width())box.moveRight(width()-1);
                p.drawText(box,Qt::AlignCenter,text);
                painted<<text;
            }
        }
        setProperty("limitAxisPainted",painted);
        if(!bounded)return;
        p.setPen(QPen(t.accent,4));
        p.drawLine(xs[0],y,xs[1],y);
        // Label boxes: centred on each bound, pushed apart when they would meet.
        QRect boxes[2];
        for(int i=0;i<2;++i) {
            int w=0;
            for(const auto &text:grid?QStringList{}:QStringList{live[i][0],live[i][1],live[i][2]})
                w=qMax(w,fontMetrics().horizontalAdvance(text)+8);
            w=grid||!scaled?qMax(0,2*a-10):qMin(w,qMax(0,2*a-10));
            boxes[i]=QRect(xs[i]-w/2,0,w,h);
        }
        if(scaled&&boxes[0].right()+8>boxes[1].left()) {
            const int mid=(xs[0]+xs[1])/2;
            boxes[0].moveRight(mid-4);
            boxes[1].moveLeft(mid+4);
        }
        for(auto &box:boxes) {
            if(box.left()<0)box.moveLeft(0);
            if(box.right()>=width())box.moveRight(width()-1);
        }
        for(int i=0;i<2;++i) {
            const int x=xs[i],row=endpoints[i];
            auto cell=[&](int col){
                if(!grid)return live[i].value(col==3?0:col==1?1:2);
                return grid->model()->index(row,col).data().toString();
            };
            auto label=[&](int top,const QString &text){
                const auto box=boxes[i].translated(0,top);
                p.drawText(box,Qt::AlignCenter,
                           fontMetrics().elidedText(text,Qt::ElideMiddle,box.width()));
            };
            p.setPen(QPen(t.accent,3));
            p.drawLine(x,y-9,x,y+9);
            if(grid&&grid->currentIndex().row()==row) {
                p.setRenderHint(QPainter::Antialiasing);
                p.drawEllipse(QPoint(x,y),7,7);
                p.setRenderHint(QPainter::Antialiasing,false);
            }
            p.setPen(t.text);
            label(h+2,grid?cell(3)+" / "+cell(2)+" L0":cell(3));
            label(y+12,cell(1));
            label(y+12+h,cell(0));
        }
    }
};

std::optional<Fluid::PredictionSides> savedPredictionSides(
    const QString &project,const QString &digest,const QJsonObject &row)
{
    if(digest.isEmpty()||row["decisions"].toArray().at(0).toObject()["step"]!="predicted")
        return {};
    const auto ref=row["attempts"].toArray().at(0).toString().split('/');
    if(ref.size()!=2||ref.first().isEmpty()||ref.last().isEmpty())return {};
    Mcp::RunStore store(project);
    const auto spec=store.readJson(ref.first(),"spec.json");
    if(!spec)return {};
    const auto search=store.readJson(ref.first(),"limit-search.json");
    if(!search||search->value("spec")!=*spec)return {};
    return Fluid::initialPredictionSides(digest,row,*search);
}

// Owned by the shell so rebuilding either dock cannot lose or restart a job.
class Search final : public QObject {
public:
    Mcp::Policy policy;
    Mcp::ToolRegistry tools;
    Mcp::EnginePool pool;
    Mcp::SessionManager sessions;
    Mcp::JobManager jobs;
    QString id, message;
    QJsonObject result, interval, live;
    // Screen 04: a family job shares id and Stop but keeps its own result,
    // since its rows are cases, not one search's probes.
    bool family = false;
    QJsonObject familyResult;
    QList<QJsonObject> familyHistory;
    QJsonArray attempts;
    // Worker events as this window observed them (screen 02 timeline).
    QJsonArray timeline;
    QHash<QString,QString> seen;
    QMap<QString,QString> fields;
    int revision = 0;
    Search(Shell &s, const QString &root) : QObject(&s),
        pool(s.engine ? s.engine->executablePath() : QString(),root,policy),
        sessions(pool,policy,root) {
        setObjectName("limitSearchController");
        auto settings=appSettings();
        policy.budget=readAutomationPreferences(settings).budget;
        jobs.hourBudget=policy.budget.jobHours;
        policy.addRoot(root,true);
        sessions.setProperty("mcpInteractiveHost",true);
    }
    ~Search() override { jobs.cancelAll(); }
    struct Record { QString search, digest, spec; };
    QList<Record> history;
    int current=-1;
    bool reload(int index) {
        if(!id.isEmpty()||index<0||index>=history.size())return false;
        const auto &record=history.at(index);
        Mcp::RunStore store(sessions.project);
        QFile file(store.artifactPath(record.search,"limit-search.json"));
        if(!file.open(QIODevice::ReadOnly))return false;
        const auto bytes=file.readAll();
        if(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=record.digest.toLatin1())return false;
        const auto disk=QJsonDocument::fromJson(bytes).object();
        if(disk["search_id"]!=record.search||disk["spec_sha256"]!=record.spec)return false;
        for(auto value:disk["probes"].toArray()){
            auto p=value.toObject();
            if(!p.contains("provenance"))continue;
            auto provenance=p["provenance"].toObject();
            auto id=p["run_id"].toString();
            if(id.isEmpty()||!verifyLimitArtifacts(provenance,[&](const QString &file){
                return store.artifactHash(id,file);
            }))return false;
        }
        current=index;
        result=disk;
        ++revision;
        return true;
    }
    void refresh() {
        if(id.isEmpty())return;
        auto job=jobs.status(id);
        if(!job)return;
        message=QString("%1  %2 attempts recorded. %3").arg(job->state).arg(int(job->progress)).arg(job->message);
        if(family)message=QString("%1  %2").arg(job->state,job->message);
        if(!Mcp::jobTerminal(job->state)){message+="\n"+Mcp::jobTiming(*job);return;}
        if(family){
            familyResult=job->result;
            if(familyResult["rows_in_file"].toBool()){
                const auto familyId=familyResult["family_id"].toString();
                Mcp::RunStore store(sessions.project);
                QFile file(store.artifactPath(familyId,"family.json"));
                const auto disk=file.open(QIODevice::ReadOnly)
                    ?QJsonDocument::fromJson(file.readAll()).object():QJsonObject{};
                if(!familyId.isEmpty()&&disk["family_id"]==familyId&&disk["rows"].isArray())
                    familyResult["rows"]=disk["rows"];
            }
            familyResult["job_state"]=job->state;
            if(familyResult["reason"].toString().isEmpty()&&job->state!="done")
                familyResult["reason"]=familyResult["error"].toString(job->message);
            if(!familyResult["family_id"].toString().isEmpty()&&!familyResult["rows"].toArray().isEmpty())
                familyHistory.prepend(familyResult);
            id.clear();
            family=false;
            ++revision;
            return;
        }
        result=job->result;
        id.clear();
        auto search=result.value("search_id").toString();
        if(!search.isEmpty()){
            Mcp::RunStore store(sessions.project);
            auto digest=store.artifactHash(search,"limit-search.json");
            auto spec=result.value("spec_sha256").toString();
            if(!digest.isEmpty()&&!spec.isEmpty()){
                history.prepend({search,digest,spec});
                current=0;
            }
            if(result.value("probes_in_file").toBool()&&!reload(current))
                result={{"reason","Cannot verify the recorded probe list"}};
        }
        if(job->state!="done")result["qualified"]=false;
        if(result["reason"].toString().isEmpty()&&!result["qualified"].toBool())
            result["reason"]=result["error"].toString(message);
        ++revision;
    }
};
Search *controller(Shell &s) {
    if(auto existing=s.findChild<QObject *>("limitSearchController",Qt::FindDirectChildrenOnly))
        return static_cast<Search *>(existing);
    auto parent=s.property("limitSearchDirectory").toString();
    if(parent.isEmpty())parent=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    auto root=QDir(parent).filePath("limit-search-"+QUuid::createUuid().toString(QUuid::Id128));
    return new Search(s,root);
}
QString probeConvergence(const QJsonObject &p) {
    return !p["convergence_known"].toBool()?"Unknown":p["converged"].toBool()?"Met":"Unmet";
}
QLabel *note() {
    auto l=new QLabel;
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}
// Label/value evidence rows. A value label is named <box>_<key>; an empty
// value hides its row so the dock never shows placeholder text.
class Facts final : public QWidget {
    QFormLayout *form;
    QMap<QString,QLabel *> values;
public:
    QLabel *heading;
    Facts(const QString &name,const QList<QPair<QString,QString>> &rows) {
        setObjectName(name);
        form=new QFormLayout(this);
        form->setContentsMargins(0,4,0,4);
        form->setVerticalSpacing(4);
        form->setRowWrapPolicy(QFormLayout::DontWrapRows);
        // Responsive::tame would stack labels above values in the narrow dock.
        form->setProperty("compactNumericRows",true);
        heading=new QLabel;
        heading->setObjectName(name+"_heading");
        auto font=heading->font();font.setBold(true);heading->setFont(font);
        form->addRow(heading);
        for(const auto &row:rows) {
            auto value=note();
            value->setObjectName(name+"_"+row.first);
            value->setAccessibleName(row.second);
            form->addRow(row.second,value);
            values.insert(row.first,value);
        }
    }
    void set(const QString &key,const QString &text,const QString &full=QString()) {
        auto label=values.value(key);
        if(!label)return;
        if(label->text()!=text)label->setText(text);
        label->setToolTip(full);
        label->setAccessibleDescription(full);
        form->setRowVisible(label,!text.isEmpty());
    }
    void relabel(const QString &key,const QString &text) {
        auto value=values.value(key);
        auto label=value?qobject_cast<QLabel *>(form->labelForField(value)):nullptr;
        if(!label||label->text()==text)return;
        label->setText(text);
        value->setAccessibleName(text);
    }
    void clear() { for(auto it=values.begin();it!=values.end();++it)set(it.key(),{}); }
    void addBelowHeading(QWidget *w) { form->insertRow(1,w); }
};

// Worker state of one attempt row for the dock's per-probe attempt table.
QString attemptWorker(const QJsonObject &row) {
    if(row.contains("side"))return "Completed";
    if(row["verdict"].toString()=="worker_exit")return "Exited";
    if(row["verdict"].toString()=="stopped")return "Stopped";
    if(row.contains("verdict")||row.contains("failure"))return "Failed";
    return "Running";
}

QString workerLog(Search *c,const QJsonObject &row,bool *verified=nullptr) {
    if(verified)*verified=false;
    const bool measured=row.contains("transcript_sha256");
    const auto digest=row[measured?"transcript_sha256":"attempt_log_sha256"].toString();
    if(digest.isEmpty())return row.contains("delivery")?"No recorded worker log.":"Waiting for recorded worker log.";
    Mcp::RunStore store(c->sessions.project);
    QFile file(store.artifactPath(row["run_id"].toString(),measured?"transcript.txt":"attempt-log.txt"));
    if(!file.open(QIODevice::ReadOnly))return "Worker log unavailable.";
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray tail;
    constexpr int limit=65536;
    while(!file.atEnd()){
        const auto chunk=file.read(limit);
        if(chunk.isEmpty())return "Worker log read failed.";
        hash.addData(chunk);
        tail=(tail+chunk).right(limit);
    }
    if(file.error()!=QFileDevice::NoError||hash.result().toHex()!=digest.toLatin1())
        return "Worker log verification failed.";
    if(verified)*verified=true;
    return QString("SHA-256 verified%1\n").arg(file.pos()>limit?" (last 64 KiB)":"")+QString::fromUtf8(tail);
}

// Display only. Records keep the exact decimal; labels use the shortest
// representation that reads back as the same double.
QString shortest(const QString &decimal) {
    bool ok=false;
    const double v=decimal.toDouble(&ok);
    return ok?QString::number(v,'g',QLocale::FloatingPointShortest):decimal;
}

// Screen 03 shows a recorded length one decimal finer than the event
// tolerance (reference: 0.01 mm tolerance, 11.987 mm). Callers keep the full
// recorded decimal in the tooltip; CSV and JSON use the recorded field.
QString atTolerance(const QString &decimal,const QString &tolerance) {
    bool ok=false,known=false;
    const double v=decimal.toDouble(&ok),t=tolerance.toDouble(&known);
    if(!ok||!known||!(t>0)||!std::isfinite(t))return decimal;
    const int places=qBound(0,int(std::ceil(-std::log10(t)-1e-9))+1,15);
    return QString::number(v,'f',places);
}

QString eventSubtitle(const Shell &s,const QJsonObject &spec,bool historical) {
    const auto o=spec["observable"].toObject();
    const auto units=o["units"].toString("L0");
    QString gas="Gas body "+spec["body"].toString();
    if(!historical)
        for(const auto &f:s.design.features)
            if(f.id==spec["gas"].toString())gas=f.name;
    const auto sense=spec["sense"].toString();
    return QString("%1   ·   %2 %3   ·   %4 through %5 ± %6 %7   ·   Model frame   ·   %8 starts")
        .arg(gas,o["extreme"].toString()=="min"?"Minimum":"Maximum",o["axis"].toString(),
             sense.isEmpty()?sense:sense.left(1).toUpper()+sense.mid(1),shortest(spec["plane"].toString()),
             shortest(spec["tolerance"].toString()),units,
             spec["start"].toString()=="cold"?"Cold":spec["start"].toString());
}

// Accent callout for interpretation text, rebuilt when the theme changes.
// A qualified crossing uses the success tone (reference 03 note "ok").
void callout(QLabel *label) {
    const auto &t=Theme::tokens(Theme::current());
    const bool ok=label->property("tone").toString()=="ok";
    const auto css=QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 0px 10px; }")
        .arg((ok?t.finish:t.accent).name(),t.raised.name(),t.text.name());
    if(label->styleSheet()!=css)label->setStyleSheet(css);
}

QString summary(const QJsonObject &r) {
    bool ok=r["qualified"].toBool();
    auto b=r[ok?"bracket":"last_supported"].toObject();
    QString text=ok?"Geometric crossing":"Unresolved - "+r["reason"].toString(r["state"].toString());
    if(!b.isEmpty())text+=QString("\n%1%2 [%3, %4]   width %5").arg(ok?"":"Last supported ",parameterSymbol(r["spec"].toObject()),b["lower"].toString(),b["upper"].toString(),b["width"].toString());
    return text;
}

// Reference 03 "Search history": recorded counts plus a link to the first
// probe that needed a replacement worker. *row is that probe's first attempt.
QString historySummary(const QJsonObject &r, int *row) {
    int accepted=0,exits=0,retries=0;
    QMap<QString,QList<int>> attempts;
    const auto rows=r["probes"].toArray();
    *row=-1;
    for(int i=0;i<rows.size();++i){
        const auto p=rows[i].toObject();
        const auto attempt=p["attempt_id"].toString();
        attempts[attempt.section('.',0,0)]<<i;
        const bool sided=!p["side"].toString().isEmpty();
        accepted+=sided;
        retries+=sided&&attempt.section('.',1)!="a1";
        exits+=p["verdict"].toString()=="worker_exit"||p["failure"].toString().startsWith("worker_exit");
    }
    QString probe;
    for(auto it=attempts.cbegin();it!=attempts.cend();++it)
        if(it.value().size()>1&&(*row<0||it.value().first()<*row)){*row=it.value().first();probe=it.key();}
    auto count=[](int n,const char *one,const char *many){return QString("%1 %2").arg(n).arg(n==1?one:many);};
    auto text=QString("Search history   ·   %1   ·   %2   ·   %3").arg(count(accepted,"accepted probe","accepted probes"),
        count(exits,"worker exit","worker exits"),count(retries,"successful retry","successful retries")).toHtmlEscaped();
    if(*row>=0){
        const int n=attempts[probe].size();
        text+=QString("   ·   <a href=\"#%1\">Inspect %2 at probe %1</a>").arg(probe.toHtmlEscaped(),
            n==2?QString("both attempts"):QString("all %1 attempts").arg(n));
    }
    // Rich text collapses runs of spaces; keep the separators of the other lines.
    return text.replace("   ","&nbsp;&nbsp;&nbsp;");
}
}

// Private work has its own typed dispatch. Never interpret console text as a job
// or send a private schedule to the live model.
bool Shell::dispatch(const LimitSearchJob &request) {
    auto c=controller(*this);
    if(!c->id.isEmpty()||!engine)return false;
    auto args=request.arguments;
    args["design"]=design.toJson();
    c->result={};
    c->attempts={};
    c->interval={};
    c->timeline={};
    c->seen.clear();
    c->live={{"gas",args["gas"]},{"observable",QJsonObject{{"axis",args["axis"]},{"extreme",args["extreme"]}}},
             {"sense",args["sense"]},{"plane",QString::number(args["plane"].toDouble(),'g',17)},
             {"tolerance",QString::number(args["tolerance"].toDouble(),'g',17)},{"start","cold"}};
    if(args.value("parameter")=="gas_volume")c->live["parameter"]=QJsonObject{{"name","gas_volume"}};
    if(args.value("parameter")=="runtime_parameter"){
        const auto runtime=args.value("runtime").toObject();
        c->live["parameter"]=QJsonObject{{"name","runtime_parameter"},{"runtime_parameter",runtime["name"]},{"unit",runtime["unit"]}};
    }
    c->current=-1;
    ++c->revision;
    if(!QDir().mkpath(c->sessions.project)) {
        c->result={{"reason","Cannot create the private run directory"}};
        return false;
    }
    Mcp::findLimitSearch(c->tools,c->sessions,c->pool,c->jobs,args,{},[c](Mcp::ToolResult r){
        c->id=r.structured["id"].toString();
        c->message=r.summary;
        if(r.isError)c->result={{"reason",r.structured["error"].toString(r.summary)}};
    },[c](QJsonArray rows,QJsonObject bounds){
        c->attempts=rows;
        c->interval=bounds;
    });
    return !c->id.isEmpty();
}

bool Shell::dispatch(const LimitFamilyJob &request) {
    auto c=controller(*this);
    if(!c->id.isEmpty()||!engine)return false;
    auto args=request.arguments;
    args["design"]=design.toJson();
    const auto shown=c->familyResult;
    c->familyResult={};
    c->attempts={};
    c->interval={};
    c->timeline={};
    c->seen.clear();
    ++c->revision;
    if(!QDir().mkpath(c->sessions.project)) {
        c->familyResult={{"job_state","failed"},{"reason","Cannot create the private run directory"}};
        return false;
    }
    const auto reply=[this,c,shown,branch=!request.family.isEmpty()](Mcp::ToolResult r){
        c->id=r.structured["id"].toString();
        c->family=!c->id.isEmpty();
        c->message=r.summary;
        if(!r.isError)return;
        const auto why=r.structured["error"].toString(r.summary);
        // A refused branch leaves the family and its gap on screen.
        if(branch){c->familyResult=shown;notify("Cannot start the cold branch: "+why,8000);}
        else c->familyResult={{"job_state","failed"},{"reason",why}};
    };
    if(request.family.isEmpty())Mcp::findLimitFamily(c->tools,c->sessions,c->pool,c->jobs,args,{},reply);
    else Mcp::branchLimitFamily(c->sessions,c->pool,c->jobs,request.family,request.caseKey,{},reply);
    return !c->id.isEmpty();
}

// Route-only presentation records use the window's private artifact store.
QJsonObject recordLimitFamilyFixture(Shell &s,const QJsonArray &rows,const QByteArray &csv) {
    auto c=controller(s);
    Mcp::RunStore store(c->sessions.project);
    QString folder;
    const auto id=store.create("limit_family",&folder);
    if(id.isEmpty()||!store.writeArtifact(id,"family.csv",csv))return {};
    QJsonObject record{{"family_id",id},{"family_sha256","fixture-digest"},
                       {"event_definition","Gas max z rising through 12 L0 +/- 0.0001"},{"rows",rows},{"job_state","done"},
                       {"csv",QUrl::fromLocalFile(store.artifactPath(id,"family.csv")).toString()}};
    if(!store.writeArtifact(id,"family.json",QJsonDocument(record).toJson()))return {};
    c->familyHistory.prepend(record);
    return record;
}

QJsonObject limitFamilyRecord(Shell &s) {
    auto c=controller(s);
    return {{"running",c->family},{"status",c->message},{"result",c->familyResult}};
}

// One line per family outcome for the status note: state and case counts.
static QString familySummary(const QJsonObject &r) {
    const auto rows=r["rows"].toArray();
    int done=0;
    for(const auto &v:rows)done+=v.toObject()["status"].toString()=="done";
    QString text=QString("Family %1").arg(r["job_state"].toString(r["state"].toString()));
    if(!rows.isEmpty())text+=QString(": %1 of %2 cases qualified").arg(done).arg(rows.size());
    else if(r["rows_in_file"].toBool())text+=" - Cannot load rows from family.json";
    if(!r["reason"].toString().isEmpty())text+=" - "+r["reason"].toString();
    return text;
}

bool loadLimitSearchVerificationRecord(Shell &s,const QString &file,const QString &digest) {
    QFile source(file);
    if(digest.isEmpty()||!source.open(QIODevice::ReadOnly)
       ||s.findChild<QObject *>("limitSearchController",Qt::FindDirectChildrenOnly))return false;
    const auto bytes=source.readAll();
    if(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=digest.toLatin1())return false;
    const auto record=QJsonDocument::fromJson(bytes).object();
    auto dir=QFileInfo(file).absoluteDir();
    if(dir.dirName()!=record["search_id"].toString()||!dir.cdUp()||dir.dirName()!="runs"||!dir.cdUp())return false;
    auto c=new Search(s,dir.absolutePath());
    c->history.append(Search::Record{record["search_id"].toString(),digest,record["spec_sha256"].toString()});
    return c->reload(0);
}

// The live record behind the monitor header's Copy as JSON action.
QJsonObject limitLiveRecord(Search *c) {
    return {{"search",c->live},{"status",c->message},{"interval",c->interval},{"attempts",c->attempts}};
}
QJsonObject limitLiveRecord(Shell &s) { return limitLiveRecord(controller(s)); }

// Screen 03 Export CSV: one row per recorded attempt, values as recorded.
QString limitSearchCsv(Shell &s) {
    const auto r=controller(s)->result;
    if(r.isEmpty())return {};
    auto cell=[](QString v){
        if(v.contains(',')||v.contains('"')||v.contains('\n'))v="\""+v.replace("\"","\"\"")+"\"";
        return v;
    };
    QStringList lines{"search_id,attempt_id,probe,"+cell(parameterText(r["spec"].toObject(),"signed_bo","gas_volume",true))+",extreme,side,solver_convergence,hessian,run_id"};
    const auto hessian=r["hessian"].toString().startsWith("not_evaluated")?QString("Not run"):r["hessian"].toString("Unknown");
    for(const auto &v:r["probes"].toArray()){
        const auto p=v.toObject();
        lines<<QStringList{cell(r["search_id"].toString()),cell(p["attempt_id"].toString()),cell(p["probe"].toString()),
            cell(rowParameter(p).toString()),cell(p["extreme"].toString()),cell(p["side"].toString("Unresolved")),
            cell(probeConvergence(p)),cell(hessian),cell(p["run_id"].toString())}.join(',');
    }
    return lines.join('\n')+'\n';
}

// While a search runs the dock shows only the search rows (screen 02): hide
// the other visible rows of the Study form and restore exactly those after.
void focusStudyForm(QWidget *panel,bool busy) {
    auto page=panel->parentWidget();
    auto form=page?qobject_cast<QFormLayout *>(page->layout()):nullptr;
    if(!form)return;
    for(int r=0;r<form->rowCount();++r){
        QWidget *w=nullptr;
        for(auto role:{QFormLayout::SpanningRole,QFormLayout::FieldRole,QFormLayout::LabelRole})
            if(auto item=form->itemAt(r,role);item&&item->widget()){w=item->widget();break;}
        if(!w||w==panel)continue;
        if(busy&&form->isRowVisible(r)){w->setProperty("limitSearchHidden",true);form->setRowVisible(r,false);}
        else if(!busy&&w->property("limitSearchHidden").toBool()){w->setProperty("limitSearchHidden",QVariant());form->setRowVisible(r,true);}
    }
}

// Append one timeline event per observed attempt state change. Times are when
// this window saw the change (250 ms poll), not worker clock times.
void observeAttempts(Search *c) {
    for(auto v:c->attempts){
        const auto r=v.toObject();
        const auto id=r["attempt_id"].toString();
        QString state,text;
        if(r.contains("verdict")){
            state="verdict:"+r["verdict"].toString();
            text=r["verdict"].toString()=="worker_exit"?QString("Worker exited"):r["verdict"].toString()=="stopped"?QString("Stopped"):"Failed: "+r["verdict"].toString();
        } else if(r.contains("failure")){state="failure";text="Failed: "+r["failure"].toString();}
        else if(r.contains("side")){state="side";text="Published, "+r["side"].toString()+" plane";}
        else {
            state="stage:"+r["stage"].toString();
            text=r["stage"].toString().isEmpty()?QString():"Stage "+r["stage"].toString();
        }
        const bool fresh=!c->seen.contains(id);
        if(!fresh&&c->seen.value(id)==state)continue;
        c->seen.insert(id,state);
        const auto time=QTime::currentTime().toString("HH:mm:ss");
        auto add=[&](const QString &event){
            c->timeline.append(QJsonObject{{"time",time},{"attempt_id",id},{"run_id",r["run_id"].toString()},{"event",event}});
        };
        if(fresh){
            // A later attempt of the same probe is a replacement after a worker exit.
            const auto probe=id.section('.',0,0);
            bool replacement=false;
            for(auto k=c->seen.cbegin();k!=c->seen.cend();++k)
                replacement|=k.key()!=id&&!k.key().contains(':')&&k.key().section('.',0,0)==probe;
            add(replacement?"Started a replacement private worker.":"Started a private worker.");
        }
        if(!text.isEmpty())add(text);
    }
    // The engine marks a replacement verified only after it loads the same
    // engine build, model and commands; record that as its own event.
    for(auto v:c->attempts){
        const auto r=v.toObject();
        const auto key=r["attempt_id"].toString()+":verified";
        if(!r["retry_verified"].toBool()||c->seen.contains(key))continue;
        c->seen.insert(key,"1");
        c->timeline.append(QJsonObject{{"time",QTime::currentTime().toString("HH:mm:ss")},{"attempt_id",r["attempt_id"].toString()},
            {"run_id",r["run_id"].toString()},{"event","Verified inputs (engine, model, commands)."}});
    }
}
QJsonArray limitTimeline(Shell &s) { return controller(s)->timeline; }

QJsonObject limitSearchEvidence(Shell &s) {
    auto c=controller(s);
    c->refresh();
    return c->result;
}

Engine *limitSearchVerificationWorker(Shell &s) {
    auto c=controller(s);
    const auto lanes=c->sessions.listJson();
    if(lanes.size()!=1)return nullptr;
    auto w=c->sessions.find(lanes.first().toObject()["session"].toString());
    if(!w||!w->busy())return nullptr;
    for(auto child:w->children())if(auto engine=dynamic_cast<Engine *>(child))return engine;
    return nullptr;
}

QWidget *limitSearchPanel(Shell &s) {
    auto c=controller(s);
    auto panel=new QWidget;
    panel->setObjectName("limitSearchPanel");
    auto form=new QFormLayout(panel);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setContentsMargins(0,0,0,0);
    auto inputs=new QWidget;
    auto rows=new QFormLayout(inputs);
    rows->setContentsMargins(0,0,0,0);
    rows->setProperty("compactNumericRows",true);
    rows->setVerticalSpacing(5);
    form->setProperty("compactNumericRows",true);
    rows->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->addRow(inputs);
    auto section=[rows](const QString &text){
        auto label=new QLabel(text);
        auto font=label->font();font.setBold(true);label->setFont(font);
        label->setContentsMargins(0,5,0,2);
        rows->addRow(label);
        return label;
    };
    // Screen 04 (A3 A4 A5): one search per orientation and trace. The family
    // reuses the bracket, event and worker limits below as its outer limits.
    auto scope=new QComboBox;
    scope->setObjectName("limit_scope");
    scope->setAccessibleName("Search");
    scope->addItem("Single search","single");
    scope->addItem("Study family","family");
    scope->setCurrentIndex(qMax(0,scope->findData(c->fields.value("scope","single"))));
    QObject::connect(scope,&QComboBox::currentIndexChanged,panel,[c,scope]{c->fields["scope"]=scope->currentData().toString();});
    rows->addRow("Search",scope);
    auto family=new QWidget;
    family->setObjectName("limitFamilySetup");
    auto familyRows=new QFormLayout(family);
    familyRows->setContentsMargins(0,0,0,0);
    familyRows->setVerticalSpacing(5);
    familyRows->setRowWrapPolicy(QFormLayout::WrapLongRows);
    familyRows->setProperty("compactNumericRows",true);
    rows->addRow(family);
    auto familySection=[familyRows](const QString &text){
        auto label=new QLabel(text);
        auto font=label->font();font.setBold(true);label->setFont(font);
        label->setContentsMargins(0,5,0,2);
        familyRows->addRow(label);
        return label;
    };
    auto familyEdit=[&](QString key,QString label,QString initial,QString unit=QString()){
        auto e=new QLineEdit(c->fields.value(key,initial));
        e->setObjectName("limit_"+key);
        e->setAccessibleName(unit.isEmpty()?label:label+" ("+unit+")");
        if(!unit.isEmpty()){
            auto suffix=new QLabel(unit,e);
            suffix->setObjectName("unit");
            suffix->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto layout=new QHBoxLayout(e);
            layout->setContentsMargins(0,0,6,0);
            layout->addWidget(suffix,0,Qt::AlignRight|Qt::AlignVCenter);
            e->setTextMargins(0,0,suffix->sizeHint().width()+10,0);
            e->setToolTip("Enter a number without the displayed unit.");
        }
        familyRows->addRow(label,e);
        QObject::connect(e,&QLineEdit::textChanged,panel,[c,key](QString v){c->fields[key]=v;});
        return e;
    };
    auto familyNote=[&](QString text){
        auto n=note();n->setWordWrap(true);n->setText(text);familyRows->addRow(n);return n;
    };
    familySection("Study family");
    auto geometry=new QComboBox;
    geometry->setObjectName("limit_family_geometry");
    geometry->setAccessibleName("Geometry");
    geometry->addItem("Current design","design");
    familyRows->addRow("Geometry",geometry);
    auto orientations=familyEdit("family_angles","Orientation (°)","0, 15, 30, 45, 60, 75, 90");
    auto trace=new QComboBox;
    trace->setObjectName("limit_family_traces");
    trace->setAccessibleName("Trace");
    trace->addItem("Forward and reverse","both");
    trace->addItem("Forward","forward");
    trace->addItem("Reverse","reverse");
    trace->setCurrentIndex(qMax(0,trace->findData(c->fields.value("family_traces","both"))));
    QObject::connect(trace,&QComboBox::currentIndexChanged,panel,[c,trace]{c->fields["family_traces"]=trace->currentData().toString();});
    familyRows->addRow("Trace",trace);
    auto predict=new QCheckBox("Predict from the previous interval");
    predict->setObjectName("limit_family_predict");
    predict->setAccessibleName("Predict from the previous interval");
    predict->setChecked(c->fields.value("family_predict","1")=="1");
    QObject::connect(predict,&QCheckBox::toggled,panel,[c](bool on){c->fields["family_predict"]=on?"1":"0";});
    familyRows->addRow(predict);
    familyNote("Recheck both bounds. Widen within the search range, then fall back to a cold search.");
    auto spanHeading=familySection("Flag changes in Z span");
    auto spanAbsolute=familyEdit("span_absolute","Absolute change","","L0");
    auto spanRelative=familyEdit("span_relative","Relative change","","%");
    auto spanFloor=familyEdit("span_floor","Scale floor","","L0");
    for(auto e:{spanAbsolute,spanRelative,spanFloor})e->setPlaceholderText("Off");
    familyNote("A failed solve breaks the series.");
    familySection("Family limits");
    auto engines=new QLabel(QString::number(c->policy.budget.engines));
    engines->setObjectName("limit_family_engines");
    engines->setToolTip("Private engines allowed by the project budget (Automation preferences)");
    familyRows->addRow("Private engines",engines);
    // B3, reference 07: what a failed case does to the cases after it.
    auto onFailure=new QComboBox;
    onFailure->setObjectName("limit_family_on_failure");
    onFailure->setAccessibleName("On failure");
    onFailure->addItem("Skip","0 skip");
    onFailure->addItem("Retry once, then skip","1 skip");
    onFailure->addItem("Stop","0 stop");
    onFailure->addItem("Retry once, then stop","1 stop");
    onFailure->setCurrentIndex(qMax(0,onFailure->findData(c->fields.value("family_on_failure","0 skip"))));
    onFailure->setToolTip("Skip keeps the failed case as a gap and starts the next case cold on a new branch. Only a lost or silent worker is retried. Stop ends the family at the first gap.");
    QObject::connect(onFailure,&QComboBox::currentIndexChanged,panel,[c,onFailure]{c->fields["family_on_failure"]=onFailure->currentData().toString();});
    familyRows->addRow("On failure",onFailure);
    auto totalTime=familyEdit("family_total_min","Total time","60","min");
    auto familyPreview=note();
    familyPreview->setObjectName("limitFamilyPreview");
    familyPreview->setWordWrap(true);
    familyPreview->setTextFormat(Qt::PlainText);
    familyRows->addRow(familyPreview);
    auto parameterHeading=section("Signed Bond number   /   Cold starts");
    // SE-FIT A2: a family always searches signed Bo, so its form hides this row.
    auto parameter=new QComboBox;
    parameter->setObjectName("limit_parameter");
    parameter->setAccessibleName("Parameter");
    parameter->addItem("Signed Bond number","signed_bond");
    parameter->addItem("Gas volume","gas_volume");
    parameter->addItem("Runtime parameter","runtime_parameter");
    parameter->setCurrentIndex(qMax(0,parameter->findData(c->fields.value("parameter","signed_bond"))));
    QObject::connect(parameter,&QComboBox::currentIndexChanged,panel,[c,parameter]{c->fields["parameter"]=parameter->currentData().toString();});
    rows->addRow("Parameter",parameter);
    auto parameterKind=[scope,parameter]{return scope->currentData().toString()=="family"?QString("signed_bond"):parameter->currentData().toString();};
    // The engine knows neither units nor legal values, so the form asks for both.
    auto runtimeChoice=[&](const QString &key,const QString &label,const QStringList &options){
        auto box=new QComboBox;
        box->setObjectName("limit_"+key);
        box->setAccessibleName(label);
        for(const auto &v:options)box->addItem(v,v);
        box->setCurrentIndex(box->findData(c->fields.value(key,options.size()==1?options.first():QString())));
        QObject::connect(box,&QComboBox::currentIndexChanged,panel,[c,box,key]{c->fields[key]=box->currentData().toString();});
        rows->addRow(label,box);
        return box;
    };
    auto runtimeEdit=[&](const QString &key,const QString &label){
        auto e=new QLineEdit(c->fields.value(key));
        e->setObjectName("limit_"+key);
        e->setAccessibleName(label);
        QObject::connect(e,&QLineEdit::textChanged,panel,[c,key](QString v){c->fields[key]=v;});
        rows->addRow(label,e);
        return e;
    };
    QStringList writable;
    for(const auto &p:s.design.parameters)if(p.runtime)writable<<p.name;
    auto runtimeName=runtimeChoice("runtime_name","Design parameter",writable);
    auto runtimeUnit=runtimeChoice("runtime_unit","Unit",Fluid::runtimeUnits());
    auto legalLower=runtimeEdit("legal_lower","Legal lowest"), legalUpper=runtimeEdit("legal_upper","Legal highest");
    const QList<QWidget *> runtimeRows{runtimeName,runtimeUnit,legalLower,legalUpper};
    for(auto w:runtimeRows)rows->setRowVisible(w,parameterKind()=="runtime_parameter");
    auto runtimeRefusal=[&s,runtimeName](const QJsonObject &declaration,double lower,double upper){
        if(!runtimeName->count())return QString("Mark a design parameter as runtime first.");
        QString refusal;
        const auto declared=Fluid::runtimeParameter(s.design,declaration,&refusal);
        if(!declared)return refusal+".";
        return lower<declared->lo||upper>declared->hi?QString("Keep the bounds inside the legal range."):QString();
    };
    auto runtimeArgument=[=]{
        QJsonArray domain;
        for(auto e:{legalLower,legalUpper}){
            bool ok=false; const double v=e->text().toDouble(&ok);
            if(ok&&std::isfinite(v))domain.append(v);
        }
        return QJsonObject{{"name",runtimeName->currentData().toString()},{"unit",runtimeUnit->currentData().toString()},{"domain",domain}};
    };
    QMap<QString,QLineEdit *> numbers;
    auto number=[&](QString key,QString label,QString initial={}){
        auto e=new QLineEdit(c->fields.value(key,initial));
        e->setObjectName("limit_"+key);
        e->setAccessibleName(label);
        rows->addRow(label,e);
        numbers[key]=e;
        QObject::connect(e,&QLineEdit::textChanged,panel,[c,key](QString v){c->fields[key]=v;});
    };
    number("lower","Lower Bo");
    number("upper","Upper Bo");
    number("width","Target width");
    auto choice=[&](QString key,QString label,QStringList options){
        auto box=new QComboBox;
        box->setObjectName("limit_"+key);
        for(auto v:options)box->addItem(v,v);
        if(key=="gas")for(const auto &f:s.design.features)
            if(f.role==Fluid::Role::Gas&&!f.suppressed)box->addItem(f.name,f.id);
        if(c->fields.contains(key))box->setCurrentIndex(box->findData(c->fields[key]));
        QObject::connect(box,&QComboBox::currentIndexChanged,panel,[c,box,key]{c->fields[key]=box->currentData().toString();});
        box->setAccessibleName(label);
        rows->addRow(label,box);
        return box;
    };
    section("Geometric event   /   Model frame");
    auto gas=choice("gas","Gas body",{});
    auto axis=choice("axis","Axis",{"z","x","y"});
    auto extreme=choice("extreme","Extreme",{"max","min"});
    number("plane","Plane (L0)");
    number("tolerance","Event tolerance (L0)");
    auto sense=choice("sense","Crossing",{"rising","falling"});
    section("Worker limits   /   fluid_solve");
    number("max_attempts","Attempts","16");
    number("silence_s","Silence (s)","600");
    number("attempt_s","Deadline (s)","3600");
    // Reference 01: one check box for the single verified replacement (0 or 1).
    auto retries=new QCheckBox("Retry once from verified input");
    retries->setObjectName("limit_retries");
    retries->setAccessibleName("Retry once from verified input");
    retries->setChecked(c->fields.value("retries")=="1");
    QObject::connect(retries,&QCheckBox::toggled,panel,[c](bool on){c->fields["retries"]=on?"1":"0";});
    rows->addRow(retries);
    // Reference 01 labels, without icons, so the pinned row fits the dock.
    auto run=new QPushButton("Run search");
    run->setObjectName("limitRun");
    auto stop=new QPushButton("Stop");
    stop->setObjectName("limitStop");
    Theme::setRole(run,"primary");
    run->setEnabled(false);stop->setEnabled(false);
    auto activity=new Facts("limitActivity",{{"probe","Current probe"},{"stage","Stage"},
        {"progress","Last progress"},{"budget","Elapsed / budget"},{"state","Search"}});
    activity->heading->setText("Search in progress");
    auto selection=new Facts("limitSelectedAttempt",{{"attempt","Attempt"},{"run","Run"},
        {"bond","Signed Bo"},{"inputs","Input hash"},{"predecessor","Predecessor"},{"extreme","Extreme"},
        {"event","Event"},{"convergence","Energy test"},{"outcome","Outcome"}});
    // Every attempt of the selected probe; selecting one inspects it.
    auto probeAttempts=new QTableWidget(0,3);
    probeAttempts->setObjectName("limitProbeAttempts");
    probeAttempts->setAccessibleName("Attempts of the selected probe");
    probeAttempts->setHorizontalHeaderLabels({"Attempt","Worker","Evidence"});
    probeAttempts->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    probeAttempts->verticalHeader()->hide();
    probeAttempts->setSelectionMode(QAbstractItemView::SingleSelection);
    probeAttempts->setSelectionBehavior(QAbstractItemView::SelectRows);
    probeAttempts->setEditTriggers(QAbstractItemView::NoEditTriggers);
    probeAttempts->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    probeAttempts->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Fixed vertical size: an expanding table would spread the Facts rows apart.
    probeAttempts->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    selection->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    selection->addBelowHeading(probeAttempts);
    auto probeNote=note();
    probeNote->setObjectName("limitProbeNote");
    probeNote->setWordWrap(true);
    probeNote->hide();
    form->addRow(activity);
    form->addRow(selection);
    form->addRow(probeNote);
    activity->hide();
    selection->hide();
    auto openRun=new QPushButton("Open run");
    openRun->setObjectName("limitOpenRun");
    openRun->setToolTip("Open the selected attempt's run folder");
    openRun->setEnabled(false);
    openRun->hide();
    // Reference 01: Copy as JSON and Run stay pinned at the Study dock foot
    // while the form scrolls. Copy as JSON gives the exact job specification
    // (setup fields plus design) and makes way for Open run during a search.
    auto copySpec=new QPushButton("Copy as JSON");
    copySpec->setObjectName("limitCopySpec");
    copySpec->setToolTip("Copy this search's job specification (setup and design) as JSON");
    Theme::setRole(copySpec,"command");
    auto actions=new QWidget;
    actions->setObjectName("limitFooter");
    auto footerRows=new QVBoxLayout(actions);
    footerRows->setContentsMargins(0,0,0,0);
    footerRows->setSpacing(4);
    // FIX-185: why Run is off stays beside Run, not in the scrolling form.
    auto reason=note();
    reason->setObjectName("limitReason");
    reason->hide();
    footerRows->addWidget(reason);
    auto actionRow=new QHBoxLayout;
    footerRows->addLayout(actionRow);
    actionRow->addWidget(openRun);
    actionRow->addStretch(1);
    actionRow->addWidget(copySpec);
    actionRow->addWidget(stop);
    actionRow->addWidget(run);
    if(auto pinned=s.designStudyDock?dynamic_cast<DesignDockScroll *>(s.designStudyDock->widget()):nullptr)
        pinned->addFooter(actions,panel);
    else form->addRow(actions);
    QObject::connect(openRun,&QPushButton::clicked,panel,[c,openRun]{
        const auto path=openRun->property("folder").toString();
        QString why;
        if(QFileInfo(path).isDir()&&c->policy.canRead(path,&why))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    // A tooltip, not a row: the compact dock must keep the setup in view.
    stop->setToolTip("Stop cancels the search and any pending retry. The live model is never changed.");
    stop->setAccessibleDescription(stop->toolTip());
    auto status=note();
    form->addRow(status);
    auto results=new QTableView;
    results->setObjectName("limitFamilyResults");
    results->setAccessibleName("Family results by orientation and trace");
    results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    results->setSelectionBehavior(QAbstractItemView::SelectRows);
    results->setSelectionMode(QAbstractItemView::SingleSelection);
    results->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    results->setMinimumHeight(180);
    auto familyTable=new Fluid::LimitFamilyTable(results);
    results->setModel(familyTable);
    auto plot=new FamilyPlotView(results);
    auto warning=new QLabel("Trace disagreement: forward and reverse bounds do not overlap at one or more angles.");
    warning->setObjectName("limitTraceWarning");
    warning->setWordWrap(true);
    warning->hide();
    QObject::connect(familyTable,&QAbstractItemModel::modelReset,plot,[familyTable,plot,warning]{
        plot->setRows(familyTable->sourceRows());
        warning->setVisible(plot->hasDisagreement());
    });
    plot->hide();
    auto compare=new QPushButton("Compare traces");
    compare->setObjectName("limitCompareTraces");
    compare->setCheckable(true);
    compare->setChecked(true);
    form->addRow(compare);
    auto comparison=new QWidget(s.viewportCentre);
    comparison->setAutoFillBackground(true);
    comparison->hide();
    QObject::connect(panel,&QObject::destroyed,comparison,&QWidget::deleteLater);
    auto layout=new QVBoxLayout(comparison);
    layout->addWidget(warning);
    layout->addWidget(plot);
    auto pair=new QLabel;
    pair->setObjectName("limitFlaggedPair");
    pair->setTextFormat(Qt::PlainText);
    pair->setWordWrap(true);
    pair->hide();
    layout->addWidget(pair);
    auto fallbackNote=new QLabel;
    fallbackNote->setObjectName("limitFallback");
    fallbackNote->setTextFormat(Qt::PlainText);
    fallbackNote->setWordWrap(true);
    fallbackNote->hide();
    layout->addWidget(fallbackNote);
    auto familyHeader=results->horizontalHeader();
    familyHeader->moveSection(familyHeader->visualIndex(Fluid::LimitFamilyTable::LowerRun),4);
    familyHeader->moveSection(familyHeader->visualIndex(Fluid::LimitFamilyTable::UpperRun),5);
    QObject::connect(familyTable,&QAbstractItemModel::modelReset,familyHeader,[familyHeader,familyTable,results]{
        bool failed=false;
        for(const auto &entry:familyTable->sourceRows()){
            if(entry.toObject()["status"].toString()=="failed"){
                failed=true;
                break;
            }
        }
        // Keep nearby opposite-trace failures in view when centering a selection.
        if(failed)results->verticalHeader()->setDefaultSectionSize(results->fontMetrics().height()+6);
        else results->verticalHeader()->resetDefaultSectionSize();
        familyHeader->moveSection(familyHeader->visualIndex(Fluid::LimitFamilyTable::Reason),
                                  failed?2:familyHeader->count()-1);
    });
    results->hide();
    layout->addWidget(results);
    auto csvBar=new QHBoxLayout;
    auto familyHistory=new QComboBox;
    familyHistory->setObjectName("limitFamilyHistory");
    familyHistory->setAccessibleName("Family history");
    familyHistory->setToolTip("Select a recorded family from this session, newest first");
    familyHistory->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    familyHistory->setMinimumContentsLength(16);
    csvBar->addWidget(familyHistory,1);
    auto previewCsv=new QPushButton("Preview CSV");
    auto saveCsv=new QPushButton("Export CSV");
    previewCsv->setObjectName("limitFamilyPreviewCsv");
    saveCsv->setObjectName("limitFamilyExportCsv");
    previewCsv->setCheckable(true);
    csvBar->addStretch();
    csvBar->addWidget(previewCsv);
    csvBar->addWidget(saveCsv);
    layout->addLayout(csvBar);
    auto csvView=new QPlainTextEdit;
    csvView->setObjectName("limitFamilyCsv");
    csvView->setAccessibleName("Recorded family CSV");
    csvView->setReadOnly(true);
    csvView->setLineWrapMode(QPlainTextEdit::NoWrap);
    csvView->hide();
    layout->addWidget(csvView);
    QObject::connect(previewCsv,&QPushButton::toggled,csvView,[csvView,layout,results](bool visible){
        csvView->setVisible(visible);
        if(visible && results->currentIndex().isValid()){
            // Scroll against the smaller table viewport after showing the preview.
            layout->activate();
            results->scrollTo(results->currentIndex());
        }
    });
    // Bind the original artifact to this table, including gaps and both directions.
    auto bytes=std::make_shared<QByteArray>();
    QObject::connect(familyTable,&QAbstractItemModel::modelReset,csvView,[=]{
        previewCsv->setChecked(false);
        bytes->clear();
        const auto id=c->familyResult["family_id"].toString();
        if(!id.isEmpty()&&!familyTable->sourceRows().isEmpty()
           &&familyTable->sourceRows()==c->familyResult["rows"].toArray()){
            Mcp::RunStore store(c->sessions.project);
            QFile file(store.artifactPath(id,"family.csv"));
            if(file.open(QIODevice::ReadOnly)){
                *bytes=file.readAll();
                if(file.error()!=QFileDevice::NoError)bytes->clear();
            }
        }
        csvView->setPlainText(QString::fromUtf8(*bytes));
        for(auto button:{previewCsv,saveCsv}){
            button->setEnabled(!bytes->isEmpty());
            button->setToolTip(bytes->isEmpty()?"No recorded CSV for these rows":"All scheduled cases, including gaps");
        }
    });
    QObject::connect(saveCsv,&QPushButton::clicked,comparison,[bytes,comparison,&s]{
        const auto data=*bytes;
        const auto file=QFileDialog::getSaveFileName(comparison,"Export family CSV",QDir(QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation)).filePath("family.csv"),"CSV files (*.csv)");
        if(file.isEmpty())return;
        QString why;
        if(!AtomicWrite::replace(file,data,&why))
            s.notify("Could not write "+QDir::toNativeSeparators(file)+". "+AtomicWrite::reason(file,why),8000);
    });
    auto bounds=new QLabel;
    bounds->setObjectName("limitSelectedBounds");
    bounds->setToolTip("Initial sides refer to the predicted lower and upper probes before widening or cold fallback.");
    bounds->setTextFormat(Qt::PlainText);
    bounds->setWordWrap(true);
    bounds->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    bounds->setTextInteractionFlags(Qt::TextSelectableByMouse);
    bounds->hide();
    form->addRow(bounds);
    auto traceComparison=new QLabel;
    traceComparison->setObjectName("limitTraceComparison");
    traceComparison->setTextFormat(Qt::PlainText);
    traceComparison->setWordWrap(true);
    traceComparison->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    traceComparison->setTextInteractionFlags(Qt::TextSelectableByMouse);
    traceComparison->setToolTip("The > marker identifies the selected direction. The opposite row number is followed by its recorded status. Other lower and Other upper show its run IDs. Span flags and log buttons follow the selected direction. Only strictly separated intervals disagree.");
    traceComparison->hide();
    form->addRow(traceComparison);
    auto gapStatus=new QLabel;
    gapStatus->setObjectName("limitGapStatus");
    gapStatus->setTextFormat(Qt::PlainText);
    gapStatus->setWordWrap(true);
    gapStatus->hide();
    form->addRow(gapStatus);
    // B3, reference 06: an explicit restart keeps the recorded gap.
    auto coldBranch=new QPushButton("New cold branch");
    coldBranch->setObjectName("limitColdBranch");
    coldBranch->hide();
    form->addRow(coldBranch);
    auto evidence=new QPlainTextEdit;
    evidence->setObjectName("limitFamilyEvidence");
    evidence->setAccessibleName("Selected case evidence (JSON)");
    evidence->setReadOnly(true);
    evidence->setMaximumHeight(180);
    evidence->hide();
    form->addRow(evidence);
    auto familySelection=results->selectionModel();
    auto lowerLog=new QPushButton("Lower log");
    auto upperLog=new QPushButton("Upper log");
    lowerLog->setObjectName("limitFamilyLower");
    upperLog->setObjectName("limitFamilyUpper");
    auto endpointBar=new QWidget;
    auto endpointLayout=new QHBoxLayout(endpointBar);
    endpointLayout->setContentsMargins(0,0,0,0);
    form->addRow(endpointBar);
    auto failures=new QComboBox;
    failures->setObjectName("limitFamilyFailures");
    failures->setAccessibleName("Failed attempt logs");
    failures->setPlaceholderText("Choose failed attempt...");
    failures->setToolTip("Select a failed attempt to verify and read its worker log");
    form->addRow(failures);
    failures->hide();
    auto endpointLog=new QPlainTextEdit;
    endpointLog->setObjectName("limitFamilyLog");
    endpointLog->setAccessibleName("Family worker log");
    endpointLog->setReadOnly(true);
    endpointLog->setMaximumHeight(180);
    form->addRow(endpointLog);
    endpointLog->hide();
    endpointBar->hide();
    for(auto button:{lowerLog,upperLog}){
        endpointLayout->addWidget(button);
        button->setToolTip("Inspect the selected endpoint's SHA-256 checked worker log without loading the run");
        button->setEnabled(false);
        QObject::connect(button,&QPushButton::clicked,endpointLog,[=]{
            const auto selected=familySelection->selectedRows();
            if(selected.size()!=1)return;
            const auto row=selected.first().data(Qt::UserRole).toJsonObject();
            const auto id=row[button==lowerLog?"lower_run":"upper_run"].toString();
            if(row["status"]!="done"||id.isEmpty())return;
            Mcp::RunStore store(c->sessions.project);
            QHash<QString,QJsonArray> searches;
            endpointLog->setPlainText(id+" | Worker log unavailable.");
            endpointLog->show();
            for(const auto &ref:row["attempts"].toArray()){
                const auto parts=ref.toString().split('/');
                if(parts.size()!=2||parts.first().isEmpty()||parts.last().isEmpty())continue;
                const auto search=parts.first();
                if(!searches.contains(search)){
                    const auto record=store.readJson(search,"limit-search.json");
                    searches.insert(search,record?record->value("probes").toArray():QJsonArray());
                }
                for(const auto &entry:searches.value(search)){
                    const auto probe=entry.toObject();
                    if(probe["attempt_id"]==parts.last()&&probe["run_id"]==id){
                        // A stale attempt can cite the same run before its valid probe.
                        bool verified=false;
                        endpointLog->setPlainText(id+" | "+workerLog(c,probe,&verified));
                        if(verified)return;
                    }
                }
            }
        });
    }
    QObject::connect(failures,&QComboBox::currentIndexChanged,endpointLog,[=](int index){
        if(index<0)return;
        const auto probe=failures->itemData(index).toJsonObject();
        endpointLog->setPlainText(probe["run_id"].toString()+" | "+workerLog(c,probe));
        endpointLog->show();
    });
    QWidget::setTabOrder({evidence,lowerLog,upperLog,failures,endpointLog});
    auto showCase=[=]{
        failures->clear();
        failures->hide();
        endpointLog->clear();
        endpointLog->hide();
        lowerLog->setEnabled(false);
        upperLog->setEnabled(false);
        endpointBar->hide();
        fallbackNote->hide();
        const auto selected=familySelection->selectedRows();
        QString spanSummary;
        pair->setText(selected.isEmpty()?QString():plot->flaggedPair(selected.first().row(),familyTable->sourceRows(),spanSummary));
        pair->setVisible(!pair->text().isEmpty());
        traceComparison->clear();
        traceComparison->hide();
        gapStatus->clear();
        gapStatus->hide();
        coldBranch->hide();
        coldBranch->setProperty("case",QVariant());
        if(selected.isEmpty()){
            bounds->clear();
            bounds->hide();
            evidence->clear();
            evidence->hide();
            return;
        }
        const auto row=selected.first().data(Qt::UserRole).toJsonObject();
        int gapOpposite=-1;
        if(const auto traces=Fluid::selectedTracePair(familyTable->sourceRows(),selected.first().row(),&gapOpposite)){
            auto interval=[](const QJsonObject &entry){
                return entry["branch"].toString()+" ["+entry["lower"].toString()+", "+entry["upper"].toString()+"]";
            };
            const bool forward=row["trace"].toString()=="forward";
            const auto &other=forward?traces->reverse:traces->forward;
            auto runId=[&other](const char *key){
                const auto id=other[key].toString();
                return id.isEmpty()?QString("unavailable"):id;
            };
            traceComparison->setText(QString(traces->disjoint?"Disagreement at ":"Overlap at ")
                +traces->forward["angle"].toString()+" deg vs "
                +(forward?"Reverse":"Forward")+" row "+QString::number(traces->oppositeRow+1)
                +" ("+other["status"].toString()+")"
                +(forward?"\n> Forward ":"\nForward ")+interval(traces->forward)
                +(forward?"\nReverse ":"\n> Reverse ")+interval(traces->reverse)
                +"\nOther lower "+runId("lower_run")
                +"\nOther upper "+runId("upper_run")
                +(spanSummary.isEmpty()?QString():"\n"+spanSummary));
            traceComparison->show();
        }else if(gapOpposite>=0){
            const auto other=familyTable->sourceRows().at(gapOpposite).toObject();
            gapStatus->setText(QString("Other: %1 row %2 (%3)")
                .arg(other["trace"].toString()=="forward"?"Forward":"Reverse")
                .arg(gapOpposite+1).arg(other["status"].toString()));
            gapStatus->show();
        }
        const auto parent=c->familyResult.value("parent").toObject();
        if(!parent.isEmpty()){
            gapStatus->setText(gapStatus->text()+(gapStatus->text().isEmpty()?"":"\n")+QString("Cold branch of %1, gap at %2")
                .arg(parent["family_id"].toString(),parent["case"].toString()));
            gapStatus->show();
        }
        if(row["status"]=="unresolved"||row["status"]=="stopped"){
            Mcp::RunStore store(c->sessions.project);
            const auto request=store.readJson(c->familyResult.value("family_id").toString(),"family-request.json");
            if(const auto next=request?Mcp::branchedLimitFamily(*request,c->familyResult,row["case"].toString(),nullptr):std::nullopt){
                const int count=int(next->family.angles.size());
                coldBranch->setProperty("case",row["case"]);
                coldBranch->setToolTip(QString("Rerun %1 %2 from this gap, cold on branch cold-%3, with a new time limit of %4 min. The gap and its logs stay in this family.")
                    .arg(count).arg(count==1?"case":"cases").arg(next->firstBranch).arg(next->totalSeconds/60));
                coldBranch->setAccessibleDescription(coldBranch->toolTip());
                coldBranch->show();
            }
        }
        const auto decisions=row["decisions"].toArray();
        for(const auto &entry:decisions){
            const auto decision=entry.toObject();
            if(decision["step"].toString()!="fallback")continue;
            fallbackNote->setText(QString("Cold fallback [%1, %2]: %3").arg(
                decision["lower"].toString(),decision["upper"].toString(),decision["reason"].toString()));
            fallbackNote->show();
            break;
        }
        const QString position=row["trace"].toString()+" "+row["angle"].toString()+" deg | ";
        if(row["status"]=="done" && row["lower"].isString() && row["upper"].isString()){
            lowerLog->setEnabled(!row["lower_run"].toString().isEmpty());
            upperLog->setEnabled(!row["upper_run"].toString().isEmpty());
            endpointBar->show();
            bounds->setText(position+"Bo (dimensionless)\nLower "+row["lower"].toString()
                +"   "+row["lower_run"].toString()+"\nUpper "+row["upper"].toString()
                +"   "+row["upper_run"].toString());
        }else bounds->setText(position+"Gap ("+row["status"].toString()+")");
        if(row["status"]=="failed"||row["status"]=="unresolved"){
            // A gap can also reference successful probes. Join by search and attempt.
            Mcp::RunStore store(c->sessions.project);
            QHash<QString,QJsonObject> searches;
            for(const auto &ref:row["attempts"].toArray()){
                const auto parts=ref.toString().split('/');
                if(parts.size()!=2||parts.first().isEmpty()||parts.last().isEmpty())continue;
                const auto search=parts.first(),key=parts.last();
                if(!searches.contains(search)){
                    const auto saved=store.readJson(search,"limit-search.json");
                    searches.insert(search,saved?*saved:QJsonObject{});
                }
                const auto record=searches.value(search);
                bool failed=false;
                for(const auto &entry:record["attempts"].toArray()){
                    const auto attempt=entry.toObject();
                    if(attempt["attempt_id"]==key&&attempt["status"]=="failed"){failed=true;break;}
                }
                if(!failed)continue;
                for(const auto &entry:record["probes"].toArray()){
                    const auto probe=entry.toObject();
                    if(probe["attempt_id"]!=key||probe["run_id"].toString().isEmpty())continue;
                    failures->addItem(QString("Failure %1 | %2").arg(failures->count()+1).arg(key),probe);
                    break;
                }
            }
            failures->setVisible(failures->count()>0);
        }
        // Only an explicit link to an earlier qualified case in this family
        // can establish provenance, including after a cold fallback.
        for(const auto &entry:decisions){
            const auto decision=entry.toObject();
            const auto key=decision["source_case"].toString();
            if(decision["step"]!="predicted" || key.isEmpty())continue;
            const auto rows=familyTable->sourceRows();
            for(int i=0;i<selected.first().row();++i){
                const auto source=rows.at(i).toObject();
                if(source["case"]==key && source["status"]=="done"
                   && source["trace"]==row["trace"] && source["geometry"]==row["geometry"]
                   && !source["angle"].toString().isEmpty()){
                    bounds->setText(bounds->text()+"\nPredicted from "+source["angle"].toString()+" deg");
                    break;
                }
            }
            break;
        }
        if(const auto sides=savedPredictionSides(c->sessions.project,c->familyResult["family_sha256"].toString(),row))
            bounds->setText(bounds->text()+"\nInitial sides (low/high): "+sides->lower+"/"+sides->upper);
        bounds->show();
        evidence->setPlainText(QString::fromUtf8(QJsonDocument(row).toJson()));
        evidence->show();
        // Pair and evidence labels can shrink the viewport after plot navigation.
        layout->activate();
        results->scrollTo(selected.first());
    };
    QObject::connect(familySelection,&QItemSelectionModel::selectionChanged,evidence,showCase);
    QObject::connect(familyTable,&QAbstractItemModel::modelReset,evidence,showCase);
    auto view=new QPushButton("Review in Results");
    view->setObjectName("limitReview");
    form->addRow(view);
    auto args=[=]{
        QJsonObject a;
        for(auto box:{gas,axis,extreme,sense})a[box->objectName().mid(6)]=box->currentData().toString();
        for(auto it=numbers.begin();it!=numbers.end();++it) {
            bool ok=false;
            double v=it.value()->text().toDouble(&ok);
            if(!ok||!std::isfinite(v))return QJsonObject{};
            a[it.key()]=v;
        }
        a["retries"]=retries->isChecked()?1:0;
        auto lower=a.take("lower"), upper=a.take("upper");
        a["bracket"]=QJsonArray{lower,upper};
        const auto kind=parameterKind();
        if(kind!="signed_bond")a["parameter"]=kind;
        if(kind=="runtime_parameter")a["runtime"]=runtimeArgument();
        return a;
    };
    // Family job arguments: the single-search fields plus the family keys.
    // Empty when a number does not parse; blank span fields are off.
    auto familyArgs=[=]{
        auto a=args();
        if(a.isEmpty())return QJsonObject{};
        QJsonArray angles;
        for(const auto &part:orientations->text().split(',',Qt::SkipEmptyParts)) {
            bool ok=false; const double v=part.trimmed().toDouble(&ok);
            if(!ok||!std::isfinite(v))return QJsonObject{};
            angles.append(v);
        }
        a["geometry"]=geometry->currentData().toString();
        a["angles"]=angles;
        a["traces"]=trace->currentData().toString();
        a["predict"]=predict->isChecked();
        const auto policy=onFailure->currentData().toString().split(' ');
        a["retries"]=policy.first().toInt();
        a["on_failure"]=policy.last();
        const auto optional=[&](QLineEdit *e,const char *key,double scale){
            if(e->text().trimmed().isEmpty())return true;
            bool ok=false; const double v=e->text().toDouble(&ok);
            if(!ok||!std::isfinite(v))return false;
            a[key]=v*scale; return true;
        };
        if(!optional(spanAbsolute,"span_absolute",1)||!optional(spanRelative,"span_relative",0.01)||!optional(spanFloor,"span_floor",1)
           ||!optional(totalTime,"total_s",60))return QJsonObject{};
        return a;
    };
    auto familyMode=[scope]{return scope->currentData().toString()=="family";};
    auto monitor=new QWidget(s.viewportCentre);
    monitor->setObjectName("limitMonitor");
    monitor->setAutoFillBackground(true);
    monitor->hide();
    QObject::connect(panel,&QObject::destroyed,monitor,&QWidget::deleteLater);
    auto stack=new QVBoxLayout(monitor);
    stack->setContentsMargins(20,16,20,16);
    auto heading=note(), subtitle=note(), details=note();
    heading->setObjectName("limitLiveTitle");
    subtitle->setObjectName("limitLiveSubtitle");
    details->setObjectName("limitLiveDetails");
    auto title=heading->font();
    title.setBold(true);
    title.setPointSizeF(title.pointSizeF()+2);
    heading->setFont(title);
    heading->setText("Limit search");
    // Header actions: the private search folder and the live record as JSON.
    auto header=new QHBoxLayout;
    header->addWidget(heading,1);
    auto openFolder=new QPushButton("Open folder"), copyJson=new QPushButton("Copy as JSON");
    openFolder->setObjectName("limitOpenFolder");
    openFolder->setToolTip("Open this search's private run folder");
    copyJson->setObjectName("limitCopyJson");
    copyJson->setToolTip("Copy the search settings, supported interval and attempt rows");
    openFolder->setProperty("folder",c->sessions.project);
    header->addWidget(openFolder);
    header->addWidget(copyJson);
    stack->addLayout(header);
    QObject::connect(openFolder,&QPushButton::clicked,monitor,[c,openFolder]{
        const auto path=openFolder->property("folder").toString();
        QString why;
        if(QFileInfo(path).isDir()&&c->policy.canRead(path,&why))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    QObject::connect(copyJson,&QPushButton::clicked,monitor,[c]{
        QGuiApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(limitLiveRecord(c)).toJson()));
    });
    stack->addWidget(subtitle);
    auto interval=new BondInterval(nullptr);
    stack->addWidget(interval);
    auto attempts=new QTableWidget(0,7);
    attempts->setObjectName("limitAttempts");
    attempts->setAccessibleName("Cold search attempts");
    attempts->setHorizontalHeaderLabels({"Attempt","Signed Bo","Stage","Outcome","Seconds","Extreme (L0)","Run"});
    attempts->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    attempts->horizontalHeader()->setMinimumSectionSize(attempts->fontMetrics().horizontalAdvance("worker_exit")+24);
    attempts->verticalHeader()->hide();
    attempts->setSelectionMode(QAbstractItemView::SingleSelection);
    attempts->setSelectionBehavior(QAbstractItemView::SelectRows);
    attempts->setEditTriggers(QAbstractItemView::NoEditTriggers);
    attempts->setAlternatingRowColors(true);
    stack->addWidget(attempts,1);
    auto logRow=new QHBoxLayout;
    logRow->addWidget(details,1);
    auto showLog=new QPushButton("Show log");
    showLog->setObjectName("limitShowLog");
    showLog->setCheckable(true);
    showLog->setToolTip("Show the selected attempt's SHA-256 verified worker log");
    logRow->addWidget(showLog);
    stack->addLayout(logRow);
    auto timeline=new QTableWidget(0,3);
    timeline->setObjectName("limitTimeline");
    timeline->setAccessibleName("Worker events");
    timeline->setHorizontalHeaderLabels({"Observed","Attempt","Event"});
    timeline->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    timeline->horizontalHeader()->setStretchLastSection(true);
    timeline->horizontalHeader()->hide();
    timeline->verticalHeader()->hide();
    timeline->setShowGrid(false);
    timeline->setSelectionMode(QAbstractItemView::SingleSelection);
    timeline->setSelectionBehavior(QAbstractItemView::SelectRows);
    timeline->setEditTriggers(QAbstractItemView::NoEditTriggers);
    stack->addWidget(timeline,1);
    auto transcript=new QPlainTextEdit;
    transcript->setReadOnly(true);
    transcript->setObjectName("limitWorkerLog");
    transcript->setAccessibleName("Selected worker log");
    transcript->hide();
    stack->addWidget(transcript,1);
    QObject::connect(showLog,&QPushButton::toggled,monitor,[=](bool on){
        transcript->setVisible(on);timeline->setVisible(!on);showLog->setText(on?"Show events":"Show log");
    });
    // Selecting an event selects its attempt, so its evidence and log follow.
    QObject::connect(timeline,&QTableWidget::cellClicked,monitor,[=](int row,int){
        const auto id=timeline->item(row,1)?timeline->item(row,1)->text():QString();
        for(int i=0;i<attempts->rowCount();++i)
            if(attempts->item(i,0)&&attempts->item(i,0)->text()==id){attempts->selectRow(i);break;}
    });
    auto inspect=[=]{
        auto item=attempts->item(attempts->currentRow(),0);
        if(!item){
            selection->clear();
            probeAttempts->setRowCount(0);
            probeNote->hide();
            openRun->setEnabled(false);
            openRun->setProperty("folder",QVariant());
            details->clear();
            transcript->clear();
            transcript->setProperty("source",QVariant());
            return;
        }
        const auto row=item->data(Qt::UserRole).toJsonObject();
        const auto id=row["run_id"].toString();
        QString text=row["attempt_id"].toString()+"   Run "+id;
        if(row["retry_verified"].toBool())text+="   Verified replacement";
        if(row.contains("failure"))text+="\n"+row["failure"].toString();
        if(row.contains("idle_s"))text+=QString("   Last activity %1 s ago").arg(row["idle_s"].toDouble(),0,'f',1);
        const auto side=row["side"].toString();
        selection->heading->setText("Selected probe   /   "+row["probe"].toString(row["attempt_id"].toString()));
        selection->set("attempt",row["attempt_id"].toString());
        selection->set("run",id);
        selection->set("bond",rowParameter(row).toString());
        selection->set("inputs",row["retry_verified"].toBool()?"Verified (engine, model, commands)":QString());
        selection->set("predecessor","None   /   cold");
        selection->set("extreme",row.contains("extreme")?row["extreme"].toString()+" L0":QString());
        selection->set("event",side.isEmpty()?QString():side.left(1).toUpper()+side.mid(1)+" plane");
        selection->set("convergence",side.isEmpty()?QString():probeConvergence(row));
        selection->set("outcome",row.contains("verdict")?row["verdict"].toString():row["failure"].toString());
        {
            const auto probe=row["attempt_id"].toString().section('.',0,0);
            QList<QJsonObject> mine;
            for(auto v:c->attempts)
                if(v.toObject()["attempt_id"].toString().section('.',0,0)==probe)mine<<v.toObject();
            QSignalBlocker quiet(probeAttempts);
            probeAttempts->setRowCount(mine.size());
            int current=-1;
            for(int i=0;i<mine.size();++i){
                const QStringList cells{mine[i]["attempt_id"].toString(),attemptWorker(mine[i]),mine[i]["run_id"].toString()};
                for(int j=0;j<3;++j){
                    if(!probeAttempts->item(i,j))probeAttempts->setItem(i,j,new QTableWidgetItem);
                    probeAttempts->item(i,j)->setText(cells[j]);
                    probeAttempts->item(i,j)->setToolTip(cells[j]);
                }
                if(cells[0]==row["attempt_id"].toString())current=i;
            }
            if(probeAttempts->currentRow()!=current)probeAttempts->selectRow(current);
            const int rowHeight=probeAttempts->verticalHeader()->defaultSectionSize();
            probeAttempts->setFixedHeight(probeAttempts->horizontalHeader()->sizeHint().height()+rowHeight*mine.size()+2*probeAttempts->frameWidth());
            probeNote->setText(QString("All %1 attempts of this probe are retained. Only a completed run updates the bracket.").arg(mine.size()));
            probeNote->setVisible(mine.size()>1&&selection->isVisible());
            Mcp::RunStore store(c->sessions.project);
            const auto file=id.isEmpty()?QString():store.artifactPath(id,"record.json");
            const auto folder=file.isEmpty()?QString():QFileInfo(file).absolutePath();
            openRun->setProperty("folder",folder);
            openRun->setEnabled(!folder.isEmpty()&&QFileInfo(folder).isDir());
        }
        details->setText("Worker log   /   "+text);
        const auto key=id+"/"+row["delivery"].toString();
        if(transcript->property("source").toString()!=key){
            transcript->setProperty("source",key);
            transcript->setPlainText(workerLog(c,row));
        }
    };
    QObject::connect(attempts,&QTableWidget::currentCellChanged,monitor,inspect);
    QObject::connect(probeAttempts,&QTableWidget::cellClicked,monitor,[=](int row,int){
        const auto id=probeAttempts->item(row,0)?probeAttempts->item(row,0)->text():QString();
        for(int i=0;i<attempts->rowCount();++i)
            if(attempts->item(i,0)&&attempts->item(i,0)->text()==id){attempts->selectRow(i);break;}
    });
    auto display=[=,&s](bool busy){
        monitor->setVisible(busy);
        if(!busy)return;
        monitor->setGeometry(s.viewportCentre->rect());
        monitor->raise();
        subtitle->setText(eventSubtitle(s,c->live,false));
        attempts->horizontalHeaderItem(1)->setText(parameterLabel(c->live));
        selection->relabel("bond",parameterLabel(c->live));
        observeAttempts(c);
        if(timeline->rowCount()!=c->timeline.size()){
            const int from=timeline->rowCount();
            timeline->setRowCount(c->timeline.size());
            for(int i=from;i<c->timeline.size();++i){
                const auto e=c->timeline.at(i).toObject();
                const QStringList cells{e["time"].toString(),e["attempt_id"].toString(),e["event"].toString()};
                for(int j=0;j<3;++j){auto item=new QTableWidgetItem(cells[j]);item->setToolTip(cells[j]);timeline->setItem(i,j,item);}
            }
            timeline->scrollToBottom();
        }
        interval->loadLive(c->interval,c->attempts,numbers["width"]->text(),
                          numbers["lower"]->text(),numbers["upper"]->text(),c->live);
        QSignalBlocker block(attempts);
        const auto current=attempts->item(attempts->currentRow(),0);
        const auto selected=current?current->text():QString();
        int index=0;
        attempts->setRowCount(c->attempts.size());
        for(int i=0;i<c->attempts.size();++i){
            const auto row=c->attempts.at(i).toObject();
            const auto id=row["attempt_id"].toString();
            if(id==selected)index=i;
            const QStringList cells{id,rowParameter(row).toString(),row["stage"].toString("publish"),
                row["verdict"].toString(row["side"].toString("Running")),QString::number(row["seconds"].toDouble(),'f',1),
                row["extreme"].toString(QString::fromUtf8("—")),row["run_id"].toString()};
            for(int j=0;j<cells.size();++j){
                if(!attempts->item(i,j))attempts->setItem(i,j,new QTableWidgetItem);
                attempts->item(i,j)->setText(cells[j]);
                attempts->item(i,j)->setToolTip(cells[j]);
            }
            attempts->item(i,0)->setData(Qt::UserRole,row);
        }
        if(attempts->rowCount()&&attempts->currentRow()!=index)attempts->selectRow(index);
        inspect();
    };
    QString scaleError;
    const auto scale=Fluid::Evaluator(s.design).value(s.design.units.lengthScale,&scaleError);
    auto update=[=,&s]{
        bool ok=false;
        double plane=numbers["plane"]->text().toDouble(&ok);
        QVariantMap data;
        if(ok&&scale&&*scale>0&&std::isfinite(plane * *scale)&&s.design.units.system=="dimensionless"
           &&panel->isVisible()&&s.designStudyDock&&s.designStudyDock->property("designPanelExposed").toBool()) {
            data={{"axis",axis->currentText()},{"coordinate",plane * *scale},
                  {"label",numbers["plane"]->text()},{"gas",gas->currentData()}};
        }
        if(s.viewport->property("limitPreview").toMap()!=data){
            s.viewport->setProperty("limitPreview",data);
            s.viewport->update();
        }
        if(!panel->isVisible()||panel->objectName().isEmpty()){monitor->hide();comparison->hide();return;}
        c->refresh();
        bool busy=!c->id.isEmpty();
        display(busy&&!c->family&&s.designMode&&s.designStudyDock&&s.designStudyDock->property("designPanelExposed").toBool());
        focusStudyForm(panel,busy);
        inputs->setVisible(!busy);
        inputs->setEnabled(!busy);
        run->setVisible(!busy);
        copySpec->setVisible(!busy);
        activity->setVisible(busy);
        selection->setVisible(busy);
        openRun->setVisible(busy);
        if(!busy)probeNote->hide();
        if(busy) {
            QJsonObject running;
            for(auto v:c->attempts) {
                const auto r=v.toObject();
                if(!r.contains("side")&&!r.contains("verdict")&&!r.contains("failure"))running=r;
            }
            const bool live=!running.isEmpty();
            activity->set("probe",c->family?QString():live?running["attempt_id"].toString()+QString("   /   attempt %1   /   cap %2 failures")
                .arg(running["attempt"].toInt(1)).arg(numbers["max_attempts"]->text()):QString("Between probes"));
            activity->set("stage",live?running["stage"].toString("publish"):QString());
            activity->set("progress",live&&running.contains("idle_s")?QString("%1 s ago   /   silence limit %2 s")
                .arg(running["idle_s"].toDouble(),0,'f',1).arg(numbers["silence_s"]->text()):QString());
            activity->set("budget",live?QString("%1 s   /   %2 s").arg(running["seconds"].toDouble(),0,'f',1)
                .arg(numbers["attempt_s"]->text()):QString());
            activity->set("state",c->message);
        }
        const auto kind=parameterKind();
        const bool volume=kind=="gas_volume",runtimeMode=kind=="runtime_parameter";
        if(!busy)for(auto w:runtimeRows)if(rows->isRowVisible(w)!=runtimeMode)rows->setRowVisible(w,runtimeMode);
        if(!busy&&rows->isRowVisible(retries)==familyMode())rows->setRowVisible(retries,!familyMode());
        if(!busy&&rows->isRowVisible(parameter)==familyMode())rows->setRowVisible(parameter,!familyMode());
        const QString headingText=volume?"Gas volume   /   Cold starts":runtimeMode?"Runtime parameter   /   Cold starts":"Signed Bond number   /   Cold starts";
        if(parameterHeading->text()!=headingText)parameterHeading->setText(headingText);
        for(QString key:{"lower","upper"}) {
            const QString text=(key=="lower"?"Lower ":"Upper ")+(volume?QString("volume (L0^3)"):runtimeMode?QString("value"):QString("Bo"));
            auto label=qobject_cast<QLabel *>(rows->labelForField(numbers[key]));
            if(!label||label->text()==text)continue;
            label->setText(text);
            label->setWordWrap(false);   // a wrapped short label is clipped at the row height
            numbers[key]->setAccessibleName(text);
        }
        const auto a=args();
        const auto b=a.value("bracket").toArray();
        QString why;
        if(!s.engine)why="Engine unavailable.";
        else if(gas->currentIndex()<0)why="Select an active gas body.";
        else if(s.design.units.system!="dimensionless")why="Use a dimensionless design.";
        else if(kind=="signed_bond"&&(!s.design.gravity.enabled||s.design.acceleration.model=="gradient"))why="Enable uniform gravity, alone or with the gradient field.";
        else if(b.size()!=2)why="Enter finite values in every field.";
        else if(b[0].toDouble()>=b[1].toDouble()||a["width"].toDouble()<=0||a["tolerance"].toDouble()<0)
            why="Order the bounds and use a positive width and nonnegative tolerance.";
        else if(volume&&b[0].toDouble()<=0)why="Enter positive gas volumes.";
        else if(QString refusal;volume&&!Fluid::withGasVolume(s.design,gas->currentData().toString(),b[0].toDouble(),&refusal))why=refusal+".";
        else if(const auto refusal=runtimeMode?runtimeRefusal(a["runtime"].toObject(),b[0].toDouble(),b[1].toDouble()):QString();!refusal.isEmpty())why=refusal;
        else if(a["max_attempts"].toInt()<2||a["max_attempts"].toInt()>c->policy.budget.sweepPoints||
                a["silence_s"].toDouble()<=0||a["attempt_s"].toDouble()<a["silence_s"].toDouble()||
                a["attempt_s"].toDouble()>c->jobs.hourBudget*3600)
            why="Check the attempt budget and worker limits. Silence must fit within the deadline.";
        // Screen 04: the family preview runs the job's own validation and
        // budget answer, recomputed only when the arguments change.
        const bool isFamily=familyMode();
        family->setVisible(isFamily);
        const auto sourceRows=c->familyResult.value("rows").toArray();
        const auto familyId=c->familyResult["family_id"].toString();
        {
            QSignalBlocker block(familyHistory);
            if(familyHistory->count()!=c->familyHistory.size()){
                familyHistory->clear();
                for(const auto &record:c->familyHistory){
                    const auto key=record["family_id"].toString();
                    familyHistory->addItem("Family history / "+key,key);
                }
            }
            familyHistory->setCurrentIndex(familyHistory->findData(familyId));
            familyHistory->setVisible(c->familyHistory.size()>1);
        }
        if(familyTable->property("familyId").toString()!=familyId||familyTable->sourceRows()!=sourceRows){
            familyTable->setProperty("familyId",familyId);
            familyTable->setRows(sourceRows);
            if(!sourceRows.isEmpty())results->selectRow(0);
        }
        plot->setEvent(c->familyResult["event_definition"].toString());
        const bool available=isFamily&&!busy&&!sourceRows.isEmpty();
        compare->setVisible(available);
        const bool comparing=available&&compare->isChecked()&&s.designMode&&s.designStudyDock
            &&s.designStudyDock->property("designPanelExposed").toBool();
        if(comparing){
            comparison->setGeometry(s.viewportCentre->rect());
            comparison->raise();
        }
        comparison->setVisible(comparing);
        results->setVisible(comparing);
        plot->setVisible(!results->isHidden());
        evidence->setVisible(!results->isHidden()&&!evidence->document()->isEmpty());
        bounds->setVisible(!evidence->isHidden());
        traceComparison->setVisible(!evidence->isHidden()&&!traceComparison->text().isEmpty());
        gapStatus->setVisible(!evidence->isHidden()&&!gapStatus->text().isEmpty());
        coldBranch->setVisible(comparing&&coldBranch->property("case").isValid());
        endpointBar->setVisible(comparing&&(lowerLog->isEnabled()||upperLog->isEnabled()));
        failures->setVisible(comparing&&failures->count()>0);
        endpointLog->setVisible(comparing&&!endpointLog->document()->isEmpty());
        spanHeading->setText(QString("Flag changes in %1 span").arg(axis->currentText().toUpper()));
        run->setText(isFamily?"Run family":"Run search");
        QString familyWhy;
        if(isFamily) {
            auto fa=familyArgs();
            if(!fa.isEmpty())fa["design"]=s.design.toJson();
            const auto key=QJsonDocument(fa).toJson(QJsonDocument::Compact)+QByteArray::number(c->jobs.runtimeSeconds()>=c->policy.budget.jobHours*3600);
            if(familyPreview->property("key").toByteArray()!=key) {
                familyPreview->setProperty("key",key);
                QString text;
                if(fa.isEmpty())text="Enter finite numbers: orientations separated by commas, blank span fields are off.";
                else {
                    const auto p=Mcp::previewLimitFamily(fa,c->policy.budget,c->jobs.runtimeSeconds());
                    text=p.ok?QString("%1 searches. Each direction keeps its own history; %2 cold starts.").arg(p.positions).arg(p.coldStarts)
                             :QString("Cannot run: %1").arg(p.refusal);
                    // Reference 04 shows the preview on the accent bar (a plan, not a result).
                    familyPreview->setProperty("tone","");
                    familyPreview->setProperty("ready",p.ok);
                }
                if(fa.isEmpty())familyPreview->setProperty("ready",false);
                familyPreview->setText(text);
            }
            callout(familyPreview);
            familyWhy=familyPreview->property("ready").toBool()?QString():familyPreview->text();
        }
        run->setEnabled(!busy&&why.isEmpty()&&(!isFamily||familyWhy.isEmpty()));
        copySpec->setEnabled(isFamily?!familyArgs().isEmpty():!args().isEmpty());
        if(isFamily&&why.isEmpty())why=familyWhy;
        stop->setEnabled(busy);
        view->setVisible(!c->result.isEmpty());
        if(busy)why.clear();
        if(reason->text()!=why)reason->setText(why);
        reason->setVisible(!why.isEmpty());
        if(run->toolTip()!=why)run->setToolTip(why);
        QString text;
        if(!busy&&isFamily&&!c->familyResult.isEmpty())text+="\n"+familySummary(c->familyResult);
        if(!busy&&!c->result.isEmpty())text+="\nSelected result\n"+summary(c->result);
        status->setText(text.trimmed());
    };
    QObject::connect(run,&QPushButton::clicked,panel,[=,&s]{
        if(familyMode()){const auto fa=familyArgs();if(!fa.isEmpty())s.dispatch(LimitFamilyJob{fa});}
        else s.dispatch(LimitSearchJob{args()});
        update();});
    QObject::connect(coldBranch,&QPushButton::clicked,panel,[=,&s]{
        s.dispatch(LimitFamilyJob{{},c->familyResult.value("family_id").toString(),coldBranch->property("case").toString()});
        update();});
    QObject::connect(stop,&QPushButton::clicked,panel,[c]{c->jobs.cancel(c->id);});
    QObject::connect(copySpec,&QPushButton::clicked,panel,[=,&s]{
        auto spec=familyMode()?familyArgs():args();
        if(spec.isEmpty())return;
        spec["design"]=s.design.toJson();
        QGuiApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(spec).toJson()));
    });
    QObject::connect(view,&QPushButton::clicked,panel,[&s]{s.setProperty("limitReportOpen",true);s.fluidResultsTab=0;s.showDesignPanel("Results");});
    auto timer=new QTimer(panel);
    QObject::connect(compare,&QPushButton::clicked,panel,update);
    QObject::connect(familyHistory,&QComboBox::currentIndexChanged,panel,[=](int index){
        if(!c->id.isEmpty()||index<0)return;
        for(const auto &record:c->familyHistory){
            if(record["family_id"].toString()!=familyHistory->itemData(index).toString())continue;
            c->familyResult=record;
            update();
            break;
        }
    });
    QObject::connect(timer,&QTimer::timeout,panel,update);
    timer->start(250);
    QObject::connect(panel,&QObject::destroyed,s.viewport,[v=s.viewport]{v->setProperty("limitPreview",QVariant());v->update();});
    QTimer::singleShot(0,panel,update);
    return panel;
}

QWidget *limitSearchResults(Shell &s, QWidget *ordinaryReport) {
    auto c=controller(s);
    auto panel=new QWidget(s.designResultsDock);
    panel->setObjectName("limitResults");
    auto layout=new QVBoxLayout(panel);
    layout->setContentsMargins(0,0,0,0);
    auto title=note(), event=note();
    // The centre report heads with the same outcome and event (screen 03),
    // so the dock shows them only while that report is closed.
    title->setObjectName("limitDockSummary");
    event->setObjectName("limitDockEvent");
    auto history=new QComboBox;
    history->setObjectName("limitHistory");
    history->setAccessibleName("Search history");
    history->setPlaceholderText("Search history");
    layout->addWidget(history);
    layout->addWidget(title);
    layout->addWidget(event);
    // Energy values stay in the selected-run details; the table carries the
    // separate solver, mesh and Hessian outcomes the event does not imply.
    auto table=new QTableWidget(0,7);
    table->setObjectName("limitProbes");
    table->setHorizontalHeaderLabels({"Attempt","Signed Bo","Extreme (L0)","Event","Energy test","Hessian","Run"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->hide();
    table->setMinimumHeight(160);
    QMap<QString,QPushButton *> boundButtons;
    for(auto key:{"lower","upper"}) {
        auto button=new QPushButton;
        boundButtons.insert(key,button);
        button->setObjectName(QString("limit_")+key+"_run");
        layout->addWidget(button);
        QObject::connect(button,&QPushButton::clicked,panel,[button,table]{
            table->selectRow(button->property("probeRow").toInt());
        });
    }
    // Keep the viewport in its original parent. The report shares the dock
    // table's model and selection, and goes away when the dock is rebuilt.
    layout->addWidget(table);
    auto report=new QWidget(s.viewportCentre);
    report->setObjectName("limitReport");
    report->setAutoFillBackground(true);
    report->hide();
    // Hide first: the shared probe model is already gone when this runs.
    QObject::connect(panel,&QObject::destroyed,report,[report]{report->hide();report->deleteLater();});
    auto reportLayout=new QVBoxLayout(report);
    reportLayout->setContentsMargins(24,20,24,20);
    auto heading=note();
    heading->setObjectName("limitHeading");
    auto font=heading->font();font.setPointSizeF(font.pointSizeF()+3);font.setBold(true);heading->setFont(font);
    // Screen 03 header: one title row with the search folder and probe CSV.
    auto reportHeader=new QHBoxLayout;
    reportHeader->addWidget(heading,1);
    auto reportFolder=new QPushButton("Open folder"), exportCsv=new QPushButton("Export CSV");
    reportFolder->setObjectName("limitReportOpenFolder");
    reportFolder->setToolTip("Open the private folder that holds this search's runs");
    exportCsv->setObjectName("limitExportCsv");
    exportCsv->setToolTip("Save every recorded attempt of this search as CSV");
    reportHeader->addWidget(reportFolder);
    reportHeader->addWidget(exportCsv);
    reportLayout->addLayout(reportHeader);
    QObject::connect(reportFolder,&QPushButton::clicked,report,[c]{
        const auto path=c->sessions.project;
        QString why;
        if(QFileInfo(path).isDir()&&c->policy.canRead(path,&why))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    QObject::connect(exportCsv,&QPushButton::clicked,report,[&s,c,report]{
        if(c->result.isEmpty())return;
        const auto name=c->result["search_id"].toString("limit-search")+"-attempts.csv";
        const auto file=QFileDialog::getSaveFileName(report,"Export CSV",QDir(QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation)).filePath(name),"CSV files (*.csv)");
        if(file.isEmpty())return;
        QFile out(file);
        if(!out.open(QIODevice::WriteOnly|QIODevice::Truncate|QIODevice::Text)||out.write(limitSearchCsv(s).toUtf8())<0)
            s.statusBar()->showMessage("Could not write "+QDir::toNativeSeparators(file),8000);
    });
    auto definition=note();
    reportLayout->addWidget(definition);
    auto grid=new QTableView;
    grid->setAccessibleName("Limit search probes");
    grid->setTabKeyNavigation(false);
    grid->setModel(table->model());
    grid->setSelectionModel(table->selectionModel());
    grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Equal columns as approved; long decimals elide with the full value as tooltip.
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    grid->verticalHeader()->hide();
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideMiddle);
    grid->setAlternatingRowColors(true);
    auto interval=new BondInterval(grid);
    reportLayout->addWidget(interval);
    auto precision=note();
    precision->setObjectName("limitPrecision");
    precision->setAlignment(Qt::AlignCenter);
    reportLayout->addWidget(precision);
    auto tabs=new QTabBar;
    tabs->setObjectName("limitProbeTabs");
    tabs->setAccessibleName("Probe filter");
    tabs->setFocusPolicy(Qt::StrongFocus);
    tabs->setExpanding(false);
    // Reference 03 tabs: Endpoints | All probes | Attempts | Worker log.
    // All probes lists one row per probe (its accepted attempt, else its
    // latest); Attempts lists every recorded attempt.
    tabs->addTab("Endpoints");
    tabs->addTab("All probes");
    tabs->addTab("Attempts");
    tabs->addTab("Worker log");
    reportLayout->addWidget(tabs);
    reportLayout->addWidget(grid,1);
    auto reportLog=new QPlainTextEdit;
    reportLog->setObjectName("limitReportLog");
    reportLog->setAccessibleName("Selected attempt worker log");
    reportLog->setReadOnly(true);
    reportLog->hide();
    reportLayout->addWidget(reportLog,0);
    auto interpretation=note();
    interpretation->setObjectName("limitInterpretation");
    reportLayout->addWidget(interpretation);
    auto searchHistory=new QLabel;
    searchHistory->setObjectName("limitHistorySummary");
    searchHistory->setWordWrap(true);
    searchHistory->setTextFormat(Qt::RichText);
    searchHistory->setTextInteractionFlags(Qt::LinksAccessibleByMouse|Qt::LinksAccessibleByKeyboard);
    reportLayout->addWidget(searchHistory);
    // The link selects the first attempt of the retried probe; the dock
    // attempt table then lists every attempt of that probe.
    QObject::connect(searchHistory,&QLabel::linkActivated,panel,[=](const QString &){
        const int row=searchHistory->property("retryRow").toInt();
        if(row>=0&&row<table->rowCount())table->selectRow(row);
    });
    reportLayout->addStretch();
    // Verified tail of the selected attempt's worker log (Worker log tab).
    auto showLog=[=]{
        const int row=table->currentRow();
        const auto p=c->result["probes"].toArray().at(row).toObject();
        const auto key=row<0?QString():p["run_id"].toString();
        if(reportLog->property("source").toString()==key&&!key.isEmpty())return;
        reportLog->setProperty("source",key);
        reportLog->setPlainText(key.isEmpty()?QString("Select an attempt to view its worker log."):workerLog(c,p));
    };
    auto filter=[=]{
        const auto bracket=c->result.value("bracket").toObject();
        const auto lower=bracket["lower_run"].toString();
        const auto upper=bracket["upper_run"].toString();
        const auto rows=c->result["probes"].toArray();
        QMap<QString,int> shown;
        for(int i=0;i<rows.size();++i){
            const auto p=rows[i].toObject();
            const auto probe=p["probe"].toString();
            if(!shown.contains(probe)||!p["side"].toString().isEmpty()
               ||rows[shown[probe]].toObject()["side"].toString().isEmpty())shown[probe]=i;
        }
        const int mode=tabs->currentIndex();
        int fallback=-1;
        for(int i=0;i<table->rowCount();++i){
            const auto id=table->item(i,0)->data(Qt::UserRole).toString();
            const auto probe=rows.at(i).toObject()["probe"].toString();
            grid->setRowHidden(i,(mode==0&&id!=lower&&id!=upper)||(mode==1&&shown.value(probe,-1)!=i));
            if(id==lower)fallback=i;
        }
        const int current=table->currentRow();
        if(current>=0&&mode==1&&grid->isRowHidden(current))
            fallback=shown.value(rows.at(current).toObject()["probe"].toString(),fallback);
        if(current>=0&&mode<=1&&grid->isRowHidden(current))
            table->selectRow(fallback);
        const bool endpoints=mode==0,log=mode==3;
        grid->setVisible(!log);
        reportLog->setVisible(log);
        if(log)showLog();
        grid->setSizeAdjustPolicy(endpoints?QAbstractScrollArea::AdjustToContents:
                                            QAbstractScrollArea::AdjustIgnored);
        reportLayout->setStretchFactor(grid,endpoints||log?0:1);
        reportLayout->setStretchFactor(reportLog,log?1:0);
        reportLayout->setStretch(reportLayout->count()-1,endpoints?1:0);
        grid->scrollTo(grid->currentIndex());
    };
    QObject::connect(tabs,&QTabBar::currentChanged,panel,filter);
    // The dock always lists every attempt, including interior probes.
    QObject::connect(table,&QTableWidget::currentCellChanged,panel,[=](int row,int){
        if(tabs->currentIndex()==3)showLog();
        else if(row>=0&&grid->isRowHidden(row))tabs->setCurrentIndex(2);
    });
    auto toggle=new QPushButton("Show probe table in centre");
    toggle->setObjectName("limitToggleReport");
    layout->addWidget(toggle);
    QObject::connect(toggle,&QPushButton::clicked,panel,[&s]{s.setProperty("limitReportOpen",!s.property("limitReportOpen").toBool());});
    // Selected run as Facts groups (reference 03): endpoint, solver evidence
    // and retained files. Empty values hide their rows.
    auto details=new QWidget;
    details->setObjectName("limitRunDetails");
    auto detailsLayout=new QVBoxLayout(details);
    detailsLayout->setContentsMargins(0,0,0,0);
    detailsLayout->setSpacing(0);
    auto endpoint=new Facts("limitRunEndpoint",{{"attempt","Attempt"},{"start","Start"},{"bond","Signed Bo"},
        {"event","Event"},{"extreme","Extreme"},{"distance","Distance to plane"},{"failure","Failure"}});
    auto solver=new Facts("limitRunSolver",{{"convergence","Energy test"},{"energy","Energy"},
        {"mesh","Mesh target"},{"hessian","Hessian"}});
    solver->heading->setText("Solver evidence");
    auto files=new Facts("limitRunFiles",{});
    files->heading->setText("Retained files");
    // Reference 03 order: endpoint, solver evidence, retained files. The dock
    // omits the outcome lines while the centre report is open, which leaves
    // room for the files actions at 1000x768.
    for(auto group:{endpoint,solver,files})detailsLayout->addWidget(group);
    layout->addWidget(details);
    // Files actions, reload and its status stay visible with no run selected.
    auto actionsBox=new QWidget;
    auto actionsColumn=new QVBoxLayout(actionsBox);
    actionsColumn->setContentsMargins(0,0,0,0);
    auto actions=new QHBoxLayout;
    actionsColumn->addLayout(actions);
    files->addBelowHeading(actionsBox);
    auto clearDetails=[=]{
        endpoint->heading->clear();
        endpoint->clear();
        solver->clear();
        endpoint->hide();
        solver->hide();
    };
    auto input=new QPushButton("View input");
    auto dump=new QPushButton("View dump");
    auto logButton=new QPushButton("Worker log");
    logButton->setObjectName("limitLog");
    auto open=new QPushButton("Run folder");
    open->setObjectName("limitRunFolder");
    input->setObjectName("limitInput");
    dump->setObjectName("limitDump");
    for(auto button:{input,dump,logButton,open})actions->addWidget(button);
    auto verification=note();
    auto showPreview=[=](const QString &id,const QString &name,const QString &text){
        auto view=new QPlainTextEdit(panel);
        view->setWindowFlag(Qt::Window);
        view->setAttribute(Qt::WA_DeleteOnClose);
        view->setObjectName("limitPreview");
        view->setReadOnly(true);
        view->setWindowTitle(id+" / "+name+" (read only)");
        view->setPlainText(text);
        view->resize(760,540);
        view->show();
        verification->setText(name+" verified for "+id);
    };
    QObject::connect(logButton,&QPushButton::clicked,panel,[=]{
        const auto row=c->result["probes"].toArray().at(table->currentRow()).toObject();
        const auto id=row["run_id"].toString();
        bool verified=false;
        const auto text=workerLog(c,row,&verified);
        if(verified)showPreview(id,row.contains("transcript_sha256")?"transcript.txt":"attempt-log.txt",text);
        else verification->setText(text+" Run "+id);
    });
    for(auto button:{input,dump})QObject::connect(button,&QPushButton::clicked,panel,[=]{
        const auto p=c->result["probes"].toArray().at(table->currentRow()).toObject();
        const auto id=p["run_id"].toString();
        const QString name=button==input?"model.fe":"solved.dmp";
        const auto digest=p["provenance"].toObject()[button==input?"datafile_sha256":"dump_sha256"].toString();
        Mcp::RunStore store(c->sessions.project);
        QFile file(store.artifactPath(id,name));
        if(digest.isEmpty()||file.fileName().isEmpty()||!file.open(QIODevice::ReadOnly)){
            verification->setText(name+" unavailable for "+id);
            return;
        }
        // Verify the same snapshot we display. Never dispatch a load to the engine.
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QByteArray preview;
        constexpr int limit=256*1024;
        while(!file.atEnd()){
            const auto chunk=file.read(65536);
            if(chunk.isEmpty())break;
            hash.addData(chunk);
            if(preview.size()<limit)preview+=chunk;
        }
        if(file.error()!=QFile::NoError||!file.atEnd()||hash.result().toHex()!=digest.toLatin1()){
            verification->setText(name+" verification failed for "+id);
            return;
        }
        showPreview(id,name,QString::fromUtf8(preview.left(limit))+
            (file.pos()>limit?"\n[Preview limited to 256 KiB]":""));
    });
    QObject::connect(open,&QPushButton::clicked,panel,[=]{
        auto path=open->property("folder").toString();
        QString why;
        if(!path.isEmpty()&&c->policy.canRead(path,&why))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    QObject::connect(table,&QTableWidget::currentCellChanged,panel,[=](int row,int){
        auto rows=c->result.value("probes").toArray();
        interpretation->clear();
        clearDetails();
        if(row<0||row>=rows.size())return;
        auto p=rows.at(row).toObject();
        auto id=p["run_id"].toString();
        const auto r=c->result;
        // A qualified bracket means the bubble crossed the plane between the bounds.
        const bool crossed=r["qualified"].toBool();
        interpretation->setProperty("tone",crossed?"ok":"");
        callout(interpretation);
        interpretation->setText(QString("%4\nSelected run %1   /   Solver convergence %2   /   Energy %3\n"
            "Mesh resolution untested   /   Hessian stability untested   /   Event in model coordinates")
            .arg(id,probeConvergence(p),p["energy"].toString("unknown"),
                 crossed?"The bubble crossed the selected plane. This measurement does not establish a loss of stability."
                        :"No crossing was bracketed. A geometric crossing would not establish a loss of stability."));
        const auto bracket=r["bracket"].toObject();
        const auto spec=r["spec"].toObject();
        const auto units=" "+spec["observable"].toObject()["units"].toString("L0");
        const bool qualified=r["qualified"].toBool();
        const auto side=p["side"].toString();
        endpoint->heading->setText((qualified&&id==bracket["lower_run"].toString()?QString("Lower endpoint")
            :qualified&&id==bracket["upper_run"].toString()?QString("Upper endpoint")
            :"Probe "+p["probe"].toString())+"   /   "+id);
        endpoint->set("attempt",p["attempt_id"].toString());
        endpoint->set("start",spec["start"].toString()=="cold"?"Cold   /   independent":spec["start"].toString());
        endpoint->relabel("bond",parameterLabel(spec));
        endpoint->set("bond",rowParameter(p).toString("unknown"));
        endpoint->set("event",side.isEmpty()?QString("Unresolved"):side.left(1).toUpper()+side.mid(1)+" plane");
        const auto tolerance=spec["tolerance"].toString();
        for(auto [key,field]:{std::pair<const char *,const char *>{"extreme","extreme"},{"distance","signed_distance"}})
            endpoint->set(key,p.contains(field)?atTolerance(p[field].toString(),tolerance)+units:QString(),
                          p.contains(field)?p[field].toString()+units:QString());
        endpoint->set("failure",p["failure"].toString());
        solver->set("convergence",probeConvergence(p));
        solver->set("energy",p["energy"].toString());
        // No mesh study is part of a limit search; the Hessian is reported per search.
        solver->set("mesh","Not requested");
        solver->set("hessian",r["hessian"].toString().startsWith("not_evaluated")?"Not run":r["hessian"].toString("Unknown"));
        endpoint->show();
        solver->show();
        const auto provenance=p["provenance"].toObject();
        verification->clear();
        const bool hasLog=!p[p.contains("transcript_sha256")?"transcript_sha256":"attempt_log_sha256"].toString().isEmpty();
        logButton->setEnabled(hasLog);
        logButton->setToolTip(hasLog?"Verify and view the last 64 KiB":"Worker log unavailable without a recorded hash");
        input->setEnabled(!provenance["datafile_sha256"].toString().isEmpty());
        dump->setEnabled(!provenance["dump_sha256"].toString().isEmpty());
        dump->setToolTip(dump->isEnabled()?"View verified solved.dmp":"No dump recorded for this run");
        Mcp::RunStore store(c->sessions.project);
        auto path=store.artifactPath(id,"model.fe");
        open->setEnabled(!path.isEmpty()&&QFileInfo::exists(path));
        open->setProperty("folder",path.isEmpty()?QString():QFileInfo(path).absolutePath());
    });
    auto reload=new QPushButton("Verify and reload evidence");
    reload->setObjectName("limitReload");
    verification->setObjectName("limitVerification");
    actionsColumn->addWidget(reload);
    actionsColumn->addWidget(verification);
    auto refresh=[=,&s]{
        c->refresh();
        auto r=c->result;
        if(panel->property("generation").toInt()==c->revision&&panel->property("generation").isValid())return;
        panel->setProperty("generation",c->revision);

        panel->setVisible(!r.isEmpty());
        if(r.isEmpty())return;
        QSignalBlocker historyBlock(history);
        history->clear();
        for(const auto &record:c->history)
            history->addItem("Search history   /   "+record.search,record.search);
        history->setCurrentIndex(c->current);
        reload->setEnabled(c->current>=0);
        verification->clear();
        bool historical=r["spec"].toObject()["design_sha256"].toString()!=s.design.sha256Hex();
        title->setText(QString(historical?"Limit search   /   Historical design\n":"Limit search\n")+summary(r));
        event->setText(eventSubtitle(s,r["spec"].toObject(),historical));
        // Per-probe solver, mesh and Hessian outcomes are the Solver evidence rows.
        event->setToolTip(r["event_definition"].toString());
        // One title line; qualified bounds live in the interval, precision and endpoint rows.
        auto lines=summary(r).split('\n');
        heading->setText(lines.first()+(historical?"   /   Historical design":"")
            +(r["qualified"].toBool()||lines.size()<2?QString():"\n"+lines.mid(1).join('\n')));
        heading->setAccessibleDescription(summary(r));
        heading->setToolTip(summary(r));
        int retryRow=-1;
        searchHistory->setText(historySummary(r,&retryRow));
        searchHistory->setProperty("retryRow",retryRow);
        definition->setText(eventSubtitle(s,r["spec"].toObject(),historical));
        definition->setToolTip(r["event_definition"].toString());
        definition->setAccessibleDescription(r["event_definition"].toString());
        auto rows=r["probes"].toArray();
        auto previous=table->item(table->currentRow(),0);
        const auto selected=previous?previous->data(Qt::UserRole).toString():QString();
        const auto searched=r["spec"].toObject();
        table->horizontalHeaderItem(1)->setText(parameterLabel(searched));
        table->setRowCount(0);
        table->setRowCount(rows.size());
        QMap<QString,int> indexes;
        QSet<QString> probes;
        for(int i=0;i<rows.size();++i) {
            auto p=rows[i].toObject();
            indexes[p["run_id"].toString()]=i;
            probes.insert(p["probe"].toString());
            QString convergence=probeConvergence(p);
            QStringList cells{p["attempt_id"].toString(),rowParameter(p).toString(),
                atTolerance(p["extreme"].toString(),r["spec"].toObject()["tolerance"].toString()),
                p["side"].toString("Unresolved"),convergence,
                r["hessian"].toString().startsWith("not_evaluated")?"Not run":r["hessian"].toString("Unknown"),
                p["run_id"].toString()};
            for(int j=0;j<cells.size();++j){
                auto item=new QTableWidgetItem(cells[j]);
                item->setToolTip(j==2?p["extreme"].toString()+" L0 (recorded)":cells[j]);
                table->setItem(i,j,item);
            }
            table->item(i,0)->setData(Qt::UserRole,p["run_id"].toString());
        }
        tabs->setTabText(1,QString("All probes (%1)").arg(probes.size()));
        tabs->setTabText(2,QString("Attempts (%1)").arg(rows.size()));
        reportLog->setProperty("source",QVariant());
        table->resizeColumnsToContents();
        interval->load(r,indexes);
        const auto target=r["spec"].toObject()["parameter"].toObject()["width"].toString();
        precision->setText(QString("Interval width %1   /   Target width %2")
            .arg(r["bracket"].toObject()["width"].toString(),target));
        precision->setVisible(!interval->isHidden()&&!target.isEmpty());
        for(auto key:{"lower","upper"}) {
            auto button=boundButtons.value(key);
            auto b=r["bracket"].toObject();
            auto id=b[QString(key)+"_run"].toString();
            // Shown only while the centre report, whose Endpoints rows select
            // the same runs, is closed (reference 03 dock starts at the facts).
            button->setProperty("available",r["qualified"].toBool()&&!id.isEmpty());
            button->setVisible(button->property("available").toBool()&&report->isHidden());
            button->setEnabled(indexes.contains(id));
            button->setProperty("probeRow",indexes.value(id,-1));
            button->setText(QString("%1 %2 %3   /   %4").arg(key,parameterSymbol(searched),b[key].toString(),id));
        }
        clearDetails();
        input->setEnabled(false);
        dump->setEnabled(false);
        logButton->setEnabled(false);
        open->setEnabled(false);
        const bool restore=!selected.isEmpty()&&indexes.contains(selected);
        const bool bounds=!interval->isHidden();
        QSignalBlocker block(tabs);
        tabs->setTabEnabled(0,bounds);
        if(!bounds||!restore)tabs->setCurrentIndex(bounds?0:2);
        filter();
        if(!rows.isEmpty())table->selectRow(restore?indexes[selected]:
            bounds?indexes.value(r["bracket"].toObject()["lower_run"].toString()):0);
    };
    auto timer=new QTimer(panel);
    QObject::connect(&s.designUndo,&QUndoStack::indexChanged,panel,[=]{
        panel->setProperty("generation",QVariant());
    });
    auto verify=[=](int index){
        if(c->reload(index)){
            refresh();
            verification->setText("Recorded evidence, inputs and commands verified.");
        } else {
            QSignalBlocker block(history);
            history->setCurrentIndex(c->current);
            verification->setText("Evidence missing or changed. Retained the previous view.");
        }
    };
    QObject::connect(history,&QComboBox::currentIndexChanged,panel,verify);
    QObject::connect(reload,&QPushButton::clicked,panel,[=]{verify(c->current);});
    QObject::connect(timer,&QTimer::timeout,panel,[=,&s]{
        // renderDesignPanels clears names before deferred deletion of the old form.
        if(panel->objectName().isEmpty()){report->hide();return;}
        refresh();
        callout(interpretation);
        bool show=panel->isVisible()&&s.designMode&&s.designResultsDock&&
                  s.designResultsDock->property("designPanelExposed").toBool()&&s.property("limitReportOpen").toBool();
        // Reference 03 dock starts at the selected-run facts: while the centre
        // report is open, the viewport return and the search chooser sit in
        // its header (the chooser only when there is more than one search).
        // Move them before the focus chain is set; reparenting edits it.
        if(show!=toggle->property("inReportHeader").toBool()){
            if(show){
                reportHeader->insertWidget(1,history);
                reportHeader->insertWidget(2,toggle);
            }else{
                layout->insertWidget(0,history);
                layout->insertWidget(layout->indexOf(table)+1,toggle);
            }
            toggle->setProperty("inReportHeader",show);
            toggle->show();
        }
        history->setVisible(!show||history->count()>1);
        // The Results page is reparented into the dock after construction.
        // Connect the two focus chains only once they share a window.
        if(show&&report->isHidden()&&toggle->window()==report->window()){
            QWidget::setTabOrder(toggle,tabs);
            QWidget::setTabOrder(tabs,grid);
            QWidget::setTabOrder(grid,input);
            QWidget::setTabOrder(input,dump);
            QWidget::setTabOrder(dump,logButton);
            QWidget::setTabOrder(logButton,open);
            QWidget::setTabOrder(open,reload);
        }
        report->setVisible(show);
        if(show){
            report->setGeometry(s.viewportCentre->rect());
            report->raise();
        }
        ordinaryReport->setVisible(!show);
        for(auto button:boundButtons)button->setVisible(button->property("available").toBool()&&!show);
        table->setVisible(!show);
        title->setVisible(!show);
        event->setVisible(!show);
        toggle->setText(show?"Return to viewport":"Show probe table in centre");
    });
    timer->start(250);
    refresh();
    return panel;
}

// Display only. The projected Design mesh and camera never enter an observation.
void paintLimitPreview(const Viewport &view,QPainter &painter)
{
    const auto data=view.property("limitPreview").toMap();
    const auto axis=data.value("axis").toString();
    const int k=QString("xyz").indexOf(axis);
    if(axis.size()!=1||k<0)return;
    const auto &scene=view.designScene();
    const auto gas=data.value("gas").toString();
    QPolygonF plane;
    for(int corner:{0,1,3,2}) {
        double point[3];
        point[k]=data.value("coordinate").toDouble();
        for(int j=0;j<2;++j){
            int i=(k+j+1)%3;
            point[i]=(corner&(1<<j))?scene.high[i]:scene.low[i];
        }
        QPointF pixel;
        if(!view.projectPoint(point,&pixel))return;
        plane<<pixel;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const auto &tokens=Theme::tokens(Theme::current());
    auto gasColour=tokens.accent;
    gasColour.setAlpha(110);
    painter.setPen(QPen(gasColour,0.8));
    for(const auto &triangle:scene.triangles) {
        if(gas.isEmpty()||triangle.feature!=gas)continue;
        QPolygonF projected;
        for(auto &v:triangle.p){
            double point[]={v[0],v[1],v[2]};
            QPointF pixel;
            if(view.projectPoint(point,&pixel))projected<<pixel;
        }
        if(projected.size()==3)painter.drawPolygon(projected);
    }
    auto fill=tokens.selection;
    fill.setAlpha(32);
    painter.setBrush(fill);
    painter.setPen(QPen(tokens.selection,1.5,Qt::DashLine));
    painter.drawPolygon(plane);
    if(Theme::current()==Theme::Scheme::Light)painter.setPen(tokens.text);
    painter.drawText(plane.boundingRect().topRight()+QPointF(5,0),
                     axis+" = "+data.value("label").toString()+" L0");
    painter.restore();
}
