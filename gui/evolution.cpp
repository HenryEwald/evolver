// Phase 13 - first-order evolution controls.
//
// Everything in this panel is a view of what the engine published plus a
// registry action sent through `Shell::dispatch`, the single dispatcher of
// D-031. Nothing here computes a solver value, decides when the surface has
// converged, or moves a setting the user did not ask for:
//
//  * the status column is the engine's own `solver` block (D-045), shown as
//    published, never recomputed;
//  * every button and box is one entry of the shared registry (D-038), so the
//    command it sends is the command the generated form and the action search
//    would send, and History records it;
//  * a field or box refreshed from a snapshot sends nothing, and committing a
//    field that still holds the published value sends nothing either, exactly
//    as the phase-07 parameter fields and the phase-12 edits behave;
//  * the convergence threshold is evaluated by the interpreter inside an
//    ordinary DO ... WHILE loop, so the GUI never schedules the solver;
//  * the plot draws samples already published at owner boundaries. Drawing it
//    asks the engine nothing (D-008 forbids a state-changing poll) and cannot
//    change a solver setting or an iteration count.
//
// Second-order and Hessian work is phase 16 and deliberately absent.
#include "shell.h"
#include "evolution.h"
#include "actions.h"
#include "engine.h"
#include "responsive.h"
#include "settings/enginesettings.h"
#include <QCheckBox>
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleValidator>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include "manualbrowser.h"
#include <QHBoxLayout>
#include <QUrl>
#include "theme.h"
#include <cmath>
#include <limits>
#include <QSet>
#include "feedback.h"

namespace {

// The published solver block, or an empty object when the engine has published
// none. Absent means unknown, never a default (D-045).
QJsonObject solverBlock(Engine *engine)
{
    if(!engine || !engine->haveState) return QJsonObject();
    return engine->stateValues.value("solver").toObject();
}
QString boolWord(const QJsonObject &solver,const char *key)
{
    const auto value=solver.value(QString::fromLatin1(key));
    if(value.isUndefined() || value.isNull()) return QString("unknown");
    return value.toBool()?QString("on"):QString("off");
}

}


// D-253: replace the manual link with a quiet help button.
static QToolButton *manualButton(const ActionSpec &spec)
{
    auto help=new QToolButton;
    help->setText("Manual");
    const QString url=Actions::manualUrl(spec,Actions::documentationRoot());
    help->setAccessibleName("Manual: "+spec.title);
    help->setToolTip("Manual: "+spec.title);
    help->setProperty("manualUrl",url);
    Theme::setRole(help,"help","book-open");
    QObject::connect(help,&QToolButton::clicked,help,[url] { ManualBrowser::open(QUrl(url)); });
    return help;
}
// A list-row command (with an optional published value beside it) and, on the
// line below as before D-253, its Manual help button, so the row is no wider
// than the command itself.
static QWidget *commandRow(QAbstractButton *button,const ActionSpec &spec,const QString &icon,QWidget *value=nullptr)
{
    auto row=new QWidget;
    auto column=new QVBoxLayout(row);column->setContentsMargins(0,0,0,0);column->setSpacing(2);
    auto line=new QHBoxLayout;line->setContentsMargins(0,0,0,0);line->setSpacing(6);
    Theme::setListRow(button,spec.icon.isEmpty()?icon:spec.icon);
    line->addWidget(button,1);
    if(value) line->addWidget(value);
    column->addLayout(line);
    column->addWidget(manualButton(spec),0,Qt::AlignLeft);
    return row;
}

// A command and its published value as a form row, so Responsive::tame can
// stack the value under the command in a narrow pane, then the Manual button.
static void formCommand(QFormLayout *form,QAbstractButton *button,const ActionSpec &spec,const QString &icon,QWidget *value)
{
    Theme::setListRow(button,spec.icon.isEmpty()?icon:spec.icon);
    form->addRow(button,value);
    auto help=new QWidget;auto line=new QHBoxLayout(help);line->setContentsMargins(0,0,0,0);
    line->addWidget(manualButton(spec));line->addStretch();
    form->addRow(help);
}

// 21au: the flow model switches in dock order.
static QStringList flowModelWords()
{
    return {"sobolev_mode","dirichlet_mode","deturck","zener_drag","pinning",
            "self_similar","ambient_pressure","volgrads_every","homothety"};
}

