// Phase 15 - parameters, bodies, constraints and boundaries.
//
// Two distinctions hold this panel together, and everything in it exists to
// keep them visible.
//
//  1. Applied against pending. Every value shown is the engine's own published
//     decimal string, shown exactly as published. A field the user has typed
//     into and not yet seen published back is marked pending, and says whether
//     it has been sent. Committing a field that still holds the published
//     value sends **nothing**: a no-op edit cannot round an authoritative REAL
//     through a display float (D-014).
//  2. Runtime against source. A constraint, a boundary and a parameter are
//     *declared* in the datafile, and the declaration is shown read-only, as
//     the engine's own printer prints it. What this panel changes is runtime
//     state: which elements are on a declared constraint or boundary, a
//     parameter's current value, a body's target volume, pressure or volconst
//     (D-052). It never writes a declaration; authoring source is separate
//     work with its own phase.
//
// Everything else follows the rules the earlier phases settled. Each control
// is one entry of the shared registry (D-038) sent through `Shell::dispatch`,
// the single dispatcher (D-031), so History records the command that actually
// went out. An assignment scoped to the selection is refused, with the reason
// named, while no selection is confirmed at the current revision (D-043,
// D-044), and is never widened to the whole model. Nothing polls and nothing
// recalculates: the panel is a view of the last published snapshot (D-008).
#include "theme.h"
#include "shell.h"
#include "responsive.h"
#include "modeltree.h"
#include "actions.h"
#include "engine.h"
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace {

// The element types the engine accepts for each assignment, from the switches
// in `src/evalmore.c`: SET_CONSTRAINT_ and SET_BOUNDARY_ each handle a vertex,
// an edge or a facet, and nothing else.
const QStringList elementTypes={"vertex","edge","facet"};

QString yesNo(bool value) { return value?QString("yes"):QString("no"); }

// The words a declaration carries, so a constraint that is one-sided, global
// or convex says so rather than looking like an ordinary equality.
QString constraintWords(const QJsonObject &c)
{
    QStringList words;
    if(c.value("global").toBool()) words << "global";
    if(c.value("nonnegative").toBool()) words << "nonnegative";
    if(c.value("nonpositive").toBool()) words << "nonpositive";
    if(c.value("convex").toBool()) words << "convex";
    if(c.value("nonwall").toBool()) words << "nonwall";
    if(c.value("energy").toBool()) words << "energy integrand";
    if(c.value("content").toBool()) words << "content integrand";
    if(c.value("quantity_energy").toBool()) words << "energy taken over by a named quantity";
    return words.isEmpty()?QString("equality, local"):words.join(", ");
}

QString boundaryWords(const QJsonObject &b)
{
    QStringList words;
    if(b.value("convex").toBool()) words << "convex";
    if(b.value("nonwall").toBool()) words << "nonwall";
    if(b.value("partner_hitting").toBool()) words << "partner_hitting";
    if(b.value("energy").toBool()) words << "energy integrand";
    if(b.value("content").toBool()) words << "content integrand";
    return words.isEmpty()?QString("no extra attributes"):words.join(", ");
}

}

// Rebuilding this panel deletes and recreates the fields and list rows it
// contains, so it must never run inside a signal emitted by one of them: a
// field that rebuilt the panel from its own returnPressed handler would be
// destroyed while that handler was still running. Every control therefore asks
// for the rebuild on the next turn of the event loop instead.
static void deferRender(Shell *shell)
{
    QTimer::singleShot(0,shell,[shell] { shell->renderModel(); });
}

// ---- the selection an assignment may name -----------------------------------

QString Shell::modelSelectionSelector(QString *why,const QStringList &types) const
{
    auto refuse=[why](const QString &reason) {
        if(why) *why=reason;
        return QString();
    };
    if(!engine || !engine->haveState)
        return refuse("the engine has published no state yet");
    if(!engine->stateValues.value("model_present").toBool())
        return refuse("no model is loaded");
    if(!selection.isSet())
        return refuse("nothing is selected - pick an element in the viewport "
                      "or the element browser first");
    if(selectionStale || selection.revision!=engine->stateRevision)
        return refuse("the selection is not confirmed at the current revision; "
                      "the engine is being asked whether that ID still names "
                      "the same element");
    if(selection.generation!=engine->stateGeneration)
        return refuse("the selection belongs to a model generation that has "
                      "been replaced");
    if(!types.contains(selection.typeWord()))
        return refuse("the engine takes this assignment on a "+
                      types.join(", ")+", and a "+selection.typeWord()+
                      " is selected");
    if(why) why->clear();
    return selection.reference();
}

