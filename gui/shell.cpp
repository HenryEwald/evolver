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
    auto form = new QFormLayout(inspector);
    form->addRow(new QLabel("Fixture information; no editable engine state"));
    form->addRow("Selection:",new QLabel("GPU test tetrahedron"));
    form->addRow("Source:",new QLabel("Built-in provisional fixture"));
    auto engineLabel=new QLabel("Disconnected");
    engineLabel->setObjectName("engineLabel");
    form->addRow("Engine:",engineLabel);
    inspectorDock = dock("Inspector (fixture)","inspector",inspector,Qt::RightDockWidgetArea);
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
    findChild<QLabel *>("engineLabel")->setText("Live console; inspectors unavailable");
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
