// Phase 14 - mesh operations, with scope always explicit.
//
// The one idea this panel exists to make visible is that scope is a property
// of the command, not of a mode the window happens to be in (D-050). The two
// groups are two sets of different commands:
//
//   * "Whole model" sends commands that carry no element generator at all -
//     `'r'`, `'u'`, `'V'`, `'O'`, `'o'`, `edgeweed x`, `areaweed x`,
//     `edge_divide x`. Nothing about the selection reaches them;
//   * "Selected elements" sends commands whose generator is the phase-12
//     selection's own reference (`edge[7]`, `facet[3]`), and refuses to send
//     at all while no selection is confirmed at the current revision - the
//     same rule the phase-12 edits follow (D-043, D-044).
//
// Everything else here is a view. The element counts and the `mesh_counts`
// block are the engine's own published numbers (D-049), the report of what an
// operation changed is the difference between the snapshot before it and the
// snapshot after it, and the consistency check is the engine's own `check`
// command sent through `Shell::dispatch` like every other control (D-031).
// Nothing in this file computes a mesh quantity, and nothing polls: no
// `recalc`, no state-changing query (D-008).
#include "theme.h"
#include "shell.h"
#include "responsive.h"
#include "actions.h"
#include "engine.h"
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QWidget>
#include <QToolButton>

namespace {

// The counter keys the engine publishes, in the order the panel reports them,
// with the words this GUI uses for them. An engine that publishes none of them
// is reported as unknown, never as zero (the D-041 rule, applied to D-049).
struct CounterName { const char *key, *caption; };
const CounterName counterNames[]={
    {"edge_refines","edges refined"},
    {"facet_refines","facets refined"},
    {"equiangulations","edges switched in equiangulation"},
    {"edgeswaps","edges swapped"},
    {"t1_edgeswaps","T1 edge swaps"},
    {"edge_deletes","edges deleted"},
    {"facet_deletes","facets deleted"},
    {"vertex_dissolves","vertices dissolved"},
    {"edge_dissolves","edges dissolved"},
    {"facet_dissolves","facets dissolved"},
    {"body_dissolves","bodies dissolved"},
    {"vertex_pops","vertices popped"},
    {"edge_pops","edges popped"},
    {"pop_tri_to_edge","triangles popped to edges"},
    {"pop_edge_to_tri","edges popped to triangles"},
    {"pop_quad_to_quad","quadrilaterals popped"},
    {"notches","facets notched"},
};
const char *const countKeys[]={"vertices","edges","facets","bodies","facetedges"};

QMap<QString,QString> flatten(const QJsonObject &object)
{
    QMap<QString,QString> out;
    for(auto it=object.begin();it!=object.end();++it)
        out.insert(it.key(),it.value().toString());
    return out;
}

}

QString Shell::selectionIdentityProblem() const
{
    if(!engine || !engine->haveState) return "the engine has published no state yet";
    if(!selection.isSet())
        return "nothing is selected - pick an element in the viewport "
               "or the element browser first";
    if(selectionStale || selection.revision!=engine->stateRevision)
        return "the selection is not confirmed at the current revision; "
               "the engine is being asked whether that ID still names "
               "the same element";
    if(selection.generation!=engine->stateGeneration)
        return "the selection belongs to a model generation that has "
               "been replaced";
    return {};
}

QString Shell::meshSelectionSelector(QString *why) const
{
    auto refuse=[why](const QString &reason) {
        if(why) *why=reason;
        return QString();
    };
    if(!engine || !engine->haveState)
        return refuse("the engine has published no state yet");
    if(!engine->stateValues.value("model_present").toBool())
        return refuse("no model is loaded");
    const auto problem=selectionIdentityProblem();
    if(!problem.isEmpty()) return refuse(problem);
    if(why) why->clear();
    // The unoriented reference: a mesh operation acts on the element, and the
    // orientation a pick happened to see is not part of what is operated on.
    return selection.reference();
}

