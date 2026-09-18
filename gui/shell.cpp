#include "shell.h"
#include "viewport.h"
#include "engine.h"
#include <QCloseEvent>
#include <QFileDialog>
#include <QDir>
#include <QTextDocument>
#include <QDockWidget>
#include <QTreeWidget>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>
#include <QShortcut>
#include <QToolButton>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QAction>
#include <QMenu>
#include <QTimer>
#include <QJsonObject>
#include <QJsonArray>

Shell::Shell()
{
    setWindowTitle("Surface Evolver — provisional desktop feasibility shell");
    resize(1280,800);
    setDockOptions(AllowNestedDocks | AllowTabbedDocks | AnimatedDocks);
    viewport = new Viewport(this);
    setCentralWidget(viewport);
    auto dock = [this](const QString &title, const QString &name, QWidget *content,
                       Qt::DockWidgetArea area) {
        auto result = new QDockWidget(title,this);
        result->setObjectName(name);
        // Keep the same draggable/double-clickable title in docked and floating
        // states; Windows native floating captions have a different event path.
        auto titleBar = new QWidget(result);
        auto titleLayout = new QHBoxLayout(titleBar);
        titleLayout->setContentsMargins(6,2,2,2);
        auto caption = new QLabel(title);
        caption->setObjectName(name+"Caption");
        caption->setAttribute(Qt::WA_TransparentForMouseEvents);
        titleLayout->addWidget(caption,1);
        auto floatButton = new QToolButton;
        floatButton->setText("Float");
        connect(result,&QDockWidget::topLevelChanged,floatButton,[floatButton](bool floating) {
            floatButton->setText(floating ? "Dock" : "Float");
        });
        floatButton->setAccessibleName("Float or dock " + title);
        floatButton->setToolTip("Float / dock");
        connect(floatButton,&QToolButton::clicked,result,[result] {
            result->setFloating(!result->isFloating());
        });
        auto closeButton = new QToolButton;
        closeButton->setText("×");
        closeButton->setAccessibleName("Close " + title);
        closeButton->setToolTip("Close panel");
        connect(closeButton,&QToolButton::clicked,result,&QWidget::close);
        titleLayout->addWidget(floatButton);
        titleLayout->addWidget(closeButton);
        result->setTitleBarWidget(titleBar);
        result->setWidget(content);
        addDockWidget(area,result);
        return result;
    };
    auto tree = new QTreeWidget;
    tree->setHeaderLabel("Fixture categories — no model loaded");
    for (const auto &name : {"Parameters", "Constraints", "Boundaries", "Quantities",
                            "Bodies", "Element lists", "Procedures"})
        new QTreeWidgetItem(tree, QStringList{name});
    tree->setAccessibleName("Provisional model categories");
    modelDock = dock("Model tree (fixture)","model",tree,Qt::LeftDockWidgetArea);
    auto inspector = new QWidget;
    auto inspectorLayout = new QVBoxLayout(inspector);
    auto header = new QFormLayout;
    auto engineLabel=new QLabel("Disconnected");
    engineLabel->setObjectName("engineLabel");
    header->addRow("Engine:",engineLabel);
    inspectorLayout->addLayout(header);
    // The published-state rows are rebuilt from each snapshot, so they live in
    // their own scrolled form; the engine row above survives the rebuild.
    auto stateValues = new QWidget;
    stateValues->setObjectName("inspectorValues");
    inspectorForm = new QFormLayout(stateValues);
    inspectorForm->addRow(new QLabel("No engine state published yet"));
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(stateValues);
    inspectorLayout->addWidget(scroll,1);
    inspectorDock = dock("Inspector","inspector",inspector,Qt::RightDockWidgetArea);
    auto console = new QWidget;
    auto layout = new QVBoxLayout(console);
    transcript = new QPlainTextEdit;
    transcript->setReadOnly(true);
    transcript->setMaximumBlockCount(2000);
    transcript->setAccessibleName("Fixture console transcript");
    transcript->setPlainText("Desktop feasibility shell. Input is echoed locally.\n"
        "Commands are NOT executed; engine integration starts in later phases.");
    input = new QLineEdit;
    input->setAccessibleName("Fixture console command input");
    input->setPlaceholderText("Type a command to test input — local echo only");
    auto label = new QLabel("&Enter command (fixture):");
    label->setObjectName("commandLabel");
    label->setBuddy(input);
    layout->addWidget(transcript);
    layout->addWidget(label);
    layout->addWidget(input);
    consoleDock = dock("Console — local echo only","console",console,Qt::BottomDockWidgetArea);
    connect(input,&QLineEdit::returnPressed,this,[this] {
        if (input->text().isEmpty()) return;
        transcript->appendPlainText("[local fixture echo; not executed] " + input->text());
        input->clear();
    });
    auto file = menuBar()->addMenu("&File");
    file->addAction("E&xit",QKeySequence::Quit,this,&QWidget::close);
    for (const auto &name : {"Model","Evolve","Mesh","View","Analysis","Scripts"}) {
        auto menu = menuBar()->addMenu(name);
        auto action = menu->addAction("Provisional shell — available in later phases");
        action->setEnabled(false);
    }
    auto window = menuBar()->addMenu("&Window");
    for (auto panel : {modelDock,inspectorDock,consoleDock})
        window->addAction(panel->toggleViewAction());
    window->addSeparator();
    window->addAction("&Reset layout",this,&Shell::resetLayout);
    auto focusConsole = [this] { consoleDock->show(); consoleDock->raise(); input->setFocus(); };
    window->addAction("Focus &console",QKeySequence("Ctrl+L"),this,focusConsole);
    auto tools = addToolBar("Workspace");
    tools->setObjectName("workspace");
    tools->addAction("Reset layout",this,&Shell::resetLayout);
    tools->addAction("Focus console",this,focusConsole);
    auto help = menuBar()->addMenu("&Help");
    auto info = help->addAction("Phase 03: fixture shell; no engine, model builder or program editor yet");
    info->setEnabled(false);
    statusBar()->showMessage("Fixture ready | Engine disconnected | Energy / volume / counts unavailable");
    resizeDocks({modelDock,inspectorDock},{230,290},Qt::Horizontal);
    resizeDocks({consoleDock},{240},Qt::Vertical);
    initialLayout = saveState();
    input->setFocus();
}

