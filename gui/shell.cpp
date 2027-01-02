#include "energytrace.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "workspacebar.h"
#include <QHeaderView>
#include <QStyle>
#include "fluid/accelerationpanel.h"
#include "shell.h"
#include "menulayout.h"
#include "saveprompt.h"
#include "historypolicy.h"
#include "modelhistory.h"
#include "detailregion.h"
#include <QUuid>
#include "about.h"
#include "github.h"
#include "reportlog.h"
#include "refreshprobe.h"
#include "appearancedialog.h"
#include "motionwidgets.h"
#include "feedback.h"
#include "tutorial/player.h"
#include "learn/maker.h"
#include "workspacechrome.h"
#include "criticalpanel.h"
#include "fluid/meshtargetpanel.h"
#include "ide/editorworkspace.h"
#include "ide/programrunner.h"
#include <QStackedWidget>
#include <QStackedLayout>
#include "automation.h"
#include "automationpreferences.h"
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
#include "numberdisplay.h"
#include "settings/settingsstore.h"
#include "settings/settingbinding.h"
#include "settings/viewportsettings.h"
#include "settings/enginesettings.h"
#include "settings/settingswindow.h"
#include "startup.h"
#include "settings/pagepopover.h"
#include "settings/profilemenu.h"
#include "settings/settingssearch.h"
#include <QDesktopServices>
#include "console/consoleinput.h"
#include "console/transcriptview.h"
#include <QOpenGLContext>
#include <QCloseEvent>
#include <QFileDialog>
#include <QMessageBox>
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
#include "motion.h"
#include "motionstyle.h"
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
#include <QElapsedTimer>
#include <QJsonObject>
#include <QJsonArray>
#include <QComboBox>
#include <QInputDialog>
#include <QSettings>
#include <QScreen>
#include <QPushButton>

