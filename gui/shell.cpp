#include "shell.h"
#include "about.h"
#include "refreshprobe.h"
#include "appearancedialog.h"
#include "motionwidgets.h"
#include "feedback.h"
#include "tutorial/player.h"
#include "workspacechrome.h"
#include "criticalpanel.h"
#include "ide/editorworkspace.h"
#include "ide/programrunner.h"
#include <QStackedWidget>
#include <QStackedLayout>
#include "automation.h"
#include "agentdock.h"
#include "constraintview.h"
#include "fluid/browseroverlay.h"
#include "fluid/seedsweeprunner.h"
#include "actions.h"
#include "help/coveragedialog.h"
#include "help/helpcard.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "assist/reportdialog.h"
#include "assist/agentoverlay.h"
#include "assist/chatpanel.h"
#include "assist/chatqueue.h"
#include "assist/editorassist.h"
#include "viewport.h"
#include "snapshot.h"
#include "engine.h"
#include "authoring/editordocument.h"
#include "authoring/validation.h"
#include "consoletext.h"
#include "responsive.h"
#include "console/consoleinput.h"
#include <QOpenGLContext>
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
#include <QScrollBar>
#include <QDateTime>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include "theme.h"
#include "docktitle.h"
#include <QApplication>
#include <QSettings>
#include <QStandardPaths>
#include "viewporthud.h"
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QShortcut>
#include <QToolButton>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QAction>
#include <QActionGroup>
#include <QMenu>
#include <QTimer>
#include <QJsonObject>
#include <QJsonArray>
#include <QComboBox>
#include <QInputDialog>
#include <QSettings>
#include <QScreen>
#include <QPushButton>

namespace {
// QA-019: the menu-bar corner (engine chip, Agent chip, action search) must
// not push menus into the overflow extension. When the menus and the full
// corner do not fit, the search button drops its shortcut hint, then its
// label (icon only; the tooltip and accessible name keep both).
class MenuBarFit : public QObject {
public:
    MenuBarFit(QMenuBar *bar,QWidget *corner,QToolButton *search,QLabel *text,QLabel *hint)
        : QObject(bar),bar(bar),corner(corner),search(search),text(text),hint(hint) {
            bar->installEventFilter(this);
            // When even the icon-only corner leaves too little room (a very small
            // window), Qt's overflow button stays; give it a themed, readable icon.
            if(auto more=bar->findChild<QToolButton *>("qt_menubar_ext_button")) Theme::themed(more,"chevron-right");
        }
    void fit() {
        int menus=0;
        for(auto a : bar->actions()) if(a->isVisible()) menus=qMax(menus,bar->actionGeometry(a).right()+1);
        // Corner width with every part shown, measured from the current layout.
        const int saved=search->width();
        const int full=corner->sizeHint().width()-saved+Full;
        const int room=bar->width()-menus-8;
        int level=0;
        if(full>room) level=1;
        if(full-hint->sizeHint().width()-8>room) level=2;
        if(level==applied) return;
        applied=level;
        hint->setVisible(level==0);
        text->setVisible(level<2);
        search->setFixedWidth(level==0?Full:level==1?Full-hint->sizeHint().width()-8:IconOnly);
        // QMenuBar places its corner widget only when the layout is redone.
        bar->setCornerWidget(corner,Qt::TopRightCorner);
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        switch(event->type()) {
        case QEvent::Resize: case QEvent::Show: case QEvent::ActionAdded: case QEvent::ActionChanged:
        case QEvent::ActionRemoved: case QEvent::FontChange:
            if(!queued) { queued=true; QTimer::singleShot(0,this,[this] { queued=false; fit(); }); }
            break;
        default: break;
        }
        return QObject::eventFilter(object,event);
    }
private:
    enum { Full=270, IconOnly=36 };
    QMenuBar *bar; QWidget *corner; QToolButton *search; QLabel *text,*hint;
    bool queued=false; int applied=0;
};
}