// The Fixed elements buttons and the VP6 viewport context menu both send here.
bool Shell::runSelectionFixed(const QString &actionId,const QString &origin)
{
    QString why;
    const auto selector=modelSelectionSelector(&why,elementTypes);
    if(selector.isEmpty()) {
        transcript->appendPlainText("["+origin+" not sent: "+why+"]");
        return false;
    }
    return runModelAction(actionId,{{"selector",selector}},origin);
}

// ---- construction -----------------------------------------------------------

void Shell::buildModelPanel()
{
    auto page=new QWidget;
    auto outer=new QVBoxLayout(page);

    auto note=new QLabel(
        "Declarations are the datafile's: constraints, boundaries and the "
        "parameter list are shown as the engine prints them and cannot be "
        "edited here. What this panel changes is runtime state - a parameter's "
        "value, a body's target volume or pressure, and which elements are on "
        "a declared constraint or boundary.");
    note->setObjectName("modelSourceNote");
    note->setWordWrap(true);
    outer->addWidget(note);

    auto selectionLabel=new QLabel("-");
    selectionLabel->setObjectName("modelSelectionLabel");
    selectionLabel->setWordWrap(true);
    selectionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    outer->addWidget(selectionLabel);

    // ---- parameters --------------------------------------------------------
    auto parameters=new QGroupBox("Parameters (runtime values)");
    parameters->setObjectName("modelParameterGroup");
    auto parameterBox=new QVBoxLayout(parameters);
    auto parameterSummary=new QLabel("-");
    parameterSummary->setObjectName("modelParametersLabel");
    parameterSummary->setWordWrap(true);
    parameterBox->addWidget(parameterSummary);
    auto parameterHost=new QWidget;
    parameterHost->setObjectName("modelParameterHost");
    new QFormLayout(parameterHost);
    parameterBox->addWidget(parameterHost);
    outer->addWidget(parameters);

    // ---- bodies ------------------------------------------------------------
    auto bodies=new QGroupBox("Bodies (volume and pressure)");
    bodies->setObjectName("modelBodyGroup");
    auto bodyBox=new QVBoxLayout(bodies);
    auto bodySummary=new QLabel("-");
    bodySummary->setObjectName("modelBodiesLabel");
    bodySummary->setWordWrap(true);
    bodyBox->addWidget(bodySummary);
    auto bodyRule=new QLabel(
        "The engine's own rule: setting a pressure on a body unfixes its "
        "volume, so a body cannot hold both a prescribed pressure and a fixed "
        "target volume (doc/commands.htm, SET).");
    bodyRule->setObjectName("modelBodyRule");
    bodyRule->setWordWrap(true);
    bodyBox->addWidget(bodyRule);
    auto bodyHost=new QWidget;
    bodyHost->setObjectName("modelBodyHost");
    new QFormLayout(bodyHost);
    bodyBox->addWidget(bodyHost);
    outer->addWidget(bodies);

    // ---- constraints -------------------------------------------------------
    auto constraints=new QGroupBox("Constraints (declared; membership is runtime)");
    constraints->setObjectName("modelConstraintGroup");
    auto constraintBox=new QVBoxLayout(constraints);
    auto constraintList=new QListWidget;
    constraintList->setObjectName("modelConstraintList");
    constraintList->setAccessibleName("Declared constraints");
    constraintList->setMinimumHeight(70);
    constraintBox->addWidget(constraintList);
    auto constraintDetail=new QLabel("-");
    constraintDetail->setObjectName("modelConstraintDetail");
    constraintDetail->setWordWrap(true);
    constraintDetail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    constraintBox->addWidget(constraintDetail);
    auto constraintButtons=new FlowLayout;
    auto constraintPreview=new QLabel("-");
    constraintPreview->setObjectName("modelConstraintPreview");
    constraintPreview->setWordWrap(true);
    constraintPreview->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto assignButton=[&](FlowLayout *grid,int,int,
                          const QString &caption,const QString &actionId,
                          const char *name,const QString &origin,
                          const QString &valueKey,
                          std::function<QString()> value,
                          bool scoped) {
        auto button=new QPushButton(caption);
        button->setObjectName(name);
        const auto spec=Actions::find(actionId);
        button->setToolTip(spec?spec->summary:QString());
        button->setProperty("actionId",actionId);
        button->setProperty("modelScoped",scoped);
        Theme::setRole(button,"command",spec&&!spec->icon.isEmpty()?spec->icon:"settings-2");
        connect(button,&QPushButton::clicked,this,
                [this,actionId,origin,valueKey,value,scoped] {
            QMap<QString,QString> values;
            const auto number=value();
            if(number.isEmpty()) {
                transcript->appendPlainText("["+origin+" not sent: nothing is "
                    "selected in the list]");
                return;
            }
            values.insert(valueKey,number);
            if(scoped) {
                QString why;
                const auto selector=modelSelectionSelector(&why,elementTypes);
                if(selector.isEmpty()) {
                    transcript->appendPlainText("["+origin+" not sent: "+why+"]");
                    return;
                }
                values.insert("selector",selector);
            }
            runModelAction(actionId,values,origin);
        });
        grid->addWidget(button);
        return button;
    };
    auto currentConstraint=[this]() -> QString {
        auto list=findChild<QListWidget *>("modelConstraintList");
        if(!list || !list->currentItem()) return QString();
        return list->currentItem()->data(Qt::UserRole).toString();
    };
    assignButton(constraintButtons,0,0,"Put selection on this constraint",
                 "model.constraint_set","modelConstraintSet",
                 "Constraint assignment","constraint",currentConstraint,true);
    assignButton(constraintButtons,0,1,"Take selection off this constraint",
                 "model.constraint_unset","modelConstraintUnset",
                 "Constraint removal","constraint",currentConstraint,true);
    assignButton(constraintButtons,1,0,"Make this constraint global",
                 "model.constraint_global","modelConstraintGlobal",
                 "Constraint global","constraint",currentConstraint,false);
    assignButton(constraintButtons,1,1,"Make this constraint local",
                 "model.constraint_unglobal","modelConstraintUnglobal",
                 "Constraint local","constraint",currentConstraint,false);
    constraintBox->addLayout(constraintButtons);
    constraintBox->addWidget(constraintPreview);
    connect(constraintList,&QListWidget::currentRowChanged,this,[this](int row) {
        modelConstraint=row;
        deferRender(this);
    });
    outer->addWidget(constraints);

    // ---- boundaries --------------------------------------------------------
    auto boundaries=new QGroupBox("Boundaries (declared; membership is runtime)");
    boundaries->setObjectName("modelBoundaryGroup");
    auto boundaryBox=new QVBoxLayout(boundaries);
    auto boundaryList=new QListWidget;
    boundaryList->setObjectName("modelBoundaryList");
    boundaryList->setAccessibleName("Declared boundaries");
    boundaryList->setMinimumHeight(70);
    boundaryBox->addWidget(boundaryList);
    auto boundaryDetail=new QLabel("-");
    boundaryDetail->setObjectName("modelBoundaryDetail");
    boundaryDetail->setWordWrap(true);
    boundaryDetail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    boundaryBox->addWidget(boundaryDetail);
    auto boundaryRule=new QLabel(
        "A vertex on a parametric boundary is stored as its boundary "
        "parameters; its coordinates are the boundary's coordinate functions "
        "of them. The manual's order therefore applies: set p1, p2, ... first, "
        "then put the vertex on the boundary (doc/commands.htm, SET).");
    boundaryRule->setObjectName("modelBoundaryRule");
    boundaryRule->setWordWrap(true);
    boundaryBox->addWidget(boundaryRule);
    auto boundaryButtons=new FlowLayout;
    auto currentBoundary=[this]() -> QString {
        auto list=findChild<QListWidget *>("modelBoundaryList");
        if(!list || !list->currentItem()) return QString();
        return list->currentItem()->data(Qt::UserRole).toString();
    };
    assignButton(boundaryButtons,0,0,"Put selection on this boundary",
                 "model.boundary_set","modelBoundarySet",
                 "Boundary assignment","boundary",currentBoundary,true);
    assignButton(boundaryButtons,0,1,"Take selection off this boundary",
                 "model.boundary_unset","modelBoundaryUnset",
                 "Boundary removal","boundary",currentBoundary,true);
    boundaryBox->addLayout(boundaryButtons);
    auto boundaryPreview=new QLabel("-");
    boundaryPreview->setObjectName("modelBoundaryPreview");
    boundaryPreview->setWordWrap(true);
    boundaryPreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    boundaryBox->addWidget(boundaryPreview);
    auto parameterHostBoundary=new QWidget;
    parameterHostBoundary->setObjectName("modelBoundaryParameterHost");
    new QFormLayout(parameterHostBoundary);
    boundaryBox->addWidget(parameterHostBoundary);
    connect(boundaryList,&QListWidget::currentRowChanged,this,[this](int row) {
        modelBoundary=row;
        deferRender(this);
    });
    outer->addWidget(boundaries);

    // ---- fixed elements ----------------------------------------------------
    auto fixed=new QGroupBox("Fixed elements");
    fixed->setObjectName("modelFixedGroup");
    auto fixedBox=new QVBoxLayout(fixed);
    auto fixedLabel=new QLabel("-");
    fixedLabel->setObjectName("modelFixedLabel");
    fixedLabel->setWordWrap(true);
    fixedBox->addWidget(fixedLabel);
    auto fixedButtons=new FlowLayout;
    auto fixButton=new QPushButton("Fix selection");
    fixButton->setObjectName("modelFix");
    fixButton->setProperty("actionId","model.fix");
    fixButton->setProperty("modelScoped",true);
    auto unfixButton=new QPushButton("Unfix selection");
    unfixButton->setObjectName("modelUnfix");
    unfixButton->setProperty("actionId","model.unfix");
    unfixButton->setProperty("modelScoped",true);
    auto sendFixed=[this](const QString &actionId,const QString &origin) {
        runSelectionFixed(actionId,origin);
    };
    connect(fixButton,&QPushButton::clicked,this,
            [sendFixed] { sendFixed("model.fix","Fix selection"); });
    connect(unfixButton,&QPushButton::clicked,this,
            [sendFixed] { sendFixed("model.unfix","Unfix selection"); });
    Theme::setRole(fixButton,"command","pin"); Theme::setRole(unfixButton,"command","x");
    fixedButtons->addWidget(fixButton);
    fixedButtons->addWidget(unfixButton);
    fixedBox->addLayout(fixedButtons);
    outer->addWidget(fixed);
    outer->addStretch(1);

    auto scroll=new QScrollArea;
    scroll->setObjectName("modelScroll");
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());

    modelPanelDock=new QDockWidget("Model",this);
    modelPanelDock->setObjectName("modelPanel");
    modelPanelDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,modelPanelDock);
    tabifyDockWidget(inspectorDock,modelPanelDock);
    inspectorDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->insertAction(action->menu()->actions().value(6),
                                         modelPanelDock->toggleViewAction());
    renderModel();
}