namespace {
// Leave permanent controls in the corners and let QMenuBar keep the original
// menu actions, mnemonics and keyboard navigation when it overflows.
class MenuBarFit : public QObject {
public:
    MenuBarFit(QMenuBar *bar,QToolButton *search) : QObject(bar),bar(bar),search(search) {
        bar->installEventFilter(this);
        Theme::setOverflow(bar,"More application menus");
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        switch(event->type()) {
        case QEvent::Resize: case QEvent::Show: case QEvent::ActionAdded: case QEvent::ActionChanged:
        case QEvent::ActionRemoved: case QEvent::FontChange: case QEvent::StyleChange:
            if(!queued) {
                queued=true;
                QTimer::singleShot(0,this,[this] {
                    queued=false;
                    int needed=bar->cornerWidget(Qt::TopLeftCorner)->sizeHint().width();
                    int laidOut=0;
                    for(auto a:bar->actions())
                        if(a->isVisible()) {
                            needed+=bar->fontMetrics().size(Qt::TextShowMnemonic,a->text()).width()+
                                2*bar->style()->pixelMetric(QStyle::PM_MenuBarItemSpacing,nullptr,bar)+14;
                            // Critique follow-up: the real laid-out edge when Qt has one (the
                            // estimate fell short at 150% once Edit was always in the bar).
                            const QRect at=bar->actionGeometry(a);
                            if(at.isValid()) laidOut=qMax(laidOut,at.right()+1);
                        }
                    needed=qMax(needed,laidOut);
                    auto *corner=bar->cornerWidget(Qt::TopRightCorner);
                    // Learn (D-297) and Agent shorten together.
                    QList<QToolButton *> chips;
                    for(const char *name:{"learnButton","agentChip"})
                        if(auto *chip=corner->findChild<QToolButton *>(name)) chips<<chip;
                    const auto styles=[&] {
                        QList<Qt::ToolButtonStyle> out{search->toolButtonStyle()};
                        for(auto *chip:chips) out<<chip->toolButtonStyle();
                        return out;
                    };
                    const int searchText=search->fontMetrics().horizontalAdvance(search->text())+40;
                    // The corner at full size: margins plus each button with its label.
                    int cornerFull=corner->sizeHint().width()-search->sizeHint().width()+searchText+8;
                    for(auto *chip:chips)
                        if(chip->toolButtonStyle()==Qt::ToolButtonIconOnly) cornerFull+=chip->fontMetrics().horizontalAdvance(chip->text())+12;
                    const bool compact=needed+cornerFull>bar->width();
                    const auto before=styles();
                    search->setToolButtonStyle(compact?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
                    // Still too tight with Search as an icon: the chips show only their icons too.
                    const int cornerSearchIcon=cornerFull-searchText+search->iconSize().width()+16;
                    for(auto *chip:chips)
                        chip->setToolButtonStyle(needed+cornerSearchIcon>bar->width()?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
                    // QMenuBar sizes its corner widget only on its own resize, so a
                    // style change left the corner at its old width and clipped the
                    // labels ("A...t", "..."). Re-lay it out once when a style changed.
                    if(before!=styles()
                       || (corner->width()<corner->sizeHint().width() && needed+corner->sizeHint().width()<=bar->width())) {
                        corner->adjustSize();
                        QResizeEvent relayout(bar->size(),bar->size());
                        QCoreApplication::sendEvent(bar,&relayout);
                    }
                });
            }
            break;
        default: break;
        }
        return QObject::eventFilter(object,event);
    }
private:
    QMenuBar *bar;
    QToolButton *search;
    bool queued=false;
};

// The Value column keeps its preferred width until the dock gets narrow, then
// yields so element names stay readable. A width the user dragged is kept
// while it still fits.
class TreeValueFit : public QObject {
public:
    TreeValueFit(QTreeWidget *view,int width) : QObject(view),tree(view),preferred(width) {
        tree->viewport()->installEventFilter(this);
        connect(tree->header(),&QHeaderView::sectionResized,this,[this](int section,int,int size) {
            if(section==1 && !fitting) preferred=size;
        });
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        if(event->type()==QEvent::Resize) {
            const int cap=tree->viewport()->width()/3;
            fitting=true;
            tree->header()->resizeSection(1,qMax(24,qMin(preferred,cap)));
            fitting=false;
        }
        return QObject::eventFilter(object,event);
    }
private:
    QTreeWidget *tree;
    int preferred;
    bool fitting=false;
};

}

Shell::Shell()
    : journal(std::make_unique<CommandHistory::Journal>()),historyRecords(journal->records)
{
    setWindowTitle("Surface Evolver — provisional desktop feasibility shell");
    programRunner=std::make_unique<ProgramRunner>(this);   // D-238 Task 30
    resize(1280,800);
    setDockOptions(AllowNestedDocks | AllowTabbedDocks | AnimatedDocks);
    setDocumentMode(true);
    viewport = new Viewport(this);
    viewport->setObjectName("modelViewport");   // tutorial target catalog
    // D-275 Task 9: the store serves defaults in verification runs, so routes
    // never read or write the user's settings.
    settingsStore=new SettingsStore(this,QString(),viewport->property("verification").toBool());
    NumberDisplay::setSessionDigits(settingsStore->value("display/significantDigits").toInt());
    // D-275 Task 10: a new window starts from the remembered view style.
    Settings::loadRemembered(*settingsStore);
    viewport->presentation=Settings::fromStore(*settingsStore,viewport->presentation);
    connect(settingsStore,&SettingsStore::changed,this,[this](const QString &key) { applySetting(key); });
    connect(settingsStore,&SettingsStore::previewed,this,[this](const QString &key,const QVariant &value) { applySettingValue(key,value,true); });
    // D-275 Task 13: Engine rows change through the same send the Settings
    // window uses, so reset and undo leave through Shell::dispatch.
    settingsStore->setEngineSender([this](const Settings::Spec &spec,const QVariant &value,QString *note) {
        return Settings::EngineSettings::send(*this,spec,value,note);
    });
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
    modelTree->setIndentation(13);
    modelTree->setUniformRowHeights(true);
    // Critique F13: long names keep both ends; the tooltip has the whole text.
    modelTree->setTextElideMode(Qt::ElideMiddle);
    modelTree->setAlternatingRowColors(true);
    modelTree->headerItem()->setTextAlignment(1,Qt::AlignRight | Qt::AlignVCenter);
    modelTree->header()->setStretchLastSection(false);
    modelTree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    modelTree->header()->setSectionResizeMode(1,QHeaderView::Interactive);
    modelTree->header()->resizeSection(1,122);
    new TreeValueFit(modelTree,122);
    modelTree->setHeaderLabels({"Model","Value"});
    modelTree->setAccessibleName("Model tree");
    modelTree->setContextMenuPolicy(Qt::CustomContextMenu);
    modelDock = dock("Model tree","model",modelTree,Qt::LeftDockWidgetArea);
    renderModelTree();
    auto inspector = new QWidget;
    auto inspectorLayout = new QVBoxLayout(inspector);
    inspectorLayout->setContentsMargins(8,4,8,4);
    inspectorLayout->setSpacing(4);
    auto stateValues = new QWidget;
    stateValues->setObjectName("inspectorValues");
    inspectorControls.state = new QFormLayout(stateValues);
    inspectorControls.state->setProperty("compactNumericRows",true);
    inspectorControls.state->setContentsMargins(0,2,0,2);
    inspectorControls.state->setVerticalSpacing(4);
    energyTrace=new EnergyTrace(stateValues);
    energyTrace->hide();
    auto engineLabel=new QLabel("Disconnected",stateValues);
    engineLabel->setObjectName("engineLabel");
    engineLabel->setWordWrap(true);
    engineLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    inspectorControls.state->addRow(engineLabel);
    inspectorControls.state->addRow(new QLabel("No engine state published yet"));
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
    transcript = new Console::TranscriptView;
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
            transcript->setProperty("consoleHeldNewline",false);
        });
        clear->setObjectName("consoleClear");
        clear->setToolTip("Empties the console view only; History and the engine are unchanged");
        clear->setEnabled(!transcript->document()->isEmpty());
        // Command cards: fold or open every card, and the automatic fold.
        if(auto *view=dynamic_cast<Console::TranscriptView *>(transcript)) {
            menu->addSeparator();
            auto *foldAll=menu->addAction("&Fold all command output",this,[view] { view->foldAll(true); });
            foldAll->setObjectName("consoleFoldAll");
            auto *openAll=menu->addAction("&Show all command output",this,[view] { view->foldAll(false); });
            openAll->setObjectName("consoleUnfoldAll");
            const bool any=!view->cards().isEmpty();
            foldAll->setEnabled(any); openAll->setEnabled(any);
            auto *autoFold=menu->addAction("Fold finished commands &automatically");
            autoFold->setObjectName("consoleAutoFold");
            autoFold->setCheckable(true);
            autoFold->setToolTip("When a command starts, fold the previous successful command's long output");
            // D-275 Task 11: the store owns console/autoFold; applySetting sets view->autoFold.
            Settings::bind(autoFold,"console/autoFold",*settingsStore);
        }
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
    auto label = new QLabel(">");
    label->setObjectName("commandLabel");
    label->setAccessibleName("Enter command");
    label->setBuddy(input);
    auto *commandFocus=new QShortcut(QKeySequence(Qt::ALT|Qt::Key_N),console);
    connect(commandFocus,&QShortcut::activated,input,[this] { input->setFocus(Qt::ShortcutFocusReason); });
    layout->addWidget(transcript);
    auto prompt=new QHBoxLayout;
    prompt->setContentsMargins(0,0,0,0);
    prompt->addWidget(label);
    prompt->addWidget(input,1);
    layout->addLayout(prompt);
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
    tools->addWidget(workspaceBar->liveModelWidget());
    tools->addAction(resetAction);
    tools->addAction(focusAction);
    auto help = menuBar()->addMenu("&Help");
    buildLearn(help);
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
    GitHub::addActions(help,this);
    help->addSeparator();
    auto about = help->addAction("About Surface Evolver",this,[this] { showAbout(*this); });
    about->setObjectName("aboutSurfaceEvolverAction");
    auto corner = new QWidget(this);
    auto cornerLayout = new QHBoxLayout(corner);
    cornerLayout->setContentsMargins(4, 3, 4, 2);
    auto engineChip = new QLabel;
    engineChip->setObjectName("engineChip");
    // In the status bar the workflow's engineStateDot already marks the state,
    // so the chip keeps its dot hidden instead of drawing a second one.
    auto chipLayout = new QHBoxLayout(engineChip);
    chipLayout->setContentsMargins(3, 0, 0, 0);
    auto engineDot = new QLabel;
    engineDot->setObjectName("engineDot");
    engineDot->setFixedSize(7, 7);
    engineDot->hide();
    chipLayout->addWidget(engineDot, 0, Qt::AlignVCenter);
    chipLayout->addStretch();
    statusBar()->addPermanentWidget(engineChip);
    statusBar()->addPermanentWidget(workspaceBar->lessonChip());
    // D-275 Task 26: the active settings profile, shown when not Default.
    auto profileChip=new QToolButton;
    profileChip->setObjectName("profileChip");
    profileChip->setAutoRaise(true);
    profileChip->setPopupMode(QToolButton::InstantPopup);
    profileChip->setToolTip("Settings profile");
    auto profileMenu=new QMenu(profileChip);
    profileMenu->setObjectName("profileChipMenu");
    Settings::attachProfileMenu(profileMenu,settingsStore,this);
    profileChip->setMenu(profileMenu);
    auto showProfile=[profileChip](const QString &name) {
        profileChip->setText("Profile: "+name);
        profileChip->setVisible(name!=QLatin1String("Default"));
    };
    showProfile(settingsStore->activeProfile());
    connect(settingsStore,&SettingsStore::activeProfileChanged,profileChip,showProfile);
    statusBar()->addPermanentWidget(profileChip);
    // D-275 Task 29: Engine startup changes waiting for a restart, shown here
    // as in the Settings window; a click opens the Engine startup page.
    auto restartPending=new QToolButton;
    restartPending->setObjectName("restartPendingChip");
    restartPending->setAutoRaise(true);
    restartPending->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(restartPending,"refresh-cw");
    restartPending->hide();
    connect(restartPending,&QToolButton::clicked,this,[this] { showSettingsWindow("startup"); });
    statusBar()->addPermanentWidget(restartPending);
    connect(settingsStore,&SettingsStore::changed,this,[this] { refreshRestartPending(); });
    cornerLayout->addWidget(createLearnButton());   // D-297 Task 12
    auto agentChip=new QToolButton; agentChip->setObjectName("agentChip"); agentChip->setAutoRaise(true);
    cornerLayout->addWidget(agentChip);
    agentChip->setText("Agent");
    agentChip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(agentChip,"bot");
    auto search=new QToolButton(corner);
    search->setObjectName("ribbonSearch");
    search->setText("Search actions");
    search->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    search->setAccessibleName("Search actions (Ctrl+Shift+A)");
    search->setToolTip(search->accessibleName());
    search->setProperty("searchField",true);
    Theme::setRole(search,"help","search");
    connect(search,&QToolButton::clicked,this,&Shell::openActionSearch);
    cornerLayout->addWidget(search);
    menuBar()->setCornerWidget(corner,Qt::TopRightCorner);
    new MenuBarFit(menuBar(),search);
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
    auto popup=new QMenu("Section plane options",sectionButton);popup->setObjectName("sectionOptionsMenu");sectionButton->setMenu(popup);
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
    designPreparation.reset();   // joins its threads, which post to this window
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
    if(engine) engine->detachObservers();
    if(viewport) {
        viewport->picked=nullptr;
        viewport->cameraChanged=nullptr;
        viewport->sketchChanged = nullptr;
        viewport->sketchController = nullptr;
        viewport->contextRequested=nullptr; viewport->presentationChanged=nullptr;
    }
}

// D-275 Task 9: the side effects of a registry key, run once per change
// whoever made it (a menu, the Settings window, a profile, undo).
QString Shell::settingsEngineLabel() const
{
    if(!engine || !engine->haveState || !engine->stateValues.value("model_present").toBool())
        return "Engine · no model";
    // The state publishes no datafile name: only a path this window loaded
    // names its own generation (see treeDatafile).
    if(!treeDatafile.isEmpty() && treeDatafileGeneration==engine->stateGeneration)
        return "Engine · "+QFileInfo(treeDatafile).fileName();
    return "Engine · model";
}

// D-275 Task 15: why an Engine row cannot be changed now, or nothing.
QString Shell::settingsEngineNote(const Settings::Spec &spec) const
{
    if(!engine || !engine->haveState || !engine->stateValues.value("model_present").toBool())
        return "Load a model to change its engine settings.";
    if(!engine->ready || engine->busy() || !engine->inputContext().isEmpty() || !promptPlan.isEmpty())
        return "Engine busy";
    if(const auto *action=Actions::find(spec.actionId)) {
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        if(!status.usable())
            return status.explanation.isEmpty()?spec.title+" is not available now.":status.explanation;
    }
    return {};
}

