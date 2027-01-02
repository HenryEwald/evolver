// Phase 16 - named quantities and advanced analysis.
//
// This panel is deliberately a thin client.  Quantity and method rows are
// metadata from the engine's quantity registry, second-order settings are the
// globals the Hessian code actually reads, and every operation is an action
// registry form dispatched through the same command route as the console.
#include "theme.h"
#include "shell.h"
#include "refreshprobe.h"
#include "actions.h"
#include "manualbrowser.h"
#include "engine.h"
#include "responsive.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollBar>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {
QJsonObject secondOrder(Engine *engine)
{
    return engine && engine->haveState
        ? engine->stateValues.value("second_order").toObject() : QJsonObject();
}
QStringList optionalBuildActions()
{
    return {"analysis.metis","analysis.kmetis","analysis.body_metis","analysis.metis_readjust",
            "analysis.ometis","hessian.metis_factor","parallel.repartition","parallel.parallel_exec",
            "parallel.task_exec"};
}
QStringList platformWords()
{
    return {"big_endian","little_endian","debug","itdebug","memdebug","assume_oriented","autorecalc","mpi_debug"};
}
QStringList diagnosticActions()
{
    return {"diag.free_discards","diag.dump_memlist","diag.flush_counts","diag.reset_counts",
            "diag.reorder_storage","diag.renumber_all","analysis.profiling_times",
            "analysis.print_profiling","analysis.reset_profiling"};
}
QStringList outputActions()
{
    return {"output.quiet","output.quietgo","output.verbose","output.quietload",
            "output.break_after_warning","output.show_all_quantities","output.warning_messages",
            "program.exec","program.exec_sprintf","program.subcommand"};
}
QStringList secondOrderFlowActions()
{
    QStringList ids={"analysis.saddle","analysis.saddle_limit","analysis.lanczos",
        "analysis.lanczos_count","analysis.sobolev","analysis.sobolev_seek",
        "analysis.dirichlet","analysis.dirichlet_seek","hessian.metric_convert",
        "hessian.blas_flag"};
    for(const auto &action : Actions::all())
        if(action.id.startsWith("hessian_menu.")) ids << action.id;
    return ids;
}
}