Shell::Shell()
{
    setWindowTitle("Surface Evolver — provisional desktop feasibility shell");
    programRunner=std::make_unique<ProgramRunner>(this);   // D-238 Task 30
    resize(1280,800);
    setDockOptions(AllowNestedDocks | AllowTabbedDocks | AnimatedDocks);
    setDocumentMode(true);
    viewport = new Viewport(this);
    viewport->setObjectName("modelViewport");   // tutorial target catalog
    // Keep the OpenGL widget's parent stable when a workspace adds tool tabs.
    // Reparenting an exposed QOpenGLWidget destroys its native GL context.
    viewportCentre=new QWidget(this);
    viewportCentre->setAcceptDrops(true);
    viewportCentre->installEventFilter(this);
    auto viewportLayout=new QStackedLayout(viewportCentre);
    viewportLayout->setContentsMargins(0,0,0,0);
    viewportLayout->setStackingMode(QStackedLayout::StackAll);
    viewportLayout->addWidget(viewport);
    // D-238: the Editor workspace is a second page of the centre; the
    // viewport page keeps its parent so its GL context is never recreated.
    centreStack=new QStackedWidget(this);
    centreStack->setObjectName("centreStack");
    centreStack->addWidget(viewportCentre);
    // D-244: Evolve's panel rail sits at the centre's right edge, beside the
    // stack, so the viewport's parent never changes after it is exposed.
    workspaceChrome=new WorkspaceChrome(*this);
    setCentralWidget(workspaceChrome->wrap(centreStack));
    auto dock = [this](const QString &title, const QString &name, QWidget *content,
                       Qt::DockWidgetArea area) {
        auto result = new QDockWidget(title,this);
        result->setObjectName(name);
        DockTitle::install(result);
        result->setWidget(content);
        addDockWidget(area,result);
        return result;
    };
    // VP6: the live Model tree, built only from published state.
    modelTree = new QTreeWidget;
    modelTree->setObjectName("modelTree");
    modelTree->setColumnCount(2);
    modelTree->setHeaderLabels({"Model","Value"});
    modelTree->setAccessibleName("Model tree");
    modelTree->setContextMenuPolicy(Qt::CustomContextMenu);
    modelDock = dock("Model tree","model",modelTree,Qt::LeftDockWidgetArea);
    renderModelTree();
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
    Responsive::makeVerticalScroll(scroll);Responsive::tame(stateValues,scroll->viewport());
    inspectorLayout->addWidget(scroll,1);
    Responsive::tame(inspector,inspector);
    inspectorDock = dock("Inspector","inspector",inspector,Qt::RightDockWidgetArea);
    auto console = new QWidget;
    auto layout = new QVBoxLayout(console);
    layout->setContentsMargins(6,4,6,4);
    transcript = new QPlainTextEdit;
    transcript->setReadOnly(true);
    transcript->setMaximumBlockCount(2000);
    // QA-022: the transcript scrolls; a short window may give it less than the
    // default scroll-area minimum height.
    transcript->setMinimumHeight(48);
    // The standard Copy / Select All menu plus two local view actions. Clearing
    // empties this widget only: no engine command, and History is untouched.
    transcript->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(transcript,&QWidget::customContextMenuRequested,this,[this](const QPoint &at) {
        auto *menu=transcript->createStandardContextMenu(at);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addSeparator();
        auto *end=menu->addAction("Scroll to &end",this,[this] {
            transcript->verticalScrollBar()->setValue(transcript->verticalScrollBar()->maximum());
        });
        end->setObjectName("consoleScrollEnd");
        auto *clear=menu->addAction("C&lear console",this,[this] {
            transcript->clear();
            transcript->setProperty("consoleEndedCR",false);
        });
        clear->setObjectName("consoleClear");
        clear->setToolTip("Empties the console view only; History and the engine are unchanged");
        clear->setEnabled(!transcript->document()->isEmpty());
        Assist::addConsoleMenuItems(*this,transcript,menu,at);   // D-258 Task 19: Explain error
        menu->popup(transcript->viewport()->mapToGlobal(at));
    });
    transcript->setAccessibleName("Fixture console transcript");
    transcript->setPlainText("Desktop feasibility shell. Input is echoed locally.\n"
        "Commands are NOT executed; engine integration starts in later phases.");
    consoleInput = new ConsoleInput;
    input = consoleInput;
    input->setAccessibleName("Fixture console command input");
    input->setPlaceholderText("Type a command to test input — local echo only");
    auto label = new QLabel("E&nter command (fixture):");
    label->setObjectName("commandLabel");
    label->setBuddy(input);
    layout->addWidget(transcript);
    layout->addWidget(label);
    layout->addWidget(input);
    // D-221: what the word at the cursor means, or what the check found.
    consoleHint = new QLabel;
    consoleHint->setObjectName("consoleHint");
    consoleHint->setAccessibleName("Console hint");
    consoleHint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    consoleHint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    layout->addWidget(consoleHint);
    consoleDock = dock("Console — local echo only","console",console,Qt::BottomDockWidgetArea);
    connect(input,&QLineEdit::returnPressed,this,[this] {
        if (input->text().isEmpty()) return;
        transcript->appendPlainText("[local fixture echo; not executed] " + input->text());
        input->clear();
    });
    auto file = menuBar()->addMenu("&File");
    file->addAction("E&xit",QKeySequence::Quit,this,&QWidget::close);
    // QA-016: each menu-bar mnemonic is unique (Alt+E Evolve, Alt+S Mesh,
    // Alt+R Scripts; Alt+C is Run count, Alt+N the command input); a shared
    // letter makes Alt+key open no menu.
    for (const auto &name : {"&Model","&Evolve","Me&sh","&View","&Analysis","Sc&ripts"}) {
        auto menu = menuBar()->addMenu(name);
        auto action = menu->addAction("Provisional shell — available in later phases");
        action->setEnabled(false);
    }
    auto window = menuBar()->addMenu("&Window");
    for (auto panel : {modelDock,inspectorDock,consoleDock})
        window->addAction(panel->toggleViewAction());
    window->addSeparator();
    auto resetAction = window->addAction("&Reset layout",this,&Shell::resetLayout);
    resetAction->setObjectName("resetLayoutAction");
    // D-254 put Reset layout on the toolbar; every toolbar operation has a
    // keyboard shortcut (usability route, keyboard-only check).
    resetAction->setShortcut(QKeySequence(Qt::CTRL|Qt::ALT|Qt::Key_L));
    // QA-022: in the Editor the console lives in the Editor's Console tab and
    // the dock is empty, so the console commands bring that tab forward.
    auto focusConsole = [this] {
        if (editorMode && editorWorkspace) { editorWorkspace->showConsole(); input->setFocus(); return; }
        // D-244: from a collapsed drawer too, and it replaces History.
        if (workspaceChrome && !designMode) workspaceChrome->openDrawer(consoleDock);
        else { consoleDock->show(); consoleDock->raise(); }
        input->setFocus();
    };
    connect(consoleDock->toggleViewAction(),&QAction::triggered,this,[this](bool checked) {
        if (!checked || !editorMode || !editorWorkspace || consoleDock->widget()) return;
        consoleDock->hide(); editorWorkspace->showConsole(); input->setFocus();
    });
    connect(consoleDock,&QDockWidget::visibilityChanged,this,[this](bool visible) {
        if (!visible || !editorMode || !editorWorkspace || consoleDock->widget()) return;
        QTimer::singleShot(0,this,[this] {
            if (!editorMode || consoleDock->widget()) return;
            consoleDock->hide(); editorWorkspace->showConsole(); input->setFocus();
        });
    });
    auto focusAction = window->addAction("Focus &console",QKeySequence("Ctrl+L"),this,focusConsole);
    focusAction->setObjectName("focusConsoleAction");
    // D-244: the Evolve drawer's selectors and collapse controls.
    workspaceChrome->addToMenu(window);
    auto tools = addToolBar("Workspace");
    tools->setObjectName("workspace");
    // QA-001: the toolbar shows the Window menu's own actions, so each
    // operation is one action with one shortcut and one menu item.
    tools->addAction(resetAction);
    tools->addAction(focusAction);
    auto help = menuBar()->addMenu("&Help");
    buildTutorials(help);
    evolveStartPanel=buildEvolveStartPanel();
    viewportLayout->addWidget(evolveStartPanel);
    evolveStartPanel->hide();
    help->addSeparator();
    // D-258 Task 3: completeness of the control help catalog.
    auto coverage = help->addAction("Control help...");
    coverage->setObjectName("controlHelpCoverageAction");
    coverage->setToolTip("Shows, per workspace, which controls have finished help text");
    connect(coverage, &QAction::triggered, this, [this] {
        auto dialog = new ControlHelpCoverageDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    });
    help->addSeparator();
    auto about = help->addAction("About Surface Evolver",this,[this] { showAbout(*this); });
    about->setObjectName("aboutSurfaceEvolverAction");
    auto corner = new QWidget(this);
    auto cornerLayout = new QHBoxLayout(corner);
    cornerLayout->setContentsMargins(4, 0, 4, 0);
    auto engineChip = new QLabel;
    engineChip->setObjectName("engineChip");
    engineChip->setIndent(14);
    auto chipLayout = new QHBoxLayout(engineChip);
    chipLayout->setContentsMargins(3, 0, 0, 0);
    auto engineDot = new QLabel;
    engineDot->setObjectName("engineDot");
    engineDot->setFixedSize(7, 7);
    chipLayout->addWidget(engineDot, 0, Qt::AlignVCenter);
    chipLayout->addStretch();
    cornerLayout->addWidget(engineChip);
    auto agentChip=new QToolButton; agentChip->setObjectName("agentChip"); agentChip->setAutoRaise(true);
    cornerLayout->addWidget(agentChip);
    auto ribbonSearch = new QToolButton;
    ribbonSearch->setObjectName("ribbonSearch");
    ribbonSearch->setAutoRaise(true);
    ribbonSearch->setFixedWidth(270);
    ribbonSearch->setAccessibleName("Search actions (Ctrl+Shift+A)");
    ribbonSearch->setToolTip("Search actions (Ctrl+Shift+A)");
    auto searchLayout = new QHBoxLayout(ribbonSearch);
    searchLayout->setContentsMargins(8, 0, 8, 0);
    searchLayout->setSpacing(8);
    auto searchIcon = new QLabel;
    searchIcon->setObjectName("ribbonSearchIcon");
    searchIcon->setProperty("themeIcon", "ev-search");
    searchIcon->setPixmap(Theme::icon("ev-search").pixmap(16, 16));
    auto searchText = new QLabel("Search actions");
    searchText->setObjectName("ribbonSearchText");
    auto searchHint = new QLabel("Ctrl+Shift+A");
    searchHint->setObjectName("ribbonSearchHint");
    // Disabled text is the muted token (Theme::apply), and follows a live switch.
    searchHint->setEnabled(false);
    for (auto label : {searchIcon, searchText, searchHint})
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    searchLayout->addWidget(searchIcon);
    searchLayout->addWidget(searchText);
    searchLayout->addStretch();
    searchLayout->addWidget(searchHint);
    connect(ribbonSearch, &QToolButton::clicked, this, &Shell::openActionSearch);
    cornerLayout->addWidget(ribbonSearch);
    menuBar()->setCornerWidget(corner, Qt::TopRightCorner);
    new MenuBarFit(menuBar(),corner,ribbonSearch,searchText,searchHint);
    // When each message appeared, so the engine status handler can let a
    // control's note stand for a while before clearing it.
    connect(statusBar(),&QStatusBar::messageChanged,this,[this](const QString &) {
        statusBar()->setProperty("messageShownMs",QDateTime::currentMSecsSinceEpoch());
    });
    statusLine("Fixture ready | Engine disconnected | Energy / volume / counts unavailable");
    refreshEngineChip();
    // VP4/VD-6: all committed sections use the ordinary shared dispatcher.
    viewport->sectionRefusal=[this]() -> QString {
        if(designMode || viewport->cameraMode==CameraMode::Local)return "Section plane requires the Explore / Evolve engine viewport";
        if(!engine || !engine->stateValues.value("model_present").toBool() || !viewport->hasSnapshot())return "Section plane requires a loaded model";
        if(viewport->snapshot().spaceDimension!=3)return "Section plane requires space dimension 3";
        if(!engine->ready || engine->busy() || !engine->inputContext().isEmpty())return "Section plane requires READY_MAIN; engine busy or at a prompt";
        if(engine->stateValues.value("display").toObject().value("slice_view").toBool())return "Turn slice_view off before using Section plane (the engine gives slicing priority)";
        return {};
    };
    viewport->submitSection=[this](const QString &text) {
        if(!viewport->sectionRefusal().isEmpty())return false;
        if(!dispatch(text,"section plane"))return false;
        requestDisplay();return true;
    };
    auto sectionAction=new QAction("Section plane",this);sectionAction->setCheckable(true);
    sectionAction->setObjectName("actionSectionPlane");sectionAction->setProperty("navigationId","viewport.section");
    sectionAction->setToolTip("Section plane: drag the arrow to apply engine clip_coeff; kept side normal . x <= offset");
    for(auto menu:menuBar()->findChildren<QMenu *>())if(menu->title().remove('&')=="View") {menu->addAction(sectionAction);break;}
    auto sectionButton=new QToolButton(viewport);sectionButton->setObjectName("sectionHudButton");
    sectionButton->setAccessibleName("Section plane");sectionButton->setDefaultAction(sectionAction);
    sectionButton->setPopupMode(QToolButton::MenuButtonPopup);sectionButton->setGeometry(16,40,130,28);
    auto popup=new QMenu("Section plane options",sectionButton);sectionButton->setMenu(popup);
    const QStringList choices={"X","Y","Z","Align to view","Flip side"};
    for(int i=0;i<choices.size();++i){auto choice=popup->addAction(choices[i]);choice->setObjectName(QString("sectionChoice%1").arg(i));choice->setProperty("navigationId",QString("viewport.section_%1").arg(i));connect(choice,&QAction::triggered,this,[this,i]{viewport->sectionChoice(i);});}
    connect(sectionAction,&QAction::triggered,this,[this](bool on){viewport->setSection(on);});
    viewport->sectionChanged=[this,sectionAction,sectionButton,popup] {
        sectionAction->setChecked(viewport->sectionEnabled);
        const auto reason=viewport->sectionRefusal();
        sectionAction->setEnabled(reason.isEmpty());
        sectionAction->setToolTip(reason.isEmpty()?"Section plane: drag arrow to apply engine clipping; View > Section plane":reason);
        // A disabled choice says why: the engine refusal, or that the plane is off.
        for(auto choice:popup->actions()) {
            choice->setEnabled(reason.isEmpty() && viewport->sectionEnabled);
            choice->setToolTip(!reason.isEmpty()?reason:viewport->sectionEnabled?QString():
                               QStringLiteral("Turn Section plane on first (View > Section plane)"));
        }
        sectionButton->setText(viewport->sectionEnabled?QString("Section plane %1").arg(viewport->presentation.sectionPlane):"Section plane");
    };
    viewport->sectionChanged();
    auto cameraChip=new QWidget(this);cameraChip->setObjectName("cameraCommitChip");
    auto cameraLayout=new QHBoxLayout(cameraChip);cameraLayout->setContentsMargins(4,0,4,0);
    cameraLayout->addWidget(new QLabel("Camera not committed",cameraChip));
    auto cameraCommit=new QPushButton("Commit",cameraChip);cameraCommit->setObjectName("cameraCommitButton");
    cameraCommit->setAccessibleName("Commit camera to engine");cameraLayout->addWidget(cameraCommit);
    Theme::setRole(cameraCommit,"command","check");
    connect(cameraCommit,&QPushButton::clicked,this,[this]{viewport->commitCamera();});
    statusBar()->addPermanentWidget(cameraChip);cameraChip->hide();
    buildFeedback();   // D-252: notices, busy line, error banner, console pill
    resizeDocks({modelDock,inspectorDock},{230,360},Qt::Horizontal);
    resizeDocks({consoleDock},{180},Qt::Vertical);
    setupConsoleAssist();
    workspaceChrome->bind();
    initialLayout = saveState();
    QTimer::singleShot(0,this,[this] { if(workspaceChrome) workspaceChrome->restoreRemembered(); });
    input->setFocus();
}