// D-275 Task 23: one popover at a time; the rows carry the window's hooks.
void Shell::showPageSettings(QWidget *anchor,const QString &page)
{
    if(pageSettings) pageSettings->close();
    Settings::PopoverHooks hooks;
    hooks.store=settingsStore;
    hooks.engineNote=[this](const Settings::Spec &spec) { return settingsEngineNote(spec); };
    hooks.engineState=[this] { return publishedValues(); };
    hooks.actions.insert("console/geminiKey",{"Edit…",[this] { editAiKey(); }});
    hooks.actions.insert("console/history",{"Clear…",[this] { clearConsoleHistory(); }});
    hooks.actions.insert("automation/*",{"Edit…",[this] { showAutomationPreferences(); }});
    hooks.openAll=[this](const QString &category) { showSettingsWindow(category); };
    auto popover=new Settings::PagePopover(page,hooks,this);
    pageSettings=popover;
    popover->popup(anchor);
}

// The docks whose title carries a settings gear, and the page each shows.
void Shell::addPageSettingsButtons()
{
    // D-275 Task 24: a row's "Also on" link reveals the control on its page.
    SettingRow::revealer=[](QWidget *row,const QString &key,const QString &page) {
        for(QWidget *w=row;w;w=w->parentWidget())
            if(auto *shell=dynamic_cast<Shell *>(w)) { shell->revealSettingOnPage(key,page);return; }
    };
    DockTitle::settingsOpener=[](QToolButton *button,const QString &page) {
        for(QWidget *w=button;w;w=w->parentWidget())
            if(auto *shell=dynamic_cast<Shell *>(w)) { shell->showPageSettings(button,page); return; }
    };
    const QList<QPair<QString,QString>> docks={{"displayPanel","Evolve › Display"},{"evolution","Evolve › Evolution"},
        {"console","Console"},{"inspector","Inspector"}};
    for(const auto &d : docks)
        if(auto *dock=findChild<QDockWidget *>(d.first))
            if(auto *title=dynamic_cast<DockTitle *>(dock->titleBarWidget())) title->addSettingsButton(d.second);
}

void Shell::showSettingsWindow(const QString &category)
{
    if(!settingsWindow) {
        QElapsedTimer openClock;
        openClock.start();
        settingsWindow=new SettingsWindow(settingsStore,[this] { return settingsEngineLabel(); },this);
        // D-275 Task 18: Engine startup values wait for a restart; the
        // Automation page summarises the Automation dialog.
        settingsWindow->setStartup([this] { return startupRunningValues(); },[this] { showPendingStartupOptions(); });
        settingsWindow->setRestart([this] { if(auto *a=findChild<QAction *>("restartEngineAction")) a->trigger(); });
        settingsWindow->setAutomation([this] {
            SettingsWindow::AutomationSummary s;
            AutomationPreferences p;
            if(!settingsStore || !settingsStore->verification()) { auto settings=appSettings();p=readAutomationPreferences(settings); }
            s.attach=p.allowAttach;s.folders=p.projectFolders.size();s.consent=p.assistConsent;
            s.budget=QString("%1 engines · %2 h a job · %3 GB disk · %4 sweep points")
                .arg(p.budget.engines).arg(p.budget.jobHours).arg(p.budget.diskGb).arg(p.budget.sweepPoints);
            return s;
        },[this] { showAutomationPreferences(); });
        // D-275 Task 15: rows that run a dialog or an action of this window.
        settingsWindow->setActionHandler("console/geminiKey","Edit…",[this] { editAiKey(); });
        settingsWindow->setActionHandler("console/history","Clear…",[this] { clearConsoleHistory(); });
        settingsWindow->setActionSearch([this](const QString &text) { openActionSearchFor(text); });
        settingsWindow->setEngineNote([this](const Settings::Spec &spec) { return settingsEngineNote(spec); });
        // D-275 Task 17: command chips read the published state; with no
        // model the engine pages offer the window's own Open action.
        settingsWindow->setEngineState([this] { return publishedValues(); });
        // D-275 Task 28: "Open in Editor" puts the commands in a new untitled script.
        settingsWindow->setEngineExport([this](const QString &text) {
            buildEditorWorkspace();
            selectWorkspace(Workspace::Editor,WorkspaceReason::User);
            if(editorWorkspace) editorWorkspace->newDocument(text,true);
        });
        settingsWindow->setEngineModel(
            [this] { return engine && engine->haveState && engine->stateValues.value("model_present").toBool(); },
            [this] { if(auto *open=findChild<QAction *>("openModelAction")) open->trigger(); });
        settingsWindow->open(category);
        // D-275 Task 32: first open, build and show, budget 150 ms.
        settingsWindow->setProperty("settingsOpenMs",openClock.elapsed());
        return;
    }
    settingsWindow->open(category);
}

bool Shell::openSettingsLink(const QString &url)
{
    if(!url.startsWith("evolver-settings:",Qt::CaseInsensitive)) return false;
    const auto link=Settings::parseLink(url);
    if(!link.valid()) {
        // The scheme is ours alone: an unknown target never reaches the desktop.
        statusBar()->showMessage("No setting matches "+url,4000);
        return true;
    }
    showSettingsWindow(link.category);
    if(!link.key.isEmpty()) settingsWindow->showRow(link.key);
    return true;
}

void Shell::applySetting(const QString &key)
{
    applySettingValue(key,settingsStore->value(key),false);
}

// D-275 Task 22: preview applies a hover candidate and skips remembering it.
void Shell::applySettingValue(const QString &key,const QVariant &value,bool preview)
{
    if(key=="display/significantDigits") {
        NumberDisplay::setSessionDigits(value.toInt());
        if(engine && engine->haveState) renderState();
        updateWorkflow();
        if(energyTrace) energyTrace->refresh();
    } else if(key=="theme") {
        const int i=qMax(0,QStringList{"system","dark","light"}.indexOf(value.toString()));
        // D-252 S16: a live scheme change crossfades the whole window.
        Motion::crossfade(this,[this,i] {
            Theme::setOverride(i==0?std::nullopt:std::optional<Theme::Scheme>(i==1?Theme::Scheme::Dark:Theme::Scheme::Light));
            Theme::apply(*qApp);setProperty("themeScheme",i);
            if(browser)renderDesign();
            if(editorWorkspace)editorWorkspace->applyTheme(Theme::current());
        });
    } else if(key=="appearance/motion") {
        Motion::setMode(Motion::resolve(value.toString(),Motion::platformDefault()));
        MotionStyle::modeChanged();
    } else if(key=="console/autoFold") {
        // D-275 Task 11: the pages below write their key through the store and
        // are applied here; each setter stops when the value is unchanged.
        if(auto *view=dynamic_cast<Console::TranscriptView *>(transcript)) view->autoFold=value.toBool();
    } else if(key=="ide/minimap") {
        if(editorWorkspace && editorWorkspace->minimapShownSetting()!=value.toBool()) editorWorkspace->setMinimapShown(value.toBool());
    } else if(key=="ide/math") {
        if(editorWorkspace && editorWorkspace->mathModeKey()!=value.toString()) editorWorkspace->setMathMode(value.toString());
    } else if(key=="design/propertiesCollapsed") {
        if(propertiesCollapsed!=value.toBool()) setPropertiesCollapsed(value.toBool());
    } else if(key=="workspace/evolve/rail") {
        if(workspaceChrome && workspaceChrome->railEnabled()!=value.toBool()) workspaceChrome->setRailEnabled(value.toBool());
    } else if(key=="viewport/hudCollapsed") {
        if(viewport->hud) viewport->hud->setCollapsed(value.toBool());
    } else if(key=="tutorials/presentation") {
        if(tutorial) tutorial->setPresentation(value.toString());
    } else if(Settings::mirroredKeys().contains(key)) {
        // Task 10: the one place a presentation key reaches the viewport.
        auto p=viewport->presentation;
        if(Settings::applyPresentationValue(p,key,value)) viewport->setPresentation(p);
        // The Design ground grid never becomes the Evolver workspace default.
        const bool designGrid=key=="viewport/grid" && viewport->cameraMode==CameraMode::Local;
        if(!preview && settingsStore->value("viewport/remember").toBool() && !designGrid)
            Settings::remember(*settingsStore,key,value);
    }
}