void Shell::buildAnalysisPanel()
{
    auto page=new QWidget;
    auto outer=new QVBoxLayout(page);
    const auto report=Actions::find("analysis.quantity_report");
    auto note=new QLabel("Engine-published quantities. <a href=\""+
        Actions::manualUrl(*report,Actions::documentationRoot())+"\">Manual</a>");
    note->setWordWrap(true);note->setForegroundRole(QPalette::PlaceholderText);ManualBrowser::bind(note);
    note->setObjectName("analysisNote");outer->addWidget(note);

    auto quantities=new QGroupBox("Named quantities and method instances");
    auto qbox=new QVBoxLayout(quantities);
    auto qsummary=new QLabel("-"); qsummary->setObjectName("analysisQuantitySummary");
    qsummary->setWordWrap(true); qbox->addWidget(qsummary);
    auto qlist=new QListWidget; qlist->setObjectName("analysisQuantityList"); qbox->addWidget(qlist);
    auto mlist=new QListWidget; mlist->setObjectName("analysisMethodList"); qbox->addWidget(mlist);
    auto qform=new QFormLayout;
    auto qchoice=new QComboBox; qchoice->setObjectName("analysisQuantityChoice");
    auto qattr=new QComboBox; qattr->setObjectName("analysisQuantityAttribute");
    qattr->addItems({"modulus","target","tolerance","volconst"});
    auto qvalue=new QLineEdit; qvalue->setObjectName("analysisQuantityValue");
    auto qapply=new QPushButton("Apply quantity setting"); qapply->setObjectName("analysisQuantityApply");
    qform->addRow("Quantity:",qchoice); qform->addRow("Attribute:",qattr);
    qapply->setAccessibleName("Apply quantity setting"); qvalue->setAccessibleName("Quantity value");
    qform->addRow("Value:",Theme::fusedRow(qvalue,qapply)); qbox->addLayout(qform);
    connect(qapply,&QPushButton::clicked,this,[this,qchoice,qattr,qvalue] {
        const auto id="quantity."+qattr->currentText();
        runAnalysisAction(id,{{"name",qchoice->currentText()},{"value",qvalue->text()}},
                          "Quantities panel");
    });
    auto mform=new QFormLayout;
    auto mchoice=new QComboBox; mchoice->setObjectName("analysisMethodChoice");
    auto mvalue=new QLineEdit; mvalue->setObjectName("analysisMethodValue");
    auto mapply=new QPushButton("Apply method modulus"); mapply->setObjectName("analysisMethodApply");
    mapply->setAccessibleName("Apply method modulus"); mvalue->setAccessibleName("Method modulus");
    mform->addRow("Method instance:",mchoice); mform->addRow("Modulus:",Theme::fusedRow(mvalue,mapply)); qbox->addLayout(mform);
    connect(mapply,&QPushButton::clicked,this,[this,mchoice,mvalue] {
        runAnalysisAction("quantity.method_modulus",
            {{"name",mchoice->currentText()},{"value",mvalue->text()}},"Quantities panel");
    });
    outer->addWidget(quantities);

    auto information=new QGroupBox("Information");
    information->setObjectName("informationPanel");
    auto informationBox=new QVBoxLayout(information);
    auto informationNote=new QLabel("Read current engine reports in the Console, or captured element values in Selection. Each form shows the exact command and its local manual. History and date/time reflect the instant you read them.");
    informationNote->setWordWrap(true); informationBox->addWidget(informationNote);
    for(const auto &id : QStringList{"history","list_procedures","datafilename","date_and_time","topinfo","bottominfo","total","length","area","valence","oid"}) {
        const auto action=Actions::find("analysis."+id);
        auto button=new QPushButton(action->title);
        button->setObjectName("information_"+id);
        button->setToolTip(action->summary);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm("analysis."+id); });
        Theme::setListRow(button,action->icon.isEmpty()?"info":action->icon);
        informationBox->addWidget(button);
    }
    outer->addWidget(information);

    auto curvature=new QGroupBox("Curvature energy settings");
    curvature->setObjectName("curvatureSettingsPanel");
    auto curvatureBox=new QFormLayout(curvature);
    for(const auto &word : QStringList{"boundary_curvature","normal_curvature","mean_curvature_integral","sqgauss","conf_edge","div_normal_curvature","kusner","effective_area"}) {
        auto button=new QPushButton(word); button->setObjectName("curvatureControl_"+word);
        auto state=new QLabel("unknown"); state->setObjectName("curvatureState_"+word);
        connect(button,&QPushButton::clicked,this,[this,word] { openActionForm("curvature."+word); });
        Theme::setListRow(button,"sliders-horizontal");
        curvatureBox->addRow(button,state);
    }
    outer->addWidget(curvature);

    // 21aw: console output switches and string execution.
    auto output=new QGroupBox("Console output and execution");
    output->setObjectName("outputSettingsPanel");
    auto outputBox=new QFormLayout(output);
    for(const auto &id : outputActions()) {
        const auto action=Actions::find(id);
        auto button=new QPushButton(action->title); button->setObjectName("outputControl_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        Theme::setListRow(button,action->icon.isEmpty()?"terminal":action->icon);
        auto state=new QLabel(id.startsWith("output.") && id!="output.warning_messages"?"unknown":"");
        state->setObjectName("outputState_"+id.section('.',1));
        outputBox->addRow(button,state);
    }
    outer->addWidget(output);

    // 21ay: memory and profiling diagnostics.
    auto diagnostics=new QGroupBox("Memory and profiling diagnostics");
    diagnostics->setObjectName("memoryDiagnosticsPanel");
    auto diagnosticsBox=new QVBoxLayout(diagnostics);
    auto diagnosticsNote=new QLabel("Developer diagnostics. renumber_all and reorder_storage change element ids or order; "
        "every selection must be captured again afterwards.");
    diagnosticsNote->setWordWrap(true); diagnosticsBox->addWidget(diagnosticsNote);
    for(const auto &id : diagnosticActions()) {
        const auto action=Actions::find(id);
        auto button=new QPushButton(action->title); button->setObjectName("diagnosticControl_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        Theme::setListRow(button,action->icon.isEmpty()?"layers":action->icon);
        diagnosticsBox->addWidget(button);
    }
    outer->addWidget(diagnostics);

    // 21az: platform and developer switches with published state.
    auto platform=new QGroupBox("Platform and developer toggles");
    platform->setObjectName("platformTogglesPanel");
    auto platformBox=new QFormLayout(platform);
    for(const auto &word : platformWords()) {
        const auto action=Actions::find("platform."+word);
        auto button=new QPushButton(action->title); button->setObjectName("platformControl_"+word);
        connect(button,&QPushButton::clicked,this,[this,word] { openActionForm("platform."+word); });
        Theme::setListRow(button,"settings-2");
        auto state=new QLabel("unknown"); state->setObjectName("platformState_"+word);
        platformBox->addRow(button,state);
    }
    outer->addWidget(platform);

    // 21ba: optional METIS and MPI builds; disabled controls name the reason.
    auto optional=new QGroupBox("Optional builds: METIS and MPI");
    optional->setObjectName("optionalBuildsPanel");
    auto optionalBox=new QVBoxLayout(optional);
    for(const auto &id : optionalBuildActions()) {
        const auto action=Actions::find(id);
        auto button=new QPushButton(action->title); button->setObjectName("optionalControl_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        Theme::setListRow(button,"box");
        optionalBox->addWidget(button);
    }
    outer->addWidget(optional);

    auto geometry=new QGroupBox("Geometry queries");
    geometry->setObjectName("geometryQueriesPanel");
    auto geometryBox=new QVBoxLayout(geometry);
    auto geometryNote=new QLabel("Capture a confirmed element in Selection, then read explicitly. midv requires a quadratic edge; dihedral uses soap-film edges or string vertices. sqcurve reads the engine curvature routine; star-method curvature is separate.");
    geometryNote->setWordWrap(true); geometryBox->addWidget(geometryNote);
    for(const auto &id : QStringList{"mid_edge","mid_facet","midv","tetra_point","triple_point","axial_point","dihedral","sqcurve"}) {
        const auto action=Actions::find("analysis."+id);
        auto button=new QPushButton(action->title); button->setObjectName("geometryQuery_"+id);
        button->setToolTip(action->summary);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm("analysis."+id); });
        Theme::setListRow(button,"ruler");
        geometryBox->addWidget(button);
    }
    outer->addWidget(geometry);

    auto operations=new QGroupBox("Second-order operations and diagnostics");
    auto operationForm=new QFormLayout(operations);
    auto hessian=new QPushButton("Hessian step"); hessian->setObjectName("analysisHessian");
    connect(hessian,&QPushButton::clicked,this,[this] {
        runAnalysisAction("analysis.hessian",{},"Advanced analysis");
    });
    auto seekValue=new QLineEdit("1"); seekValue->setObjectName("analysisSeekValue");
    auto seek=new QPushButton("Hessian seek"); seek->setObjectName("analysisSeek");
    connect(seek,&QPushButton::clicked,this,[this,seekValue] {
        runAnalysisAction("analysis.hessian_seek",{{"maxscale",seekValue->text()}},
                          "Advanced analysis");
    });
    auto solveSteps=new QLineEdit; solveSteps->setObjectName("analysisSolveSteps");
    solveSteps->setPlaceholderText("Step limit (50)");
    auto solve=new QPushButton("Solve to equilibrium"); solve->setObjectName("analysisSolve");
    connect(solve,&QPushButton::clicked,this,[this,solveSteps] {
        runAnalysisAction("analysis.solve",{{"steps",solveSteps->text()}},"Advanced analysis");
    });
    auto solveStatus=new QLabel; solveStatus->setObjectName("analysisSolveStatus"); solveStatus->setWordWrap(true);
    auto consistency=new QPushButton("Consistency check");
    consistency->setObjectName("analysisConsistency");
    connect(consistency,&QPushButton::clicked,this,[this] {
        runAnalysisAction("analysis.consistency",{},"Advanced analysis");
    });
    auto metis=new QPushButton("Use METIS factorization");
    metis->setObjectName("analysisMetisFactor");
    connect(metis,&QPushButton::clicked,this,[this] {
        runAnalysisAction("hessian.metis_factor",{},"Advanced analysis");
    });
    Theme::setRole(hessian,"command","step-forward"); Theme::setRole(seek,"command","search");
    Theme::setRole(solve,"command","step-forward");
    Theme::setRole(consistency,"command","scan"); Theme::setRole(metis,"command","layers");
    // Responsive::tame stacks these pairs when the dock is narrow.
    operationForm->addRow(hessian,consistency);
    operationForm->addRow(seekValue,seek);
    operationForm->addRow(solveSteps,solve);
    operationForm->addRow(solveStatus);
    operationForm->addRow(metis);
    auto selector=new QLineEdit("edges"); selector->setObjectName("analysisHistogramSelector");
    auto expression=new QLineEdit("length"); expression->setObjectName("analysisHistogramExpression");
    auto histogram=new QPushButton("Print histogram"); histogram->setObjectName("analysisHistogram");
    connect(histogram,&QPushButton::clicked,this,[this,selector,expression] {
        runAnalysisAction("analysis.histogram",{{"mode","histogram"},
            {"selector",selector->text()},{"expression",expression->text()}},"Advanced analysis");
    });
    Theme::setRole(histogram,"command","list-ordered");
    operationForm->addRow(selector,expression);
    operationForm->addRow(histogram);
    outer->addWidget(operations);

    // 21at: the remaining second-order commands, metric flows and the
    // hessian_menu choices, each a registry form with its exact preview.
    auto flows=new QGroupBox("Saddle, Lanczos, metric flows and Hessian menu");
    flows->setObjectName("secondOrderFlowsPanel");
    auto flowsBox=new QVBoxLayout(flows);
    auto flowsNote=new QLabel("Hessian menu forms answer only their listed prompts and exit the menu. "
        "Unavailable controls show the engine's published reason.");
    flowsNote->setWordWrap(true); flowsBox->addWidget(flowsNote);
    for(const auto &id : secondOrderFlowActions()) {
        const auto action=Actions::find(id);
        auto button=new QPushButton(action->title); button->setObjectName("secondOrder_"+id);
        connect(button,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        Theme::setListRow(button,"step-forward");
        flowsBox->addWidget(button);
    }
    outer->addWidget(flows);

    auto settings=new QGroupBox("Published Hessian settings");
    auto settingsBox=new QVBoxLayout(settings);
    auto factor=new QLabel("-"); factor->setObjectName("analysisFactorizer"); settingsBox->addWidget(factor);
    const QList<QPair<QString,QString>> toggles={
        {"Normal motion","normal"},{"One normal at junctions","normal_one"},
        {"Normal metric","normal_perp"},{"Finite-difference Hessian","finite_difference"},
        {"Quiet Hessian diagnostics","quiet"},{"Linear metric","linear_metric"},
        {"Inverse metric","inverse_metric"},{"Named quantities only","quantities_only"},
        {"Bunch-Kaufman pivoting","bunch_kaufman"},
        {"Minimize squared gradient","squared_gradient"},
        {"Force positive definite","force_positive_definite"},
        {"Sparse constraints","sparse_constraints"},
        {"Sparse function quantities","function_quantity_sparse"}};
    for(const auto &item : toggles) {
        auto box=new QCheckBox(item.first); box->setObjectName("analysisToggle_"+item.second);
        connect(box,&QCheckBox::clicked,this,[this,box,key=item.second](bool on) {
            if(analysisRefreshing) return;
            runAnalysisAction("hessian."+key,{{"state",on?"on":"off"}},"Hessian settings");
        });
        settingsBox->addWidget(box);
    }
    outer->addWidget(settings); outer->addStretch(1);

    auto scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());
    analysisDock=new QDockWidget("Advanced Analysis",this);
    analysisDock->setObjectName("advancedAnalysis"); analysisDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,analysisDock);
    tabifyDockWidget(modelPanelDock,analysisDock); modelPanelDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->addAction(analysisDock->toggleViewAction());
    renderAnalysis();
}

