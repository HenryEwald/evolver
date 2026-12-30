#include "researchpanel.h"
#include "shell.h"
#include "docktitle.h"
#include "finalpath.h"
#include "ribbon.h"
#include "theme.h"
#include "responsive.h"
#include "mcp/tools_research.h"
#include "mcp/sessions.h"
#include "figurespanel.h"
#include "connectdialog.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {
QString identity() { return qEnvironmentVariable("USERNAME",qEnvironmentVariable("USER","user")); }
QString json(const QJsonValue &v) {
    return v.isObject()?QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)):
        v.isArray()?QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)):v.toVariant().toString();
}
QString confined(const QString &root,const QString &relative) {
    const auto path=finalPath(QDir(root).filePath(relative));
    const auto base=finalPath(root);
    return !path.isEmpty()&&!base.isEmpty()&&path.startsWith(base+"/",Qt::CaseInsensitive)?path:QString();
}
}
ResearchPanel::ResearchPanel(Shell &s):QWidget(&s),shell(s)
{
    setObjectName("researchPanel"); auto layout=new QVBoxLayout(this);
    message=new QLabel("Open a research project");message->setObjectName("researchMessage");message->setWordWrap(true);message->setTextFormat(Qt::PlainText);layout->addWidget(message);
    filter=new QComboBox;filter->setObjectName("researchFilter");filter->addItems({"All","Evolver","MATLAB"});layout->addWidget(filter);
    table=new QTableWidget;table->setObjectName("researchScoreboard");table->setColumnCount(7);table->setHorizontalHeaderLabels({"ID","Target","Tool","Published","Replicated","Gate","Status"});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setSelectionMode(QAbstractItemView::SingleSelection);table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);table->horizontalHeader()->setStretchLastSection(true);table->setMinimumHeight(180);layout->addWidget(table);
    // D-253: running the selected target is the panel's one filled action.
    auto button=[&](QString title,QString name,auto callback){auto b=new QPushButton(title);b->setObjectName(name);layout->addWidget(b,0,Qt::AlignLeft);connect(b,&QPushButton::clicked,this,callback);
        Theme::setRole(b,name=="researchRun"?"primary":"command",name=="researchRun"?"play":name=="researchApprove"?"check":"save");};
    button("Run selected with agent…","researchRun",[this]{runSelected();});
    button("Approve selected review","researchApprove",[this]{approveReview();});
    auto title=new QLabel("Discrepancies — edit status, then save selected row");title->setWordWrap(true);layout->addWidget(title);
    discrepancies=new QTableWidget;discrepancies->setObjectName("researchDiscrepancies");discrepancies->setColumnCount(3);discrepancies->setHorizontalHeaderLabels({"ID","Description","Status"});discrepancies->horizontalHeader()->setStretchLastSection(true);layout->addWidget(discrepancies);
    button("Save discrepancy status","researchSaveDiscrepancy",[this]{saveDiscrepancy();});
    assumptions=new QPlainTextEdit;assumptions->setObjectName("researchAssumptions");assumptions->setReadOnly(true);assumptions->setMaximumHeight(120);layout->addWidget(assumptions);
    button("Open ledger","researchLedger",[this]{const auto path=confined(root,"runs/ledger.csv");if(!path.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(path));});
    watcher=new QFileSystemWatcher(this);auto debounce=new QTimer(this);debounce->setSingleShot(true);debounce->setInterval(80);
    connect(watcher,&QFileSystemWatcher::fileChanged,this,[debounce]{debounce->start();});connect(watcher,&QFileSystemWatcher::directoryChanged,this,[debounce]{debounce->start();});connect(debounce,&QTimer::timeout,this,[this]{reload();});
    connect(filter,&QComboBox::currentIndexChanged,this,[this]{reload();});
}
QString ResearchPanel::directory() const { return root; }
QString ResearchPanel::selectedTarget() const {auto cell=table->item(table->currentRow(),0);return cell?cell->text():QString();}
bool ResearchPanel::openProject(const QString &directory)
{
    QString why;auto next=Research::loadProject(directory,&why);if(!next){message->setText(why);return false;}
    root=next->directory;shell.setProperty("researchProject",root);reload();return true;
}
void ResearchPanel::reload()
{
    if(root.isEmpty())return;const auto selected=selectedTarget();QString why;project=Research::loadProject(root,&why);
    if(!project){message->setText(why);table->setRowCount(0);return;}
    message->setText(project->title+"\n"+root);table->setRowCount(0);
    QStringList paths{root,QDir(root).filePath("research.json")};
    for(const auto &relative:{"data","data/results","runs","figures"})if(QFileInfo::exists(QDir(root).filePath(relative)))paths<<QDir(root).filePath(relative);
    for(const auto &t:project->targets) {
        auto status=t.status;QString replicated="No result";const auto path=confined(root,t.result);QFile result(path);
        if(!t.result.isEmpty()&&!path.isEmpty()&&result.open(QIODevice::ReadOnly)&&result.size()<=16*1024*1024){paths<<path;const auto evidence=QJsonDocument::fromJson(result.readAll()).object();replicated=json(evidence["metrics"]);}
        if(filter->currentIndex()==1&&t.tool.compare("evolver",Qt::CaseInsensitive)!=0)continue;
        if(filter->currentIndex()==2&&t.tool.compare("matlab",Qt::CaseInsensitive)!=0)continue;
        const int row=table->rowCount();table->insertRow(row);const QStringList values{t.id,t.what,t.tool,json(t.published),replicated,t.gate.kind,status};
        for(int col=0;col<values.size();++col){auto cell=new QTableWidgetItem(values[col]);cell->setToolTip(values[col]);table->setItem(row,col,cell);}
        auto chip=new QLabel(status);chip->setAccessibleName("Target status: "+status);chip->setMargin(4);const auto &colours=Theme::tokens(Theme::current());const auto fill=status=="discrepancy"?colours.error:status=="matched"?colours.finish:colours.raised;chip->setStyleSheet("border-radius: 6px; background: "+fill.name()+"; color: "+Theme::readableOn(fill).name());table->setCellWidget(row,6,chip);
        if(t.id==selected)table->selectRow(row);
    }
    if(table->currentRow()<0&&table->rowCount())table->selectRow(0);
    discrepancies->setRowCount(project->discrepancies.size());int row=0;for(auto value:project->discrepancies){const auto d=value.toObject();QStringList cells{d["id"].toString(),d["text"].toString(d["finding"].toString(d["description"].toString())),d["status"].toString()};for(int col=0;col<3;++col){auto cell=new QTableWidgetItem(cells[col]);if(col<2)cell->setFlags(cell->flags()&~Qt::ItemIsEditable);discrepancies->setItem(row,col,cell);}++row;}
    assumptions->setPlainText("Assumptions\n"+QString::fromUtf8(QJsonDocument(project->assumptions).toJson()));
    if(!watcher->files().isEmpty())watcher->removePaths(watcher->files());if(!watcher->directories().isEmpty())watcher->removePaths(watcher->directories());paths.removeDuplicates();watcher->addPaths(paths);
}
void ResearchPanel::runSelected()
{
    if(!project||selectedTarget().isEmpty())return;
    const auto prompt="Work on target "+selectedTarget()+" in research project "+root+". Read target_get and evolver://guide/research first. Use recorded assumptions and fixed gates, stay inside the project budget, retain run provenance, run replay_cli for Evolver results, and finish with target_evaluate. Request human approval for review gates and trace overlays.";
    QApplication::clipboard()->setText(prompt);if(auto label=shell.findChild<QLabel *>("agentResearchPrompt"))label->setText(prompt);
    if(auto dock=shell.findChild<QDockWidget *>("agentDock")){dock->show();dock->raise();}message->setText("Prompt copied; send it to the attached agent.");
}
void ResearchPanel::approveReview()
{
    if(!project)return;auto next=*project;for(auto &t:next.targets)if(t.id==selectedTarget()){
        if(t.gate.kind!="review"){message->setText("Only review gates accept a review approval here.");return;}
        t.review=identity()+" "+QDateTime::currentDateTimeUtc().toString(Qt::ISODate);QString why;if(!Research::saveProject(next,&why))message->setText(why);else reload();return;
    }
}
void ResearchPanel::saveDiscrepancy()
{
    if(!project)return;const auto row=discrepancies->currentRow();if(row<0)return;auto next=*project;auto d=next.discrepancies[row].toObject();d["status"]=discrepancies->item(row,2)->text();next.discrepancies[row]=d;QString why;if(!Research::saveProject(next,&why))message->setText(why);else reload();
}
void ResearchPanel::action(const QString &id)
{
    if(id=="help.connect_agent"){showConnectDialog(shell);return;}
    if(id=="research.figures") {
        if(!project||selectedTarget().isEmpty()){message->setText("Select a research target first.");return;}
        auto dialog=new QDialog(&shell);dialog->setObjectName("researchFiguresDialog");dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("Figures — "+selectedTarget());auto layout=new QVBoxLayout(dialog);layout->addWidget(new FiguresPanel(shell,root,selectedTarget()));auto close=new QDialogButtonBox(QDialogButtonBox::Close);Theme::styleButtonBox(close);layout->addWidget(close);connect(close,&QDialogButtonBox::rejected,dialog,&QDialog::reject);dialog->resize(1100,760);dialog->open();return;
    }
    if(id=="research.open"||id=="research.new") {
        // Before a project is open, start beside the open design.
        const auto from=root.isEmpty()&&!shell.designPath.isEmpty()?QFileInfo(shell.designPath).absolutePath():root;
        const auto chosen=chooseFolder?chooseFolder():QFileDialog::getExistingDirectory(this,id=="research.new"?"New research project in empty folder":"Open research project",from);if(chosen.isEmpty())return;
        if(id=="research.new") {
            if(!QDir(chosen).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden).isEmpty()){message->setText("Choose an empty folder for a new project.");return;}
            Mcp::Policy policy;policy.addRoot(chosen,true);Mcp::EnginePool pool(QString(),chosen,policy);Mcp::SessionManager sessions(pool,policy,chosen);Mcp::ToolRegistry tools;Mcp::ResourceRegistry resources;Mcp::registerResearchTools(tools,resources,sessions);
            bool created=false;tools.find("project_create")->handler({{"title",QFileInfo(chosen).fileName()}}, {},[&](const Mcp::ToolResult &r){created=!r.isError&&r.structured.contains("project");message->setText(r.summary);});if(!created)return;
        }openProject(chosen);return;
    }
    if(id=="research.manifest"){if(!root.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(root+"/research.json"));return;}
    if(id=="research.discrepancies"){discrepancies->setFocus();return;}
    if(id=="research.report"&&project) {
        Mcp::Policy policy;policy.addRoot(root,true);policy.budget.diskGb=project->budget["disk_gb"].toDouble(policy.budget.diskGb);Mcp::EnginePool pool(QString(),root,policy);Mcp::SessionManager sessions(pool,policy,root);Mcp::ToolRegistry tools;Mcp::ResourceRegistry resources;Mcp::registerResearchTools(tools,resources,sessions);
        bool overwrite=false;if(QFileInfo::exists(root+"/reports/replication.md")){if(QMessageBox::question(this,"Replace report?","Replace reports/replication.md?")!=QMessageBox::Yes)return;overwrite=true;}
        tools.find("report_build")->handler({{"format","md"},{"overwrite",overwrite}}, {},[this](const Mcp::ToolResult &r){message->setText(r.summary);});return;
    }
}
void buildResearchDock(Shell &shell)
{
    shell.designResearchDock=new QDockWidget("Research",&shell);shell.designResearchDock->setObjectName("designResearchDock");auto panel=new ResearchPanel(shell);auto scroll=new QScrollArea;Responsive::makeVerticalScroll(scroll);scroll->setWidget(panel);shell.designResearchDock->setWidget(scroll);DockTitle::install(shell.designResearchDock);shell.addDockWidget(Qt::RightDockWidgetArea,shell.designResearchDock);shell.tabifyDockWidget(shell.propertiesDock,shell.designResearchDock);shell.designResearchDock->hide();
    QObject::connect(shell.designResearchDock,&QDockWidget::visibilityChanged,&shell,[&shell](bool visible){if(visible)shell.syncDesignTask(shell.designResearchDock);});
    if(auto dock=shell.findChild<QDockWidget *>("agentDock")){auto label=new QLabel;label->setObjectName("agentResearchPrompt");label->setTextFormat(Qt::PlainText);label->setWordWrap(true);label->setTextInteractionFlags(Qt::TextSelectableByMouse);dock->widget()->layout()->addWidget(label);}
}
bool runResearchAction(Shell &shell,const QString &id)
{
    if(!id.startsWith("research.")&&id!="help.connect_agent")return false;
    shell.buildDesignWorkspace();auto panel=static_cast<ResearchPanel *>(shell.findChild<QWidget *>("researchPanel"));shell.designResearchDock->show();shell.designResearchDock->raise();panel->action(id);return true;
}