void Shell::renderState()
{
    if(!inspectorControls.state) return;
    // D-152: replace the inspector at one published boundary. Avoid layout
    // work for intermediate rows that will immediately be removed/replaced.
    struct LayoutBatch {
        QLayout *layout; bool enabled;
        explicit LayoutBatch(QLayout *l):layout(l),enabled(l->isEnabled()){l->setEnabled(false);}
        ~LayoutBatch(){layout->setEnabled(enabled);}
    } batch(inspectorControls.state);
    struct ResponsiveState {
        QWidget *page;
        ~ResponsiveState(){Responsive::tame(page,page->parentWidget());}
    } responsiveState{inspectorControls.state->parentWidget()};
    Responsive::KeepTypedEdits keepEdits(inspectorControls.state->parentWidget(),
        engine && engine->haveState?QString::number(engine->stateGeneration):QString());
    // D-154: retain matching label rows instead of destroying and recreating
    // their widgets at every revision. Every displayed string is refreshed.
    struct Rows {
        // A removed section can still own widgets taken from its inner form.
        QHash<QString,QPair<QPointer<QWidget>,QPointer<QWidget>>> old;
        ~Rows(){for(const auto &r:old){delete r.first.data();delete r.second.data();}}
    } rows;
    auto *engineLabel=findChild<QLabel *>("engineLabel");
    auto collect=[&](QFormLayout *form) {
      while(form->rowCount()) {
        const auto r=form->takeRow(0);
        auto caption=r.labelItem?r.labelItem->widget():nullptr;
        auto field=r.fieldItem?r.fieldItem->widget():nullptr;
        const auto key=field?field->property("inspectorRowKey").toString():QString();
        if(field==energyTrace || field==engineLabel) field->hide();
        else if(!key.isEmpty()) rows.old.insert(key,{caption,field});
        else {delete caption;delete field;}
        delete r.labelItem;delete r.fieldItem;
      }
    };
    for(auto form:inspectorControls.state->parentWidget()->findChildren<QFormLayout *>())
        if(form->property("inspectorSectionForm").toBool()) collect(form);
    collect(inspectorControls.state);
    publishedParameters.clear();
    const bool have=engine && engine->haveState;
    // Capability filtering is one rule, applied to every registry-backed
    // control from the engine's own published capability map (phase 11).
    refreshActionAvailability();
    if(!have) {
        inspectorControls.state->addRow(engineLabel);
        engineLabel->show();
        inspectorControls.state->addRow(new QLabel("No engine state published yet"));
        return;
    }
    const auto values=engine->stateValues;
    const auto counts=values.value("counts").toObject();
    auto form=inspectorControls.state;
    auto row=[&rows,&form](const QString &caption,const QString &value,const char *name,bool numeric=true) {
        const QString key="label/"+(name?QString::fromLatin1(name):caption+"/"+form->parentWidget()->objectName());
        const auto previous=rows.old.take(key);
        auto label=qobject_cast<QLabel *>(previous.second);
        auto title=qobject_cast<QLabel *>(previous.first);
        if(!label){delete previous.second;label=new QLabel;}
        if(!title){delete previous.first;title=new QLabel(caption);}
        const auto shown=value.isEmpty()?QString("-"):value;
        if(numeric) {
            label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            // Critique F2: read at the display precision; tooltip and Copy stay exact.
            Responsive::exactText(label,shown,NumberDisplay::format(shown));
        } else {
            label->setText(shown);
            label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        }
        label->setProperty("inspectorRowKey",key);
        if(name) label->setObjectName(name);
        form->addRow(title,label);
    };
    auto section=[this,&rows](const QString &id,const QString &title,bool expanded=false) {
        const auto previous=rows.old.take(id);
        auto section=previous.second.data();
        if(!section) {
            section=new QWidget;
            section->setProperty("inspectorRowKey",id);
            auto layout=new QVBoxLayout(section);
            layout->setContentsMargins(0,2,0,0);
            layout->setSpacing(3);
            auto toggle=new QToolButton(section);
            toggle->setObjectName(id+"Toggle");
            // FIX-068: every Body N toggle shares one help entry.
            if(id.startsWith("inspectorBody"))toggle->setProperty(Help::HelpObjectProperty,"inspectorBodyToggle");
            toggle->setProperty("inspectorSection",true);
            toggle->setText(title);
            toggle->setAccessibleName(title);
            toggle->setAutoRaise(true);
            toggle->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            toggle->setCheckable(true);
            toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            layout->addWidget(toggle);
            auto body=new QWidget(section);
            body->setObjectName(id+"Values");
            auto fields=new QFormLayout(body);
            fields->setObjectName("inspectorSectionForm");
            fields->setProperty("inspectorSectionForm",true);
            fields->setProperty("compactNumericRows",true);
            fields->setContentsMargins(8,0,0,2);
            fields->setVerticalSpacing(4);
            layout->addWidget(body);
            connect(toggle,&QToolButton::toggled,body,[toggle,body](bool open) {
                body->setVisible(open);
                toggle->setArrowType(open?Qt::DownArrow:Qt::RightArrow);
            });
            toggle->setChecked(expanded);
            body->setVisible(expanded);
            toggle->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);
        }
        inspectorControls.state->addRow(section);
        return section->findChild<QFormLayout *>("inspectorSectionForm");
    };
    auto engineDetails=[&] {
        form=section("inspectorEngineDetails","Engine details");
        form->addRow(engineLabel);
        engineLabel->show();
        row("State:",engine->stateName,"stateName",false);
        row("Generation / revision:",QString::number(engine->stateGeneration)+" / "+
            QString::number(engine->stateRevision),"stateRevision");
        row("Real format:",engine->stateFormat.value("kind").toString()+", "+
            engine->stateFormat.value("decimal_digits").toString()+" digits","stateRealFormat",false);
    };
    if(!values.value("model_present").toBool()) {
        row("Model:","none loaded","stateModel",false);
        engineDetails();
        return;
    }

    row("Total energy:",values.value("total_energy").toString(),"stateEnergy");
    const auto bodies=values.value("bodies").toArray();
    const auto firstBody=bodies.isEmpty()?QJsonObject():bodies.first().toObject();
    if(firstBody.value("fixed_volume").toBool()) {
        // Preserve the existing Inspector residual calculation and precision.
        const auto residual=firstBody.value("volume").toString().toDouble()-
            firstBody.value("target_volume").toString().toDouble();
        row("Volume residual:",QString::number(residual,'g',17),"stateBodyResidual");
    }
    inspectorControls.state->addRow(energyTrace);
    energyTrace->show();
    row("Total area:",values.value("total_area").toString(),"stateArea");
    row("Scale:",values.value("scale").toString(),"stateScale");
    {
        // Critique F10: a stale value offers the explicit Recalculate action
        // (registry evolve.recalc, a user command in History) instead of
        // naming the commands to type. Nothing is recalculated on its own.
        const bool stale=values.value("values_stale").toBool();
        row(QStringLiteral("Values:"),
            stale?QString("may be out of date"):QString("up to date"),"stateStale",false);
        if(stale) {
            const QString key="button/stateRecalculate";
            auto previous=rows.old.take(key);
            delete previous.first;
            auto button=qobject_cast<QPushButton *>(previous.second);
            if(!button) {
                delete previous.second;
                button=new QPushButton("Recalculate");
                button->setObjectName("stateRecalculate");
                button->setToolTip("Recalculate energy and constraints (recalc)");
                Theme::setRole(button,"command","refresh-cw");
                connect(button,&QPushButton::clicked,this,[this] { runAction("evolve.recalc",{},"Inspector"); });
            }
            button->setProperty("inspectorRowKey",key);
            form->addRow(QString(),button);
        }
    }
    for(int i=0;i<bodies.size() && i<8;++i) {
        const auto b=bodies.at(i).toObject();
        const auto ordinal=b.value("ordinal").toString();
        form=section("inspectorBody"+ordinal,"Body "+ordinal,i==0);
        row("Volume:",b.value("volume").toString(),i?nullptr:"stateBodyVolume");
        row("Pressure:",b.value("pressure").toString(),i?nullptr:"stateBodyPressure");
        if(b.value("fixed_volume").toBool()) {
            // The one editable body property this phase needs: its volume
            // target. Committing an unedited field sends nothing, exactly as
            // the parameter fields do, so a display value can never be
            // written back as if the user had typed it.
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
                field->setModified(false);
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
            field->setAlignment(Qt::AlignRight);
            form->addRow(pending?"* Target volume:":"Target volume:",field);
            if(i) {
                const auto residual=b.value("volume").toString().toDouble()-published.toDouble();
                row("Volume residual:",QString::number(residual,'g',17),nullptr);
            }
        }
    }
    form=section("inspectorTopology","Model and topology");
    row("Representation:",values.value("representation").toString(),"stateRepresentation",false);
    row("Model type:",values.value("model_type").toString(),"stateModelType",false);
    row("Space dimension:",values.value("space_dimension").toString(),"stateSpaceDimension");
    if(values.contains("surface_dimension"))
        row("Surface dimension:",values.value("surface_dimension").toString(),"stateSurfaceDimension");
    row("Vertices:",counts.value("vertices").toString(),"stateVertices");
    row("Edges:",counts.value("edges").toString(),"stateEdges");
    row("Facets:",counts.value("facets").toString(),"stateFacets");
    row("Bodies:",counts.value("bodies").toString(),"stateBodies");
    row("Facetedges:",counts.value("facetedges").toString(),"stateFacetedges");
    const auto parameters=values.value("parameters").toArray();
    if(!parameters.isEmpty()) form=section("inspectorParameters","Parameters");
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
            field->setModified(false);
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
        if(parameter.value("type").toString()!="string") field->setAlignment(Qt::AlignRight);
        form->addRow((pending?"* ":"")+name+
            (parameter.value("optimizing").toBool()?" (optimizing):":":"),field);
    }
    const auto quantities=values.value("quantities").toArray();
    if(!quantities.isEmpty()) form=section("inspectorQuantities","Quantities");
    for(int i=0;i<quantities.size() && i<8;++i) {
        const auto q=quantities.at(i).toObject();
        row("Quantity "+q.value("name").toString()+" ("+q.value("kind").toString()+"):",
            q.value("value").toString(),i?nullptr:"stateQuantityValue");
    }
    engineDetails();
    if(values.value("detail_truncated").toBool())
        row("Detail lists:","truncated to fit one control frame","stateTruncated",false);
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
    // Critique F2: the chip reads at the display precision; its tooltip and
    // exactText keep the published decimal.
    if(energyLabel) energyLabel->setProperty("exactText","Energy "+values.value("total_energy").toString());
    publish(energyLabel,"Energy "+NumberDisplay::format(values.value("total_energy").toString()));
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
    if(!engine || (modelHistory && modelHistory->holdingFrame())) return;
    // E2: the main view and the Editor preview show one picture. Whatever
    // removes it from one removes it from both.
    auto invalidate=[this](const QString &why) {
        viewport->clearSnapshot(why);
        if(editorPreview) editorPreview->clearSnapshot(why);
        shownPicture=PictureIdentity();
    };
    if(!engine->haveGeometry) {
        invalidate("No model geometry published yet");
        geometryShown=0; geometryGenerationShown=0;
        return;
    }
    if(engine->geometrySnapshot==geometryShown &&
       engine->geometryGeneration==geometryGenerationShown) return;
    // A rejected snapshot counts as handled, so it is reported once rather
    // than decoded again at every later boundary.
    geometryShown=engine->geometrySnapshot;
    geometryGenerationShown=engine->geometryGeneration;
    if(engine->geometryEncoding!="evolver-primitives-v2" && engine->geometryEncoding!="evolver-primitives-v3") {
        invalidate("Unsupported geometry encoding "+engine->geometryEncoding);
        return;
    }
    const auto snapshot=Snapshot::decode(engine->geometryBytes,engine->geometryManifest);
    if(!snapshot.valid) {
        // A snapshot the client cannot read is reported, never half-drawn.
        transcript->appendPlainText("[Geometry snapshot rejected: "+snapshot.error+"]");
        invalidate("Snapshot rejected: "+snapshot.error);
        return;
    }
    // D-204: a live frame is drawn like any snapshot; selections still
    // reconfirm against the engine, so it only changes the label.
    viewport->liveFrame=engine->geometryProvisional;
    viewport->setSnapshot(snapshot,engine->geometryGeneration);
    // D-238 Task 29: the Editor's preview draws the same snapshot through
    // the same camera; it never commits one.
    // T2: the preview labels a provisional frame as the main view does.
    if(editorPreview) { editorPreview->liveFrame=engine->geometryProvisional;
        editorPreview->camera=viewport->camera; editorPreview->setSnapshot(snapshot,engine->geometryGeneration); }
    // T4 (FIX-091): the picture belongs to the state it was captured against.
    shownPicture=engine->publishedPicture();
    reviewPicture();
}