// 21av: numeric switches and extrapolation reports in dock order.
static QStringList numericActions()
{
    return {"numeric.estimate","numeric.post_project","numeric.normal_motion","numeric.old_area",
            "numeric.approx_curv","analysis.extrapolate","analysis.stability_test","analysis.utest"};
}

void Shell::buildEvolutionPanel()
{
    auto page=new QWidget;
    auto outer=new QVBoxLayout(page);
    auto runControls=new QWidget;
    auto runRow=new FlowLayout(runControls);runRow->setContentsMargins(0,0,0,0);
    auto count=new QSpinBox;count->setAlignment(Qt::AlignRight);count->setObjectName("solverRunCount");
    count->setRange(runCount->minimum(),runCount->maximum());count->setValue(runCount->value());
    count->setAccessibleName("Iterations");runRow->addWidget(count);
    connect(count,&QSpinBox::valueChanged,runCount,&QSpinBox::setValue);
    connect(runCount,&QSpinBox::valueChanged,count,&QSpinBox::setValue);
    for(const QString &name:{QString("runAction"),QString("stepAction"),QString("stopAction")}) {
        auto button=new QToolButton;button->setObjectName("solver_"+name);
        button->setDefaultAction(findChild<QAction *>(name));button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        Theme::setRole(button,"command");
        runRow->addWidget(button);
        if(name=="stopAction") { dockStop=button;button->hide(); }   // D-310: shown by presentRunControls
    }
    outer->addWidget(runControls);

    // ---- what the engine says ---------------------------------------------
    auto status=new QGroupBox("Published solver state");
    status->setObjectName("solverStatusGroup");
    auto statusForm=new QFormLayout(status);
    statusForm->setProperty("compactNumericRows",true);
    auto statusRow=[&](const QString &caption,const char *name,bool numeric=false) {
        auto label=new QLabel("-");
        label->setObjectName(name);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if(numeric) label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        statusForm->addRow(caption,label);
        return label;
    };
    statusRow("Scale mode:","solverScaleMode");
    statusRow("Scale:","solverScale",true);
    statusRow("Scale bound:","solverScaleLimit",true);
    statusRow("Motion multiplier:","solverScaleScale",true);
    statusRow("Conjugate gradient:","solverConjGradState");
    statusRow("Polak-Ribiere:","solverRibiereState");
    statusRow("Reject increases:","solverCheckIncreaseState");
    statusRow("Area normalization:","solverAreaNormState");
    statusRow("Jiggle:","solverJiggleState");
    statusRow("Runge-Kutta:","solverRungeKuttaState");
    statusRow("Diffusion:","solverDiffusionState");
    statusRow("Accumulated motion:","solverTotalTime",true);
    statusRow("Energy:","solverEnergy",true);
    statusRow("Volume residual:","solverResidual",true);
    status->setTitle(QString());
    auto publishedToggle=new QToolButton;publishedToggle->setObjectName("solverPublishedToggle");
    publishedToggle->setText("Published solver state");publishedToggle->setCheckable(true);
    publishedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);publishedToggle->setArrowType(Qt::RightArrow);
    outer->addWidget(publishedToggle);outer->addWidget(status);status->hide();
    connect(publishedToggle,&QToolButton::toggled,status,[publishedToggle,status](bool expanded) {
        status->setVisible(expanded);publishedToggle->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);
    });

    auto perturb=new QGroupBox("One-shot perturbations");
    auto perturbLayout=new QVBoxLayout(perturb);
    for(const auto &id : {"evolve.jiggle_once","evolve.longj"}) {
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+QString(id));
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        perturbLayout->addWidget(commandRow(button,*spec,"move-3d"));
    }
    outer->addWidget(perturb);

    auto motion=new QGroupBox("Optimization and explicit motion");
    auto motionLayout=new QVBoxLayout(motion);
    for(const auto &id : {"evolve.optimize","analysis.ritz","evolve.move","evolve.recalc","evolve.pause","evolve.notch","evolve.burchard"}) {
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+QString(id));
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        motionLayout->addWidget(commandRow(button,*spec,"step-forward"));
    }
    outer->addWidget(motion);

    auto topology=new QGroupBox("Topology settings");
    auto topologyLayout=new QFormLayout(topology);
    for(const auto &id : {"evolve.autopop","evolve.autopop_quartic","evolve.autochop","evolve.autochop_length","evolve.immediate_autopop","evolve.star_finagling","evolve.force_deletion","evolve.pop_disjoin","evolve.pop_enjoin","evolve.pop_to_edge","evolve.pop_to_face","evolve.kraynikpopvertex","evolve.kraynikpopedge"}) {
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+QString(id));
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        auto published=new QLabel("unknown"); published->setObjectName("topologyState_"+QString(id));
        published->setTextInteractionFlags(Qt::TextSelectableByMouse);
        formCommand(topologyLayout,button,*spec,"settings-2",published);
    }
    outer->addWidget(topology);

    // 21au: flow model switches with the engine's published state.
    auto flows=new QGroupBox("Flow models");
    flows->setObjectName("flowModelsPanel");
    auto flowsLayout=new QFormLayout(flows);
    for(const auto &word : flowModelWords()) {
        const QString id="flow."+word;
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        auto published=new QLabel("unknown"); published->setObjectName("flowState_"+word);
        published->setTextInteractionFlags(Qt::TextSelectableByMouse);
        formCommand(flowsLayout,button,*spec,"droplets",published);
    }
    outer->addWidget(flows);

    // 21av: numeric switches and extrapolation.
    auto numeric=new QGroupBox("Numeric settings and extrapolation");
    numeric->setObjectName("numericSettingsPanel");
    auto numericLayout=new QFormLayout(numeric);
    for(const auto &id : numericActions()) {
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        auto published=new QLabel(id.startsWith("numeric.")?"unknown":""); published->setObjectName("numericState_"+id.section('.',1));
        published->setTextInteractionFlags(Qt::TextSelectableByMouse);
        formCommand(numericLayout,button,*spec,"sliders-horizontal",published);
    }
    outer->addWidget(numeric);

    auto gravity=new QGroupBox("Gravity");
    auto gravityLayout=new QVBoxLayout(gravity);
    for(const auto &id : {"evolve.gravity","evolve.gravity_toggle","evolve.gravity_prompt","evolve.gravity_assign"}) {
        const auto spec=Actions::find(id);
        auto button=new QPushButton(spec->title); button->setObjectName("solverControl_"+QString(id));
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        gravityLayout->addWidget(commandRow(button,*spec,"circle-dot"));
    }
    outer->addWidget(gravity);

    // ---- scale settings ----------------------------------------------------
    // Each row is one registry action. The value field shows what the engine
    // published, so committing it unchanged sends nothing at all.
    auto scale=new QGroupBox("Scale");
    scale->setObjectName("solverScaleGroup");
    auto scaleGrid=new QGridLayout(scale);
    int row=0;
    auto valueRow=[&](const QString &caption,const QString &actionId,
                      const QString &parameter,const char *fieldName,
                      const char *buttonName,const QString &origin) {
        auto field=new QLineEdit;
        Responsive::alignNumericInput(field);
        field->setObjectName(fieldName);
        field->setAccessibleName(caption);
        auto button=new QPushButton("Apply");
        button->setObjectName(buttonName);
        const auto spec=Actions::find(actionId);
        button->setToolTip(spec?spec->summary:QString());
        Theme::bindApply(field,button);
        auto send=[this,actionId,parameter,field,fieldName,origin] {
            const auto published=field->property("published").toString();
            if(Settings::EngineSettings::alreadySet(actionId,field->text(),published,publishedValues())) {
                transcript->appendPlainText("[No change: "+QString(fieldName)+
                    " is already "+published+
                    " at published precision; no command sent]");
                return;
            }
            runSolverAction(actionId,{{parameter,field->text()}},origin);
        };
        connect(button,&QPushButton::clicked,this,send);
        connect(field,&QLineEdit::returnPressed,this,send);
        scaleGrid->addWidget(new QLabel(caption),row,0);
        scaleGrid->addWidget(field,row,1);
        scaleGrid->addWidget(button,row,2);
        scaleGrid->setColumnStretch(1,1);
        ++row;
        return field;
    };
    valueRow("Scale value","evolve.scale","value",
             "solverScaleField","solverScaleApply","Evolution scale");
    valueRow("Scale bound","evolve.scale_limit","value",
             "solverLimitField","solverLimitApply","Evolution scale bound");
    valueRow("Motion multiplier","evolve.scale_scale","value",
             "solverMultiplierField","solverMultiplierApply","Evolution multiplier");
    valueRow("Optimize with bound","evolve.optimize","bound",
             "solverOptimizeField","solverOptimizeApply","Evolution optimize");
    auto fix=new QPushButton("Fix the scale (optimize off)");
    fix->setObjectName("solverFixScale");
    fix->setToolTip(Actions::find("evolve.fix_scale")->summary);
    connect(fix,&QPushButton::clicked,this,[this] {
        runSolverAction("evolve.fix_scale",{},"Evolution fix scale");
    });
    Theme::setRole(fix,"command","pin");
    scaleGrid->addWidget(fix,row++,0,1,3,Qt::AlignLeft);
    outer->addWidget(scale);

    // ---- conjugate gradient and the motion toggles -------------------------
    auto toggles=new QGroupBox("Solver options");
    toggles->setObjectName("solverToggleGroup");
    auto toggleBox=new QVBoxLayout(toggles);
    auto toggleRow=[&](const QString &caption,const QString &actionId,
                       const char *name,const QString &origin) {
        auto box=new QCheckBox(caption);
        box->setObjectName(name);
        const auto spec=Actions::find(actionId);
        box->setToolTip(spec?spec->summary:QString());
        box->setTristate(false);
        // `clicked` is emitted only for a real user action, so a refresh that
        // sets the check state can never send a command.
        connect(box,&QCheckBox::clicked,this,[this,actionId,box,origin](bool on) {
            if(solverRefreshing) return;
            runSolverAction(actionId,{{"state",on?"on":"off"}},origin);
        });
        toggleBox->addWidget(box);
        return box;
    };
    toggleRow("Conjugate gradient","evolve.conjugate_gradient",
              "solverConjGradBox","Evolution conjugate gradient");
    toggleRow("Polak-Ribiere coefficient","evolve.ribiere",
              "solverRibiereBox","Evolution ribiere");
    toggleRow("Reject moves that raise the energy","evolve.check_increase",
              "solverCheckIncreaseBox","Evolution check_increase");
    toggleRow("Area normalization (motion by mean curvature)",
              "evolve.normalize_force","solverAreaNormBox","Evolution area normalization");
    toggleRow("Jiggle after every move","evolve.jiggle",
              "solverJiggleBox","Evolution jiggle");
    toggleRow("Runge-Kutta motion (fixed scale only)","evolve.runge_kutta",
              "solverRungeKuttaBox","Evolution runge_kutta");
    toggleRow("Diffusion before each force calculation","evolve.diffusion",
              "solverDiffusionBox","Evolution diffusion");
    auto extraGrid=new QGridLayout;
    int extra=0;
    auto extraRow=[&](const QString &caption,const QString &actionId,
                      const char *fieldName,const char *buttonName,
                      const QString &origin) {
        auto field=new QLineEdit;
        Responsive::alignNumericInput(field);
        field->setObjectName(fieldName);
        field->setAccessibleName(caption);
        auto button=new QPushButton("Apply");
        button->setObjectName(buttonName);
        Theme::bindApply(field,button);
        auto send=[this,actionId,field,fieldName,origin] {
            const auto published=field->property("published").toString();
            if(Settings::EngineSettings::samePublished(field->text(),published)) {
                transcript->appendPlainText("[No change: "+QString(fieldName)+
                    " is already "+published+
                    " at published precision; no command sent]");
                return;
            }
            runSolverAction(actionId,{{"value",field->text()}},origin);
        };
        connect(button,&QPushButton::clicked,this,send);
        connect(field,&QLineEdit::returnPressed,this,send);
        extraGrid->addWidget(new QLabel(caption),extra,0);
        extraGrid->addWidget(field,extra,1);
        extraGrid->addWidget(button,extra,2);
        extraGrid->setColumnStretch(1,1);
        ++extra;
    };
    extraRow("Jiggle temperature","evolve.jiggle_temperature",
             "solverTemperatureField","solverTemperatureApply","Evolution temperature");
    extraRow("Diffusion coefficient","evolve.diffusion_coefficient",
             "solverDiffusionField","solverDiffusionApply","Evolution diffusion coefficient");
    toggleBox->addLayout(extraGrid);
    outer->addWidget(toggles);

    // ---- convergence stopping ---------------------------------------------
    auto converge=new QGroupBox("Run to convergence");
    converge->setObjectName("solverConvergeGroup");
    auto convergeForm=new QFormLayout(converge);
    auto tolerance=new QLineEdit(
        Actions::find("evolve.converge")->parameters.at(0).defaultValue);
    tolerance->setObjectName("solverConvergeTolerance");
    tolerance->setAccessibleName("Energy change threshold");
    convergeForm->addRow("Energy change below:",tolerance);
    auto limit=new QSpinBox;
    limit->setObjectName("solverConvergeLimit");
    limit->setRange(1,100000000);
    limit->setValue(200);
    limit->setAccessibleName("Iteration limit");
    convergeForm->addRow("Iteration limit:",limit);
    auto preview=new QLabel;
    preview->setObjectName("solverConvergePreview");
    preview->setWordWrap(true);
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    convergeForm->addRow("Command to send:",preview);
    auto run=new QPushButton("Run to convergence");
    run->setObjectName("solverConvergeRun");
    Theme::setRole(run,"primary","play");
    run->setToolTip("The engine evaluates the threshold itself, in an ordinary "
                    "DO ... WHILE loop. Stop ends it at the next safe point.");
    convergeForm->addRow(run);
    auto convergeValues=[tolerance,limit] {
        return QMap<QString,QString>{{"tolerance",tolerance->text()},
                                     {"limit",QString::number(limit->value())}};
    };
    auto refreshPreview=[this,convergeValues,preview] {
        QString problem;
        const auto command=Actions::preview(*Actions::find("evolve.converge"),
                                            convergeValues(),&problem);
        preview->setObjectName("solverConvergePreview");
        preview->setText(command.isEmpty()?"not valid: "+problem:command);
        return command;
    };
    connect(tolerance,&QLineEdit::textChanged,this,
            [refreshPreview](const QString &) { refreshPreview(); });
    connect(limit,&QSpinBox::valueChanged,this,[refreshPreview](int) { refreshPreview(); });
    connect(run,&QPushButton::clicked,this,[this,convergeValues] {
        runSolverAction("evolve.converge",convergeValues(),"Evolution converge");
    });
    refreshPreview();
    outer->insertWidget(1,converge);

    // ---- the history plot --------------------------------------------------
    auto plots=new QGroupBox("History");
    plots->setObjectName("solverHistoryGroup");
    auto plotBox=new QVBoxLayout(plots);
    auto series=new QComboBox;
    series->setObjectName("solverPlotSeries");
    series->addItems({"Total energy","Scale factor","Volume residual"});
    series->setToolTip("Which published value the plot draws");
    plotBox->addWidget(series);
    solverPlot=new SolverPlot;
    solverPlot->setSamples(&solverHistory);
    plotBox->addWidget(solverPlot);
    auto plotCount=new QLabel("No published samples yet");
    plotCount->setObjectName("solverPlotCount");
    plotCount->setTextInteractionFlags(Qt::TextSelectableByMouse);
    plotBox->addWidget(plotCount);
    auto clear=new QPushButton("Clear history");
    clear->setObjectName("solverPlotClear");
    Theme::setRole(clear,"caution","trash-2");
    clear->setToolTip("Forget the collected samples. The engine is not touched.");
    connect(clear,&QPushButton::clicked,this,[this] {
        solverHistory.clear();
        renderSolver();
    });
    plotBox->addWidget(clear);
    connect(series,&QComboBox::currentIndexChanged,this,[this](int index) {
        if(!solverPlot) return;
        solverPlot->setSeries(index==0?SolverPlot::Energy:
                              index==1?SolverPlot::Scale:SolverPlot::Residual);
        renderSolver();
    });
    outer->addWidget(plots);
    outer->addStretch(1);

    auto scroll=new QScrollArea;
    scroll->setObjectName("solverScroll");
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);
    Responsive::tame(page,scroll->viewport());

    evolutionDock=new QDockWidget("Evolution",this);
    evolutionDock->setObjectName("evolution");
    evolutionDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,evolutionDock);
    tabifyDockWidget(inspectorDock,evolutionDock);
    inspectorDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->insertAction(action->menu()->actions().value(4),
                                         evolutionDock->toggleViewAction());
    renderSolver();
}