bool Shell::runAnalysisAction(const QString &id,const QMap<QString,QString> &values,
                              const QString &origin)
{
    const bool sent=runAction(id,values,origin);
    renderAnalysis();
    return sent;
}

void Shell::renderAnalysis()
{
    if(!analysisDock) return;
    REFRESH_PROBE("Shell::renderAnalysis");
    struct ResponsivePanel {
        QScrollArea *scroll;
        ~ResponsivePanel(){REFRESH_PROBE("Responsive::tame (Analysis)");if(scroll)Responsive::tame(scroll->widget(),scroll->viewport());}
    } responsivePanel{qobject_cast<QScrollArea *>(analysisDock->widget())};
    analysisRefreshing=true;
    const bool have=engine && engine->haveState &&
        engine->stateValues.value("model_present").toBool();
    const auto caps=have?engine->stateValues.value("capabilities").toObject():QJsonObject();
    const auto quantities=have?engine->stateValues.value("quantities").toArray():QJsonArray();
    auto qlist=persistentControl<QListWidget *>("analysisQuantityList");
    auto mlist=persistentControl<QListWidget *>("analysisMethodList");
    auto qchoice=persistentControl<QComboBox *>("analysisQuantityChoice");
    auto mchoice=persistentControl<QComboBox *>("analysisMethodChoice");
    const auto oldq=qchoice->currentText(),oldm=mchoice->currentText();
    // Each snapshot rebuilds both lists; keep the highlighted row (by its
    // name, the text before the first space) and the scroll position, so a
    // row shown from the model tree stays shown while the model evolves.
    struct ListView { QString name; int scroll=0; };
    auto saveList=[](QListWidget *list) {
        ListView view; view.scroll=list->verticalScrollBar()->value();
        if(auto item=list->currentItem()) view.name=item->text().section(' ',0,0);
        return view;
    };
    const auto qview=saveList(qlist),mview=saveList(mlist);
    qlist->clear(); mlist->clear(); qchoice->clear(); mchoice->clear();
    int methods=0;
    for(const auto &item : quantities) {
        const auto q=item.toObject();
        const auto name=q.value("name").toString();
        qchoice->addItem(name);
        qlist->addItem(name+" ["+q.value("kind").toString()+"] value "+
            q.value("value").toString()+"  modulus "+q.value("modulus").toString()+
            (q.value("stale").toBool()?"  (stale)":""));
        for(const auto &methodItem : q.value("methods").toArray()) {
            const auto m=methodItem.toObject();
            const auto mn=m.value("name").toString();
            mchoice->addItem(mn); ++methods;
            mlist->addItem(mn+" -> "+m.value("method").toString()+" on "+
                m.value("element_type").toString()+"  value "+m.value("value").toString()+
                "  modulus "+m.value("modulus").toString()+
                // 21ao: the method options the declaration listing prints.
                (m.value("global").toBool()?"  global":"")+
                (m.value("ignore_constraints").toBool()?"  ignore_constraints":"")+
                (m.value("ignore_fixed").toBool()?"  ignore_fixed":""));
        }
    }
    auto restoreList=[](QListWidget *list,const ListView &view) {
        if(!view.name.isEmpty())
            for(int i=0;i<list->count();++i)
                if(list->item(i)->text().section(' ',0,0)==view.name) { list->setCurrentRow(i); break; }
        list->verticalScrollBar()->setValue(view.scroll);
    };
    restoreList(qlist,qview); restoreList(mlist,mview);
    if(qchoice->findText(oldq)>=0) qchoice->setCurrentText(oldq);
    if(mchoice->findText(oldm)>=0) mchoice->setCurrentText(oldm);
    persistentControl<QLabel *>("analysisQuantitySummary")->setText(!have?
        "No model state published.":QString("%1 quantities, %2 attached method instances%3; everything_quantities %4")
        .arg(quantities.size()).arg(methods)
        .arg(engine->stateValues.value("detail_truncated").toBool()?"; detail truncated":"")
        .arg(engine->stateValues.value("everything_quantities").toBool()?1:0));
    qchoice->setEnabled(!quantities.isEmpty()); mchoice->setEnabled(methods>0);
    persistentControl<QPushButton *>("analysisQuantityApply")->setEnabled(!quantities.isEmpty());
    persistentControl<QPushButton *>("analysisMethodApply")->setEnabled(methods>0);
    // A disabled control names its condition (UI sweep).
    const QString noQuantities=!have?"No model state published":"The model has no named quantities";
    const QString noMethods=!have?"No model state published":"The model has no attached method instances";
    persistentControl<QPushButton *>("analysisQuantityApply")->setToolTip(quantities.isEmpty()?noQuantities:QString());
    persistentControl<QPushButton *>("analysisMethodApply")->setToolTip(methods>0?QString():noMethods);
    qchoice->setToolTip(quantities.isEmpty()?noQuantities:QString()); mchoice->setToolTip(methods>0?QString():noMethods);

    const auto so=secondOrder(engine);
    persistentControl<QLabel *>("analysisFactorizer")->setText(so.isEmpty()?"Factorizer: unknown":
        "Factorizer: "+so.value("factorizer").toString()+
        " | augmented: "+so.value("augmented_hessian").toString()+
        " | epsilon "+so.value("epsilon").toString()+
        " | slant cutoff "+so.value("slant_cutoff").toString()+
        (so.contains("metric_convert")?QString(" | metric_convert ")+(so.value("metric_convert").toBool()?"on":"off"):QString())+
        (so.contains("move_constraints")?QString(" | menu M projection ")+(so.value("move_constraints").toBool()?"on":"off"):QString())+
        (so.contains("last_eigenvalue")?" | last_eigenvalue "+so.value("last_eigenvalue").toString():QString()));
    for(const auto &id : secondOrderFlowActions()) {
        const auto action=Actions::find(id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        if(auto button=persistentControl<QPushButton *>("secondOrder_"+id)) {
            button->setEnabled(status.usable());
            button->setToolTip(status.usable()?action->summary:status.explanation);
        }
    }
    const QStringList keys={"normal","normal_one","normal_perp","finite_difference","quiet",
        "linear_metric","inverse_metric","quantities_only","bunch_kaufman","squared_gradient",
        "force_positive_definite","sparse_constraints","function_quantity_sparse"};
    for(const auto &key : keys) {
        auto box=persistentControl<QCheckBox *>("analysisToggle_"+key);
        box->setChecked(so.value(key).toBool());
        const auto status=Actions::availability(*Actions::find("hessian."+key),publishedValues(),haveEngineState());
        box->setEnabled(!so.isEmpty() && status.usable());
        box->setToolTip(status.usable()?QString():status.explanation);
    }
    auto metis=persistentControl<QPushButton *>("analysisMetisFactor");
    metis->setEnabled(caps.value("metis_partitioning").toBool());
    metis->setToolTip(metis->isEnabled()?"The engine was compiled with METIS.":
        "Unavailable: capability metis_partitioning is false for this build.");
    for(const auto &name : {"analysisHessian","analysisSeek","analysisConsistency","analysisHistogram"})
        if(auto button=persistentControl<QPushButton *>(name)) button->setEnabled(have);
    {
        const auto *action=Actions::find("analysis.solve");
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("analysisSolve");
        button->setEnabled(status.usable());
        button->setToolTip(status.usable()?action->summary:status.explanation);
        const auto result=have?Actions::solveResult(publishedValues()):QString();
        persistentControl<QLabel *>("analysisSolveStatus")->setText(result.isEmpty()?"Last solve: none on this model":result);
    }
    for(const auto &id : QStringList{"mid_edge","mid_facet","midv","tetra_point","triple_point","axial_point","dihedral","sqcurve"}) {
        const auto action=Actions::find("analysis."+id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("geometryQuery_"+id);
        if(button) { button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation); }
    }
    for(const auto &id : QStringList{"history","list_procedures","datafilename","date_and_time","topinfo","bottominfo","total","length","area","valence","oid"}) {
        const auto action=Actions::find("analysis."+id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("information_"+id);
        button->setEnabled(status.usable());
        button->setToolTip(status.usable()?action->summary:status.explanation);
    }
    const auto curvature=publishedValues().value("curvature_settings").toObject();
    bool anyCurvature=false;
    for(const auto &word : QStringList{"boundary_curvature","normal_curvature","mean_curvature_integral","sqgauss","conf_edge","div_normal_curvature","kusner","effective_area"}) {
        const auto action=Actions::find("curvature."+word);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("curvatureControl_"+word);
        auto label=persistentControl<QLabel *>("curvatureState_"+word);
        const bool applicable=curvature.value(word+"_applicable").toBool();
        anyCurvature |= applicable;
        button->setVisible(applicable); label->setVisible(applicable);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation);
        label->setText(!curvature.contains(word)?"unknown":curvature.value(word).toBool()?"on":"off");
        label->setToolTip(status.explanation);
    }
    persistentControl<QGroupBox *>("curvatureSettingsPanel")->setVisible(anyCurvature);
    for(const auto &id : diagnosticActions()) {
        const auto action=Actions::find(id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        if(auto button=persistentControl<QPushButton *>("diagnosticControl_"+id)) {
            button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation);
        }
    }
    for(const auto &id : optionalBuildActions()) {
        const auto action=Actions::find(id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        if(auto button=persistentControl<QPushButton *>("optionalControl_"+id)) {
            button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation);
        }
    }
    const auto platformState=publishedValues().value("platform_settings").toObject();
    for(const auto &word : platformWords()) {
        const auto action=Actions::find("platform."+word);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("platformControl_"+word);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation);
        persistentControl<QLabel *>("platformState_"+word)->setText(!platformState.contains(word)?"unknown":platformState.value(word).toBool()?"on":"off");
    }
    const auto outputState=publishedValues().value("output_settings").toObject();
    for(const auto &id : outputActions()) {
        const auto action=Actions::find(id);
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("outputControl_"+id);
        button->setEnabled(status.usable()); button->setToolTip(status.usable()?action->summary:status.explanation);
        const QString word=id.section('.',1);
        auto label=persistentControl<QLabel *>("outputState_"+word);
        if(id=="output.warning_messages")
            label->setText(outputState.contains("warning_messages_new")?
                outputState.value("warning_messages_new").toString()+" new":QString());
        else if(id.startsWith("output."))
            label->setText(!outputState.contains(word)?"unknown":outputState.value(word).toBool()?"on":"off");
    }
    analysisRefreshing=false;
}