// D-301: a mesh over the snapshot ceiling arrives simplified. Once the camera
// rests, ask for the real facets where it looks. The engine answers with the
// same surface, so nothing is computed and nothing reaches the console.
void Shell::requestDetail()
{
    if(!engine || engine->failed || engine->finished || viewport->liveFrame ||
        viewport->cameraMode==CameraMode::Local || (modelHistory && modelHistory->holdingFrame())) return;
    const auto &scene=viewport->snapshot();
    if(!scene.simplified) return;
    if(!engine->ready || engine->busy() || engine->readPending() || viewport->previewing) {
        detailTimer->start(); return;
    }
    const auto view=viewport->projectionMatrix()*viewport->camera.modelView();
    const auto source=scene.sourceFacets+scene.sourceEdges;
    if(view==detailView && detailGeneration==viewport->shownGeneration() && detailSource==source) return;
    const auto planes=DetailRegion::wanted(scene,view);
    // Only a view that asked is served. A view that needed nothing may still
    // receive the picture an earlier view asked for, and must then ask.
    if(!planes) return;
    if(!engine->queryDetail(*planes)) {detailTimer->start(); return;}
    detailView=view; detailGeneration=viewport->shownGeneration(); detailSource=source;
}

// The GUI is a display device, so it asks the engine to publish a display once
// a model exists. This is an ordinary toggle command at a ready boundary, not
// a poll, and it is echoed so the user sees exactly what was sent.
void Shell::requestDisplay()
{
    if(!engine || !autoDisplay || displayRequested || !engine->ready || agentDraining) return;
    if(!engine->stateValues.value("model_present").toBool()) return;
    displayRequested=true;
    if(!dispatchInput("autodisplay on","System",CommandHistory::Kind::Display)) displayRequested=false;
}