void Shell::buildMeshPanel()
{
    auto page=new QWidget;
    auto outer=new QVBoxLayout(page);
    auto compactCounts=new QLabel("-");compactCounts->setObjectName("meshCompactCounts");
    compactCounts->setWordWrap(true);outer->addWidget(compactCounts);

    // ---- what the engine says about the mesh -------------------------------
    auto status=new QGroupBox("Published mesh state");
    status->setObjectName("meshStatusGroup");
    auto statusForm=new QFormLayout(status);
    auto statusRow=[&](const QString &caption,const char *name) {
        auto label=new QLabel("-");
        label->setObjectName(name);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        statusForm->addRow(caption,label);
        return label;
    };
    statusRow("Model:","meshModelLabel");
    statusRow("Elements:","meshCountsLabel");
    statusRow("Engine counters:","meshCountersLabel");
    statusRow("Last operation:","meshOutcomeLabel");
    status->setTitle(QString());
    auto countersToggle=new QToolButton;countersToggle->setObjectName("meshPublishedToggle");
    countersToggle->setText("Published mesh state");countersToggle->setCheckable(true);
    countersToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);countersToggle->setArrowType(Qt::RightArrow);
    outer->addWidget(countersToggle);outer->addWidget(status);status->hide();
    connect(countersToggle,&QToolButton::toggled,status,[countersToggle,status](bool expanded) {
        status->setVisible(expanded);countersToggle->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);
    });

    // ---- whole model -------------------------------------------------------
    // Not one of these commands carries an element generator, so none of them
    // can be quietly narrowed to the selection.
    auto whole=new QGroupBox("Whole model");
    whole->setObjectName("meshWholeGroup");
    auto wholeBox=new QVBoxLayout(whole);
    auto explainWhole=new QLabel(
        "These commands carry no element generator: they act on the entire "
        "surface whatever is selected.");
    explainWhole->setWordWrap(true);
    wholeBox->addWidget(explainWhole);
    auto wholeGrid=new FlowLayout;
    auto wholeButton=[&](const QString &caption,const QString &actionId,
                         const char *name,const QString &origin) {
        auto button=new QPushButton(caption);
        button->setObjectName(name);
        const auto spec=Actions::find(actionId);
        button->setToolTip(spec?spec->summary:QString());
        button->setProperty("actionId",actionId);
        button->setProperty("meshScope","whole");
        Theme::setRole(button,"command",spec&&!spec->icon.isEmpty()?spec->icon:"grid-2x2");
        connect(button,&QPushButton::clicked,this,[this,actionId,origin] {
            runMeshAction(actionId,{},origin);
        });
        wholeGrid->addWidget(button);
        return button;
    };
    wholeButton("Refine every element","mesh.refine",
                "meshRefineWhole","Mesh refine (whole model)");
    wholeButton("Equiangulate","mesh.equiangulate",
                "meshEquiangulateWhole","Mesh equiangulate (whole model)");
    wholeButton("Average every vertex","mesh.average",
                "meshAverageWhole","Mesh average (whole model)");
    wholeButton("Pop non-minimal edges","mesh.pop",
                "meshPopEdgesWhole","Mesh pop edges (whole model)");
    wholeButton("Pop non-minimal vertices","mesh.pop_vertices",
                "meshPopVerticesWhole","Mesh pop vertices (whole model)");
    wholeBox->addLayout(wholeGrid);

    // The three thresholded whole-model operations. The value is one argument
    // of one command; the form shows the command before it is sent.
    auto thresholdGrid=new QGridLayout;
    int thresholdRow=0;
    auto thresholdField=[&](const QString &caption,const QString &actionId,
                            const QString &parameter,const char *fieldName,
                            const char *buttonName,const QString &origin) {
        const auto spec=Actions::find(actionId);
        auto field=new QLineEdit(spec&&!spec->parameters.isEmpty()?
                                 spec->parameters.first().defaultValue:QString());
        field->setObjectName(fieldName);
        field->setAccessibleName(caption);
        auto button=new QPushButton("Apply");
        button->setObjectName(buttonName);
        button->setToolTip(spec?spec->summary:QString());
        button->setProperty("actionId",actionId);
        button->setProperty("meshScope","whole");
        // D-253 apply suffix: a check icon while the field holds the value last
        // sent (or the default), "Apply" once it is edited.
        Theme::bindApply(field,button);
        Theme::setPublished(field,field->text());
        auto send=[this,actionId,parameter,field,origin] {
            if(runMeshAction(actionId,{{parameter,field->text()}},origin))Theme::setPublished(field,field->text());
        };
        connect(button,&QPushButton::clicked,this,send);
        connect(field,&QLineEdit::returnPressed,this,send);
        thresholdGrid->addWidget(new QLabel(caption),thresholdRow,0);
        thresholdGrid->addWidget(Theme::fusedRow(field,button),thresholdRow,1);
        ++thresholdRow;
    };
    thresholdField("Delete edges shorter than","mesh.weed","minlength",
                   "meshWeedField","meshWeedApply","Mesh edgeweed (whole model)");
    thresholdField("Delete facets smaller than","mesh.areaweed","minarea",
                   "meshAreaweedField","meshAreaweedApply","Mesh areaweed (whole model)");
    thresholdField("Divide edges longer than","mesh.divide_long_short","maxlength",
                   "meshDivideField","meshDivideApply","Mesh edge_divide (whole model)");
    wholeBox->addLayout(thresholdGrid);
    outer->insertWidget(1,whole);

    // ---- selected elements -------------------------------------------------
    // Every command here carries the selection's own reference as its element
    // generator, and none of them is sent while that reference does not exist.
    auto scoped=new QGroupBox("Selected elements");
    scoped->setObjectName("meshSelectedGroup");
    auto scopedBox=new QVBoxLayout(scoped);
    auto selectionLabel=new QLabel("-");
    selectionLabel->setObjectName("meshSelectionLabel");
    selectionLabel->setWordWrap(true);
    selectionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    scopedBox->addWidget(selectionLabel);
    auto preview=new QLabel("-");
    preview->setObjectName("meshSelectedPreview");
    preview->setWordWrap(true);
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto modeBox=[&](const char *name,const QString &actionId) {
        auto combo=new QComboBox;
        combo->setObjectName(name);
        if(auto spec=Actions::find(actionId))
            for(const auto &parameter : spec->parameters)
                if(parameter.kind==ParamSpec::Enum) combo->addItems(parameter.choices);
        connect(combo,&QComboBox::currentIndexChanged,this,
                [this](int) { renderMesh(); });
        return combo;
    };
    auto averageMode=modeBox("meshAverageMode","mesh.average_selected");
    auto swapMode=modeBox("meshSwapMode","mesh.edgeswap");
    auto popMode=modeBox("meshPopMode","mesh.pop_modes");

    auto scopedGrid=new QGridLayout;
    int scopedRow=0;
    auto scopedButton=[&](const QString &caption,const QString &actionId,
                          const char *name,const QString &origin,
                          QComboBox *mode) {
        auto button=new QPushButton(caption);
        button->setObjectName(name);
        const auto spec=Actions::find(actionId);
        button->setToolTip(spec?spec->summary:QString());
        button->setProperty("actionId",actionId);
        button->setProperty("meshScope","selected");
        // Deleting or dissolving elements cannot be undone by the GUI (D-253 caution).
        const bool removes=actionId.contains("delete") || actionId.contains("dissolve");
        Theme::setRole(button,removes?"caution":"command",removes?"trash-2":(spec&&!spec->icon.isEmpty()?spec->icon:"grid-2x2"));
        connect(button,&QPushButton::clicked,this,[this,actionId,origin,mode] {
            runSelectionMeshAction(actionId,origin,mode?mode->currentText():QString());
        });
        if(mode) {
            // The mode above its command, so the command keeps the full width.
            scopedGrid->addWidget(mode,scopedRow++,0,1,2);
            scopedGrid->addWidget(button,scopedRow,0,1,2);
        } else {
            scopedGrid->addWidget(button,scopedRow,0,1,2);
        }
        ++scopedRow;
        button->setProperty("meshMode",mode?mode->objectName():QString());
        return button;
    };
    scopedButton("Refine selection","mesh.refine_selected",
                 "meshRefineSelected","Mesh refine (selection)",nullptr);
    scopedButton("Equiangulate selection","mesh.equiangulate_selected",
                 "meshEquiangulateSelected","Mesh equiangulate (selection)",nullptr);
    scopedButton("Average selection","mesh.average_selected",
                 "meshAverageSelected","Mesh average (selection)",averageMode);
    scopedButton("Swap selection","mesh.edgeswap",
                 "meshSwapSelected","Mesh edge swap (selection)",swapMode);
    scopedButton("Pop selection","mesh.pop_selected",
                 "meshPopSelected","Mesh pop (selection)",nullptr);
    scopedButton("Directed pop","mesh.pop_modes",
                 "meshPopModeSelected","Mesh directed pop (selection)",popMode);
    scopedButton("Dissolve selection","mesh.dissolve_selected",
                 "meshDissolveSelected","Mesh dissolve (selection)",nullptr);
    scopedButton("Delete selection","mesh.delete_selected",
                 "meshDeleteSelected","Mesh delete (selection)",nullptr);
    scopedBox->addLayout(scopedGrid);
    // 21al2: where-clause builders, whole model or one captured selection.
    auto guidedRow=new QHBoxLayout;
    const struct { const char *caption,*actionId,*name; } guided[]={
        {"Delete matching...","mesh.delete_where","meshDeleteWhere"},
        {"Dissolve matching...","mesh.dissolve_where","meshDissolveWhere"}};
    for(const auto &entry : guided) {
        const QString actionId=entry.actionId,name=entry.name;
        auto button=new QPushButton(entry.caption);
        button->setObjectName(name);
        if(auto spec=Actions::find(actionId)) button->setToolTip(spec->summary);
        button->setProperty("actionId",actionId);
        connect(button,&QPushButton::clicked,this,[this,actionId] { openActionForm(actionId); });
        Theme::setRole(button,"caution","trash-2");
        guidedRow->addWidget(button);
    }
    scopedBox->addLayout(guidedRow);
    scopedBox->addWidget(preview);
    outer->addWidget(scoped);

    // ---- the engine's own consistency check --------------------------------
    auto checks=new QGroupBox("Checks");
    checks->setObjectName("meshCheckGroup");
    auto checkBox=new QVBoxLayout(checks);
    auto runCheck=new QPushButton("Run consistency check");
    runCheck->setObjectName("meshRunCheck");
    Theme::setRole(runCheck,"command","scan");
    runCheck->setToolTip("Sends the engine's own `check` command, which walks "
                         "the element connectivity and reports what it finds.");
    connect(runCheck,&QPushButton::clicked,this,[this] {
        runMeshAction("analysis.consistency",{},"Mesh consistency check");
    });
    checkBox->addWidget(runCheck);
    auto checkNote=new QLabel(
        "`check` reports its findings in the console. A topology change also "
        "re-confirms the selection: the engine is asked whether the packed ID "
        "still names the same element, and the selection is dropped rather "
        "than retargeted if it does not.");
    checkNote->setWordWrap(true);
    checkBox->addWidget(checkNote);
    outer->addWidget(checks);
    outer->addStretch(1);

    auto scroll=new QScrollArea;
    scroll->setObjectName("meshScroll");
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());

    meshDock=new QDockWidget("Mesh",this);
    meshDock->setObjectName("mesh");
    meshDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,meshDock);
    tabifyDockWidget(inspectorDock,meshDock);
    inspectorDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->insertAction(action->menu()->actions().value(5),
                                         meshDock->toggleViewAction());
    renderMesh();
}