void Shell::refreshEngineChip()
{
    auto chip = findChild<QLabel *>("engineChip");
    if (!chip) return;
    QString text = "No engine";
    QString color = "#b8c0cc";
    if (engine && !engine->failed && !engine->finished) {
        const bool noModel = engine->boundary == "NO_MODEL" && engine->inputContext() == "file_name" && engine->haveState && engine->stateValues.contains("model_present") && !engine->stateValues.value("model_present").toBool();
        const bool available = !engine->busy() && ((engine->ready && engine->inputContext().isEmpty()) || noModel);
        text = available ? "Engine ready" : "Engine busy";
        color = available ? "#3ecf8e" : "#ffb454";
    }
    chip->setText(text);
    chip->setAccessibleName(text);
    if (auto dot = chip->findChild<QLabel *>("engineDot"))
        dot->setStyleSheet("background-color: " + color + "; border-radius: 3px;");
    refreshWorkspaceBar();   // D-244: the live model's name follows the engine
}

Shell::~Shell()
{
    automation.reset();
    if(seedSweepRunner) {
        seedSweepRunner->rowAdded=nullptr;seedSweepRunner->historyCommand=nullptr;seedSweepRunner->finished=nullptr;
        delete seedSweepRunner.data();
    }
    // Sketch forms may still own focus at exit. Child-widget teardown must
    // not emit an editing callback after the Design members are destroyed.
    for(auto child:findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);
    designUndo.disconnect(this);
    if(studyValidation){studyValidation->completed=nullptr;delete studyValidation.data();}
    // Every one of these callbacks captures this shell and its widgets. A late
    // engine event or viewport gesture during teardown must not reach a
    // half-destroyed window, so they are detached before anything is deleted.
    if(engine) {
        engine->output=nullptr; engine->status=nullptr; engine->exited=nullptr;
        engine->stateChanged=nullptr; engine->geometryChanged=nullptr;
        engine->executionStarted=nullptr;
        engine->bindingPageReceived=nullptr;
        engine->commandFinished=nullptr; engine->diagnostic=nullptr; engine->printed=nullptr;
    }
    if(viewport) {
        viewport->picked=nullptr; viewport->submitCommand=nullptr;
        viewport->cameraChanged=nullptr;
        viewport->sketchChanged = nullptr;
        viewport->sketchController = nullptr;
        viewport->contextRequested=nullptr; viewport->presentationChanged=nullptr;
    }
}