bool Shell::runSolverAction(const QString &id,const QMap<QString,QString> &values,
                            const QString &origin)
{
    // The registry builds the command and `dispatch` sends it: no second path
    // and no GUI-side queue (D-031, D-038).
    const bool sent=runAction(id,values,origin);
    // The panel must not pretend a refused command happened; a refresh from
    // the next snapshot is what puts the boxes back.
    renderSolver();
    return sent;
}

void Shell::sampleSolverHistory()
{
    if(!engine || !engine->haveState) return;
    if(!engine->stateValues.value("model_present").toBool()) return;
    const auto energyText=engine->stateValues.value("total_energy").toString();
    if(energyText.isEmpty()) return;
    if(!solverHistory.isEmpty()) {
        const auto &last=solverHistory.last();
        if(last.generation==engine->stateGeneration &&
           last.revision==engine->stateRevision) return;
        // A new model generation is a different surface, and its energies are
        // not comparable with the previous one's. The history follows the model
        // rather than drawing two surfaces on one axis.
        if(last.generation!=engine->stateGeneration) solverHistory.clear();
    }
    SolverSample sample;
    sample.generation=engine->stateGeneration;
    sample.revision=engine->stateRevision;
    sample.energyText=energyText;
    sample.energy=energyText.toDouble();
    sample.scale=solverBlock(engine).value("scale").toString().toDouble();
    sample.command=lastDispatched;
    const auto bodies=engine->stateValues.value("bodies").toArray();
    for(const auto &entry : bodies) {
        const auto body=entry.toObject();
        if(!body.value("fixed_volume").toBool()) continue;
        const double residual=body.value("volume").toString().toDouble()-
                              body.value("target_volume").toString().toDouble();
        if(!sample.haveResidual || std::fabs(residual)>std::fabs(sample.residual))
            sample.residual=residual;
        sample.haveResidual=true;
    }
    solverHistory.append(sample);
    // A long session must not grow without bound; the oldest samples go first
    // and the count is reported, so nothing is silently dropped.
    while(solverHistory.size()>4000) solverHistory.removeFirst();
}