// The Selected elements buttons and the VP6 viewport context menu both send a
// scoped operation here, so both carry the same generator and refuse alike.
bool Shell::runSelectionMeshAction(const QString &actionId,const QString &origin,
                                   const QString &mode)
{
    QString why;
    const auto selector=meshSelectionSelector(&why);
    if(selector.isEmpty()) {
        transcript->appendPlainText("[Selection-scoped mesh operation "
            "not sent: "+why+"]");
        return false;
    }
    QMap<QString,QString> values{{"selector",selector}};
    if(!mode.isEmpty()) values.insert("mode",mode);
    return runMeshAction(actionId,values,origin);
}

bool Shell::runMeshAction(const QString &id,const QMap<QString,QString> &values,
                          const QString &origin)
{
    // What the state looked like before, so the report of what the operation
    // changed is a difference between two published snapshots rather than a
    // number this panel worked out for itself.
    MeshOutcome outcome;
    outcome.scope=origin.contains("(selection)")?QString("selection"):
                  origin.contains("(whole model)")?QString("whole model"):
                  QString("model");
    if(engine && engine->haveState) {
        outcome.countsBefore=flatten(engine->stateValues.value("counts").toObject());
        outcome.meshBefore=flatten(engine->stateValues.value("mesh_counts").toObject());
        outcome.revisionBefore=engine->stateRevision;
        outcome.generation=engine->stateGeneration;
    }
    outcome.selectionBefore=selection.isSet()?selection.reference():QString();
    const auto before=lastDispatched;
    const bool sent=runAction(id,values,origin);
    if(sent) {
        outcome.command=lastDispatched;
        meshOutcome=outcome;
        meshPending=true;
    } else {
        // A refused action is not an operation: the previous report stands and
        // nothing is invented for it.
        lastDispatched=before;
    }
    renderMesh();
    return sent;
}

