#include "shell.h"
#include "viewport.h"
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
    form->addRow("Engine:",new QLabel("Disconnected"));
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