// One row per capability-gated action: object name, capability key, command.
static const struct { const char *action, *capability, *command, *title; }
capabilityActions[]={
    {"capBodyVolumes","body_volumes","v","Analysis"},
    {"capGravity","gravity","G","Evolve"},
    {"capEdgePopping","edge_popping","O","Mesh"},
    {"capTorusDuplication","torus_duplication","y","Mesh"},
};
void Shell::renderState()
{
    if(!inspectorForm) return;
    while(inspectorForm->rowCount()) inspectorForm->removeRow(0);
    publishedParameters.clear();
    const bool have=engine && engine->haveState;
    for(const auto &entry : capabilityActions)
        if(auto action=findChild<QAction *>(entry.action)) {
            const bool on=have &&
                engine->stateValues.value("capabilities").toObject()
                    .value(entry.capability).toBool();
            action->setEnabled(on);
            action->setToolTip(on?QString("Sends the engine command \"%1\"").arg(entry.command)
                :QString("Unavailable for the loaded model (capability %1)").arg(entry.capability));
        }
    if(!have) {
        inspectorForm->addRow(new QLabel("No engine state published yet"));
        return;
    }
    const auto values=engine->stateValues;
    const auto counts=values.value("counts").toObject();
    auto row=[this](const QString &caption,const QString &value,const char *name) {
        auto label=new QLabel(value.isEmpty()?QString("-"):value);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if(name) label->setObjectName(name);
        inspectorForm->addRow(caption,label);
    };
    row("State:",engine->stateName,"stateName");
    row("Generation / revision:",QString::number(engine->stateGeneration)+" / "+
        QString::number(engine->stateRevision),"stateRevision");
    row("Real format:",engine->stateFormat.value("kind").toString()+", "+
        engine->stateFormat.value("decimal_digits").toString()+" digits","stateRealFormat");
    if(!values.value("model_present").toBool()) {
        row("Model:",QString("none loaded"),"stateModel");
        return;
    }
    row("Representation:",values.value("representation").toString(),"stateRepresentation");
    row("Model type:",values.value("model_type").toString(),"stateModelType");
    row("Space dimension:",values.value("space_dimension").toString(),"stateSpaceDimension");
    row("Vertices:",counts.value("vertices").toString(),"stateVertices");
    row("Edges:",counts.value("edges").toString(),"stateEdges");
    row("Facets:",counts.value("facets").toString(),"stateFacets");
    row("Bodies:",counts.value("bodies").toString(),"stateBodies");
    row("Facetedges:",counts.value("facetedges").toString(),"stateFacetedges");
    row("Total energy:",values.value("total_energy").toString(),"stateEnergy");
    row("Total area:",values.value("total_area").toString(),"stateArea");
    row("Scale:",values.value("scale").toString(),"stateScale");
    row("Values recalculated:",values.value("values_stale").toBool()?
        QString("no - run v or recalc to refresh"):QString("yes"),"stateStale");
    const auto parameters=values.value("parameters").toArray();
    for(int i=0;i<parameters.size() && i<24;++i) {
        const auto parameter=parameters.at(i).toObject();
        const auto name=parameter.value("name").toString();
        const auto published=parameter.value("type").toString()=="string"?
            parameter.value("text").toString():parameter.value("value").toString();
        publishedParameters.insert(name,published);
        if(pendingEdits.value(name)==published) pendingEdits.remove(name);
        const bool pending=pendingEdits.contains(name);
        auto field=new QLineEdit(pending?pendingEdits.value(name):published);
        field->setObjectName("parameter_"+name);
        field->setReadOnly(parameter.value("read_only").toBool());
        field->setAccessibleName("Parameter "+name);
        // Values are shown exactly as the engine published them, so committing
        // an unedited field sends nothing and cannot round a REAL.
        connect(field,&QLineEdit::returnPressed,this,[this,name,field] {
            const auto value=publishedParameters.value(name);
            if(field->text()==value) {
                pendingEdits.remove(name);
                transcript->appendPlainText("[No change: "+name+" is already "+value+
                    " at published precision; no command sent]");
            } else {
                pendingEdits.insert(name,field->text());
                if(!engine || !engine->submit(name+" := "+field->text()))
                    transcript->appendPlainText("[Parameter edit needs a ready boundary]");
            }
            QTimer::singleShot(0,this,[this] { renderState(); });
        });
        inspectorForm->addRow((pending?"* ":"")+name+
            (parameter.value("optimizing").toBool()?" (optimizing):":":"),field);
    }
    const auto bodies=values.value("bodies").toArray();
    for(int i=0;i<bodies.size() && i<8;++i) {
        const auto b=bodies.at(i).toObject();
        row("Body "+b.value("ordinal").toString()+" volume:",
            b.value("volume").toString(),i?nullptr:"stateBodyVolume");
        row("Body "+b.value("ordinal").toString()+" pressure:",
            b.value("pressure").toString(),i?nullptr:"stateBodyPressure");
        if(b.value("fixed_volume").toBool())
            row("Body "+b.value("ordinal").toString()+" target:",
                b.value("target_volume").toString(),i?nullptr:"stateBodyTarget");
    }
    const auto quantities=values.value("quantities").toArray();
    for(int i=0;i<quantities.size() && i<8;++i) {
        const auto q=quantities.at(i).toObject();
        row("Quantity "+q.value("name").toString()+" ("+q.value("kind").toString()+"):",
            q.value("value").toString(),i?nullptr:"stateQuantityValue");
    }
    if(values.value("detail_truncated").toBool())
        row("Detail lists:",QString("truncated to fit one control frame"),"stateTruncated");
    statusBar()->showMessage("Generation "+QString::number(engine->stateGeneration)+
        " revision "+QString::number(engine->stateRevision)+
        " | energy "+values.value("total_energy").toString()+
        " | V/E/F "+counts.value("vertices").toString()+"/"+
        counts.value("edges").toString()+"/"+counts.value("facets").toString()+
        (pendingEdits.isEmpty()?QString():QString(" | %1 pending edit(s)")
            .arg(pendingEdits.size())));
}