void Shell::renderMesh()
{
    if(!meshDock) return;
    const bool have=engine && engine->haveState;
    const bool loaded=have && engine->stateValues.value("model_present").toBool();
    const auto counts=have?flatten(engine->stateValues.value("counts").toObject())
                          :QMap<QString,QString>();
    const auto mesh=have?flatten(engine->stateValues.value("mesh_counts").toObject())
                        :QMap<QString,QString>();
    auto text=[this](const char *name,const QString &value) {
        if(auto label=persistentControl<QLabel *>(name)) label->setText(value);
    };

    text("meshModelLabel",!loaded?QString("no model loaded"):
         engine->stateValues.value("representation").toString()+", "+
         engine->stateValues.value("model_type").toString()+
         " model at revision "+QString::number(engine->stateRevision));
    QStringList countText;
    for(const char *key : countKeys)
        countText << QString::fromLatin1(key)+" "+
                     counts.value(QString::fromLatin1(key),QString("-"));
    text("meshCountsLabel",loaded?countText.join(", "):QString("-"));
    text("meshCompactCounts",loaded?QStringLiteral("V %1 \u00b7 E %2 \u00b7 F %3")
        .arg(counts.value("vertices","-")).arg(counts.value("edges","-")).arg(counts.value("facets","-")):QString("-"));

    if(!loaded) text("meshCountersLabel","-");
    else if(mesh.isEmpty())
        text("meshCountersLabel","unknown - this engine build publishes no "
             "mesh_counts block");
    else {
        QStringList nonZero;
        for(const auto &name : counterNames) {
            const auto value=mesh.value(QString::fromLatin1(name.key));
            if(value.isEmpty()||value=="0") continue;
            nonZero << value+" "+QString::fromLatin1(name.caption);
        }
        text("meshCountersLabel",nonZero.isEmpty()?
             QString("every counter is 0"):nonZero.join("; ")+
             " (each is the engine's own count from its most recent batch of "
             "that operation)");
    }

    // The difference between the snapshot before the operation and the one
    // after it. Until a newer revision is published there is nothing to
    // report, and that is what is said.
    if(meshPending && have && engine->stateRevision!=meshOutcome.revisionBefore &&
       engine->stateGeneration==meshOutcome.generation) {
        meshOutcome.countsAfter=counts;
        meshOutcome.meshAfter=mesh;
        meshOutcome.revisionAfter=engine->stateRevision;
        meshOutcome.complete=true;
        meshPending=false;
    }
    if(meshOutcome.command.isEmpty()) text("meshOutcomeLabel","none yet");
    else if(!meshOutcome.complete)
        text("meshOutcomeLabel",meshOutcome.command+
             " - sent; waiting for the engine's next published boundary");
    else {
        QStringList moved;
        for(const char *key : countKeys) {
            const auto name=QString::fromLatin1(key);
            const auto before=meshOutcome.countsBefore.value(name);
            const auto after=meshOutcome.countsAfter.value(name);
            if(before==after||before.isEmpty()||after.isEmpty()) continue;
            moved << name+" "+before+" -> "+after;
        }
        QStringList reported;
        for(const auto &name : counterNames) {
            const auto key=QString::fromLatin1(name.key);
            const auto after=meshOutcome.meshAfter.value(key);
            if(after.isEmpty()||after=="0") continue;
            if(meshOutcome.meshBefore.value(key)==after) continue;
            reported << after+" "+QString::fromLatin1(name.caption);
        }
        text("meshOutcomeLabel",meshOutcome.command+"  ["+meshOutcome.scope+"]  "+
             (moved.isEmpty()?QString("element counts unchanged"):moved.join(", "))+
             (reported.isEmpty()?QString():"; engine reported "+reported.join(", ")));
    }

    // The selection, and what a scoped command would therefore be.
    QString why;
    const auto selector=meshSelectionSelector(&why);
    text("meshSelectionLabel",selector.isEmpty()?
         "No selection-scoped operation can be sent: "+why:
         "Selected: "+selector+" ("+selection.typeWord()+", confirmed at "
         "revision "+QString::number(selection.revision)+")");
    QString previewText;
    if(selector.isEmpty()) previewText="Commands here stay unsent until a "
        "selection is confirmed; they are never widened to the whole model.";
    else {
        QStringList lines;
        for(auto button : findChildren<QPushButton *>()) {
            const auto id=button->property("actionId").toString();
            if(id.isEmpty()||button->property("meshScope").toString()!="selected")
                continue;
            QMap<QString,QString> values{{"selector",selector}};
            const auto modeName=button->property("meshMode").toString();
            if(!modeName.isEmpty())
                if(auto combo=persistentControl<QComboBox *>(modeName))
                    values.insert("mode",combo->currentText());
            QString problem;
            if(auto spec=Actions::find(id)) {
                const auto command=Actions::preview(*spec,values,&problem);
                lines << (command.isEmpty()?button->text()+": not valid - "+problem
                                           :command);
            }
        }
        previewText="Commands these buttons would send:\n"+lines.join('\n');
    }
    text("meshSelectedPreview",previewText);

    for(auto button : findChildren<QPushButton *>()) {
        const auto id=button->property("actionId").toString();
        if(id.isEmpty()) continue;
        const auto spec=Actions::find(id);
        if(!spec) continue;
        const auto status=Actions::availability(*spec,publishedValues(),
                                                haveEngineState());
        const bool scoped=button->property("meshScope").toString()=="selected";
        // A disabled or unknown capability, and a missing selection, are two
        // different reasons; the button says which one stopped it.
        button->setEnabled(status.usable() && (!scoped||!selector.isEmpty()));
        button->setToolTip(!status.usable()?status.explanation:
                           scoped&&selector.isEmpty()?why:spec->summary);
    }
}