// ---- dispatch ---------------------------------------------------------------

bool Shell::runModelAction(const QString &id,const QMap<QString,QString> &values,
                           const QString &origin)
{
    const auto before=lastDispatched;
    const bool sent=runAction(id,values,origin);
    if(!sent) lastDispatched=before;
    deferRender(this);
    return sent;
}

// ---- rendering --------------------------------------------------------------

void Shell::renderModel()
{
    if(!modelPanelDock) return;
    struct ResponsivePanel {
        QScrollArea *scroll;
        ~ResponsivePanel(){if(scroll)Responsive::tame(scroll->widget(),scroll->viewport());}
    } responsivePanel{qobject_cast<QScrollArea *>(modelPanelDock->widget())};
    // A parameter, body or boundary value being typed survives the rebuild
    // every published snapshot makes, within one model generation.
    const Responsive::KeepTypedEdits keepTyped(modelPanelDock->widget(),
        engine && engine->haveState ? QString::number(engine->stateGeneration) : QString());
    const bool have=engine && engine->haveState;
    const auto values=have?engine->stateValues:QJsonObject();
    const bool loaded=have && values.value("model_present").toBool();
    auto text=[this](const char *name,const QString &value) {
        if(auto label=persistentControl<QLabel *>(name)) {
            if(QString(name)=="modelConstraintPreview"||QString(name)=="modelBoundaryPreview")Responsive::exactText(label,value);
            else label->setText(value);
        }
    };

    QString why;
    const auto selector=modelSelectionSelector(&why,elementTypes);
    text("modelSelectionLabel",selector.isEmpty()?
         "No assignment can be scoped to a selection: "+why:
         "Selected: "+selector+" (confirmed at revision "+
         QString::number(selection.revision)+")");

    // ---- parameters --------------------------------------------------------
    // One field per published parameter. The published string is the field's
    // value; a field the user changed is pending until the engine publishes
    // the new value, and is said to be.
    auto parameterHost=persistentControl<QWidget *>("modelParameterHost");
    auto parameterForm=parameterHost?
        qobject_cast<QFormLayout *>(parameterHost->layout()):nullptr;
    if(parameterForm) {
        while(parameterForm->rowCount()) parameterForm->removeRow(0);
        const auto parameters=values.value("parameters").toArray();
        if(!loaded) text("modelParametersLabel","no model loaded");
        else if(!values.contains("parameters"))
            text("modelParametersLabel","unknown - this engine build publishes "
                 "no parameter list");
        else if(parameters.isEmpty())
            text("modelParametersLabel","this model declares no parameters");
        else text("modelParametersLabel",
                  QString("%1 declared parameter(s); %2 shown, listed %3")
                  .arg(values.value("counts").toObject().value("parameters").toString())
                  .arg(parameters.size())
                  .arg(values.value("parameters_listed").toString()));
        for(const auto &item : parameters) {
            const auto parameter=item.toObject();
            const auto name=parameter.value("name").toString();
            const bool isString=parameter.value("type").toString()=="string";
            const auto published=isString?parameter.value("text").toString()
                                         :parameter.value("value").toString();
            const auto key="parameter/"+name;
            modelPublished.insert(key,published);
            if(modelPending.value(key)==published) modelPending.remove(key);
            const bool pending=modelPending.contains(key);
            const bool readOnly=parameter.value("read_only").toBool();

            auto row=new QWidget;
            auto rowLayout=new FlowLayout(row);
            rowLayout->setContentsMargins(0,0,0,0);
            auto field=new QLineEdit(pending?modelPending.value(key):published);
            field->setObjectName("modelParameter_"+name);
            field->setAccessibleName("Parameter "+name);
            field->setReadOnly(readOnly);
            auto apply=new QPushButton("Apply");
            apply->setObjectName("modelParameterApply_"+name);
            apply->setEnabled(!readOnly);
            auto state=new QLabel(readOnly?QString("declared read-only by the model"):
                                  pending?QString("pending - not yet published"):
                                          QString("applied"));
            state->setObjectName("modelParameterState_"+name);
            const QString actionId=isString?QString("model.parameter_text")
                                           :QString("model.parameter");
            const QString valueKey=isString?QString("text"):QString("value");
            auto send=[this,name,field,key,published,actionId,valueKey,readOnly] {
                if(readOnly) {
                    transcript->appendPlainText("[Parameter "+name+" is declared "
                        "read-only by the model; no command sent]");
                    return;
                }
                if(field->text()==published) {
                    modelPending.remove(key);
                    transcript->appendPlainText("[No change: "+name+" is already "+
                        published+" at published precision; no command sent]");
                    deferRender(this);
                    return;
                }
                modelPending.insert(key,field->text());
                runModelAction(actionId,{{"name",name},{valueKey,field->text()}},
                               "Model parameter "+name);
            };
            connect(apply,&QPushButton::clicked,this,send);
            connect(field,&QLineEdit::returnPressed,this,send);
            Theme::setPublished(field,published);
            rowLayout->addWidget(Theme::fusedRow(field,apply));
            rowLayout->addWidget(state);
            QStringList caption;
            if(pending) caption << "*";
            caption << name;
            if(parameter.value("optimizing").toBool()) caption << "(optimizing)";
            if(parameter.value("forces_recalc").toBool()) caption << "(recalc)";
            parameterForm->addRow(caption.join(' ')+":",row);
        }
    }

    // ---- bodies ------------------------------------------------------------
    auto bodyHost=persistentControl<QWidget *>("modelBodyHost");
    auto bodyForm=bodyHost?qobject_cast<QFormLayout *>(bodyHost->layout()):nullptr;
    if(bodyForm) {
        while(bodyForm->rowCount()) bodyForm->removeRow(0);
        const auto bodies=values.value("bodies").toArray();
        if(!loaded) text("modelBodiesLabel","no model loaded");
        else if(bodies.isEmpty())
            text("modelBodiesLabel","this model declares no bodies, so there is "
                 "no volume or pressure to control");
        else text("modelBodiesLabel",
                  QString("%1 body(ies) published; the outside body is not one "
                          "of them, exactly as the engine's own volume report "
                          "leaves it out").arg(bodies.size()));
        for(const auto &item : bodies) {
            const auto body=item.toObject();
            const auto ordinal=body.value("ordinal").toString();
            const auto reference="body["+ordinal+"]";
            const bool fixedVolume=body.value("fixed_volume").toBool();
            const bool prescribed=body.value("prescribed_pressure").toBool();
            auto plain=[&](const QString &caption,const QString &value,
                           const QString &objectName) {
                auto label=new QLabel(value.isEmpty()?QString("-"):value);
                label->setObjectName(objectName);
                label->setTextInteractionFlags(Qt::TextSelectableByMouse);
                bodyForm->addRow(caption,label);
            };
            plain("Body "+ordinal+" volume:",body.value("volume").toString(),
                  "modelBodyVolume_"+ordinal);
            // One editable field, with its release button beside it. The
            // release is a different command, not the same one with an empty
            // value, so it cannot be reached by accident.
            auto editable=[&](const QString &caption,const QString &published,
                              const QString &objectName,const QString &actionId,
                              const QString &releaseId,const QString &releaseCaption,
                              const QString &releaseName,bool enabled,
                              const QString &disabledWhy) {
                const auto key=objectName;
                modelPublished.insert(key,published);
                if(modelPending.value(key)==published) modelPending.remove(key);
                const bool pending=modelPending.contains(key);
                auto row=new QWidget;
                auto rowLayout=new FlowLayout(row);
                rowLayout->setContentsMargins(0,0,0,0);
                auto field=new QLineEdit(pending?modelPending.value(key):published);
                field->setObjectName(objectName);
                field->setAccessibleName(caption);
                field->setEnabled(enabled);
                auto apply=new QPushButton("Apply");
                apply->setObjectName(objectName+"Apply");
                apply->setEnabled(enabled);
                apply->setToolTip(enabled?QString():disabledWhy);
                auto state=new QLabel(!enabled?disabledWhy:
                                      pending?QString("pending - not yet published"):
                                              QString("applied"));
                state->setObjectName(objectName+"State");
                state->setWordWrap(true);
                auto send=[this,field,key,published,actionId,reference,caption] {
                    if(field->text()==published) {
                        modelPending.remove(key);
                        transcript->appendPlainText("[No change: "+caption+" is "
                            "already "+published+" at published precision; no "
                            "command sent]");
                        deferRender(this);
                        return;
                    }
                    modelPending.insert(key,field->text());
                    runModelAction(actionId,{{"body",reference},
                                             {"value",field->text()}},caption);
                };
                connect(apply,&QPushButton::clicked,this,send);
                connect(field,&QLineEdit::returnPressed,this,send);
                Theme::setPublished(field,published);
                rowLayout->addWidget(Theme::fusedRow(field,apply));
                if(!releaseId.isEmpty()) {
                    auto release=new QPushButton(releaseCaption);
                    release->setObjectName(releaseName);
                    release->setEnabled(enabled);
                    connect(release,&QPushButton::clicked,this,
                            [this,releaseId,reference,releaseCaption] {
                        runModelAction(releaseId,{{"body",reference}},releaseCaption);
                    });
                    Theme::setRole(release,"command","x");
                    rowLayout->addWidget(release);
                }
                rowLayout->addWidget(state);
                bodyForm->addRow((pending?"* ":"")+caption+":",row);
            };
            editable("Body "+ordinal+" target volume",
                     body.value("target_volume").toString(),
                     "modelBodyTarget_"+ordinal,"model.body_target",
                     "model.body_unfix","Release","modelBodyRelease_"+ordinal,
                     fixedVolume,
                     "this body has no fixed volume, so it has no target to "
                     "move; set one with the datafile's own declaration or "
                     "with a target command");
            editable("Body "+ordinal+" pressure",
                     body.value("pressure").toString(),
                     "modelBodyPressure_"+ordinal,"model.body_pressure",
                     prescribed?QString("model.body_unpressure"):QString(),
                     "Release","modelBodyUnpressure_"+ordinal,true,QString());
            editable("Body "+ordinal+" volconst",
                     body.value("volconst").toString(),
                     "modelBodyVolconst_"+ordinal,"model.body_volconst",
                     QString(),QString(),QString(),true,QString());
            plain("Body "+ordinal+" volume is:",
                  QString(fixedVolume?"fixed at a target":"free")+
                  (prescribed?", pressure prescribed":", pressure not prescribed"),
                  "modelBodyMode_"+ordinal);
            if(fixedVolume) {
                // A derived display of two published numbers, and only a
                // display: nothing writes it back, so no authoritative value
                // passes through a float here.
                const auto volume=body.value("volume").toString();
                const auto target=body.value("target_volume").toString();
                const double residual=volume.toDouble()-target.toDouble();
                plain("Body "+ordinal+" volume residual:",
                      QString::number(residual,'g',17)+
                      "  (published volume minus published target)",
                      "modelBodyResidual_"+ordinal);
            }
        }
    }

    // ---- constraints -------------------------------------------------------
    auto constraintList=persistentControl<QListWidget *>("modelConstraintList");
    if(constraintList) {
        const QSignalBlocker block(constraintList);
        const auto constraints=values.value("constraints").toArray();
        constraintList->clear();
        for(const auto &item : constraints) {
            const auto c=item.toObject();
            const auto number=c.value("number").toString();
            const auto name=c.value("name").toString();
            auto row=new QListWidgetItem("constraint "+number+
                (name.isEmpty()?QString():"  \""+name+"\"")+
                "   "+constraintWords(c),constraintList);
            row->setData(Qt::UserRole,number);
        }
        if(modelConstraint>=constraintList->count()) modelConstraint=-1;
        if(modelConstraint<0 && constraintList->count()) modelConstraint=0;
        if(modelConstraint>=0) constraintList->setCurrentRow(modelConstraint);
        const auto current=modelConstraint>=0?
            constraints.at(modelConstraint).toObject():QJsonObject();
        if(!loaded) text("modelConstraintDetail","no model loaded");
        else if(!values.contains("constraints"))
            text("modelConstraintDetail","unknown - this engine build publishes "
                 "no constraint declarations");
        else if(constraints.isEmpty())
            text("modelConstraintDetail","this model declares no constraints");
        else {
            QStringList lines;
            lines << "Declared in the datafile, shown as the engine prints it:";
            lines << "formula: "+(current.contains("formula")?
                    current.value("formula").toString():QString("(none)"))+
                    (current.value("formula_truncated").toBool()?
                     "  [truncated; `list constraint` prints it in full]":"");
            lines << "attributes: "+constraintWords(current);
            lines << "content rank: "+ModelTree::contentRank(current);
            text("modelConstraintDetail",lines.join('\n'));
        }
    }

    // ---- boundaries --------------------------------------------------------
    auto boundaryList=persistentControl<QListWidget *>("modelBoundaryList");
    QJsonObject currentBoundaryEntry;
    if(boundaryList) {
        const QSignalBlocker block(boundaryList);
        const auto boundaries=values.value("boundaries").toArray();
        boundaryList->clear();
        for(const auto &item : boundaries) {
            const auto b=item.toObject();
            const auto number=b.value("number").toString();
            const auto name=b.value("name").toString();
            auto row=new QListWidgetItem("boundary "+number+
                (name.isEmpty()?QString():"  \""+name+"\"")+
                "   "+b.value("parameters").toString()+" parameter(s)   "+
                boundaryWords(b),boundaryList);
            row->setData(Qt::UserRole,number);
        }
        if(modelBoundary>=boundaryList->count()) modelBoundary=-1;
        if(modelBoundary<0 && boundaryList->count()) modelBoundary=0;
        if(modelBoundary>=0) boundaryList->setCurrentRow(modelBoundary);
        currentBoundaryEntry=modelBoundary>=0?
            boundaries.at(modelBoundary).toObject():QJsonObject();
        if(!loaded) text("modelBoundaryDetail","no model loaded");
        else if(!values.contains("boundaries"))
            text("modelBoundaryDetail","unknown - this engine build publishes "
                 "no boundary declarations");
        else if(boundaries.isEmpty())
            text("modelBoundaryDetail","this model declares no parametric "
                 "boundaries");
        else {
            QStringList lines;
            lines << "Declared in the datafile, shown as the engine prints it:";
            lines << "parameters: "+currentBoundaryEntry.value("parameters").toString();
            for(const auto &coordinate : currentBoundaryEntry.value("coordinates").toArray()) {
                const auto c=coordinate.toObject();
                lines << "x"+c.value("index").toString()+": "+
                         c.value("formula").toString()+
                         (c.value("formula_truncated").toBool()?
                          "  [truncated; `list boundary` prints it in full]":"");
            }
            lines << "attributes: "+boundaryWords(currentBoundaryEntry);
            text("modelBoundaryDetail",lines.join('\n'));
        }
    }

    // The boundary parameters of the selected vertex, when it is on one. These
    // are the stored quantities: the coordinates are a function of them, which
    // is why editing them is how such a vertex moves.
    auto boundaryParameterHost=persistentControl<QWidget *>("modelBoundaryParameterHost");
    auto boundaryParameterForm=boundaryParameterHost?
        qobject_cast<QFormLayout *>(boundaryParameterHost->layout()):nullptr;
    if(boundaryParameterForm) {
        while(boundaryParameterForm->rowCount()) boundaryParameterForm->removeRow(0);
        const bool onBoundary=selection.isSet() && !selectionStale &&
            selection.typeWord()=="vertex" &&
            selectionEntry.contains("boundary_parameters");
        if(!onBoundary) {
            auto label=new QLabel(selection.isSet() && selection.typeWord()=="vertex"?
                QString("The selected vertex is not on a parametric boundary."):
                QString("Select a vertex on a parametric boundary to edit its "
                        "boundary parameters."));
            label->setObjectName("modelBoundaryParameterNote");
            label->setWordWrap(true);
            boundaryParameterForm->addRow(label);
        } else {
            const auto parameters=selectionEntry.value("boundary_parameters").toArray();
            for(int i=0;i<parameters.size();++i) {
                const auto name=QString("p%1").arg(i+1);
                const auto published=parameters.at(i).toString();
                const auto key="boundaryParameter/"+selection.reference()+"/"+name;
                modelPublished.insert(key,published);
                if(modelPending.value(key)==published) modelPending.remove(key);
                const bool pending=modelPending.contains(key);
                auto row=new QWidget;
                auto rowLayout=new FlowLayout(row);
                rowLayout->setContentsMargins(0,0,0,0);
                auto field=new QLineEdit(pending?modelPending.value(key):published);
                field->setObjectName("modelBoundaryParameter_"+name);
                field->setAccessibleName("Boundary parameter "+name);
                auto apply=new QPushButton("Apply");
                apply->setObjectName("modelBoundaryParameterApply_"+name);
                auto state=new QLabel(pending?QString("pending - not yet published"):
                                              QString("applied"));
                state->setObjectName("modelBoundaryParameterState_"+name);
                auto send=[this,field,key,published,name] {
                    QString why;
                    const auto reference=modelSelectionSelector(&why,{"vertex"});
                    if(reference.isEmpty()) {
                        transcript->appendPlainText("[Boundary parameter not "
                            "sent: "+why+"]");
                        return;
                    }
                    if(field->text()==published) {
                        modelPending.remove(key);
                        transcript->appendPlainText("[No change: "+name+" is "
                            "already "+published+" at published precision; no "
                            "command sent]");
                        deferRender(this);
                        return;
                    }
                    modelPending.insert(key,field->text());
                    runModelAction("model.boundary_parameter",
                                   {{"vertex",reference},{"parameter",name},
                                    {"value",field->text()}},
                                   "Boundary parameter "+name);
                };
                connect(apply,&QPushButton::clicked,this,send);
                connect(field,&QLineEdit::returnPressed,this,send);
                Theme::setPublished(field,published);
                rowLayout->addWidget(Theme::fusedRow(field,apply));
                rowLayout->addWidget(state);
                boundaryParameterForm->addRow(
                    (pending?"* ":"")+selection.reference()+"."+name+":",row);
            }
        }
    }

    // ---- what the selection is, and what each button would send -------------
    if(selection.isSet() && !selectionEntry.isEmpty()) {
        QStringList lines;
        lines << "Fixed: "+yesNo(selectionEntry.value("fixed").toBool());
        QStringList named;
        for(const auto &item : selectionEntry.value("constraints").toArray()) {
            const auto c=item.toObject();
            named << (c.contains("name")?c.value("name").toString()
                                        :c.value("number").toString());
        }
        lines << "On constraints: "+(named.isEmpty()?QString("none"):named.join(", "));
        lines << "On boundary: "+(selectionEntry.contains("boundary")?
            selectionEntry.value("boundary").toString()+
            (selectionEntry.value("boundary_negative").toBool()?" (negative)":""):
            QString("none"));
        text("modelFixedLabel",lines.join('\n'));
    } else text("modelFixedLabel",selection.isSet()?
                QString("waiting for the engine's answer"):
                QString("nothing selected"));

    auto previewFor=[this,&selector](const char *buttonName,const QString &valueKey,
                                     const QString &value) {
        auto button=persistentControl<QPushButton *>(buttonName);
        if(!button) return QString();
        const auto spec=Actions::find(button->property("actionId").toString());
        if(!spec) return QString();
        QMap<QString,QString> values;
        if(!value.isEmpty()) values.insert(valueKey,value);
        if(button->property("modelScoped").toBool()) {
            if(selector.isEmpty()) return QString();
            values.insert("selector",selector);
        }
        QString problem;
        const auto command=Actions::preview(*spec,values,&problem);
        return command.isEmpty()?QString(button->text()+": not valid - "+problem)
                                :command;
    };
    const auto constraintNumber=constraintList && constraintList->currentItem()?
        constraintList->currentItem()->data(Qt::UserRole).toString():QString();
    const auto boundaryNumber=boundaryList && boundaryList->currentItem()?
        boundaryList->currentItem()->data(Qt::UserRole).toString():QString();
    QStringList constraintPreview;
    if(!constraintNumber.isEmpty()) {
        if(!selector.isEmpty()) {
            constraintPreview << previewFor("modelConstraintSet","constraint",constraintNumber);
            constraintPreview << previewFor("modelConstraintUnset","constraint",constraintNumber);
        }
        constraintPreview << previewFor("modelConstraintGlobal","constraint",constraintNumber);
        constraintPreview << previewFor("modelConstraintUnglobal","constraint",constraintNumber);
    }
    constraintPreview.removeAll(QString());
    text("modelConstraintPreview",constraintPreview.isEmpty()?
         QString("Nothing to send: choose a constraint, and select an element "
                 "for the two membership commands."):
         "Commands these buttons would send:\n"+constraintPreview.join('\n'));
    QStringList boundaryPreview;
    if(!boundaryNumber.isEmpty() && !selector.isEmpty()) {
        boundaryPreview << previewFor("modelBoundarySet","boundary",boundaryNumber);
        boundaryPreview << previewFor("modelBoundaryUnset","boundary",boundaryNumber);
    }
    boundaryPreview.removeAll(QString());
    text("modelBoundaryPreview",boundaryPreview.isEmpty()?
         QString("Nothing to send: choose a boundary and select an element."):
         "Commands these buttons would send:\n"+boundaryPreview.join('\n'));

    // ---- capability and selection enablement -------------------------------
    for(auto button : modelPanelDock->findChildren<QPushButton *>()) {
        const auto id=button->property("actionId").toString();
        if(id.isEmpty() || !button->objectName().startsWith("model")) continue;
        const auto spec=Actions::find(id);
        if(!spec) continue;
        const auto status=Actions::availability(*spec,publishedValues(),
                                                haveEngineState());
        const bool scoped=button->property("modelScoped").toBool();
        button->setEnabled(status.usable() && (!scoped||!selector.isEmpty()));
        button->setToolTip(!status.usable()?status.explanation:
                           scoped&&selector.isEmpty()?why:spec->summary);
    }
}