void Shell::resetLayout()
{
    if (designMode) {
        appSettings().remove("layout/design");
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
        keepMakerColumn();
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

void Shell::traceLifecycle(const QString &event)
{
    lifecycleTrace.append(QString::number(engineSession)+" "+event);
    if(lifecycleTrace.size()>400) lifecycleTrace.remove(0,lifecycleTrace.size()-400);
}

Engine *Shell::replaceEngine(const QStringList &options,const QString &model,
                             const QString &executable,const QString &directory)
{
    if(modelHistory && !modelHistory->prepareRestart(model)) {
        notify("Restart refused. The saved History state changed or is unavailable. "
               "Save a snapshot of the current surface before restarting.",10000);
        return nullptr;
    }
    auto old=engine;
    auto next=new Engine(this);
    next->options=options;
    attachEngine(next);
    if(old && old!=next) old->deleteLater();
    noteModelLoaded(model,-1,true);
    next->launch(executable,model,directory);
    return next;
}

void Shell::attachEngine(Engine *controller)
{
    // Verify routes compare exact pixels of the model alone; main.cpp turns
    // the default off for them.
    controller->constraintsByDefault=settingsStore->value("viewport/constraintSurfaces").toBool()
                                     && !property("constraintDefaultOff").toBool();
    controller->geometryMiB=EVG_GEOMETRY_MIB_MAX;
    checkpointEngineId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    energyTrace->clear();
    automation.reset();
    QTimer::singleShot(0,this,[this] { configureAutomation(); });
    finishFluidSweep("engine replaced");
    Critical::engineFinished(*this,"engine replaced");   // D-243
    meshTargetFinished(*this,"engine replaced");
    // D-244 stage 5: a request made on the old engine ends here.
    if(handoff.pending()) cancelHandoff(QStringLiteral("The engine restarted before the load finished."));
    // Generation numbers are local to a process. An equal number in the new
    // session cannot establish that the configured sweep's model is loaded.
    loadedDesignHash.clear();loadedDesignGeneration=0;
    ghostCandidatePath.clear();ghostCandidateGeneration=0;ghostCheckedGeneration=0;ghostFileDesignHash.clear();ghostFileHeader.clear();
    if(engine) {
        // A planned answer belongs to the old engine, even if the new one
        // asks an identically worded question.
        promptPlan.clear();
        promptPlanName.clear();
        finishHistory("interrupted",QString());
        // FIX-079 (I3): every operation the old engine owned ends here, once,
        // before the new session can complete or answer it. A held Stop was
        // for the old command; delivered later it would cancel the new one.
        stopRequest=false;
        if(programRunner) programRunner->engineEnded("the engine was replaced");
        finishVertexInspection("interrupted");
        finishFluidResults("interrupted");
        // An attached workspace's command or query on the old engine ends
        // here, once, before any state of the new engine is visible.
        if(agentEngineReplaced) agentEngineReplaced();
        // A replaced engine is deleted later; its callbacks capture this shell,
        // so detach them all rather than leave one able to fire during teardown.
        if(engine!=controller) engine->detachObservers();
        traceLifecycle("detach");
    }
    engine=controller;
    const quint64 session=++engineSession;
    traceLifecycle("attach");
    if(modelHistory) modelHistory->reset();
    refreshEngineChip();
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
    elementQueue.clear(); elementQueryInFlight=false; elementQueryRequest=0; elementPagesApplied=0; elementReadGeneration=0;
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
    // Camera navigation is the viewer's own and sends nothing (see
    // Viewport::commitCamera); dispatchInput syncs the engine's view_matrix
    // only in front of a command that reads it.
    viewport->navigationStatus=[this](const QString &text) {statusLine(text);};
    if(!detailTimer) {
        detailTimer=new QTimer(this); detailTimer->setSingleShot(true); detailTimer->setInterval(250);
        connect(detailTimer,&QTimer::timeout,this,&Shell::requestDetail);
    }
    viewport->cameraChanged=[this] {
        if(viewport->cameraMode==CameraMode::Local)
            statusLine("Design view: the camera stays in Design",3000);
        else if(viewport->snapshot().simplified && !viewport->liveFrame) detailTimer->start();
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
        // The user's change request (2026-12-11): no blank line under the last
        // output when scrolled to the end. A final newline is held back and
        // written when more text arrives; a note appended in between starts
        // its own line anyway, so the held newline is what separates them.
        const QLatin1Char lineEnd(char(10));
        if(transcript->property("consoleHeldNewline").toBool() && !text.isEmpty()) text.prepend(lineEnd);
        const bool hold=text.endsWith(lineEnd);
        if(hold) text.chop(1);
        transcript->setProperty("consoleHeldNewline",hold);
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
        // The view tracks whether the reader is at the end from their own
        // scrolling; the range can lag the text after a hide or show.
        auto *view=dynamic_cast<Console::TranscriptView *>(transcript);
        const bool follow=replace || (view ? view->followTail : bar->value()>=bar->maximum());
        if(view) view->followTail=follow;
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
    engine->numericalStateReceived=[this](QJsonObject state,QString error) {
        if(agentNumericalState) agentNumericalState(state,error);
    };
    engine->printed=[this](const QString &text) { receiveSweepOutput(text);Critical::engineOutput(*this,text);if(outputTap) outputTap(text);if(agentPrinted) agentPrinted(text); };
    engine->status=[this](const QString &text) {
        REFRESH_PROBE("engine status");
        if(modelHistory && (!engine->inputContext().isEmpty() || engine->failed || engine->finished))
            modelHistory->resumeUpdates();
        if(engine->failed || engine->finished) {
            finishHistory("interrupted",QString());
            stopRequest=false;   // FIX-079: nothing is left to stop
            if(programRunner) programRunner->engineEnded("the engine stopped");
        }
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
        if(engine->failed || engine->finished) meshTargetFinished(*this,"error");
        updateWorkflow();
        if(ribbon||findChild<QPushButton *>("fluidResultsUpdate")) {
            refreshDesignPanels();
        }
        observeHandoff();   // D-244 stage 5
    };
    engine->commandFinished=[this,session](const QString &outcome,const QString &at) {
        REFRESH_PROBE("engine commandFinished");
        reviewPicture();   // T4 (FIX-091): the boundary published its picture, or none
        traceLifecycle("finished "+outcome);
        ReportLog::command(outcome=="ok");
        const bool display=!historyPending.isEmpty() &&
            historyRecords.at(historyPending.first()).kind==CommandHistory::Kind::Display;
        const auto settling=historyPending;
        // S1: Engine wrote this execution's completion line just before this
        // call (engine.cpp command_finished), so it is the last block. The
        // protocol event closes the group's card; the text only locates it.
        if(auto *cards=dynamic_cast<Console::TranscriptView *>(transcript); cards && !historyPending.isEmpty()) {
            const auto last=transcript->document()->lastBlock();
            if(last.text().startsWith(QLatin1String("[execution ")))
                cards->markEnd(last,historyRecords.at(historyPending.first()).group,outcome);
        }
        finishHistory(outcome,at);
        settleFluidResults(settling);   // FIX-083, before any early return
        // D-275 Task 17: engine rows enable again and drop "Engine busy" once
        // the command ends, after the engine has cleared its busy flag.
        if(settingsWindow && settingsWindow->isVisible())
            QTimer::singleShot(0,this,[this] { if(settingsWindow) settingsWindow->refresh(); });
        auto pump=[this,session] {
            if(!currentEngineSession(session)) return;
            // The state came before the engine was ready, so the request made
            // for it can have been refused (FIX-180).
            requestDisplay();
            pumpElementQueries();refreshConstraintView(*this);
        };
        if(display) {
            // FIX-144, FIX-233: it settles nobody's request, but pages drawn
            // while it held the engine still say so.
            Critical::engineIdle(*this);
            meshTargetStateChanged(*this);
            QTimer::singleShot(0,this,pump);
            return;
        }
        if(outcome=="error" && errorBanner && !lastDispatched.isEmpty())   // D-252 S9
            errorBanner->showError(lastDispatched,lastErrorDiagnostic,
                fixGuide(settling.contains(modelLoadRecord)?"load-error":"engine-error",lastErrorDiagnostic));
        if(agentCommandActive) *agentCommandActive=false;
        if(agentCommandFinished) agentCommandFinished(outcome);
        if(tutorial) tutorial->commandFinished(outcome);
        makerCommandFinished(outcome);
        observeDatafileLoad();
        renderModelTree();
        consoleCommandFinished();
        finishVertexInspection(outcome);
        finishFluidResults(outcome);
        finishFluidSweep(outcome);
        Critical::engineFinished(*this,outcome);   // D-243: Stability panel and Convergence monitor
        meshTargetFinished(*this,outcome,settling.size()==1&&HistoryPolicy::resultsNeutral(historyRecords.at(settling.first()),true));   // SE-FIT C1, C5
        // V13: a program Run learns its outcome from the same record.
        if(programRunner) programRunner->commandFinished(outcome,at);   // D-238 Task 30
        // D-238 Task 27: an Editor Apply or script read may be waiting for this end.
        if(editorWorkspace) editorWorkspace->sessionChanged();
        observeHandoff();   // D-244 stage 5: the load's own outcome
        // A boundary snapshot arrives before the engine is ready again, so a
        // query queued while it was busy gets its turn here.
        QTimer::singleShot(0,this,pump);
    };
    engine->diagnostic=[this](const Engine::Diagnostic &item) {
        ReportLog::diagnostic(item.severity,item.code);
        if(item.severity=="error" && lastErrorDiagnostic.isEmpty()) lastErrorDiagnostic=item.text.trimmed();
        if(item.severity=="warning") offerWarningGuide(item.code,item.text.trimmed());
        observeCheckpointDiagnostic(item.severity,item.text,item.execution);   // FIX-080
        if(programRunner) programRunner->engineDiagnostic(item);
        // D-238 Task 24: the Editor lists them for the document they name.
        if(editorWorkspace) editorWorkspace->sessionDiagnostic(item.severity,item.code,item.text,item.sourceFile,item.line);
    };
    engine->exited=[this](int code) {
        if(code && !exitConfirmed && !closingEngine && engine)
            ReportLog::engineStopped(engine->hasExited()?engine->exitCode():code);
        traceLifecycle("exited "+QString::number(code));
        if(!isVisible()) return; if(closingEngine) close();
    };
    engine->bindingPageReceived=[this](const QJsonObject &page) { receiveBindingPage(page); };
    engine->stateChanged=[this,session] {
        REFRESH_PROBE("engine stateChanged");
        traceLifecycle("state "+QString::number(engine->stateGeneration)+"/"+QString::number(engine->stateRevision)+
                       " "+engine->stateName);
        if(tutorial) tutorial->stateChanged();   // a prediction compares published values
        refreshEngineChip();
        refreshConsoleVocabulary();
        retireFluidResults();
        Critical::engineStateChanged(*this);   // D-243
        meshTargetStateChanged(*this);
        if(geometryGenerationShown && geometryGenerationShown!=engine->stateGeneration &&
           !(modelHistory && modelHistory->holdingFrame())) {
            viewport->clearSnapshot("Model reloaded; waiting for its geometry");
            if(editorPreview) editorPreview->clearSnapshot("Waiting for model geometry");
        }
        observeDatafileLoad();
        energyTrace->observe(*engine);
        renderState();
        renderModelTree();
        // One plot sample per published boundary, then the panel is refreshed
        // from the published solver block. Neither asks the engine anything.
        sampleSolverHistory();
        // D-275 Task 13: Engine row baseline at load, and their history.
        if(engine->haveState) settingsStore->observeEngineState(engine->stateValues,engine->session+"/"+QString::number(engine->stateGeneration));
        if(settingsWindow) settingsWindow->refresh();
        refreshRestartPending();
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
        // Like geometry, the display block can replace the viewport camera.
        if(!modelHistory || !modelHistory->holdingFrame()) renderDisplay();
        // D-154: updateWorkflow below refreshes Files and Checkpoints from
        // this same published boundary; avoid doing each refresh twice.
        // 21ae: the published working directory and the model's presence.
        renderSession();
        refreshDesignGhosts();
        updateWorkflow();
        if(editorWorkspace) editorWorkspace->sessionChanged();   // D-238 Task 27 (IDE-6)
        observeHandoff();   // D-244 stage 5: the state the load published
        if(agentStateChanged) agentStateChanged();
        if(exportStateChanged) exportStateChanged();   // SE-FIT E1 (D-EXP-2)
        QTimer::singleShot(0,this,[this,session] { if(currentEngineSession(session)) requestDisplay(); });
    };
    engine->executionStarted=[this] {
        REFRESH_PROBE("engine executionStarted");
        traceLifecycle("started");
        for(int id:historyPending) historyRecords[id].execution=engine->executionId();
        historyRunTimer.start();
        if(settingsWindow && settingsWindow->isVisible()) settingsWindow->refresh();   // D-275 Task 17: "Engine busy"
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
            // T1 step 3: a read already in flight (an Inspector page, an
            // Editor binding page or an agent read) is named as the reason.
            if(!engine->queryState()) transcript->appendPlainText(engine->readPending()?
                "[State query waits for the engine read already in flight; try again when it settles]":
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
            auto acceleration=view->addAction("Acceleration field...",QKeySequence("Ctrl+Shift+G"),this,
                [this]{ Fluid::showField(*this); });
            acceleration->setObjectName("actionAccelerationField");
            acceleration->setIconText("Acceleration");
            findChild<QToolBar *>("workflow")->addAction(acceleration);
            view->addMenu(findChild<QToolButton *>("sectionHudButton")->menu());
            auto fit=view->addAction("&Fit model",QKeySequence("Ctrl+F"),this,[this] {
                if(!viewport->fit()&&viewport->cameraMode==CameraMode::Engine) transcript->appendPlainText(
                    "[Fit needs a published snapshot and a ready boundary]");
            });
            fit->setObjectName("fitViewAction");
            auto standards=view->addMenu("Standard views");standards->setObjectName("standardViewsMenu");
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
            viewport->addAction(saveView);   // as the standard views: a tutorial can ring the viewport for it
            saveView->setProperty("navigationId","viewport.save_view");
            auto saved=view->addMenu("Go to saved view");saved->setObjectName("namedViewsMenu");
            connect(saved,&QMenu::aboutToShow,this,[this,saved] {
                saved->clear();for(const auto &v:viewport->presentation.views) Theme::themed(saved->addAction(v.name,this,[this,v]{viewport->restoreView(v);}),"signpost");
                if(saved->isEmpty()){auto empty=saved->addAction("No saved views");empty->setEnabled(false);}
            });
            auto perspective=viewport->navigationActions[8];perspective->setCheckable(true);perspective->setChecked(viewport->presentation.perspective);view->addAction(perspective);
            auto presets=view->addMenu("Mouse preset");presets->setObjectName("mousePresetMenu");
            const QStringList presetNames={"Evolver","Fusion 360","ANSYS"};
            // D-275 Task 10: bound to viewport/mousePreset and viewport/animateViews.
            auto presetGroup=new QActionGroup(presets);
            const QStringList presetValues={"evolver","fusion","ansys"};
            for(int i=0;i<3;++i) {
                auto item=presets->addAction(presetNames[i]);item->setCheckable(true);item->setObjectName(QString("navigationPreset%1").arg(i));
                item->setProperty("navigationId",QString("viewport.preset%1").arg(i));
                item->setData(presetValues[i]);presetGroup->addAction(item);
            }
            Settings::bind(presetGroup,"viewport/mousePreset",*settingsStore);
            auto animate=view->addAction("Animate view changes");animate->setCheckable(true);animate->setObjectName("animateViewAction");
            viewport->addAction(animate);   // let the coach point to the viewport, as for Save view
            animate->setProperty("navigationId","viewport.animate");
            Settings::bind(animate,"viewport/animateViews",*settingsStore);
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
            if(!relaunchRequested && !restartRequested) { transcript->appendPlainText("[This window cannot start an engine]"); return; }
            // Startup settings waiting for a restart apply now (FIX-330).
            QString why;
            const auto options=pendingStartupOptions(*this,&why);
            if(!why.isEmpty()) {
                transcript->appendPlainText("[The engine was not restarted. "+why+"]");
                showPendingStartupOptions();
                return;
            }
            // A live engine is replaced like Startup options does; its
            // in-memory surface is lost, so ask first.
            if(!engine->failed && !engine->finished && QMessageBox::question(this,"Restart engine",
                   "The engine is running. Restart it? The current surface and any unsaved engine state are lost.",
                   QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            if(!SavePrompt::surface(*this)) return;
            // Restart reloads the model open before it.
            if(relaunchRequested) {
                transcript->appendPlainText("[Restarting the engine with "+
                    (loadedModelPath.isEmpty()?QString("no model"):QFileInfo(loadedModelPath).fileName())+"]");
                const auto *previous=engine;
                relaunchRequested(options,loadedModelPath);
                if(engine!=previous) syncStartupSettings(settingsStore,options);
            } else {
                transcript->appendPlainText("[Restarting the engine]");
                restartRequested();
            }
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
        addPageSettingsButtons();   // D-275 Task 23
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
        // D-297 Task 18: the card's quick guide and tutorials. It closes first, so focus is back on its control.
        controlHelp->onLearn=[this](const QString &id) {
            if(auto card=controlHelp->card()) card->dismiss();
            showLearn({},id);
        };
        // D-258 Task 10: Report broken writes a user entry to the fix ledger.
        controlHelp->onReportBroken=[this](const QString &id) {
            const auto *entry=Help::find(id);
            if(auto card=controlHelp->card()) card->dismiss();
            QString path;
            const QString fix=reportBroken(this,id,entry?entry->title:id,&path);
            if(!fix.isEmpty()) statusBar()->showMessage("Recorded "+fix+" in "+QDir::toNativeSeparators(path),8000);
        };
        // D-275 Task 24: a bound control's menu adds Show in Settings and Reset.
        controlHelp->extends=[this](QWidget *w) { return !settingKeyOf(w).isEmpty(); };
        controlHelp->addItems=[this](QMenu *menu,QWidget *w) { addSettingMenuItems(menu,settingKeyOf(w)); };
        // D-275 Task 30: card links and the manual button; evolver-settings: stays in the app.
        controlHelp->openUrl=[this](const QString &url) { return openSettingsLink(url) || openLearnLink(url) || QDesktopServices::openUrl(QUrl(url)); };
        qApp->installEventFilter(controlHelp);
        Assist::AgentOverlay::Host overlayHost;
        overlayHost.window=this;
        overlayHost.workspace=controlHelp->workspace;
        overlayHost.featureRect=[this](const QString &name) { return tutorialFeatureRect(name); };
        overlayHost.editor=[this]() -> Ide::FeEditor * { return editorWorkspace?editorWorkspace->currentEditor():nullptr; };
        agentOverlay=new Assist::AgentOverlay(overlayHost);
        // Critique F8: Preferences is an Edit submenu, as on Windows; Edit
        // exists from the start (Design adds its Undo and Redo to it).
        QMenu *editMenu=nullptr;
        for(auto a:menuBar()->actions())
            if(a->menu() && QString(a->text()).remove('&')=="Edit") editMenu=a->menu();
        if(!editMenu) editMenu=menuBar()->addMenu("Ed&it");   // QA-016: Alt+E is Evolve
        editMenu->setObjectName("editMenu");
        auto preferences=editMenu->addMenu("&Preferences");
        preferences->setObjectName("preferencesMenu");
        // D-275 Task 9: each submenu binds its action group to a registry key;
        // Shell::applySetting runs the side effects when the store changes.
        // D-275 Task 14: Settings… opens the one Settings window of this Shell.
        auto settingsAction=preferences->addAction("Settings…");
        settingsAction->setObjectName("settingsWindowAction");
        settingsAction->setShortcut(QKeySequence(Qt::CTRL|Qt::Key_Comma));
        settingsAction->setShortcutContext(Qt::ApplicationShortcut);
        settingsAction->setToolTip("Every setting in one window");
        connect(settingsAction,&QAction::triggered,this,[this] { showSettingsWindow(); });
        preferences->addSeparator();
        // Critique F2: the display precision of published numbers.
        auto digitsMenu=preferences->addMenu("Number &display");
        digitsMenu->setObjectName("numberDisplayMenu");
        auto digitsGroup=new QActionGroup(digitsMenu);
        digitsGroup->setExclusive(true);
        for(int digits:{6,10,0}) {
            auto a=digitsMenu->addAction(digits?QString("%1 significant digits").arg(digits):QString("All published digits"));
            a->setObjectName(QString("numberDisplay%1").arg(digits));
            a->setCheckable(true);
            a->setData(QString::number(digits));
            digitsGroup->addAction(a);
        }
        Settings::bind(digitsGroup,"display/significantDigits",*settingsStore);
        auto automationAction=preferences->addAction("Automation…");
        automationAction->setObjectName("automation.preferences");
        registryActions.insert("automation.preferences",automationAction);
        connect(automationAction,&QAction::triggered,this,[this] { showAutomationPreferences(); });
        auto startIn=preferences->addMenu("Start in");
        startIn->setObjectName("startInMenu");
        auto startGroup=new QActionGroup(startIn);
        startGroup->setExclusive(true);
        for(const auto &[label,value]:{std::pair{QString("Design"),QString("design")},std::pair{QString("Explore / Evolve"),QString("explore")}}) {
            auto a=startIn->addAction(label);
            a->setCheckable(true);
            a->setData(value);
            startGroup->addAction(a);
        }
        Settings::bind(startGroup,"startup/workspace",*settingsStore);
        auto themes=preferences->addMenu("Theme");themes->setObjectName("themeMenu");
        const QStringList schemes={"System","Dark","Light"},schemeValues={"system","dark","light"};
        setProperty("themeScheme",qMax(0,schemeValues.indexOf(settingsStore->value("theme").toString())));
        auto themeGroup=new QActionGroup(themes);
        themeGroup->setExclusive(true);
        for(int i=0;i<schemes.size();++i) {
            auto a=themes->addAction(schemes[i]);a->setCheckable(true);a->setObjectName("themeScheme"+QString::number(i));
            a->setData(schemeValues[i]);
            themeGroup->addAction(a);
        }
        Settings::bind(themeGroup,"theme",*settingsStore);
        // D-252: Preferences > Appearance, the interface motion setting.
        auto appearance=preferences->addAction("Appearance…");
        appearance->setObjectName("appearancePreferencesAction");
        appearance->setToolTip("Interface motion: Full, Reduced or Off");
        connect(appearance,&QAction::triggered,this,[this] { editAppearance(this,settingsStore); });
        // VP5: preserve every operation and use the same actions in menus.
        // D-253 roles for Evolve's two session toolbars: the model's work on
        // the left (Workflow), window and engine housekeeping right-aligned
        // (Workspace). Each operation keeps its own icon; none is shared with
        // another control in the row.
        struct ChromeStyle { QString icon, role; bool labelled; };
        const QHash<QString,ChromeStyle> chrome={
            {"openModelAction",{"folder-open","help",false}},{"saveSnapshotAction",{"save","help",false}},
            {"stepAction",{"step-forward","command",true}},{"runAction",{"play","primary",true}},
            {"modelUndo",{"ev-undo","command",true}},
            // Critique F15: Stop and Force terminate carry their names; an
            // empty square read as a checkbox.
            {"stopAction",{"square","command",true}},{"forceTerminateAction",{"octagon-x","caution",true}},
            {"refineAction",{"ev-mesh","command",true}},
            {"actionAccelerationField",{"ev-gravity","help",true}},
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
            Theme::setOverflow(bar,"More toolbar actions");
            for(auto a:bar->actions()) {
                auto button=qobject_cast<QToolButton *>(bar->widgetForAction(a));
                if(!button || a->isSeparator())continue;
                const ChromeStyle style=chrome.value(a->objectName(),{"settings-2","help",false});
                Theme::themed(a,style.icon);
                auto title=a->text().remove('&');
                // Force terminate keeps its own text: it says why it is disabled.
                if(a->objectName()!="forceTerminateAction") a->setToolTip(title+(a->shortcut().isEmpty()?QString():" ("+a->shortcut().toString()+")"));
                button->setAccessibleName(title);
                if(session) Theme::setToolbarRole(button,style.role,style.icon,style.labelled);
                // Critique F17: Restart engine is used rarely; red only when hot.
                if(session && a->objectName()=="restartEngineAction") Theme::setQuietCaution(button);
                // The Window menu already has its own Reset layout and Focus
                // console items; list each operation there once only.
                bool listed=false;
                if(windowPath)for(auto item:windowPath->actions())listed|=item->text().remove('&')==title;
                if(windowPath && !listed && a->objectName()!="modelUndo")windowPath->addAction(a);   // History has it
            }
        }
        if(auto tools=findChild<QToolBar *>("workspace")) {
            // Keep the original toolbar and its actions for saved layouts.
            const QList<QAction *> before=tools->actions();
            const QStringList order={"","focusConsoleAction","resetLayoutAction","",
                                     "refreshStateAction","startupOptionsAction","restartEngineAction"};
            QList<QAction *> rest;
            for(auto a:before)if(tools->widgetForAction(a)!=workspaceBar->liveModelWidget() && !a->isSeparator() && (a->objectName().isEmpty() || (!order.contains(a->objectName()) && a->objectName()!="actionSearchAction")))rest<<a;
            for(auto a:before)
                if(tools->widgetForAction(a)!=workspaceBar->liveModelWidget()) tools->removeAction(a);
            auto spacer=new QWidget(tools);
            spacer->setObjectName("workspaceToolbarSpacer");
            spacer->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
            tools->addWidget(spacer);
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
                if(a->objectName()=="restartEngineAction") Theme::setQuietCaution(button);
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
    MenuLayout::organize(menuBar());
    orderMenuBar();
    updateWorkflow();
}

// Critique F8: Windows menu order. Menus are found by title, so the order
// changes nothing but their place; a menu not named here keeps its relative
// place before Window and Help.
void Shell::orderMenuBar()
{
    static const QStringList order={"File","Edit","View","Model","Evolve","Mesh","Design",
                                    "Analysis","Scripts","Window","Help"};
    QHash<QString,QAction *> byTitle;
    QList<QAction *> others;
    for(auto a:menuBar()->actions()) {
        if(!a->menu()) continue;
        const QString title=QString(a->text()).remove('&');
        if(order.contains(title) && !byTitle.contains(title)) byTitle.insert(title,a);
        else others<<a;
    }
    QList<QAction *> wanted;
    for(const auto &title:order) {
        if(title=="Window") wanted<<others;
        if(auto a=byTitle.value(title)) wanted<<a;
    }
    if(!byTitle.contains("Window")) wanted<<others;
    if(menuBar()->actions()==wanted) return;
    for(auto a:wanted) menuBar()->removeAction(a);
    for(auto a:wanted) menuBar()->addAction(a);
}

void Shell::closeEvent(QCloseEvent *event)
{
    // 21ae: closing the window is File > Exit.  It asks before unsaved
    // documents are lost and ends the engine with its own quit; the window
    // closes when the engine has exited.
    if(!exitConfirmed || (engine && !engine->finished && !engine->failed)) {
        event->ignore(); requestExit(); return;
    }
    // I5 / FIX-092: an edit made after consent is asked about again; a
    // refused close keeps the window and its recovery marker.
    if(!exitConsentHolds()) { event->ignore(); return; }
    if(exitTimer) exitTimer->stop();
    if(exitPending || exitEnginePid) {
        exitPending=false;
        if(exitObserved) exitObserved(engine?engine->exitCode():-1,exitEnginePid);
        exitEnginePid=0;
    }
    // Retire only this window's marker on a clean exit.
    if(recoveryScanned) writeRecoveryRecord(true);
    if(makerDock) makerDock->dropKept();   // saved, or given up at Exit's question
    QMainWindow::closeEvent(event);
}