void Shell::renderSolver()
{
    if(!evolutionDock) return;
    const auto solver=solverBlock(engine);
    const bool have=!solver.isEmpty();
    const auto topology=publishedValues().value("topology_settings").toObject();
    for(const auto &word : {"autopop","autopop_quartic","autochop","autochop_length","immediate_autopop","star_finagling","force_deletion","pop_disjoin","pop_enjoin","pop_to_edge","pop_to_face","kraynikpopvertex","kraynikpopedge"}) {
        const QString id="evolve."+QString(word);
        const auto spec=Actions::find(id);
        const auto status=Actions::availability(*spec,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("solverControl_"+id);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?spec->summary:status.explanation);
        const auto value=topology.value(word);
        const auto text=value.isUndefined()?QString("unknown"):
            value.isBool()?(value.toBool()?QString("on"):QString("off")):value.toString();
        persistentControl<QLabel *>("topologyState_"+id)->setText(text);
    }
    const auto flow=publishedValues().value("flow_settings").toObject();
    for(const auto &word : flowModelWords()) {
        const QString id="flow."+word;
        const auto spec=Actions::find(id);
        const auto status=Actions::availability(*spec,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("solverControl_"+id);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?spec->summary:status.explanation);
        const auto value=flow.value(word);
        QString text=value.isUndefined()?QString("unknown"):value.toBool()?QString("on"):QString("off");
        // The coefficient each switch uses, where the engine publishes one.
        const QString coefficient=word=="deturck"?"deturck_factor":word=="zener_drag"?"zener_coeff":
            word=="self_similar"?"self_sim_coeff":word=="ambient_pressure"?"ambient_pressure_value":
            word=="homothety"?"homothety_target":QString();
        if(!value.isUndefined() && !coefficient.isEmpty())
            text+=" ("+coefficient+" "+(flow.contains(coefficient)?flow.value(coefficient).toString():QString("not defined"))+")";
        persistentControl<QLabel *>("flowState_"+word)->setText(text);
    }
    const auto numericState=publishedValues().value("numeric_settings").toObject();
    for(const auto &id : numericActions()) {
        const auto spec=Actions::find(id);
        const auto status=Actions::availability(*spec,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("solverControl_"+id);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?spec->summary:status.explanation);
        if(!id.startsWith("numeric.")) continue;
        const auto value=numericState.value(id.section('.',1));
        persistentControl<QLabel *>("numericState_"+id.section('.',1))->setText(
            value.isUndefined()?QString("unknown"):value.toBool()?QString("on"):QString("off"));
    }
    solverRefreshing=true;
    for(const auto &id : {"evolve.optimize","analysis.ritz","evolve.move","evolve.recalc","evolve.pause","evolve.notch","evolve.burchard","evolve.jiggle_once","evolve.longj","evolve.gravity","evolve.gravity_toggle","evolve.gravity_prompt","evolve.gravity_assign"}) {
        auto button=persistentControl<QPushButton *>("solverControl_"+QString(id));
        const auto status=Actions::availability(*Actions::find(id),publishedValues(),haveEngineState());
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?Actions::find(id)->summary:status.explanation);
    }
    // D-252 S6: a published value switches to the engine's exact text at
    // once; energy, scale and residual rows then flash (never count up).
    auto text=[this](const char *name,const QString &value) {
        auto label=persistentControl<QLabel *>(name);
        if(!label) return;
        const bool changed=label->text()!=value && label->text()!="-";
        label->setText(value);
        static const QSet<QByteArray> flashing={"solverScale","solverEnergy","solverResidual","solverTotalTime"};
        if(changed && flashing.contains(QByteArray(name))) Feedback::flash(label);
    };
    auto word=[&](const char *name,const char *key) {
        text(name,have?boolWord(solver,key):QString("unknown"));
    };
    text("solverScaleMode",have?solver.value("scale_mode").toString():
         QString("unknown - the engine has published no solver state"));
    text("solverScale",have?solver.value("scale").toString():QString("-"));
    text("solverScaleLimit",have?solver.value("scale_limit").toString():QString("-"));
    text("solverScaleScale",have?solver.value("scale_scale").toString():QString("-"));
    word("solverConjGradState","conjugate_gradient");
    word("solverRibiereState","ribiere");
    word("solverCheckIncreaseState","check_increase");
    word("solverAreaNormState","area_normalization");
    word("solverJiggleState","jiggle");
    word("solverRungeKuttaState","runge_kutta");
    word("solverDiffusionState","diffusion");
    text("solverTotalTime",have?solver.value("total_time").toString():QString("-"));
    text("solverEnergy",engine && engine->haveState?
         engine->stateValues.value("total_energy").toString():QString("-"));
    const auto residual=residualText();
    text("solverResidual",residual.isEmpty()?
         QString("no body constrains its volume"):residual);

    // Fields show the engine's own decimal string, so committing one unchanged
    // sends nothing and cannot round a REAL.
    auto field=[this,&solver,have](const char *name,const char *key) {
        auto edit=persistentControl<QLineEdit *>(name);
        if(!edit) return;
        const auto published=have?solver.value(QString::fromLatin1(key)).toString():
                                  QString();
        const auto previous=edit->property("published").toString();
        Theme::setPublished(edit,published);
        // Text the user is in the middle of editing is never overwritten;
        // a field still showing the previous published value follows it.
        if(!edit->hasFocus() && (edit->text().isEmpty() || edit->text()==previous))
            edit->setText(published);
    };
    field("solverScaleField","scale");
    field("solverLimitField","scale_limit");
    field("solverMultiplierField","scale_scale");
    field("solverOptimizeField","scale_limit");
    field("solverTemperatureField","jiggle_temperature");
    field("solverDiffusionField","diffusion_coefficient");

    auto box=[this,&solver,have](const char *name,const char *key) {
        auto check=persistentControl<QCheckBox *>(name);
        if(!check) return;
        const auto value=solver.value(QString::fromLatin1(key));
        const bool known=have && !value.isUndefined() && !value.isNull();
        check->setChecked(known && value.toBool());
        // Unknown is reported, not shown as off (D-041's rule, applied here).
        const auto suffix=known?QString():
            QString(" - the engine has not published this setting");
        if(!check->toolTip().endsWith(suffix) && !suffix.isEmpty())
            check->setToolTip(check->toolTip()+suffix);
    };
    box("solverConjGradBox","conjugate_gradient");
    box("solverRibiereBox","ribiere");
    box("solverCheckIncreaseBox","check_increase");
    box("solverAreaNormBox","area_normalization");
    box("solverJiggleBox","jiggle");
    box("solverRungeKuttaBox","runge_kutta");
    box("solverDiffusionBox","diffusion");

    if(auto label=persistentControl<QLabel *>("solverPlotCount")) {
        int residuals=0;
        for(const auto &sample : solverHistory) if(sample.haveResidual) ++residuals;
        label->setText(QString("%1 published boundary samples (%2 with a volume "
            "residual). Plotting asks the engine nothing.")
            .arg(solverHistory.size()).arg(residuals));
    }
    if(solverPlot) solverPlot->update();
    solverRefreshing=false;
}
