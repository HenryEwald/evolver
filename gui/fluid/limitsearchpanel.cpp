#include "limitsearchpanel.h"
#include "evaluator.h"
#include "../theme.h"
#include <QDockWidget>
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
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <cmath>

namespace {
// Owned by the shell so rebuilding either dock cannot lose or restart a job.
class Search final : public QObject {
public:
    Mcp::Policy policy;
    Mcp::ToolRegistry tools;
    Mcp::EnginePool pool;
    Mcp::SessionManager sessions;
    Mcp::JobManager jobs;
    QString id, message;
    QJsonObject result;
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
    QString savedDigest;
    bool reload() {
        Mcp::RunStore store(sessions.project);
        auto search=result.value("search_id").toString();
        if(savedDigest.isEmpty()||store.artifactHash(search,"limit-search.json")!=savedDigest)return false;
        auto disk=store.readJson(search,"limit-search.json");
        if(!disk||disk->value("spec_sha256")!=result.value("spec_sha256"))return false;
        for(auto value:disk->value("probes").toArray()){
            auto p=value.toObject();
            if(!p.contains("provenance"))continue;
            auto provenance=p["provenance"].toObject();
            auto id=p["run_id"].toString();
            if(store.artifactHash(id,"model.fe")!=provenance["datafile_sha256"].toString()||
               store.artifactHash(id,"run.cmd")!=provenance["commands_sha256"].toString())return false;
        }
        result=*disk;
        ++revision;
        return true;
    }
    void refresh() {
        if(id.isEmpty())return;
        auto job=jobs.status(id);
        if(!job)return;
        message=QString("%1  %2 attempts recorded. %3").arg(job->state).arg(int(job->progress)).arg(job->message);
        if(!Mcp::jobTerminal(job->state))return;
        result=job->result;
        auto search=result.value("search_id").toString();
        if(!search.isEmpty()){
            Mcp::RunStore store(sessions.project);
            savedDigest=store.artifactHash(search,"limit-search.json");
            if(result.value("probes_in_file").toBool()&&!reload())
                result={{"reason","Cannot verify the recorded probe list"}};
        }
        if(job->state!="done")result["qualified"]=false;
        if(result["reason"].toString().isEmpty()&&!result["qualified"].toBool())
            result["reason"]=result["error"].toString(message);
        id.clear();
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
QLabel *note() {
    auto l=new QLabel;
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}
QString summary(const QJsonObject &r) {
    bool ok=r["qualified"].toBool();
    auto b=r[ok?"bracket":"last_supported"].toObject();
    QString text=ok?"Geometric crossing":"Unresolved - "+r["reason"].toString(r["state"].toString());
    if(!b.isEmpty())text+=QString("\n%1Bo [%2, %3]   width %4").arg(ok?"":"Last supported ",b["lower"].toString(),b["upper"].toString(),b["width"].toString());
    return text;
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
    c->savedDigest.clear();
    ++c->revision;
    if(!QDir().mkpath(c->sessions.project)) {
        c->result={{"reason","Cannot create the private run directory"}};
        return false;
    }
    Mcp::findLimitSearch(c->tools,c->sessions,c->pool,c->jobs,args,{},[c](Mcp::ToolResult r){
        c->id=r.structured["id"].toString();
        c->message=r.summary;
        if(r.isError)c->result={{"reason",r.structured["error"].toString(r.summary)}};
    });
    return !c->id.isEmpty();
}

QJsonObject limitSearchEvidence(Shell &s) {
    auto c=controller(s);
    c->refresh();
    return c->result;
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
    };
    section("Signed Bond number   /   Cold starts");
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
    auto run=new QPushButton("Run limit search");
    run->setObjectName("limitRun");
    auto stop=new QPushButton("Stop");
    stop->setObjectName("limitStop");
    Theme::setRole(run,"command","play");
    run->setEnabled(false);stop->setEnabled(false);
    form->addRow(run,stop);
    auto status=note();
    form->addRow(status);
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
        auto lower=a.take("lower"), upper=a.take("upper");
        a["bracket"]=QJsonArray{lower,upper};
        return a;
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
        if(!panel->isVisible())return;
        c->refresh();
        bool busy=!c->id.isEmpty();
        inputs->setEnabled(!busy);
        const auto a=args();
        const auto b=a.value("bracket").toArray();
        QString why;
        if(!s.engine)why="Engine unavailable.";
        else if(gas->currentIndex()<0)why="Select an active gas body.";
        else if(s.design.units.system!="dimensionless")why="Use a dimensionless design.";
        else if(!s.design.gravity.enabled||s.design.acceleration.model=="gradient")why="Enable uniform gravity, alone or with the gradient field.";
        else if(b.size()!=2)why="Enter finite values in every field.";
        else if(b[0].toDouble()>=b[1].toDouble()||a["width"].toDouble()<=0||a["tolerance"].toDouble()<0)
            why="Order the bounds and use a positive width and nonnegative tolerance.";
        else if(a["max_attempts"].toInt()<2||a["max_attempts"].toInt()>c->policy.budget.sweepPoints||
                a["silence_s"].toDouble()<=0||a["attempt_s"].toDouble()<a["silence_s"].toDouble()||
                a["attempt_s"].toDouble()>c->jobs.hourBudget*3600)
            why="Check the attempt budget and worker limits. Silence must fit within the deadline.";
        run->setEnabled(!busy&&why.isEmpty());
        stop->setEnabled(busy);
        view->setVisible(!c->result.isEmpty());
        QString text=busy?c->message:why;
        if(!busy&&!c->result.isEmpty())text+="\nLast submission\n"+summary(c->result);
        status->setText(text.trimmed());
    };
    QObject::connect(run,&QPushButton::clicked,panel,[=,&s]{s.dispatch(LimitSearchJob{args()});update();});
    QObject::connect(stop,&QPushButton::clicked,panel,[c]{c->jobs.cancel(c->id);});
    QObject::connect(view,&QPushButton::clicked,panel,[&s]{s.setProperty("limitReportOpen",true);s.fluidResultsTab=0;s.showDesignPanel("Results");});
    auto timer=new QTimer(panel);
    QObject::connect(timer,&QTimer::timeout,panel,update);
    timer->start(250);
    QObject::connect(panel,&QObject::destroyed,s.viewport,[v=s.viewport]{v->setProperty("limitPreview",QVariant());v->update();});
    QTimer::singleShot(0,panel,update);
    return panel;
}

QWidget *limitSearchResults(Shell &s) {
    auto c=controller(s);
    auto panel=new QWidget(s.designResultsDock);
    panel->setObjectName("limitResults");
    auto layout=new QVBoxLayout(panel);
    layout->setContentsMargins(0,0,0,0);
    auto title=note(), event=note(), details=note();
    layout->addWidget(title);
    layout->addWidget(event);
    auto table=new QTableWidget(0,6);
    table->setObjectName("limitProbes");
    table->setHorizontalHeaderLabels({"Attempt","Bo","Extreme (L0)","Side","Convergence","Energy"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->hide();
    table->setMinimumHeight(160);
    for(auto key:{"lower","upper"}) {
        auto button=new QPushButton;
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
    QObject::connect(panel,&QObject::destroyed,report,&QWidget::deleteLater);
    auto reportLayout=new QVBoxLayout(report);
    reportLayout->setContentsMargins(24,20,24,20);
    auto heading=note();
    auto font=heading->font();font.setPointSizeF(font.pointSizeF()+3);font.setBold(true);heading->setFont(font);
    reportLayout->addWidget(heading);
    auto definition=note();
    reportLayout->addWidget(definition);
    auto grid=new QTableView;
    grid->setModel(table->model());
    grid->setSelectionModel(table->selectionModel());
    grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    grid->horizontalHeader()->setStretchLastSection(true);
    grid->setAlternatingRowColors(true);
    reportLayout->addWidget(grid);
    auto interpretation=note();
    interpretation->setText("The event uses model coordinates. Solver convergence applies to each measured probe. Mesh resolution and Hessian stability need separate tests.");
    reportLayout->addWidget(interpretation);
    auto toggle=new QPushButton("Show probe table in centre");
    layout->addWidget(toggle);
    QObject::connect(toggle,&QPushButton::clicked,panel,[&s]{s.setProperty("limitReportOpen",!s.property("limitReportOpen").toBool());});
    layout->addWidget(details);
    auto open=new QPushButton("Open selected run folder");
    layout->addWidget(open);
    QObject::connect(open,&QPushButton::clicked,panel,[=]{
        auto path=open->property("folder").toString();
        QString why;
        if(!path.isEmpty()&&c->policy.canRead(path,&why))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    QObject::connect(table,&QTableWidget::currentCellChanged,panel,[=](int row,int){
        auto rows=c->result.value("probes").toArray();
        if(row<0||row>=rows.size())return;
        auto p=rows.at(row).toObject();
        auto id=p["run_id"].toString();
        details->setText(QString("Run %1\nSigned distance %2 L0\n%3").arg(id,p["signed_distance"].toString("unknown"),p["failure"].toString()));
        Mcp::RunStore store(c->sessions.project);
        auto path=store.artifactPath(id,"model.fe");
        open->setEnabled(!path.isEmpty()&&QFileInfo::exists(path));
        open->setProperty("folder",path.isEmpty()?QString():QFileInfo(path).absolutePath());
    });
    auto reload=new QPushButton("Verify and reload evidence");
    reload->setObjectName("limitReload");
    layout->addWidget(reload);
    auto verification=note();
    verification->setObjectName("limitVerification");
    layout->addWidget(verification);
    auto refresh=[=,&s]{
        c->refresh();
        auto r=c->result;
        if(panel->property("generation").toInt()==c->revision&&panel->property("generation").isValid())return;
        panel->setProperty("generation",c->revision);

        panel->setVisible(!r.isEmpty());
        if(r.isEmpty())return;
        reload->setEnabled(!c->savedDigest.isEmpty());
        verification->clear();
        bool historical=r["spec"].toObject()["design_sha256"].toString()!=s.design.sha256Hex();
        title->setText(QString(historical?"Limit search   /   Historical design\n":"Limit search\n")+summary(r));
        event->setText(r["event_definition"].toString()+"\nSolver convergence is per probe. Mesh resolution and Hessian stability were not evaluated.");
        heading->setText(title->text());
        definition->setText(r["event_definition"].toString());
        auto rows=r["probes"].toArray();
        table->clearContents();
        table->setRowCount(rows.size());
        QMap<QString,int> indexes;
        for(int i=0;i<rows.size();++i) {
            auto p=rows[i].toObject();
            indexes[p["run_id"].toString()]=i;
            QString convergence=!p["convergence_known"].toBool()?"Unknown":p["converged"].toBool()?"Met":"Unmet";
            QStringList cells{p["attempt_id"].toString(),p["bond"].toString(),p["extreme"].toString(),p["side"].toString("Unresolved"),convergence,p["energy"].toString()};
            for(int j=0;j<cells.size();++j)table->setItem(i,j,new QTableWidgetItem(cells[j]));
        }
        table->resizeColumnsToContents();
        for(auto key:{"lower","upper"}) {
            auto button=panel->findChild<QPushButton *>(QString("limit_")+key+"_run");
            auto b=r["bracket"].toObject();
            auto id=b[QString(key)+"_run"].toString();
            button->setVisible(r["qualified"].toBool()&&!id.isEmpty());
            button->setEnabled(indexes.contains(id));
            button->setProperty("probeRow",indexes.value(id,-1));
            button->setText(QString("%1 Bo %2   /   %3").arg(key,b[key].toString(),id));
        }
        details->clear();
        open->setEnabled(false);
        if(!rows.isEmpty())table->selectRow(0);
    };
    auto timer=new QTimer(panel);
    QObject::connect(reload,&QPushButton::clicked,panel,[=]{
        if(c->reload()){
            refresh();
            verification->setText("Recorded evidence, inputs and commands verified.");
        } else verification->setText("Evidence missing or changed. Retained the previous view.");
    });
    QObject::connect(timer,&QTimer::timeout,panel,[=,&s]{
        refresh();
        bool show=panel->isVisible()&&s.designMode&&s.designResultsDock&&
                  s.designResultsDock->property("designPanelExposed").toBool()&&s.property("limitReportOpen").toBool();
        report->setVisible(show);
        if(show){
            report->setGeometry(s.viewportCentre->rect());
            report->raise();
        }
        table->setVisible(!show);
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
    const auto &tokens=Theme::tokens(Theme::Scheme::Dark);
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
    painter.drawText(plane.boundingRect().topRight()+QPointF(5,0),
                     axis+" = "+data.value("label").toString()+" L0");
    painter.restore();
}