void Shell::renderState()
{
    if(!inspectorForm) return;
    // D-152: replace the inspector at one published boundary. Avoid layout
    // work for intermediate rows that will immediately be removed/replaced.
    struct LayoutBatch {
        QLayout *layout; bool enabled;
        explicit LayoutBatch(QLayout *l):layout(l),enabled(l->isEnabled()){l->setEnabled(false);}
        ~LayoutBatch(){layout->setEnabled(enabled);}
    } batch(inspectorForm);
    struct ResponsiveState {
        QWidget *page;
        ~ResponsiveState(){Responsive::tame(page,page->parentWidget());}
    } responsiveState{inspectorForm->parentWidget()};
    // D-154: retain matching label rows instead of destroying and recreating
    // their widgets at every revision. Every displayed string is refreshed.
    struct Rows {
        QHash<QString,QPair<QWidget *,QWidget *>> old;
        ~Rows(){for(const auto &r:old){delete r.first;delete r.second;}}
    } rows;
    while(inspectorForm->rowCount()) {
        const auto r=inspectorForm->takeRow(0);
        auto caption=r.labelItem?r.labelItem->widget():nullptr;
        auto field=r.fieldItem?r.fieldItem->widget():nullptr;
        const auto key=field?field->property("inspectorRowKey").toString():QString();
        if(!key.isEmpty()) rows.old.insert(key,{caption,field});
        else {delete caption;delete field;}
        delete r.labelItem;delete r.fieldItem;
    }
    publishedParameters.clear();
    const bool have=engine && engine->haveState;
    // Capability filtering is one rule, applied to every registry-backed
    // control from the engine's own published capability map (phase 11).
    refreshActionAvailability();
    if(!have) {
        inspectorForm->addRow(new QLabel("No engine state published yet"));
        return;
    }
    const auto values=engine->stateValues;
    const auto counts=values.value("counts").toObject();
    auto row=[this,&rows](const QString &caption,const QString &value,const char *name) {
        const QString key="label/"+caption;
        const auto previous=rows.old.take(key);
        auto label=qobject_cast<QLabel *>(previous.second);
        auto title=qobject_cast<QLabel *>(previous.first);
        if(!label){delete previous.second;label=new QLabel;}
        if(!title){delete previous.first;title=new QLabel(caption);}
        label->setText(value.isEmpty()?QString("-"):value);
        label->setProperty("inspectorRowKey",key);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if(name) label->setObjectName(name);
        inspectorForm->addRow(title,label);
    };
    row("State:",engine->stateName,"stateName");
    auto engineDetails=[this,&rows] {
        const auto previous=rows.old.take("engineDetails");
        delete previous.first;
        auto details=previous.second;
        if(!details) {
            details=new QWidget;details->setProperty("inspectorRowKey","engineDetails");
            auto layout=new QVBoxLayout(details);layout->setContentsMargins(0,0,0,0);
            auto toggle=new QToolButton;toggle->setObjectName("inspectorEngineDetailsToggle");
            toggle->setText("Engine details");toggle->setCheckable(true);toggle->setArrowType(Qt::RightArrow);
            toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);layout->addWidget(toggle);
            auto body=new QWidget;auto form=new QFormLayout(body);layout->addWidget(body);body->hide();
            auto revision=new QLabel;revision->setObjectName("stateRevision");revision->setTextInteractionFlags(Qt::TextSelectableByMouse);
            auto format=new QLabel;format->setObjectName("stateRealFormat");format->setTextInteractionFlags(Qt::TextSelectableByMouse);
            form->addRow("Generation / revision:",revision);form->addRow("Real format:",format);
            connect(toggle,&QToolButton::toggled,body,[toggle,body](bool expanded) {
                body->setVisible(expanded);toggle->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);
            });
        }
        details->findChild<QLabel *>("stateRevision")->setText(QString::number(engine->stateGeneration)+" / "+QString::number(engine->stateRevision));
        details->findChild<QLabel *>("stateRealFormat")->setText(engine->stateFormat.value("kind").toString()+", "+
            engine->stateFormat.value("decimal_digits").toString()+" digits");
        inspectorForm->addRow(details);
    };
    if(!values.value("model_present").toBool()) {
        row("Model:",QString("none loaded"),"stateModel");
        engineDetails();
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
    engineDetails();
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
                // Through the one dispatcher, so History records a parameter
                // edit exactly as it records a typed one (D-031).
                dispatch(name+" := "+field->text(),"Inspector");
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
        if(b.value("fixed_volume").toBool()) {
            // The one editable body property this phase needs: its volume
            // target. Committing an unedited field sends nothing, exactly as
            // the parameter fields do, so a display value can never be
            // written back as if the user had typed it.
            const auto ordinal=b.value("ordinal").toString();
            const auto published=b.value("target_volume").toString();
            const auto key="body"+ordinal+".target";
            publishedParameters.insert(key,published);
            if(pendingEdits.value(key)==published) pendingEdits.remove(key);
            const bool pending=pendingEdits.contains(key);
            auto field=new QLineEdit(pending?pendingEdits.value(key):published);
            field->setObjectName("bodyTarget_"+ordinal);
            field->setAccessibleName("Body "+ordinal+" target volume");
            if(!i) field->setProperty("firstBodyTarget",true);
            connect(field,&QLineEdit::returnPressed,this,[this,key,ordinal,field] {
                const auto value=publishedParameters.value(key);
                if(field->text()==value) {
                    pendingEdits.remove(key);
                    transcript->appendPlainText("[No change: body "+ordinal+
                        " target is already "+value+
                        " at published precision; no command sent]");
                } else {
                    pendingEdits.insert(key,field->text());
                    dispatch("body["+ordinal+"].target := "+field->text(),"Inspector");
                }
                QTimer::singleShot(0,this,[this] { renderState(); });
            });
            inspectorForm->addRow((pending?"* Body ":"Body ")+ordinal+" target:",field);
            const auto residual=b.value("volume").toString().toDouble()-
                published.toDouble();
            row("Body "+ordinal+" volume residual:",
                QString::number(residual,'g',17),i?nullptr:"stateBodyResidual");
        }
    }
    const auto quantities=values.value("quantities").toArray();
    for(int i=0;i<quantities.size() && i<8;++i) {
        const auto q=quantities.at(i).toObject();
        row("Quantity "+q.value("name").toString()+" ("+q.value("kind").toString()+"):",
            q.value("value").toString(),i?nullptr:"stateQuantityValue");
    }
    if(values.value("detail_truncated").toBool())
        row("Detail lists:",QString("truncated to fit one control frame"),"stateTruncated");
    statusBar()->setToolTip("Generation "+QString::number(engine->stateGeneration)+
        " revision "+QString::number(engine->stateRevision)+
        (pendingEdits.isEmpty()?QString():QString(" | %1 pending edit(s)")
            .arg(pendingEdits.size())));
    if(!viewport->property("navigationNote").toString().isEmpty()) {
        statusLine(viewport->property("navigationNote").toString());
        statusBar()->setProperty("engineOwnedMessage",viewport->property("navigationNote").toString());
    }
    // The permanent status widgets carry the published summary, so a transient
    // engine message cannot hide the numbers the workflow is judged by.
    // D-252 S6: exact text first, then a flash when it changed.
    const auto publish=[](QLabel *label,const QString &value) {
        if(!label || label->text()==value) return;
        const bool had=!label->text().endsWith(" -") && !label->text().isEmpty();
        label->setText(value);
        if(had) Feedback::flash(label);
    };
    publish(energyLabel,"Energy "+values.value("total_energy").toString());
    if(residualLabel) {
        const auto residual=residualText();
        publish(residualLabel,residual.isEmpty()?QString("Volume residual n/a"):
                               "Volume residual "+residual);
    }
    if(countsLabel) countsLabel->setText("V/E/F "+counts.value("vertices").toString()+
        "/"+counts.value("edges").toString()+"/"+counts.value("facets").toString()+
        " bodies "+counts.value("bodies").toString());
    refreshDesignStatus();
}

// Phase 09: consume complete published snapshots. The engine owns the capture
// and the camera; this only decodes what arrived and hands it to the viewport.
void Shell::renderGeometry()
{
    if(!engine) return;
    if(!engine->haveGeometry) {
        viewport->clearSnapshot("No model geometry published yet");
        if(editorPreview) editorPreview->clearSnapshot("No model geometry published yet");
        geometryShown=0; geometryGenerationShown=0;
        return;
    }
    if(engine->geometryEncoding!="evolver-primitives-v2" && engine->geometryEncoding!="evolver-primitives-v3") {
        viewport->clearSnapshot("Unsupported geometry encoding "+engine->geometryEncoding);
        return;
    }
    if(engine->geometrySnapshot==geometryShown &&
       engine->geometryGeneration==geometryGenerationShown) return;
    const auto snapshot=Snapshot::decode(engine->geometryBytes,engine->geometryManifest);
    if(!snapshot.valid) {
        // A snapshot the client cannot read is reported, never half-drawn.
        transcript->appendPlainText("[Geometry snapshot rejected: "+snapshot.error+"]");
        viewport->clearSnapshot("Snapshot rejected: "+snapshot.error);
        return;
    }
    geometryShown=engine->geometrySnapshot;
    geometryGenerationShown=engine->geometryGeneration;
    // D-204: a live frame is drawn like any snapshot; selections still
    // reconfirm against the engine, so it only changes the label.
    viewport->liveFrame=engine->geometryProvisional;
    viewport->setSnapshot(snapshot,engine->geometryGeneration);
    // D-238 Task 29: the Editor's preview draws the same snapshot through
    // the same camera; it never commits one.
    if(editorPreview) { editorPreview->camera=viewport->camera; editorPreview->setSnapshot(snapshot,engine->geometryGeneration); }
}

// The GUI is a display device, so it asks the engine to publish a display once
// a model exists. This is an ordinary toggle command at a ready boundary, not
// a poll, and it is echoed so the user sees exactly what was sent.
void Shell::requestDisplay()
{
    if(!engine || !autoDisplay || displayRequested || !engine->ready || agentDraining) return;
    if(!engine->stateValues.value("model_present").toBool()) return;
    displayRequested=true;
    if(engine->submit("autodisplay on"))
        transcript->appendPlainText("> autodisplay on\n");
    else displayRequested=false;
}