void Shell::resetLayout()
{
    restoreState(initialLayout);
    for (auto dock : {modelDock,inspectorDock,consoleDock}) dock->show();
}

void Shell::attachEngine(Engine *controller)
{
    if(engine) {
        engine->output=nullptr;
        engine->status=nullptr;
        engine->exited=nullptr;
    }
    engine=controller;
    findChild<QLabel *>("commandLabel")->setText("&Enter command:");
    findChild<QLabel *>("engineLabel")->setText(
        "Live console; authoritative state published at safe boundaries");
    setWindowTitle("Surface Evolver - real engine console");
    consoleDock->setWindowTitle("Console");
    findChild<QLabel *>("consoleCaption")->setText("Console - real engine");
    findChild<QTreeWidget *>()->setHeaderLabel("Fixture categories - runtime tree unavailable");
    menuBar()->actions().last()->menu()->actions().first()->setText(
        "Model builder, program editor and model display are under development");
    viewport->notice="Real console connected; model display unavailable";
    if(transcript->toPlainText().contains("Desktop feasibility shell.")) transcript->clear();
    transcript->setAccessibleName("Engine console transcript");
    input->setAccessibleName("Engine console input");
    input->setMaxLength(EVG_INPUT_MAX);
    input->setPlaceholderText("Enter an Evolver command or the requested input");
    disconnect(input,&QLineEdit::returnPressed,this,nullptr);
    connect(input,&QLineEdit::returnPressed,this,[this] {
        const auto text=input->text();
        if(engine->submit(text)) {
            transcript->appendPlainText("> "+text+"\n");
            input->clear();
        } else transcript->appendPlainText("[Input rejected: engine is busy or unavailable]");
    });
    engine->output=[this](const QString &text) {
        auto cursor=transcript->textCursor(); cursor.movePosition(QTextCursor::End);
        cursor.insertText(text);
        const int excess=transcript->document()->characterCount()-2*1024*1024;
        if(excess>0) {
            cursor.setPosition(0); cursor.setPosition(excess,QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            cursor.insertText("[Earlier console text truncated]\n");
            cursor.movePosition(QTextCursor::End);
        }
        transcript->setTextCursor(cursor);
    };
    engine->status=[this](const QString &text) {
        statusBar()->showMessage(text);
        if(engine->failed || engine->finished)
            findChild<QLabel *>("engineLabel")->setText(text);
    };
    engine->exited=[this](int) { if(!isVisible()) return; if(closingEngine) close(); };
    engine->stateChanged=[this] { renderState(); };
    renderState();
    if(!findChild<QAction *>("stopAction")) {
        auto open=menuBar()->actions().first()->menu()->addAction("Open model...");
        connect(open,&QAction::triggered,this,[this] {
            const auto path=QFileDialog::getOpenFileName(this,"Load Evolver model",{},"Evolver (*.fe);;All files (*)");
            if(path.isEmpty()) return;
            auto source=QDir::fromNativeSeparators(path);
            source.replace("\\","\\\\"); source.replace("\"","\\\"");
            if(!engine->submit("load \""+source+"\""))
                transcript->appendPlainText("[Open requires READY_MAIN; answer the startup filename prompt first]");
        });
        auto stopAction=findChild<QToolBar *>("workspace")->addAction("Stop");
        stopAction->setObjectName("stopAction");
        stopAction->setToolTip("Request a safe stop of the current engine command");
        connect(stopAction,&QAction::triggered,this,[this] {
            if(!engine->cancel()) transcript->appendPlainText("[No running command to stop]");
        });
        auto force=findChild<QToolBar *>("workspace")->addAction("Force terminate");
        force->setObjectName("forceTerminateAction");
        connect(force,&QAction::triggered,this,[this] {
            if(!engine->forceTerminate()) transcript->appendPlainText(
                "[Force terminate is available 10 seconds after a pending Stop]");
        });
        auto refresh=findChild<QToolBar *>("workspace")->addAction("Refresh state");
        refresh->setObjectName("refreshStateAction");
        refresh->setToolTip("Query authoritative engine state at a safe boundary");
        connect(refresh,&QAction::triggered,this,[this] {
            if(!engine->queryState()) transcript->appendPlainText(
                "[State query needs a ready boundary; the engine is busy or prompting]");
        });
        for(const auto &entry : capabilityActions) {
            QMenu *target=nullptr;
            for(auto action : menuBar()->actions())
                if(action->menu() && action->text()==entry.title) target=action->menu();
            if(!target) continue;
            auto item=target->addAction(QString("Run engine command \"%1\"").arg(entry.command));
            item->setObjectName(entry.action);
            item->setEnabled(false);
            const QString command=entry.command;
            connect(item,&QAction::triggered,this,[this,command] {
                if(!engine->submit(command))
                    transcript->appendPlainText("[Engine is busy or unavailable]");
            });
        }
        auto restart=findChild<QToolBar *>("workspace")->addAction("Restart engine");
        restart->setObjectName("restartEngineAction");
        connect(restart,&QAction::triggered,this,[this] {
            if((engine->failed || engine->finished) && restartRequested) restartRequested();
            else transcript->appendPlainText("[Stop or close the current engine before restarting]");
        });
    }
}
void Shell::closeEvent(QCloseEvent *event)
{
    if(engine && !engine->finished && !engine->failed) {
        closingEngine=true; engine->stop(); event->ignore(); return;
    }
    QMainWindow::closeEvent(event);
}