void Shell::resetLayout()
{
    if (designMode) {
        QSettings().remove("layout/design");
        setPropertiesCollapsed(false);
        propertiesDock->setFloating(false);
        addDockWidget(Qt::RightDockWidgetArea, propertiesDock);
        propertiesDock->show();
        propertiesDock->raise();
        for (auto dock : {designFluidDock, designMeshDock, designStudyDock, designResultsDock}) {
            dock->setFloating(false);
            addDockWidget(Qt::RightDockWidgetArea, dock);
            tabifyDockWidget(propertiesDock, dock);
            dock->hide();
        }
        browser->setCollapsed(false);
        resizeDocks({propertiesDock}, {330}, Qt::Horizontal);
        return;
    }
    selectWorkspace(Workspace::Evolve);
    restoreState(initialLayout);
    if(tutorial) tutorial->keepDockShown();   // a running lesson keeps its dock
    // D-244: the default arrangement is Inspector and Console open; the rail
    // and the strip select the rest. Documents, engine and history stay.
    workspaceChrome->restored();
    modelDock->show(); modelDock->raise();
    workspaceChrome->openPanel(inspectorDock);
    workspaceChrome->openDrawer(consoleDock);
    input->setFocus();
}

void Shell::attachEngine(Engine *controller)
{
    automation.reset();
    QTimer::singleShot(0,this,[this] { configureAutomation(); });
    finishFluidSweep("engine replaced");
    Critical::engineFinished(*this,"engine replaced");   // D-243
    // D-244 stage 5: a request made on the old engine ends here.
    if(handoff.pending()) cancelHandoff(QStringLiteral("The engine restarted before the load finished."));
    // Generation numbers are local to a process. An equal number in the new
    // session cannot establish that the configured sweep's model is loaded.
    loadedDesignHash.clear();loadedDesignGeneration=0;
    ghostCandidatePath.clear();ghostCandidateGeneration=0;ghostCheckedGeneration=0;ghostFileDesignHash.clear();ghostFileHeader.clear();
    if(engine) {
        finishHistory("interrupted",QString());
        engine->output=nullptr;
        engine->printed=nullptr;
        engine->status=nullptr;
        engine->exited=nullptr;
        // A replaced engine is deleted later; its callbacks capture this shell,
        // so detach them all rather than leave one able to fire during teardown.
        engine->stateChanged=nullptr;
        engine->bindingPageReceived=nullptr;
        engine->geometryChanged=nullptr;
        engine->executionStarted=nullptr;
        engine->commandFinished=nullptr;
        engine->diagnostic=nullptr;
    }
    engine=controller;
    refreshEngineChip();
    findChild<QLabel *>("commandLabel")->setText("E&nter command:");
    findChild<QLabel *>("engineLabel")->setText(
        "Live console; authoritative state published at safe boundaries");
    setWindowTitle("Surface Evolver");
    consoleDock->setWindowTitle("Console");
    consoleDock->setToolTip("Console - real engine");
    findChild<QLabel *>("consoleCaption")->setText("Console - real engine");
    renderModelTree();
    displayRequested=false; geometryShown=0; geometryGenerationShown=0;
    // A new engine process is a new world: no selection survives it.
    selection=ElementKey(); selectionEntry=QJsonObject(); selectionStale=false;
    selectionNote.clear(); browsePage=QJsonObject();
    elementQueue.clear(); elementQueryInFlight=false; elementPagesApplied=0;
    treeNamePending=false;
    treeDatafile.clear();
    sharedDatafile.clear();
    editorDatafilePending=designDatafilePending=false;
    invalidateAuthorBinding("the engine process was replaced");
    if(editorPreview) editorPreview->clearSnapshot("Waiting for model geometry");
    // A new engine process is a new history: samples from the old one describe
    // a surface that no longer exists.
    solverHistory.clear(); lastDispatched.clear();
    viewport->clearSnapshot("Real console connected; no model geometry published yet");
    // The viewport commits camera changes as ordinary engine commands, so a
    // pointer drag and a typed view command travel the same route.
    viewport->submitCommand=[this](const QString &command) {
        // Phase 19: a committed camera goes out through the one dispatcher
        // (D-031) like every other control, so it is in History and in an
        // exported reproduction script instead of being an invisible side
        // channel. It is still exactly the view_matrix assignments of D-029.
        return engine && engine->ready && !engine->busy() && engine->inputContext().isEmpty() && dispatch(command,"Camera");
    };
    viewport->navigationStatus=[this](const QString &text) {statusLine(text);};
    viewport->cameraChanged=[this] {
        if(viewport->cameraMode==CameraMode::Local) {
            if(auto chip=findChild<QWidget *>("cameraCommitChip"))chip->hide();
            statusLine("Design camera - local viewing");return;
        }
        if(auto chip=findChild<QWidget *>("cameraCommitChip")) {
            const bool show=viewport->previewing && viewport->property("cameraCommitRefused").toBool();
            // D-252 S12: the chip arrives with the status bar's grab sliding
            // down and fading (Standard); it leaves at once.
            if(show && !chip->isVisible())
                Motion::crossfade(statusBar(),[chip] { chip->setVisible(true); },Motion::Standard,false,QPoint(0,Motion::slide()));
            else chip->setVisible(show);
        }
        static const QString previewText="Camera preview - release to commit view_matrix to the engine";
        if(!viewport->previewing) {
            // The preview note had no timeout, so it outlived the commit and
            // still told the user to release a mouse they had released.
            if(statusBar()->currentMessage()==previewText) statusBar()->clearMessage();
            return;
        }
        statusLine(previewText);
    };
    if(transcript->toPlainText().contains("Desktop feasibility shell.")) transcript->clear();
    transcript->setAccessibleName("Engine console transcript");
    input->setAccessibleName("Engine console input");
    input->setMaxLength(EVG_INPUT_MAX);
    input->setPlaceholderText("Enter an Evolver command or the requested input");
    disconnect(input,&QLineEdit::returnPressed,this,nullptr);
    // Typed input takes the same dispatcher as every button, so History and
    // the engine see one stream of commands, not two.  D-221 adds only local
    // help in front of it (console/shellconsole.cpp).
    connect(input,&QLineEdit::returnPressed,this,[this] { submitConsoleLine(); });
    engine->output=[this](const QString &incoming) {
        // Phase 22: the console keeps its last 2000 blocks, so lines of one
        // chunk beyond that would be laid out only to be discarded at once;
        // measured, a 12k-line list blocked the event loop for 600 ms.
        bool endedCR=transcript->property("consoleEndedCR").toBool();
        QString text=consoleText(incoming,endedCR);
        transcript->setProperty("consoleEndedCR",endedCR);
        const int limit=transcript->maximumBlockCount();
        const QLatin1Char newline(char(10));
        bool replace=false;
        if(limit>0 && text.count(newline)>limit) {
            int at=text.size();
            for(int lines=0; lines<limit && at>0; ++lines) at=text.lastIndexOf(newline,at-1);
            if(at>0) { text=text.mid(at+1); replace=true; }
        }
        // Follow the tail only when the reader is already there. Moving the
        // widget's own cursor scrolled a reader who had scrolled back to the
        // bottom on every chunk and dropped any text they were selecting to
        // copy; insertion goes through a document cursor instead.
        auto *bar=transcript->verticalScrollBar();
        const bool follow=replace || bar->value()>=bar->maximum();
        const int keptScroll=bar->value();
        transcript->setUpdatesEnabled(false);
        // D-152: lay out the retained text once, after insertion and eviction.
        transcript->document()->setLayoutEnabled(false);
        // Every old block would be evicted by this chunk. Replacing the
        // document avoids laying out and removing those blocks one by one.
        if(replace) transcript->setPlainText(text);
        QTextCursor cursor(transcript->document()); cursor.movePosition(QTextCursor::End);
        if(!replace) cursor.insertText(text);
        const int excess=transcript->document()->characterCount()-2*1024*1024;
        if(excess>0) {
            cursor.setPosition(0); cursor.setPosition(excess,QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            cursor.insertText("[Earlier console text truncated]\n");
        }
        transcript->document()->setLayoutEnabled(true);
        if(follow) {
            auto end=transcript->textCursor();
            if(!end.hasSelection()) { end.movePosition(QTextCursor::End); transcript->setTextCursor(end); }
            bar->setValue(bar->maximum());
        } else bar->setValue(qMin(keptScroll,bar->maximum()));
        transcript->setUpdatesEnabled(true);
        // D-252 S11: a reader who scrolled back is told how much arrived.
        if(consoleJump) consoleJump->linesArrived(int(text.count(newline)),follow);
    };
    // 21ae: Command help shows the text its own request printed.
    engine->printed=[this](const QString &text) { receiveSweepOutput(text);Critical::engineOutput(*this,text);if(outputTap) outputTap(text);if(agentPrinted) agentPrinted(text); };
    engine->status=[this](const QString &text) {
        REFRESH_PROBE("engine status");
        if(engine->failed || engine->finished) finishHistory("interrupted",QString());
        refreshEngineChip();
        refreshConsoleVocabulary();
        const auto note=viewport->property("navigationNote").toString();
        // Clear only a message this handler (or the navigation note) put up.
        // Clearing every message on each submit and command_finished erased a
        // control's own note, such as why a loaded model draws nothing, as
        // soon as the command it had just sent finished.
        if(engine->failed || engine->finished || !note.isEmpty()) {
            const auto message=text+(note.isEmpty()?QString():" | "+note);
            statusLine(message);
            statusBar()->setProperty("engineOwnedMessage",message);
        } else if(statusBar()->currentMessage()==statusBar()->property("engineOwnedMessage").toString() ||
                  QDateTime::currentMSecsSinceEpoch()-statusBar()->property("messageShownMs").toLongLong()>=10000)
            statusBar()->clearMessage();   // a control's note is kept for at least 10 s
        if(engine->failed || engine->finished)
            findChild<QLabel *>("engineLabel")->setText(text);
        if(engine->failed || engine->finished) {
            finishVertexInspection("error");
            refreshEditorHighlight();
        }
        if(engine->failed || engine->finished) finishFluidResults("error");
        if(engine->failed || engine->finished) finishFluidSweep("error");
        if(engine->failed || engine->finished) Critical::engineFinished(*this,"error");   // D-243
        updateWorkflow();
        if(ribbon||findChild<QPushButton *>("fluidResultsUpdate")) {
            setProperty("designPanelsKeepTyped",true);renderDesignPanels();setProperty("designPanelsKeepTyped",false);
        }
        observeHandoff();   // D-244 stage 5
    };
    engine->commandFinished=[this](const QString &outcome,const QString &at) {
        REFRESH_PROBE("engine commandFinished");
        finishHistory(outcome,at);
        if(outcome=="error" && errorBanner && !lastDispatched.isEmpty())   // D-252 S9
            errorBanner->showError(lastDispatched,lastErrorDiagnostic);
        if(agentCommandActive) *agentCommandActive=false;
        if(agentCommandFinished) agentCommandFinished(outcome);
        if(tutorial) tutorial->commandFinished(outcome);
        observeDatafileLoad();
        renderModelTree();
        consoleCommandFinished();
        finishVertexInspection(outcome);
        finishFluidResults(outcome);
        finishFluidSweep(outcome);
        Critical::engineFinished(*this,outcome);   // D-243: Stability panel and Convergence monitor
        // V13: a program Run learns its outcome from the same record.
        if(programRunner) programRunner->commandFinished(outcome,at);   // D-238 Task 30
        // D-238 Task 27: an Editor Apply or script read may be waiting for this end.
        if(editorWorkspace) editorWorkspace->sessionChanged();
        observeHandoff();   // D-244 stage 5: the load's own outcome
        // A boundary snapshot arrives before the engine is ready again, so a
        // query queued while it was busy gets its turn here.
        QTimer::singleShot(0,this,[this] { pumpElementQueries();refreshConstraintView(*this); });
    };
    engine->diagnostic=[this](const Engine::Diagnostic &item) {
        if(item.severity=="error" && lastErrorDiagnostic.isEmpty()) lastErrorDiagnostic=item.text.trimmed();
        if(programRunner) programRunner->engineDiagnostic(item);
        // D-238 Task 24: the Editor lists them for the document they name.
        if(editorWorkspace) editorWorkspace->sessionDiagnostic(item.severity,item.code,item.text,item.sourceFile,item.line);
    };
    engine->exited=[this](int) { if(!isVisible()) return; if(closingEngine) close(); };
    engine->bindingPageReceived=[this](const QJsonObject &page) { receiveBindingPage(page); };
    engine->stateChanged=[this] {
        REFRESH_PROBE("engine stateChanged");
        if(tutorial) tutorial->stateChanged();   // a prediction compares published values
        refreshEngineChip();
        refreshConsoleVocabulary();
        retireFluidResults();
        Critical::engineStateChanged(*this);   // D-243
        if(geometryGenerationShown && geometryGenerationShown!=engine->stateGeneration) {
            viewport->clearSnapshot("Model reloaded; waiting for its geometry");
            if(editorPreview) editorPreview->clearSnapshot("Waiting for model geometry");
        }
        observeDatafileLoad();
        renderState();
        renderModelTree();
        // One plot sample per published boundary, then the panel is refreshed
        // from the published solver block. Neither asks the engine anything.
        sampleSolverHistory();
        renderSolver();
        // 21b: generation and topology checks first, so a binding page is
        // asked only for the model the Apply loaded.
        updateAuthorBinding();
        applyElementPage();
        refreshFeedback();
        // The mesh panel is a view of the same published snapshot: element
        // counts, the engine's own operation counters, and what the last
        // operation changed between two boundaries.
        renderMesh();
        // Parameters, bodies, constraints and boundaries are a view of the
        // same published snapshot: published values, and which elements the
        // engine says are on a declared constraint or boundary.
        renderModel();
        renderAnalysis();
        // The display panel is a view of the same published snapshot, and it
        // also hands the renderer the engine settings the picture depends on.
        renderDisplay();
        // D-154: updateWorkflow below refreshes Files and Checkpoints from
        // this same published boundary; avoid doing each refresh twice.
        // 21ae: the published working directory and the model's presence.
        renderSession();
        refreshDesignGhosts();
        updateWorkflow();
        if(editorWorkspace) editorWorkspace->sessionChanged();   // D-238 Task 27 (IDE-6)
        observeHandoff();   // D-244 stage 5: the state the load published
        if(agentStateChanged) agentStateChanged();
        QTimer::singleShot(0,this,[this] { requestDisplay(); });
    };
    engine->executionStarted=[this] {
        REFRESH_PROBE("engine executionStarted");
        historyRunTimer.start();
        updateWorkflow();
    };
    engine->geometryChanged=[this] { REFRESH_PROBE("engine geometryChanged"); renderGeometry();refreshConstraintView(*this); };
    renderState();
    renderGeometry();
    // A missing or failed GL context must be visible, not a blank panel.
    QTimer::singleShot(1500,this,[this] {
        if(contextReported) return;
        contextReported=true;
        const bool usable=viewport->isValid() && viewport->context() &&
            viewport->context()->isValid() && viewport->failure.isEmpty();
        if(usable) return;
        const auto why=viewport->failure.isEmpty()?
            QString("no usable OpenGL context"):viewport->failure;
        transcript->appendPlainText("[Viewport unavailable: "+why+
            ". The console and the engine are unaffected.]");
        findChild<QLabel *>("engineLabel")->setText("Viewport unavailable: "+why);
    });
    if(!historyDock) {
        buildWorkflow();
        auto refresh=findChild<QToolBar *>("workspace")->addAction("Refresh state");
        refresh->setObjectName("refreshStateAction");
        refresh->setShortcut(QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_R));
        refresh->setToolTip("Query authoritative engine state at a safe boundary");
        connect(refresh,&QAction::triggered,this,[this] {
            if(!engine->queryState()) transcript->appendPlainText(
                "[State query needs a ready boundary; the engine is busy or prompting]");
            // QA-017: an accepted query otherwise gives no sign that it ran.
            else notify("Engine state refreshed",5000);
        });
        buildActionMenus();
        buildSelectionPanel();
        buildEvolutionPanel();
        buildMeshPanel();
        buildModelPanel();
        buildAnalysisPanel();
        buildDisplayPanel();
        buildFilesPanel();
        buildCheckpointsPanel();
        buildWorkspaceSelector();
        installContextMenus();
        // View actions share the engine's own camera operations, so each one is
        // the graphics command of the same name (src/grapher.c view_transform).
        QMenu *view=nullptr;
        for(auto action : menuBar()->actions())
            if(action->menu() && QString(action->text()).remove('&')=="View") view=action->menu();
        if(view) {
            view->clear();
            // The navigation menu replaces the generated View menu. Keep the
            // constraint panel's registry action shared with the viewport HUD.
            if(auto constraints=registryActions.value("display.constraints"))
                view->addAction(constraints);
            view->addAction(findChild<QAction *>("actionSectionPlane"));
            view->addMenu(findChild<QToolButton *>("sectionHudButton")->menu());
            auto fit=view->addAction("&Fit model",QKeySequence("Ctrl+F"),this,[this] {
                if(!viewport->fit()&&viewport->cameraMode==CameraMode::Engine) transcript->appendPlainText(
                    "[Fit needs a published snapshot and a ready boundary]");
            });
            fit->setObjectName("fitViewAction");
            auto standards=view->addMenu("Standard views");
            auto navigation=view->addMenu("Navigation");
            for(int i=0;i<viewport->navigationActions.size();++i)
                (i<7?standards:navigation)->addAction(viewport->navigationActions[i]);
            navigation->addAction(viewport->findChild<QAction *>("viewport.roll_left"));
            navigation->addAction(viewport->findChild<QAction *>("viewport.roll_right"));
            for(int i=0;i<3;++i) {
                auto item=standards->addAction(QString("Isometric %1").arg(i+2));
                item->setProperty("navigationId",QString("viewport.iso%1").arg(i+2));
                connect(item,&QAction::triggered,this,[this,i] {
                    const double directions[3][3]={{-1,1,1},{1,-1,1},{-1,-1,1}};viewport->standardView(directions[i]);
                });
            }
            view->addAction(viewport->navigationActions[7]);
            auto setHome=view->addAction("Set current as Home",this,[this] {
                auto p=viewport->presentation;p.home=NamedView{"Home",viewport->camera.dimension,viewport->camera.view};viewport->setPresentation(p);
            });setHome->setObjectName("setHomeViewAction");
            setHome->setProperty("navigationId","viewport.set_home");
            auto saveView=view->addAction("Save view...",this,[this] {
                QInputDialog dialog(this);dialog.setWindowTitle("Save view");dialog.setLabelText("View name");
                if(screen()&&!screen()->availableGeometry().intersects(frameGeometry()))dialog.move(pos()+QPoint(30,30));
                if(dialog.exec()!=QDialog::Accepted || dialog.textValue().trimmed().isEmpty())return;
                auto p=viewport->presentation;const auto name=dialog.textValue().trimmed();
                NamedView saved{name,viewport->camera.dimension,viewport->camera.view};
                bool replaced=false;for(auto &v:p.views)if(v.name==name){v=saved;replaced=true;}
                if(!replaced)p.views.append(saved);
                viewport->setPresentation(p);
            });saveView->setObjectName("saveNamedViewAction");
            saveView->setProperty("navigationId","viewport.save_view");
            auto saved=view->addMenu("Views");saved->setObjectName("namedViewsMenu");
            connect(saved,&QMenu::aboutToShow,this,[this,saved] {
                saved->clear();for(const auto &v:viewport->presentation.views) saved->addAction(v.name,this,[this,v]{viewport->restoreView(v);});
                if(saved->isEmpty()){auto empty=saved->addAction("No saved views");empty->setEnabled(false);}
            });
            auto perspective=viewport->navigationActions[8];perspective->setCheckable(true);perspective->setChecked(viewport->presentation.perspective);view->addAction(perspective);
            auto presets=view->addMenu("Mouse preset");
            const QStringList presetNames={"Evolver","Fusion 360","ANSYS"};
            for(int i=0;i<3;++i) {
                auto item=presets->addAction(presetNames[i]);item->setCheckable(true);item->setObjectName(QString("navigationPreset%1").arg(i));
                item->setProperty("navigationId",QString("viewport.preset%1").arg(i));
                connect(item,&QAction::triggered,this,[this,i] {auto p=viewport->presentation;p.preset=ViewPresentation::NavPreset(i);viewport->setPresentation(p);});
                connect(presets,&QMenu::aboutToShow,this,[this,item,i]{item->setChecked(int(viewport->presentation.preset)==i);});
            }
            auto animate=view->addAction("Animate view changes");animate->setCheckable(true);animate->setChecked(viewport->presentation.animate);animate->setObjectName("animateViewAction");
            animate->setProperty("navigationId","viewport.animate");
            connect(animate,&QAction::triggered,this,[this](bool on){auto p=viewport->presentation;p.animate=on;viewport->setPresentation(p);});
            viewport->hud=new ViewportHud(viewport);
            viewport->hud->populate(view,findChild<QToolButton *>("sectionHudButton"),*this);
            connect(viewport,&QOpenGLWidget::frameSwapped,viewport->hud,[this] {
                viewport->hud->sync(viewport->presentation,viewport->hasSnapshot(),viewport->snapshot().spaceDimension,
                    viewport->sectionRefusal && viewport->sectionRefusal().isEmpty());
            });
        }
        auto restart=findChild<QToolBar *>("workspace")->addAction("Restart engine");
        restart->setObjectName("restartEngineAction");
        restart->setShortcut(QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_N));
        connect(restart,&QAction::triggered,this,[this] {
            if((engine->failed || engine->finished) && restartRequested) restartRequested();
            else transcript->appendPlainText("[Stop or close the current engine before restarting]");
        });
        // 21ad: the engine's command-line options, composed with named
        // controls; applying them restarts the engine.
        auto startup=findChild<QToolBar *>("workspace")->addAction("Startup options...");
        startup->setObjectName("startupOptionsAction");
        startup->setShortcut(QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_O));
        startup->setToolTip("Choose the engine's startup options (-f, -x, -w, -e, -q, -a, "
                            "developer flags) and restart the engine with them");
        connect(startup,&QAction::triggered,this,[this] { showStartupOptions(); });
        buildSessionControls();
        for(auto dock:findChildren<QDockWidget *>())DockTitle::install(dock);
        // D-258 Tasks 13-14: the chat exists before the Agent dock shows it.
        chat=new Assist::ChatQueue(this);
        chat->transcriptFolder=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+"/SurfaceEvolver/automation/chat";
        buildAgentDock(*this);
        for(const auto &id:{"agent.dock","agent.stop","agent.pause","agent.revoke"})
            registryActions.insert(id,findChild<QAction *>(id));
        // D-258 Task 7: control help on hover, F1 and the context menu. Ask
        // agent opens the Chat tab with the control as context (Task 14).
        controlHelp=new Help::HelpFilter(this);
        controlHelp->workspace=[this] {
            switch(workspace()) {
            case Workspace::Design: return QString("design");
            case Workspace::Editor: return QString("editor");
            default: return QString("evolve");
            }
        };
        controlHelp->onAskAgent=[this](const QString &id) { Assist::askAgentAbout(*this,id); };
        // D-258 Task 10: Report broken writes a user entry to the fix ledger.
        controlHelp->onReportBroken=[this](const QString &id) {
            const auto *entry=Help::find(id);
            if(auto card=controlHelp->card()) card->dismiss();
            QString path;
            const QString fix=reportBroken(this,id,entry?entry->title:id,&path);
            if(!fix.isEmpty()) statusBar()->showMessage("Recorded "+fix+" in "+QDir::toNativeSeparators(path),8000);
        };
        qApp->installEventFilter(controlHelp);
        Assist::AgentOverlay::Host overlayHost;
        overlayHost.window=this;
        overlayHost.workspace=controlHelp->workspace;
        overlayHost.featureRect=[this](const QString &name) { return tutorialFeatureRect(name); };
        overlayHost.editor=[this]() -> Ide::FeEditor * { return editorWorkspace?editorWorkspace->currentEditor():nullptr; };
        agentOverlay=new Assist::AgentOverlay(overlayHost);
        auto preferences=menuBar()->addMenu("&Preferences");
        auto automationAction=preferences->addAction("Automation…");
        automationAction->setObjectName("automation.preferences");
        registryActions.insert("automation.preferences",automationAction);
        connect(automationAction,&QAction::triggered,this,[this] { showAutomationPreferences(); });
        auto startIn = preferences->addMenu("Start in");
        auto startGroup = new QActionGroup(startIn);
        startGroup->setExclusive(true);
        const QString startupPreference = QSettings().value("startup/workspace").toString();
        auto startDesign = startIn->addAction("Design");
        startDesign->setCheckable(true);
        startDesign->setChecked(startupPreference != "explore");
        startGroup->addAction(startDesign);
        connect(startDesign, &QAction::triggered, this, [] {
            QSettings().setValue("startup/workspace", "design");
        });
        auto startExplore = startIn->addAction("Explore / Evolve");
        startExplore->setCheckable(true);
        startExplore->setChecked(startupPreference == "explore");
        startGroup->addAction(startExplore);
        connect(startExplore, &QAction::triggered, this, [] {
            QSettings().setValue("startup/workspace", "explore");
        });
        auto themes=preferences->addMenu("Theme");
        const QStringList schemes={"System","Dark","Light"};
        setProperty("themeScheme",viewport->property("verification").toBool()?0:QStringList{"system","dark","light"}.indexOf(QSettings("SurfaceEvolver","evolver-gui").value("theme","system").toString()));
        for(int i=0;i<schemes.size();++i) {
            auto a=themes->addAction(schemes[i]);a->setCheckable(true);a->setObjectName("themeScheme"+QString::number(i));
            connect(a,&QAction::triggered,this,[this,i] {
                // D-252 S16: a live scheme change crossfades the whole window.
                Motion::crossfade(this,[this,i] {
                    Theme::setOverride(i==0?std::nullopt:std::optional<Theme::Scheme>(i==1?Theme::Scheme::Dark:Theme::Scheme::Light));
                    if(!viewport->property("verification").toBool())QSettings("SurfaceEvolver","evolver-gui").setValue("theme",QStringList{"system","dark","light"}[i]);
                    Theme::apply(*qApp);setProperty("themeScheme",i);
                    if(browser)renderDesign();
                    if(editorWorkspace)editorWorkspace->applyTheme(Theme::current());
                });
            });
            connect(themes,&QMenu::aboutToShow,this,[this,a,i] {a->setChecked(property("themeScheme").toInt()==i);});
        }
        // D-252: Preferences > Appearance, the interface motion setting.
        auto appearance=preferences->addAction("Appearance…");
        appearance->setObjectName("appearancePreferencesAction");
        appearance->setToolTip("Interface motion: Full, Reduced or Off");
        connect(appearance,&QAction::triggered,this,[this] { editAppearance(this); });
        // VP5: preserve every operation and use the same actions in menus.
        // D-253 roles for Evolve's two session toolbars: the model's work on
        // the left (Workflow), window and engine housekeeping right-aligned
        // (Workspace). Each operation keeps its own icon; none is shared with
        // another control in the row.
        struct ChromeStyle { QString icon, role; bool labelled; };
        const QHash<QString,ChromeStyle> chrome={
            {"openModelAction",{"folder-open","help",false}},{"saveSnapshotAction",{"save","help",false}},
            {"stepAction",{"step-forward","command",true}},{"runAction",{"play","primary",true}},
            {"stopAction",{"square","command",false}},{"forceTerminateAction",{"octagon-x","caution",false}},
            {"refineAction",{"ev-mesh","command",true}},
            {"actionSearchAction",{"search","help",false}},
            {"focusConsoleAction",{"terminal","help",false}},{"resetLayoutAction",{"panels-right-bottom","help",false}},
            {"refreshStateAction",{"refresh-cw","help",false}},{"startupOptionsAction",{"server-cog","help",false}},
            {"restartEngineAction",{"power","caution",false}}};
        auto windowMenu=menuBar()->actions();
        QMenu *windowPath=nullptr;
        for(auto a:windowMenu)if(a->menu() && a->text().remove('&')=="Window")windowPath=a->menu();
        for(auto bar:findChildren<QToolBar *>()) {
            if(bar==workspaceChrome->strip()) continue;   // D-244: labelled selectors
            const bool session=bar->objectName()=="workflow" || bar->objectName()=="workspace";
            bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
            if(auto overflow=bar->findChild<QToolButton *>("qt_toolbar_ext_button")) {
                overflow->setAccessibleName("More toolbar actions");overflow->setToolTip("More toolbar actions");
            }
            for(auto a:bar->actions()) {
                auto button=qobject_cast<QToolButton *>(bar->widgetForAction(a));
                if(!button || a->isSeparator())continue;
                const ChromeStyle style=chrome.value(a->objectName(),{"settings-2","help",false});
                Theme::themed(a,style.icon);
                auto title=a->text().remove('&');
                a->setToolTip(title+(a->shortcut().isEmpty()?" (Window menu)":" ("+a->shortcut().toString()+")"));
                button->setAccessibleName(title);
                if(session) Theme::setToolbarRole(button,style.role,style.icon,style.labelled);
                // The Window menu already has its own Reset layout and Focus
                // console items; list each operation there once only.
                bool listed=false;
                if(windowPath)for(auto item:windowPath->actions())listed|=item->text().remove('&')==title;
                if(windowPath && !listed)windowPath->addAction(a);
            }
        }
        if(auto tools=findChild<QToolBar *>("workspace")) {
            // Rebuilt in its final order: a stretch (the last toolbar of a row
            // takes the row's spare width), Search actions as a field, then the
            // Window and Engine groups. An action this list does not name is
            // kept, at the end.
            const QList<QAction *> before=tools->actions();
            const QStringList order={"","focusConsoleAction","resetLayoutAction","",
                                     "refreshStateAction","startupOptionsAction","restartEngineAction"};
            QList<QAction *> rest;
            for(auto a:before)if(!a->isSeparator() && (a->objectName().isEmpty() || (!order.contains(a->objectName()) && a->objectName()!="actionSearchAction")))rest<<a;
            for(auto a:before)tools->removeAction(a);
            auto spacer=new QWidget(tools);
            spacer->setObjectName("workspaceToolbarSpacer");
            spacer->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
            tools->addWidget(spacer);
            if(auto search=findChild<QAction *>("actionSearchAction")) {
                auto field=new QPushButton(search->text(),tools);
                field->setObjectName("actionSearchField");
                field->setProperty("searchField",true);
                // Left-aligned like a list row (D-253 measures its icon gap,
                // not its centring), at its own width rather than stretched.
                field->setProperty("listRow",true);
                field->setAccessibleName(search->text());
                field->setToolTip(search->toolTip());
                Theme::setRole(field,"help","search");
                field->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
                auto chip=new QLabel(search->shortcut().toString(QKeySequence::NativeText),field);
                chip->setObjectName("actionSearchShortcut");
                chip->setProperty("shortcutChip",true);
                chip->setAttribute(Qt::WA_TransparentForMouseEvents);
                auto row=new QHBoxLayout(field);
                row->setContentsMargins(0,0,5,0);
                row->addStretch(1);
                row->addWidget(chip,0,Qt::AlignVCenter);
                connect(field,&QPushButton::clicked,search,&QAction::trigger);
                connect(search,&QAction::changed,field,[field,search] { field->setEnabled(search->isEnabled()); });
                tools->addWidget(field);
            }
            for(const auto &name:order) {
                if(name.isEmpty()) { tools->addSeparator(); continue; }
                for(auto a:before)if(a->objectName()==name)tools->addAction(a);
            }
            for(auto a:rest)tools->addAction(a);
            for(auto a:tools->actions()) {
                auto button=qobject_cast<QToolButton *>(tools->widgetForAction(a));
                if(!button || a->isSeparator())continue;
                button->setAccessibleName(a->text().remove('&'));
                const ChromeStyle style=chrome.value(a->objectName(),{"settings-2","help",false});
                Theme::setToolbarRole(button,style.role,style.icon,style.labelled);
            }
        }
        // Capture the complete default workspace, after every panel and
        // toolbar exists. The constructor's snapshot is only the fixture shell.
        QTimer::singleShot(0,this,[this] {
            if(selectionDock)tabifyDockWidget(inspectorDock,selectionDock);
            resizeDocks({modelDock,inspectorDock},{230,360},Qt::Horizontal);
            resizeDocks({consoleDock},{180},Qt::Vertical);
            for(auto dock : {modelDock,inspectorDock,consoleDock}) dock->raise();
            // D-244: one open panel and one drawer pane; the rail and the
            // strip select the others.
            workspaceChrome->bind();
            workspaceChrome->restored();
            initialLayout=saveState();
        });
    }
    updateWorkflow();
}
void Shell::closeEvent(QCloseEvent *event)
{
    // 21ae: closing the window is File > Exit.  It asks before unsaved
    // documents are lost and ends the engine with its own quit; the window
    // closes when the engine has exited.
    if(!exitConfirmed || (engine && !engine->finished && !engine->failed)) {
        event->ignore(); requestExit(); return;
    }
    if(exitPending) {
        exitPending=false;
        if(exitObserved) exitObserved(engine?engine->exitCode():-1,exitEnginePid);
    }
    // Phase 20: the window is closing on purpose, so this session's recovery
    // record is marked clean. A record that is still unclean on the next
    // start is what makes a crash recognisable rather than guessed at.
    if(recoveryScanned) writeRecoveryRecord(true);
    QMainWindow::closeEvent(event);
}
