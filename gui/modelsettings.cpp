#include "modelsettings.h"
#include "authoring/methodcatalog.h"
#include "expressions.h"
#include "shell.h"
#include "authoring/editordocument.h"
#include "authoring/symmetrycatalog.h"
#include "actions.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace Authoring;

ModelSettingsPanel::ModelSettingsPanel(Shell *owner,QWidget *parent):QWidget(parent),shell(owner)
{
    setObjectName("modelSettingsPanel");
    auto layout=new QVBoxLayout(this);

    auto form=new QGroupBox("Representation, element order and integration");
    auto fields=new QFormLayout(form);
    representation=new QComboBox; representation->setObjectName("settingsRepresentation");
    representation->addItem("soapfilm - 2-dimensional facets","soapfilm");
    representation->addItem("string - 1-dimensional edges","string");
    representation->addItem("simplex_representation - k-simplex facets","simplex");
    order=new QComboBox; order->setObjectName("settingsOrder");
    order->addItem("linear - straight edges, flat facets","linear");
    order->addItem("quadratic - edge midpoints","quadratic");
    order->addItem("lagrange - lagrange_order points","lagrange");
    lagrangeOrder=new QSpinBox; lagrangeOrder->setObjectName("settingsLagrangeOrder");
    lagrangeOrder->setRange(1,20); lagrangeOrder->setToolTip("lagrange_order 1..20 (MAXLAGRANGE)");
    integralOrder=new QLineEdit; integralOrder->setObjectName("settingsIntegralOrder");
    integralOrder1D=new QLineEdit; integralOrder1D->setObjectName("settingsIntegralOrder1D");
    integralOrder2D=new QLineEdit; integralOrder2D->setObjectName("settingsIntegralOrder2D");
    for(auto edit:{integralOrder,integralOrder1D,integralOrder2D}) edit->setPlaceholderText("engine default");
    fields->addRow("Representation:",representation);
    surfaceDimension=new QSpinBox; surfaceDimension->setObjectName("settingsSurfaceDimension");
    surfaceDimension->setToolTip("surface_dimension k: facets are k-simplices of k + 1 vertices (simplex only)");
    fields->addRow("surface_dimension:",surfaceDimension);
    fields->addRow("Element order:",order);
    fields->addRow("Lagrange order:",lagrangeOrder);
    ActionSpec lagrangeSpec;
    lagrangeSpec.manualFile="model.htm"; lagrangeSpec.manualAnchor="Lagrange model";
    const auto lagrangeUrl=Actions::manualUrl(lagrangeSpec,Actions::documentationRoot());
    auto *lagrangeManual=new QPushButton("Lagrange model manual");
    lagrangeManual->setObjectName("settingsLagrangeManual");
    lagrangeManual->setProperty("manualUrl",lagrangeUrl);
    lagrangeManual->setEnabled(!lagrangeUrl.isEmpty());
    connect(lagrangeManual,&QPushButton::clicked,this,[lagrangeUrl] {
        if(!lagrangeUrl.isEmpty()) QDesktopServices::openUrl(QUrl(lagrangeUrl));
    });
    fields->addRow(lagrangeManual);
    fields->addRow("integral_order:",integralOrder);
    fields->addRow("integral_order_1d:",integralOrder1D);
    fields->addRow("integral_order_2d:",integralOrder2D);
    // 21e: keep_macros, keep_originals and load_library header lines.
    keepMacros=new QCheckBox("keep_macros - #define macros stay active for the read section and commands");
    keepMacros->setObjectName("settingsKeepMacros");
    keepOriginals=new QCheckBox("keep_originals - engine element ids keep the datafile numbers (like -i)");
    keepOriginals->setObjectName("settingsKeepOriginals");
    loadLibraries=new QLineEdit; loadLibraries->setObjectName("settingsLoadLibraries");
    loadLibraries->setAccessibleName("Dynamic libraries");
    loadLibraries->setPlaceholderText("none; library file names separated by ;");
    loadLibraries->setToolTip("load_library \"FILE\" lines: compiled functions the engine loads while reading "
                              "the datafile (only an engine built with ENABLE_DLL)");
    loadLibraryState=new QLabel; loadLibraryState->setObjectName("settingsLoadLibraryState");
    loadLibraryState->setWordWrap(true);
    fields->addRow(keepMacros);
    fields->addRow(keepOriginals);
    // 21l: SYMMETRIC_CONTENT, with its manual section.
    symmetricContent=new QCheckBox("symmetric_content - body volumes use the symmetric divergence form");
    symmetricContent->setObjectName("settingsSymmetricContent");
    symmetricContent->setToolTip("Each facet's volume integrand is the symmetric (x,y,z)/3 form instead of z; the "
                                 "choice matters for open bodies closed by constraint content integrals");
    ActionSpec symmetricSpec;
    symmetricSpec.manualFile="datafile.htm"; symmetricSpec.manualAnchor="symmetric_content";
    const auto symmetricUrl=Actions::manualUrl(symmetricSpec,Actions::documentationRoot());
    symmetricContentManual=new QPushButton("Symmetric content manual");
    symmetricContentManual->setObjectName("settingsSymmetricContentManual");
    symmetricContentManual->setProperty("manualUrl",symmetricUrl);
    symmetricContentManual->setEnabled(!symmetricUrl.isEmpty());
    symmetricContentManual->setToolTip(symmetricUrl.isEmpty()?QString("No local manual page found for datafile.htm")
                                                              :symmetricUrl);
    connect(symmetricContentManual,&QPushButton::clicked,this,[symmetricUrl] {
        if(!symmetricUrl.isEmpty()) QDesktopServices::openUrl(QUrl(symmetricUrl));
    });
    auto symmetricRow=new QHBoxLayout;
    symmetricRow->addWidget(symmetricContent,1); symmetricRow->addWidget(symmetricContentManual);
    fields->addRow(symmetricRow);
    fields->addRow("load_library:",loadLibraries);
    fields->addRow(loadLibraryState);
    applySettings=new QPushButton("Apply model settings"); applySettings->setObjectName("settingsApply");
    fields->addRow(applySettings);
    layout->addWidget(form);

    domain=new QLabel; domain->setObjectName("settingsDomain"); domain->setWordWrap(true);
    layout->addWidget(domain);

    auto midpoints=new QGroupBox("Quadratic edge midpoints");
    auto midpointLayout=new QVBoxLayout(midpoints);
    midpointTable=new QTableWidget; midpointTable->setObjectName("settingsMidpointTable");
    midpointTable->setColumnCount(5);
    midpointTable->setHorizontalHeaderLabels({"Edge","Tail - head","Midpoint","Kind","Position"});
    midpointTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    midpointTable->setSelectionMode(QAbstractItemView::NoSelection);
    midpointTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    midpointTable->setMinimumHeight(110);
    auto buttons=new QHBoxLayout;
    useVertexAsMidpoint=new QPushButton("Selected vertex is the selected edge's midpoint");
    useVertexAsMidpoint->setObjectName("settingsUseVertexMidpoint");
    generatedMidpoint=new QPushButton("Selected edge uses the generated midpoint");
    generatedMidpoint->setObjectName("settingsGeneratedMidpoint");
    buttons->addWidget(useVertexAsMidpoint); buttons->addWidget(generatedMidpoint);
    midpointLayout->addWidget(new QLabel("Author vertices are listed as they are; a generated midpoint is "
                                         "written on the chord with the edge's fixed flag and constraints."));
    midpointLayout->addWidget(midpointTable); midpointLayout->addLayout(buttons);
    layout->addWidget(midpoints);

    // ---- V08-03 periodic and symmetry models ----------------------------
    auto quotient=new QGroupBox("Periodic and symmetry (quotient space)");
    auto quotientLayout=new QVBoxLayout(quotient);
    auto quotientFields=new QFormLayout;
    periodic=new QComboBox; periodic->setObjectName("settingsPeriodic");
    periodic->addItem("not periodic","");
    periodic->addItem("torus - R^n modulo the period vectors","torus");
    periodic->addItem("torus_filled - bodies fill the cell","torus_filled");
    symmetryGroup=new QComboBox; symmetryGroup->setObjectName("settingsSymmetryGroup");
    symmetryGroup->addItem("(no symmetry group)","");
    for(const auto &group: symmetryGroups()) {
        symmetryGroup->addItem(group.name,group.name);
        symmetryGroup->setItemData(symmetryGroup->count()-1,group.summary,Qt::ToolTipRole);
    }
    quotientFields->addRow("Torus:",periodic);
    quotientFields->addRow("symmetry_group (src/registry.c):",symmetryGroup);
    quotientLayout->addLayout(quotientFields);
    ActionSpec torusSpec; torusSpec.manualFile="datafile.htm"; torusSpec.manualAnchor="torus declaration";
    const auto torusUrl=Actions::manualUrl(torusSpec,Actions::documentationRoot());
    auto *torusManual=new QPushButton("Torus and wraps manual");
    torusManual->setObjectName("settingsTorusManual");
    torusManual->setProperty("manualUrl",torusUrl); torusManual->setEnabled(!torusUrl.isEmpty());
    connect(torusManual,&QPushButton::clicked,this,[torusUrl] {
        if(!torusUrl.isEmpty()) QDesktopServices::openUrl(QUrl(torusUrl));
    });
    quotientLayout->addWidget(torusManual);
    quotientLayout->addWidget(new QLabel("periods - row i is period vector a_i; each cell is exact expression text"));
    periodTable=new QTableWidget; periodTable->setObjectName("settingsPeriodTable");
    periodTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    periodTable->setMinimumHeight(90);
    quotientLayout->addWidget(periodTable);
    displayPeriods=new QCheckBox("display_periods (display cell only)");
    displayPeriods->setObjectName("settingsDisplayPeriods");
    quotientLayout->addWidget(displayPeriods);
    displayPeriodTable=new QTableWidget; displayPeriodTable->setObjectName("settingsDisplayPeriodTable");
    displayPeriodTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    displayPeriodTable->setMinimumHeight(90);
    quotientLayout->addWidget(displayPeriodTable);
    // 21t1: raw_cells / clipped / connected are commands (src/evalmore.c),
    // so the chosen mode is the first line of the generated read section.
    auto *displayRow=new QHBoxLayout;
    torusDisplay=new QComboBox; torusDisplay->setObjectName("settingsTorusDisplay");
    torusDisplay->addItem("Engine default display","");
    torusDisplay->addItem("Raw cells - each facet where its vertices lie","raw_cells");
    torusDisplay->addItem("Clipped - the surface cut to the unit cell","clipped");
    torusDisplay->addItem("Connected - each body drawn whole","connected");
    ActionSpec displaySpec; displaySpec.manualFile="toggle.htm"; displaySpec.manualAnchor="clipped";
    const auto displayUrl=Actions::manualUrl(displaySpec,Actions::documentationRoot());
    auto *displayManual=new QPushButton("Display mode manual");
    displayManual->setObjectName("settingsTorusDisplayManual");
    displayManual->setProperty("manualUrl",displayUrl); displayManual->setEnabled(!displayUrl.isEmpty());
    connect(displayManual,&QPushButton::clicked,this,[displayUrl] {
        if(!displayUrl.isEmpty()) QDesktopServices::openUrl(QUrl(displayUrl));
    });
    displayRow->addWidget(new QLabel("Startup display:"));
    displayRow->addWidget(torusDisplay,1); displayRow->addWidget(displayManual);
    quotientLayout->addLayout(displayRow);
    applyPeriodic=new QPushButton("Apply periodic settings"); applyPeriodic->setObjectName("settingsApplyPeriodic");
    quotientLayout->addWidget(applyPeriodic);
    quotientLayout->addWidget(new QLabel("Group parameters - ordinary parameters the group's wrap reads"));
    groupParameters=new QTableWidget; groupParameters->setObjectName("settingsGroupParameters");
    groupParameters->setColumnCount(4);
    groupParameters->setHorizontalHeaderLabels({"Parameter","Value","Engine default","Meaning"});
    groupParameters->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    groupParameters->setMinimumHeight(70);
    quotientLayout->addWidget(groupParameters);
    setGroupParameters=new QPushButton("Set group parameters"); setGroupParameters->setObjectName("settingsSetGroupParameters");
    quotientLayout->addWidget(setGroupParameters);
    periodicDomain=new QLabel; periodicDomain->setObjectName("settingsPeriodicDomain"); periodicDomain->setWordWrap(true);
    quotientLayout->addWidget(periodicDomain);
    quotientLayout->addWidget(new QLabel("Selected edge's wrap: one symbol per axis (- * +), or a group wrap code"));
    wrapAxisRow=new QWidget; wrapAxisRow->setLayout(new QHBoxLayout); wrapAxisRow->layout()->setContentsMargins(0,0,0,0);
    quotientLayout->addWidget(wrapAxisRow);
    auto codeRow=new QHBoxLayout;
    wrapCode=new QLineEdit; wrapCode->setObjectName("settingsWrapCode");
    wrapCode->setPlaceholderText("symmetry group: wrap code (integer expression)");
    setWrap=new QPushButton("Set selected edge's wrap"); setWrap->setObjectName("settingsSetWrap");
    codeRow->addWidget(wrapCode,1); codeRow->addWidget(setWrap);
    quotientLayout->addLayout(codeRow);
    wrapTable=new QTableWidget; wrapTable->setObjectName("settingsWrapTable");
    wrapTable->setColumnCount(4);
    wrapTable->setHorizontalHeaderLabels({"Edge","Tail - head","Wrap / crossing","Cell check"});
    wrapTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    wrapTable->setSelectionMode(QAbstractItemView::NoSelection);
    wrapTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    wrapTable->setMinimumHeight(120);
    quotientLayout->addWidget(wrapTable);
    auto *viewGroup=new QGroupBox("View transforms");
    auto *viewLayout=new QVBoxLayout(viewGroup);
    auto *viewFields=new QFormLayout;
    viewTransformKind=new QComboBox; viewTransformKind->setObjectName("settingsViewTransformKind");
    viewTransformKind->addItem("No view transforms","");
    viewTransformKind->addItem("View transforms","view_transforms");
    viewTransformKind->addItem("View transform generators","view_transform_generators");
    viewTransformCount=new QSpinBox; viewTransformCount->setObjectName("settingsViewTransformCount");
    viewTransformCount->setRange(0,100);
    viewFields->addRow("Declaration:",viewTransformKind);
    viewFields->addRow("Matrices:",viewTransformCount);
    viewLayout->addLayout(viewFields);
    viewTransformTable=new QTableWidget; viewTransformTable->setObjectName("settingsViewTransformTable");
    viewTransformTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    viewTransformTable->setMinimumHeight(160);
    viewLayout->addWidget(viewTransformTable);
    ActionSpec transformSpec; transformSpec.manualFile="datafile.htm";
    transformSpec.manualAnchor="view_transform_generators";
    const auto transformUrl=Actions::manualUrl(transformSpec,Actions::documentationRoot());
    auto *transformManual=new QPushButton("View transform manual");
    transformManual->setObjectName("settingsViewTransformManual");
    transformManual->setProperty("manualUrl",transformUrl);
    transformManual->setEnabled(!transformUrl.isEmpty());
    connect(transformManual,&QPushButton::clicked,this,[transformUrl] {
        if(!transformUrl.isEmpty()) QDesktopServices::openUrl(QUrl(transformUrl));
    });
    viewLayout->addWidget(transformManual);
    quotientLayout->addWidget(viewGroup);
    layout->addWidget(quotient);

    // ---- V08-04 higher-dimensional coordinates and simplex incidence ------
    auto higher=new QGroupBox("Higher-dimensional coordinates and simplex incidence");
    auto higherLayout=new QVBoxLayout(higher);
    dimensionDomain=new QLabel; dimensionDomain->setObjectName("settingsDimensionDomain");
    dimensionDomain->setWordWrap(true);
    higherLayout->addWidget(dimensionDomain);
    higherLayout->addWidget(new QLabel("Author viewport projection - the space axis each viewport axis shows"));
    projectionRow=new QWidget; projectionRow->setLayout(new QHBoxLayout);
    projectionRow->layout()->setContentsMargins(0,0,0,0);
    higherLayout->addWidget(projectionRow);
    projectionText=new QLabel; projectionText->setObjectName("settingsProjectionText"); projectionText->setWordWrap(true);
    higherLayout->addWidget(projectionText);
    higherLayout->addWidget(new QLabel("Simplex facet: vertex labels in order; the order is the orientation"));
    auto simplexRow=new QHBoxLayout;
    simplexVertices=new QLineEdit; simplexVertices->setObjectName("settingsSimplexVertices");
    simplexVertices->setPlaceholderText("e.g. 3 2 4 5");
    useSelectedVertices=new QPushButton("Selected vertices"); useSelectedVertices->setObjectName("settingsUseSelectedVertices");
    useSelectedVertices->setToolTip("Fill the list from the selected vertex rows in ascending label order");
    addSimplexFacet=new QPushButton("Add simplex facet"); addSimplexFacet->setObjectName("settingsAddSimplexFacet");
    setSimplexFacet=new QPushButton("Set selected facet"); setSimplexFacet->setObjectName("settingsSetSimplexFacet");
    simplexRow->addWidget(simplexVertices,1); simplexRow->addWidget(useSelectedVertices);
    simplexRow->addWidget(addSimplexFacet); simplexRow->addWidget(setSimplexFacet);
    higherLayout->addLayout(simplexRow);
    simplexTable=new QTableWidget; simplexTable->setObjectName("settingsSimplexTable");
    simplexTable->setColumnCount(5);
    simplexTable->setHorizontalHeaderLabels({"Facet","Vertices in order","Orientation","Oriented content","Validity"});
    simplexTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    simplexTable->setSelectionMode(QAbstractItemView::NoSelection);
    simplexTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    simplexTable->setMinimumHeight(140);
    higherLayout->addWidget(simplexTable);
    higherLayout->addWidget(new QLabel("Reverse selected facet (Author dock) swaps a simplex facet's first two "
                                       "vertices; Assemble body orients the selected facets so every ridge cancels."));
    layout->addWidget(higher);

    // 21n: constraint_tolerance, scale_limit and the warning lines.
    auto tolerances=new QGroupBox("Tolerances and warnings");
    auto toleranceLayout=new QVBoxLayout(tolerances);
    auto toleranceFields=new QFormLayout;
    auto manualButton=[this](const QString &name,const QString &text,const QString &file,const QString &anchor) {
        ActionSpec spec; spec.manualFile=file; spec.manualAnchor=anchor;
        const auto url=Actions::manualUrl(spec,Actions::documentationRoot());
        auto *button=new QPushButton(text); button->setObjectName(name);
        button->setProperty("manualUrl",url); button->setEnabled(!url.isEmpty());
        button->setToolTip(url.isEmpty()?"No local manual page found for "+file:url);
        connect(button,&QPushButton::clicked,this,[url] { if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url)); });
        return button;
    };
    constraintTolerance=new QLineEdit; constraintTolerance->setObjectName("settingsConstraintTolerance");
    constraintTolerance->setAccessibleName("Constraint tolerance");
    constraintTolerance->setPlaceholderText("engine default 1e-12");
    constraintTolerance->setToolTip("constraint_tolerance: a vertex satisfies a level-set constraint within this "
                                    "distance (a positive constant expression)");
    constraintToleranceManual=manualButton("settingsConstraintToleranceManual","Manual","datafile.htm",
                                           "constraint_tolerance decl");
    auto toleranceRow=new QHBoxLayout;
    toleranceRow->addWidget(constraintTolerance,1); toleranceRow->addWidget(constraintToleranceManual);
    toleranceFields->addRow("Constraint tolerance:",toleranceRow);
    scaleLimit=new QLineEdit; scaleLimit->setObjectName("settingsScaleLimit");
    scaleLimit->setAccessibleName("Scale limit");
    scaleLimit->setPlaceholderText("engine default 1");
    scaleLimit->setToolTip("scale_limit: the upper bound of the iteration's scale factor; with surface tension as "
                           "the main energy, the inverse of the tension");
    scaleLimitManual=manualButton("settingsScaleLimitManual","Manual","datafile.htm","scale_limit");
    auto scaleRow=new QHBoxLayout;
    scaleRow->addWidget(scaleLimit,1); scaleRow->addWidget(scaleLimitManual);
    toleranceFields->addRow("Scale limit:",scaleRow);
    toleranceLayout->addLayout(toleranceFields);
    auto targetNote=new QLabel("Target tolerance: a fixed quantity's own tolerance (Quantities dock) judges its "
                               "convergence; without one the engine uses target_tolerance (default 0.0001), which "
                               "a datafile header cannot set.");
    targetNote->setObjectName("settingsTargetToleranceNote"); targetNote->setWordWrap(true);
    toleranceLayout->addWidget(targetNote);
    applyTolerances=new QPushButton("Apply tolerances"); applyTolerances->setObjectName("settingsApplyTolerances");
    toleranceLayout->addWidget(applyTolerances);
    toleranceLayout->addWidget(new QLabel("Warning lines, read in order before every declaration:"));
    warningTable=new QTableWidget; warningTable->setObjectName("settingsWarningTable");
    warningTable->setColumnCount(3);
    warningTable->setHorizontalHeaderLabels({"Line","Warning","Effect"});
    warningTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    warningTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    warningTable->setSelectionMode(QAbstractItemView::SingleSelection);
    warningTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    warningTable->setMinimumHeight(90);
    toleranceLayout->addWidget(warningTable);
    auto warningRow=new QHBoxLayout;
    warningNumber=new QSpinBox; warningNumber->setObjectName("settingsWarningNumber");
    warningNumber->setAccessibleName("Warning number");
    warningNumber->setRange(1,99999); warningNumber->setValue(1000);
    warningNumber->setToolTip("The number the engine prints in WARNING nnnn");
    suppressWarning=new QPushButton("Suppress"); suppressWarning->setObjectName("settingsSuppressWarning");
    unsuppressWarning=new QPushButton("Unsuppress"); unsuppressWarning->setObjectName("settingsUnsuppressWarning");
    updateWarning=new QPushButton("Change selected"); updateWarning->setObjectName("settingsUpdateWarning");
    removeWarning=new QPushButton("Remove selected"); removeWarning->setObjectName("settingsRemoveWarning");
    warningManual=manualButton("settingsWarningManual","Manual","datafile.htm","suppress_warning");
    warningRow->addWidget(new QLabel("Warning:")); warningRow->addWidget(warningNumber);
    for(auto *button:{suppressWarning,unsuppressWarning,updateWarning,removeWarning,warningManual})
        warningRow->addWidget(button);
    toleranceLayout->addLayout(warningRow);
    suppressedWarnings=new QLabel; suppressedWarnings->setObjectName("settingsSuppressedWarnings");
    suppressedWarnings->setWordWrap(true);
    toleranceLayout->addWidget(suppressedWarnings);
    // Right below the representation form and its domain statement.
    layout->insertWidget(layout->indexOf(domain)+1,tolerances);

    // 21o: the header's evolution settings.  Each row's words come from the
    // phase-13 action registry where it has the runtime control (title,
    // summary, manual section); autopop, autopop_quartic, autochop and
    // effective_area have no registry entry and name their toggle.htm section.
    auto evolutionGroup=new QGroupBox("Evolution settings (datafile header)");
    evolutionGroup->setObjectName("settingsEvolutionGroup");
    auto evolutionLayout=new QVBoxLayout(evolutionGroup);
    auto evolutionIntro=new QLabel("How each iteration moves the surface from the start: these lines are read with "
                                   "the datafile, and the Evolution dock changes the same settings at runtime.");
    evolutionIntro->setWordWrap(true);
    evolutionLayout->addWidget(evolutionIntro);
    auto evolutionFields=new QFormLayout;
    auto registryManual=[&](const QString &name,const QString &actionId) {
        const auto *spec=Actions::find(actionId);
        return manualButton(name,"Manual",spec?spec->manualFile:QString(),spec?spec->manualAnchor:QString());
    };
    auto described=[&](QWidget *widget,const QString &actionId,const QString &keyword,const QString &fallback) {
        const auto *spec=Actions::find(actionId);
        const QString meaning=spec?spec->summary:fallback;
        widget->setToolTip(keyword+": "+meaning);
        widget->setAccessibleDescription(meaning);
        return meaning;
    };
    auto flagRow=[&](QCheckBox *&box,const QString &name,const QString &keyword,const QString &actionId,
                     const QString &title,const QString &fallback,const QString &anchor) {
        const auto *spec=Actions::find(actionId);
        box=new QCheckBox((spec?spec->title:title)+" - "+keyword);
        box->setObjectName("settingsEvolution"+name);
        box->setAccessibleName(spec?spec->title:title);
        described(box,actionId,keyword,fallback);
        auto *manual=spec?registryManual("settingsEvolution"+name+"Manual",actionId)
                         :manualButton("settingsEvolution"+name+"Manual","Manual","toggle.htm",anchor);
        evolutionManuals<<manual;
        auto row=new QHBoxLayout; row->addWidget(box,1); row->addWidget(manual);
        evolutionFields->addRow(row);
    };
    auto valueRow=[&](QCheckBox *&box,QLineEdit *&edit,const QString &name,const QString &keyword,
                      const QString &actionId,const QString &title,const QString &fallback,const QString &file,
                      const QString &anchor,const QString &placeholder) {
        const auto *spec=Actions::find(actionId);
        box=new QCheckBox((spec?spec->title:title)+" - "+keyword);
        box->setObjectName("settingsEvolution"+name);
        box->setAccessibleName(spec?spec->title:title);
        described(box,actionId,keyword,fallback);
        edit=new QLineEdit; edit->setObjectName("settingsEvolution"+name+"Value");
        edit->setAccessibleName((spec?spec->title:title)+" value");
        edit->setPlaceholderText(placeholder);
        auto *manual=spec?registryManual("settingsEvolution"+name+"Manual",actionId)
                         :manualButton("settingsEvolution"+name+"Manual","Manual",file,anchor);
        evolutionManuals<<manual;
        auto row=new QHBoxLayout; row->addWidget(box); row->addWidget(edit,1); row->addWidget(manual);
        evolutionFields->addRow(row);
    };
    flagRow(evolutionAutopop,"Autopop","autopop","","Automatic popping","Before each iteration, delete edges "
            "(and facets) projected to shrink below a critical length sqrt(2*scale), then pop improper vertices; "
            "use with a fixed scale","autopop");
    flagRow(evolutionAutopopQuartic,"AutopopQuartic","autopop_quartic","","Quartic autopop critical length",
            "Autopop with the critical length 2*sqrt(sqrt(scale)), for fourth-order motion such as "
            "laplacian_mean_curvature","autopop_quartic");
    valueRow(evolutionAutochop,evolutionAutochopLength,"Autochop","autochop","","Automatic chopping",
             "Each iteration, bisect every edge projected to grow longer than the autochop length","toggle.htm",
             "autochop","length (a constant expression)");
    flagRow(evolutionAreaNormalization,"AreaNormalization","area_normalization","evolve.normalize_force","","","");
    flagRow(evolutionEffectiveArea,"EffectiveArea","effective_area","","Effective area","With area normalization, "
            "the resistance to motion is only the vertex star area projected perpendicular to the motion",
            "effective_area");
    flagRow(evolutionJiggle,"Jiggle","jiggle","evolve.jiggle","","","");
    flagRow(evolutionRungeKutta,"RungeKutta","runge_kutta","evolve.runge_kutta","","","");
    valueRow(evolutionDiffusion,evolutionDiffusionCoefficient,"Diffusion","diffusion","evolve.diffusion","","",
             QString(),QString(),"coefficient (a constant expression)");
    {
        const auto *fix=Actions::find("evolve.fix_scale");
        evolutionScale=new QLineEdit; evolutionScale->setObjectName("settingsEvolutionScale");
        evolutionScale->setAccessibleName("Scale");
        evolutionScale->setPlaceholderText("engine default 0.1, optimizing");
        described(evolutionScale,"evolve.scale","scale",QString());
        evolutionScaleFixed=new QCheckBox("fixed"); evolutionScaleFixed->setObjectName("settingsEvolutionScaleFixed");
        evolutionScaleFixed->setAccessibleName(fix?fix->title:QString("Fix the scale"));
        described(evolutionScaleFixed,"evolve.fix_scale","scale ... fixed",QString());
        auto *manual=registryManual("settingsEvolutionScaleManual","evolve.scale");
        evolutionManuals<<manual;
        auto row=new QHBoxLayout; row->addWidget(evolutionScale,1); row->addWidget(evolutionScaleFixed);
        row->addWidget(manual);
        evolutionFields->addRow("Scale - scale:",row);
    }
    evolutionLayout->addLayout(evolutionFields);
    evolutionNote=new QLabel("Conjugate gradient (conj_grad) is not a header setting: the datafile reader refuses it "
                             "(SYNTAX ERROR 1106). Turn it on in the Evolution dock, or with `conj_grad on` in the "
                             "read section.");
    evolutionNote->setObjectName("settingsEvolutionNote"); evolutionNote->setWordWrap(true);
    evolutionLayout->addWidget(evolutionNote);
    applyEvolution=new QPushButton("Apply evolution settings"); applyEvolution->setObjectName("settingsApplyEvolution");
    evolutionLayout->addWidget(applyEvolution);
    layout->insertWidget(layout->indexOf(tolerances)+1,evolutionGroup);
    connect(evolutionAutochop,&QCheckBox::toggled,evolutionAutochopLength,&QWidget::setEnabled);
    connect(evolutionDiffusion,&QCheckBox::toggled,evolutionDiffusionCoefficient,&QWidget::setEnabled);
    connect(applyEvolution,&QPushButton::clicked,this,[this] {
        QString why;
        if(evolutionAutochop->isChecked() && evolutionAutochopLength->text().trimmed().isEmpty())
            why="Automatic chopping needs a length (a missing autochop length is engine warning 1080)";
        else if(evolutionDiffusion->isChecked() && evolutionDiffusionCoefficient->text().trimmed().isEmpty())
            why="Diffusion needs a coefficient (a missing diffusion value is engine warning 1079)";
        const bool ok=why.isEmpty() && shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Evolution settings applied as one Author entry",why);
    });

    // 21q: the gravity constant is a header declaration, with an explicit
    // zero distinct from the omitted line's default value of 1.
    auto gravityGroup=new QGroupBox("Gravitational energy (datafile header)");
    auto gravityLayout=new QVBoxLayout(gravityGroup);
    auto gravityFields=new QFormLayout;
    gravityConstant=new QLineEdit; gravityConstant->setObjectName("settingsGravityConstant");
    gravityConstant->setAccessibleName("Gravity constant");
    gravityConstant->setPlaceholderText("engine default 1; enter 0 to turn gravity off");
    gravityManual=manualButton("settingsGravityManual","Manual","datafile.htm","gravity_constant decl");
    auto gravityRow=new QHBoxLayout;
    gravityRow->addWidget(gravityConstant,1); gravityRow->addWidget(gravityManual);
    gravityFields->addRow("gravity_constant:",gravityRow);
    gravityLayout->addLayout(gravityFields);
    gravityLayout->addWidget(new QLabel("The body density and height determine the gravitational energy. "
                                        "This value is a constant expression; 0 disables gravity at load."));
    applyGravity=new QPushButton("Apply gravity constant"); applyGravity->setObjectName("settingsApplyGravity");
    gravityLayout->addWidget(applyGravity);
    layout->insertWidget(layout->indexOf(evolutionGroup)+1,gravityGroup);
    connect(applyGravity,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Gravity constant applied as one Author entry",why);
    });

    // 21q1-4: each accepted header energy has a typed field. Empty removes
    // its declaration; optional moduli use 1 if the field says 1 explicitly.
    auto legacyGroup=new QGroupBox("Legacy energy declarations");
    auto legacyLayout=new QVBoxLayout(legacyGroup);
    auto legacyForm=new QFormLayout;
    const struct { const char *key,*label,*page,*anchor,*hint; } energies[]={
        {"wulff","Wulff file","datafile.htm","wulff decl","Wulff vector file; relative names use EVOLVERPATH, while Choose file stores an absolute path"},
        {"square_curvature","Squared mean curvature","datafile.htm","square_curvature","Soapfilm or string; modulus"},
        {"square_gaussian_curvature","Squared Gaussian curvature","datafile.htm","square_gaussian_curvature","Soapfilm only; modulus"},
        {"mean_curvature_integral","Mean curvature integral","quants.htm","mean_curvature_integral","Soapfilm only; modulus"},
        {"gauss_curvature","Gaussian curvature","misc.htm","gauss_curvature","Soapfilm only; modulus"},
        {"conducting_knot_energy","Conducting knot energy","misc.htm","conducting_knot_energy","String model; modulus"},
        {"insulating_knot_energy","Insulating knot energy","misc.htm","insulating_knot_energy","String model; modulus"}};
    for(const auto &entry:energies) {
        auto edit=new QLineEdit; edit->setObjectName(QString("settingsEnergy_")+entry.key);
        edit->setAccessibleName(entry.label); edit->setToolTip(entry.hint);
        legacyEnergyFields.insert(entry.key,edit);
        auto row=new QHBoxLayout; row->addWidget(edit,1);
        if(QString(entry.key)=="wulff") {
            chooseWulff=new QPushButton("Choose file");
            connect(chooseWulff,&QPushButton::clicked,this,[this] {
                const auto path=QFileDialog::getOpenFileName(this,"Choose Wulff vectors");
                if(path.isEmpty()) return;
                legacyEnergyFields["wulff"]->setText(path);
            });
            row->addWidget(chooseWulff);
        }
        row->addWidget(manualButton(QString("settingsEnergyManual_")+entry.key,"Manual",entry.page,entry.anchor));
        legacyForm->addRow(QString(entry.label)+":",row);
    }
    approximateCurvature=new QCheckBox("approximate_curvature (legacy curvature approximation)");
    approximateCurvature->setObjectName("settingsApproximateCurvature");
    auto approxRow=new QHBoxLayout; approxRow->addWidget(approximateCurvature,1);
    approxRow->addWidget(manualButton("settingsApproximateCurvatureManual","Manual","toggle.htm","approximate_curvature"));
    legacyForm->addRow(approxRow);
    legacyLayout->addLayout(legacyForm);
    auto obsoleteRow=new QHBoxLayout;
    obsoleteRow->addWidget(new QLabel("surface_energy is rejected by this engine (error 1702); use a named "
                                     "quantity with facet_vector_integral. knot_energy is a named method; "
                                     "use the Quantities editor for it."),1);
    obsoleteRow->addWidget(manualButton("settingsSurfaceEnergyManual","Manual","misc.htm","surface_energy"));
    legacyLayout->addLayout(obsoleteRow);
    applyLegacyEnergies=new QPushButton("Apply legacy energies");
    legacyLayout->addWidget(applyLegacyEnergies);
    layout->insertWidget(layout->indexOf(gravityGroup)+1,legacyGroup);
    connect(applyLegacyEnergies,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Legacy energies applied as one Author entry",why);
    });

    // 21r: physical header settings. Each scalar has a labelled form cell;
    // the tensor is an editable matrix, with one formula per coordinate pair.
    auto physicalGroup=new QGroupBox("Physical settings (datafile header)");
    auto physicalLayout=new QVBoxLayout(physicalGroup);
    auto physicalForm=new QFormLayout;
    const struct { const char *key,*hint,*page,*anchor; } physical[]={
        {"temperature","Temperature used by thermal fluctuation commands","datafile.htm","temperature"},
        {"merit_factor","Merit factor for the area/volume efficiency report","datafile.htm","merit_factor"},
        {"gap_constant","Gap energy constant; spring_constant is the same engine value","datafile.htm","gap_constant"},
        {"homothety","Target factor for volume-preserving homothety; requires bodies","datafile.htm","homothety"},
        {"mobility","Scalar mobility formula, evaluated at every vertex","datafile.htm","mobility decl"}};
    for(const auto &entry:physical) {
        auto *edit=new QLineEdit; edit->setObjectName(QString("settingsPhysical_")+entry.key);
        edit->setAccessibleName(entry.key); edit->setToolTip(entry.hint);
        physicalFields.insert(entry.key,edit);
        auto *row=new QHBoxLayout; row->addWidget(edit,1);
        row->addWidget(manualButton(QString("settingsPhysicalManual_")+entry.key,"Manual",entry.page,entry.anchor));
        physicalForm->addRow(QString(entry.key)=="gap_constant"?
            QString("gap_constant / spring_constant:"):QString(entry.key)+":",row);
    }
    normalCurvature=new QCheckBox("normal_curvature");
    normalCurvature->setObjectName("settingsNormalCurvature");
    boundaryCurvature=new QCheckBox("boundary_curvature");
    boundaryCurvature->setObjectName("settingsBoundaryCurvature");
    for(const auto &entry:std::initializer_list<std::pair<QCheckBox *,const char *>>{
            {normalCurvature,"normal_curvature"},{boundaryCurvature,"boundary_curvature"}}) {
        auto *row=new QHBoxLayout; row->addWidget(entry.first,1);
        row->addWidget(manualButton(QString("settingsPhysicalManual_")+entry.second,"Manual",
                                    "datafile.htm",entry.second));
        physicalForm->addRow(row);
    }
    physicalLayout->addLayout(physicalForm);
    physicalLayout->addWidget(new QLabel("mobility_tensor: one formula per cell; leave all cells blank to omit it. "
                                        "Use either mobility or mobility_tensor."));
    mobilityTensor=new QTableWidget; mobilityTensor->setObjectName("settingsMobilityTensor");
    mobilityTensor->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    physicalLayout->addWidget(mobilityTensor);
    physicalLayout->addWidget(manualButton("settingsMobilityTensorManual","Mobility manual",
                                         "datafile.htm","mobility_tensor"));
    applyPhysical=new QPushButton("Apply physical settings"); applyPhysical->setObjectName("settingsApplyPhysical");
    physicalLayout->addWidget(applyPhysical);
    layout->insertWidget(layout->indexOf(legacyGroup)+1,physicalGroup);
    connect(applyPhysical,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Physical settings applied as one Author entry",why);
    });

    auto identityGroup=new QGroupBox("Identity and runtime metadata (read only)");
    auto identityForm=new QFormLayout(identityGroup);
    const struct { const char *key,*context,*page,*anchor; } identity[]={
        {"evolver_version","minimum engine version declared by source","datafile.htm","evolver_version"},
        {"phasefile","external phase tension file declared by source","datafile.htm","phasefile"},
        {"total_time","elapsed model time in source","datafile.htm","total_time"},
        {"phase","facet or body phase label","datafile.htm","phase"},
        {"parameter_1","quantity or method parameter","datafile.htm","parameter_1"},
        {"actual_volume","body's measured volume declaration","datafile.htm","actual_volume"},
        {"lagrange_multiplier","body or quantity multiplier","datafile.htm","lagrange_multiplier"},
        {"content_rank","constraint or boundary content order","datafile.htm","content_rank"}};
    for(const auto &entry:identity) {
        auto *value=new QLabel; value->setObjectName(QString("settingsIdentity_")+entry.key);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setToolTip(entry.context);
        identityValues.insert(entry.key,value);
        auto *row=new QHBoxLayout; row->addWidget(value,1);
        row->addWidget(manualButton(QString("settingsIdentityManual_")+entry.key,"Manual",entry.page,entry.anchor));
        identityForm->addRow(QString(entry.key)+":",row);
    }
    layout->insertWidget(layout->indexOf(physicalGroup)+1,identityGroup);

    // 21u: the background metric and the view and display defaults. Every
    // value is a cell or field; the emitter writes the header syntax.
    auto metricGroup=new QGroupBox("Metric, view and display defaults (datafile header)");
    metricGroup->setObjectName("settingsMetricViewGroup");
    auto metricLayout=new QVBoxLayout(metricGroup);
    auto manualRow=[&](QWidget *widget,const QString &name,const QString &file,const QString &anchor) {
        auto *row=new QHBoxLayout; row->addWidget(widget,1);
        auto *button=manualButton(name,"Manual",file,anchor);
        metricViewManuals.append(button); row->addWidget(button);
        return row;
    };
    auto table=[](const QString &name) {
        auto *t=new QTableWidget; t->setObjectName(name);
        t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        t->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
        return t;
    };
    metricKind=new QComboBox; metricKind->setObjectName("settingsMetricKind");
    metricKind->addItem("Euclidean (no metric)",QString());
    metricKind->addItem("Riemannian metric: a formula per coordinate pair","metric");
    metricKind->addItem("Conformal metric: one scalar factor","conformal_metric");
    metricLayout->addLayout(manualRow(metricKind,"settingsMetricManual","model.htm","metric"));
    metricTable=table("settingsMetricTable");
    metricTable->setToolTip("metric g_ij: one formula of the coordinates x1..xN per cell");
    metricLayout->addLayout(manualRow(metricTable,"settingsMetricGridManual","datafile.htm","metric decl"));
    conformalMetric=new QLineEdit; conformalMetric->setObjectName("settingsConformalMetric");
    conformalMetric->setAccessibleName("Conformal metric factor");
    conformalMetric->setPlaceholderText("scalar factor of the coordinates, for example 16/(4+x^2+y^2+z^2)^2");
    metricLayout->addLayout(manualRow(conformalMetric,"settingsConformalMetricManual","datafile.htm",
                                      "conformal_metric"));
    kleinMetric=new QCheckBox("klein_metric: the Klein model of hyperbolic space (vertices inside the unit ball)");
    kleinMetric->setObjectName("settingsKleinMetric");
    metricLayout->addLayout(manualRow(kleinMetric,"settingsKleinMetricManual","model.htm","Klein hyperbolic metric"));
    metricLayout->addWidget(new QLabel("view_matrix: the homogeneous view the model opens with; leave all cells "
                                       "blank to keep the engine's default view."));
    viewMatrixTable=table("settingsViewMatrix");
    metricLayout->addLayout(manualRow(viewMatrixTable,"settingsViewMatrixManual","datafile.htm","view_matrix"));
    metricLayout->addWidget(new QLabel("display_origin: the point a torus display is centered on; blank to omit."));
    displayOriginTable=table("settingsDisplayOrigin");
    metricLayout->addLayout(manualRow(displayOriginTable,"settingsDisplayOriginManual","model.htm","display_origin"));
    auto *clipRow=new QHBoxLayout;
    clipRow->addWidget(new QLabel("clip_coeff planes (a1..aN, c: a.x <= c is kept):"));
    clipCount=new QSpinBox; clipCount->setObjectName("settingsClipCount"); clipCount->setRange(0,10);
    clipCount->setAccessibleName("Clip plane count");
    clipRow->addWidget(clipCount); clipRow->addStretch(1);
    metricLayout->addLayout(clipRow);
    clipTable=table("settingsClipCoeff");
    metricLayout->addLayout(manualRow(clipTable,"settingsClipCoeffManual","graphics.htm","clip_coeff"));
    metricLayout->addWidget(new QLabel("slice_coeff plane (a1..aN, c); blank to omit:"));
    sliceTable=table("settingsSliceCoeff");
    metricLayout->addLayout(manualRow(sliceTable,"settingsSliceCoeffManual","graphics.htm","slice_coeff"));
    interpBdryParam=new QCheckBox("interp_bdry_param: new boundary vertices interpolate their parameters");
    interpBdryParam->setObjectName("settingsInterpBdryParam");
    metricLayout->addLayout(manualRow(interpBdryParam,"settingsInterpBdryParamManual","datafile.htm",
                                      "interp_bdry decl"));
    auto *zoomForm=new QFormLayout;
    zoomVertex=new QComboBox; zoomVertex->setObjectName("settingsZoomVertex");
    zoomVertex->setAccessibleName("Zoom vertex");
    zoomForm->addRow("zoom_vertex:",manualRow(zoomVertex,"settingsZoomVertexManual","datafile.htm","zoom_vertex"));
    zoomRadius=new QLineEdit; zoomRadius->setObjectName("settingsZoomRadius");
    zoomRadius->setAccessibleName("Zoom radius"); zoomRadius->setPlaceholderText("blank to omit");
    zoomForm->addRow("zoom_radius:",manualRow(zoomRadius,"settingsZoomRadiusManual","datafile.htm","zoom_radius"));
    metricLayout->addLayout(zoomForm);
    auto *highNote=new QLabel("high_boundary and high_constraint are read-only numbers the engine derives from the "
                              "declarations; they are not settings.");
    highNote->setWordWrap(true);
    metricLayout->addLayout(manualRow(highNote,"settingsHighConstraintManual","syntax.htm","high_constraint"));
    applyMetricView=new QPushButton("Apply metric and view"); applyMetricView->setObjectName("settingsApplyMetricView");
    metricLayout->addWidget(applyMetricView);
    layout->insertWidget(layout->indexOf(identityGroup)+1,metricGroup);
    connect(metricKind,&QComboBox::currentIndexChanged,this,[this](int) {
        const auto kind=metricKind->currentData().toString();
        metricTable->setEnabled(kind=="metric"); conformalMetric->setEnabled(kind=="conformal_metric");
    });
    connect(clipCount,&QSpinBox::valueChanged,this,[this](int count) {
        const int columns=clipTable->columnCount();
        const int old=clipTable->rowCount();
        clipTable->setRowCount(count);
        for(int row=old;row<count;++row)
            for(int column=0;column<columns;++column) clipTable->setItem(row,column,new QTableWidgetItem);
    });
    connect(applyMetricView,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Metric and view settings applied as one Author entry",why);
    });

    // 21p: the default method names and the special normal vector.
    auto methodsGroup=new QGroupBox("Default methods and special normal (datafile header)");
    methodsGroup->setObjectName("settingsMethodDefaultsGroup");
    auto methodsLayout=new QVBoxLayout(methodsGroup);
    auto methodsIntro=new QLabel("Which method computes the model's default edge length, facet area and body "
                                 "volume, and the vector field second-order commands perturb along when "
                                 "hessian_special_normal is on. Empty keeps the engine's method.");
    methodsIntro->setWordWrap(true);
    methodsLayout->addWidget(methodsIntro);
    auto methodsForm=new QFormLayout;
    auto methodRow=[&](QComboBox *&box,const QString &name,const QString &keyword,const QString &label,
                       const QString &meaning) {
        box=new QComboBox; box->setObjectName(name); box->setEditable(false);
        box->setAccessibleName(label); box->setToolTip(keyword+": "+meaning);
        box->setAccessibleDescription(meaning);
        auto *manual=manualButton(name+"Manual","Manual","datafile.htm",keyword);
        methodDefaultManuals<<manual;
        auto row=new QHBoxLayout; row->addWidget(box,1); row->addWidget(manual);
        methodsForm->addRow(label+" - "+keyword+":",row);
    };
    methodRow(lengthMethod,"settingsLengthMethod","length_method_name","Length method",
              "the method of the default edge length (an energy only in a string model)");
    methodRow(areaMethod,"settingsAreaMethod","area_method_name","Area method",
              "the method of the default facet area (in a string model, of each body's area)");
    methodRow(volumeMethod,"settingsVolumeMethod","volume_method_name","Volume method",
              "the method of each body's volume (in R^2 the reader stores it as the area method)");
    methodsLayout->addLayout(methodsForm);
    {
        hessianNormal=new QCheckBox("Special normal vector - hessian_special_normal_vector");
        hessianNormal->setObjectName("settingsHessianNormal");
        hessianNormal->setAccessibleName("Special normal vector");
        hessianNormal->setToolTip("With hessian_special_normal on, hessian commands, vertexnormal and vertex "
                                  "averaging use this vector field instead of the surface normal");
        auto *manual=manualButton("settingsHessianNormalManual","Manual","datafile.htm","hessian_special_normal_vector");
        methodDefaultManuals<<manual;
        auto row=new QHBoxLayout; row->addWidget(hessianNormal,1); row->addWidget(manual);
        methodsLayout->addLayout(row);
        hessianForm=new QFormLayout;
        methodsLayout->addLayout(hessianForm);
        auto builderRow=new QHBoxLayout;
        hessianFromBuilder=new QPushButton("Component from builder");
        hessianFromBuilder->setObjectName("settingsHessianFromBuilder");
        hessianFromBuilder->setToolTip("Copy the Expression builder's current source into the chosen component");
        hessianBuilderTarget=new QComboBox; hessianBuilderTarget->setObjectName("settingsHessianBuilderTarget");
        builderRow->addWidget(hessianFromBuilder); builderRow->addWidget(hessianBuilderTarget); builderRow->addStretch();
        methodsLayout->addLayout(builderRow);
    }
    methodDefaultsNote=new QLabel("Any default method name converts every energy to named quantities while the "
                                  "datafile loads (as convert_to_quantities does).");
    methodDefaultsNote->setObjectName("settingsMethodDefaultsNote"); methodDefaultsNote->setWordWrap(true);
    methodsLayout->addWidget(methodDefaultsNote);
    applyMethodDefaults=new QPushButton("Apply default methods");
    applyMethodDefaults->setObjectName("settingsApplyMethodDefaults");
    methodsLayout->addWidget(applyMethodDefaults);
    layout->insertWidget(layout->indexOf(evolutionGroup)+1,methodsGroup);
    connect(hessianNormal,&QCheckBox::toggled,this,[this](bool on) {
        for(auto *edit: hessianComponents) edit->setEnabled(on);
    });
    connect(hessianFromBuilder,&QPushButton::clicked,this,[this] {
        if(!shell->expressionPanel) return;
        const int k=hessianBuilderTarget->currentIndex();
        if(k<0 || k>=hessianComponents.size()) return;
        hessianNormal->setChecked(true);
        hessianComponents[k]->setText(shell->expressionPanel->builder.preservingSource());
    });
    connect(applyMethodDefaults,&QPushButton::clicked,this,[this] {
        QString why;
        if(hessianNormal->isChecked())
            for(int k=0;k<hessianComponents.size() && why.isEmpty();++k)
                if(hessianComponents[k]->text().trimmed().isEmpty())
                    why="The special normal vector needs every component; c"+QString::number(k+1)+" is empty "
                        "(engine error 2095)";
        const bool ok=why.isEmpty() && shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Default methods applied as one Author entry",why);
    });

    layout->addWidget(new QLabel("Settings diagnostics"));
    diagnostics=new QListWidget; diagnostics->setObjectName("settingsDiagnostics"); diagnostics->setMaximumHeight(90);
    layout->addWidget(diagnostics);
    layout->addWidget(new QLabel("Generated settings source map"));
    sourceMap=new QListWidget; sourceMap->setObjectName("settingsSourceMap"); sourceMap->setMaximumHeight(90);
    layout->addWidget(sourceMap);
    status=new QLabel; status->setObjectName("settingsStatus"); status->setWordWrap(true);
    layout->addWidget(status);
    layout->addStretch();

    connect(representation,&QComboBox::currentIndexChanged,this,[this](int) {
        if(!refreshing) surfaceDimension->setEnabled(representation->currentData().toString()=="simplex");
    });
    connect(useSelectedVertices,&QPushButton::clicked,this,[this] {
        const auto &model=shell->authorDocument->model();
        QStringList labels;
        for(const auto &vertex: model.vertices)
            if(shell->authorDocument->selection().vertices.contains(vertex.authorId)) labels<<vertex.sourceLabel;
        simplexVertices->setText(labels.join(' '));
    });
    connect(addSimplexFacet,&QPushButton::clicked,this,[this] {
        QString why;
        const auto vertices=shell->authorDocument->verticesByLabel(simplexVertices->text(),&why);
        const bool ok=vertices && !shell->authorDocument->makeSimplexFacet(*vertices,&why).isEmpty();
        report(ok,"Simplex facet added as one Author entry",why);
    });
    connect(setSimplexFacet,&QPushButton::clicked,this,[this] {
        QString why;
        const auto &selection=shell->authorDocument->selection();
        bool ok=false;
        if(selection.facets.size()!=1) why="Select exactly one facet";
        else if(const auto vertices=shell->authorDocument->verticesByLabel(simplexVertices->text(),&why))
            ok=shell->authorDocument->setSimplexFacetVertices(selection.facets.first(),*vertices,&why);
        report(ok,"Simplex facet vertices set as one Author entry",why);
    });
    connect(order,&QComboBox::currentIndexChanged,this,[this](int) {
        if(!refreshing) lagrangeOrder->setEnabled(order->currentData().toString()=="lagrange");
    });
    connect(applyTolerances,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Tolerances applied as one Author entry",why);
    });
    auto selectedWarning=[this] { return selectedWarningId(); };
    for(auto *button:{suppressWarning,unsuppressWarning}) {
        const bool suppress=button==suppressWarning;
        connect(button,&QPushButton::clicked,this,[this,suppress] {
            QString why;
            const bool ok=!shell->authorDocument->addWarningControl(suppress,warningNumber->value(),&why).isEmpty();
            report(ok,QString(suppress?"suppress_warning ":"unsuppress_warning ")+QString::number(warningNumber->value())+
                   " added as one Author entry",why);
        });
    }
    connect(updateWarning,&QPushButton::clicked,this,[this,selectedWarning] {
        QString why;
        const auto id=selectedWarning();
        const auto &controls=shell->authorDocument->model().warningControls;
        bool suppress=true;
        for(const auto &item: controls) if(item.authorId==id) suppress=item.suppress;
        const bool ok=!id.isEmpty() && shell->authorDocument->updateWarningControl(id,suppress,warningNumber->value(),&why);
        report(ok,"Warning line changed as one Author entry",id.isEmpty()?"select a warning line":why);
    });
    connect(removeWarning,&QPushButton::clicked,this,[this,selectedWarning] {
        QString why;
        const auto id=selectedWarning();
        const bool ok=!id.isEmpty() && shell->authorDocument->removeWarningControl(id,&why);
        report(ok,"Warning line removed as one Author entry",id.isEmpty()?"select a warning line":why);
    });
    connect(warningTable,&QTableWidget::itemSelectionChanged,this,[this,selectedWarning] {
        if(refreshing) return;
        const auto id=selectedWarning();
        for(const auto &item: shell->authorDocument->model().warningControls)
            if(item.authorId==id) warningNumber->setValue(qMax(1,item.number));
    });
    connect(applySettings,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Model settings applied as one Author entry",why);
    });
    auto selectedEdge=[this](QString *why) {
        const auto &selection=shell->authorDocument->selection();
        if(selection.edges.size()!=1) { *why="Select exactly one edge"; return AuthorId(); }
        return AuthorId(selection.edges.first());
    };
    connect(useVertexAsMidpoint,&QPushButton::clicked,this,[this,selectedEdge] {
        QString why;
        const auto edge=selectedEdge(&why);
        const auto &selection=shell->authorDocument->selection();
        bool ok=false;
        if(!edge.isEmpty() && selection.vertices.size()!=1) why="Select exactly one vertex and one edge";
        else if(!edge.isEmpty()) ok=shell->authorDocument->setEdgeMidpoint(edge,selection.vertices.first(),&why);
        report(ok,"Edge midpoint set to the selected vertex",why);
    });
    connect(generatedMidpoint,&QPushButton::clicked,this,[this,selectedEdge] {
        QString why;
        const auto edge=selectedEdge(&why);
        const bool ok=!edge.isEmpty() && shell->authorDocument->setEdgeMidpoint(edge,{},&why);
        report(ok,"Edge uses the generated chord midpoint",why);
    });
    // V08-03
    connect(applyPeriodic,&QPushButton::clicked,this,[this] {
        QString why;
        const bool ok=shell->authorDocument->setModelSettings(editorSettings(),&why);
        report(ok,"Periodic settings applied as one Author entry",why);
    });
    connect(symmetryGroup,&QComboBox::currentIndexChanged,this,[this](int) {
        if(!refreshing) loadGroupParameters(symmetryGroup->currentData().toString());
    });
    connect(displayPeriods,&QCheckBox::toggled,this,[this](bool on) { displayPeriodTable->setEnabled(on); });
    connect(viewTransformCount,qOverload<int>(&QSpinBox::valueChanged),this,[this](int count) {
        if(!refreshing) shapeViewTransforms(count,shell->authorDocument->model().settings.spaceDimension);
    });
    connect(setGroupParameters,&QPushButton::clicked,this,[this] {
        int changed=0; QString failed;
        for(int row=0;row<groupParameters->rowCount();++row) {
            const auto name=groupParameters->item(row,0)->text();
            const auto value=groupParameters->item(row,1)?groupParameters->item(row,1)->text().trimmed():QString();
            if(value.isEmpty()) continue;
            bool same=false;
            for(const auto &item: shell->authorDocument->model().parameters)
                same|=item.name.compare(name,Qt::CaseInsensitive)==0 && item.value==value;
            if(same) continue;
            if(shell->authorDocument->setParameter(name,value).isEmpty()) failed=name;
            else ++changed;
        }
        report(failed.isEmpty() && changed>0,QString("%1 group parameter(s) set, one Author entry each").arg(changed),
               failed.isEmpty()?"No group parameter value changed":"Parameter "+failed+" was refused");
    });
    connect(setWrap,&QPushButton::clicked,this,[this,selectedEdge] {
        QString why;
        const auto edge=selectedEdge(&why);
        QVector<int> wrap;
        for(auto *axis: wrapAxes) wrap<<axis->currentData().toInt();
        const bool ok=!edge.isEmpty() && shell->authorDocument->setEdgeWrap(edge,wrap,wrapCode->text(),&why);
        report(ok,"Edge wrap set as one Author entry",why);
    });
}

void ModelSettingsPanel::shapeTables(int n)
{
    QStringList columns,rows;
    for(int axis=0;axis<n;++axis) columns<<(n<=3?QString(QChar('x'+axis)):"x"+QString::number(axis+1));
    for(int i=0;i<n;++i) rows<<"a"+QString::number(i+1);
    for(auto *table:{periodTable,displayPeriodTable}) {
        if(table->columnCount()==n && table->rowCount()==n) continue;
        table->setColumnCount(n); table->setRowCount(n);
        table->setHorizontalHeaderLabels(columns); table->setVerticalHeaderLabels(rows);
    }
    if(wrapAxes.size()==n) return;
    for(auto *axis: wrapAxes) delete axis;
    wrapAxes.clear();
    for(int axis=0;axis<n;++axis) {
        auto *choice=new QComboBox; choice->setObjectName("settingsWrapAxis"+QString::number(axis));
        choice->addItem("* "+columns[axis]+": no crossing",0);
        choice->addItem("+ "+columns[axis]+": head + a"+QString::number(axis+1),1);
        choice->addItem("- "+columns[axis]+": head - a"+QString::number(axis+1),-1);
        wrapAxisRow->layout()->addWidget(choice);
        wrapAxes<<choice;
    }
}

void ModelSettingsPanel::shapeViewTransforms(int count,int dimension)
{
    const int side=dimension+1;
    const int oldRows=viewTransformTable->rowCount();
    const int oldColumns=viewTransformTable->columnCount();
    QVector<QStringList> prior;
    for(int row=0;row<oldRows;++row) {
        QStringList cells;
        for(int col=0;col<oldColumns;++col) {
            if(col==0 && row%side==0) {
                auto *mode=qobject_cast<QComboBox *>(viewTransformTable->cellWidget(row,col));
                cells<< (mode?mode->currentData().toString():QString());
            } else cells<< (viewTransformTable->item(row,col)?viewTransformTable->item(row,col)->text():QString());
        }
        prior<<cells;
    }
    viewTransformTable->setColumnCount(side+2);
    viewTransformTable->setRowCount(count*side);
    QStringList headers{"Facet colors","Color"};
    for(int col=0;col<side;++col) headers<<"c"+QString::number(col+1);
    viewTransformTable->setHorizontalHeaderLabels(headers);
    for(int row=0;row<count*side;++row) {
        const int matrix=row/side,axis=row%side;
        viewTransformTable->setVerticalHeaderItem(row,new QTableWidgetItem(
            "M"+QString::number(matrix+1)+" r"+QString::number(axis+1)));
        for(int col=0;col<side+2;++col) {
            QString value=row<prior.size() && col<prior[row].size()?prior[row][col]:QString();
            if(col==0 && axis==0) {
                auto *mode=new QComboBox;
                mode->addItem("Keep front/back","");
                mode->addItem("Swap front/back","swap");
                mode->addItem("Use color","color");
                mode->setCurrentIndex(qMax(0,mode->findData(value)));
                viewTransformTable->setCellWidget(row,col,mode);
                continue;
            }
            if(col>1 && value.isEmpty()) value=axis==col-2?"1":"0";
            auto *item=new QTableWidgetItem(value);
            if(axis!=0 && col<2) item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            viewTransformTable->setItem(row,col,item);
        }
    }
}

void ModelSettingsPanel::shapeProjection(int n)
{
    auto &projection=shell->authorProjection;
    // A projection naming an axis the space does not have is reset.
    bool fits=projection.size()==3;
    for(const int axis: projection) fits&=axis<n;
    if(!fits) projection={0,1,n>2?2:-1};
    if(projectionAxes.size()==3 && projectionAxes[0]->count()==n) {
        for(int view=0;view<3;++view)
            projectionAxes[view]->setCurrentIndex(qMax(0,projectionAxes[view]->findData(projection[view])));
        return;
    }
    for(auto *axis: projectionAxes) delete axis;
    projectionAxes.clear();
    const char *names[3]={"X","Y","Z"};
    for(int view=0;view<3;++view) {
        auto *choice=new QComboBox; choice->setObjectName(QString("settingsProjection")+names[view]);
        if(view==2) choice->addItem("viewport Z: (none, 0)",-1);
        for(int axis=0;axis<n;++axis)
            choice->addItem(QString("viewport %1: x%2").arg(names[view]).arg(axis+1),axis);
        choice->setCurrentIndex(qMax(0,choice->findData(projection[view])));
        connect(choice,&QComboBox::currentIndexChanged,this,[this,view,choice](int) {
            if(refreshing) return;
            shell->authorProjection[view]=choice->currentData().toInt();
            shell->renderAuthor();
        });
        projectionRow->layout()->addWidget(choice);
        projectionAxes<<choice;
    }
}

void ModelSettingsPanel::loadGroupParameters(const QString &name)
{
    const auto *group=findSymmetryGroup(name);
    const auto parameters=group?group->parameters:QList<SymmetryGroupParameter>();
    groupParameters->setRowCount(parameters.size());
    for(int row=0;row<parameters.size();++row) {
        const auto &needed=parameters[row];
        QString value;
        for(const auto &item: shell->authorDocument->model().parameters)
            if(item.name.compare(needed.name,Qt::CaseInsensitive)==0) value=item.value;
        const QStringList cells{needed.name,value,needed.engineDefault.isEmpty()?QString("required"):needed.engineDefault,
                                needed.meaning};
        for(int column=0;column<cells.size();++column) {
            auto *item=new QTableWidgetItem(cells[column]);
            if(column!=1) item->setFlags(item->flags()&~Qt::ItemIsEditable);
            groupParameters->setItem(row,column,item);
        }
    }
    setGroupParameters->setEnabled(!parameters.isEmpty());
}

// 21p: one component field per coordinate, c1..cN.
void ModelSettingsPanel::shapeHessian(int dimension)
{
    if(hessianComponents.size()==dimension) return;
    while(hessianForm->rowCount()>0) hessianForm->removeRow(0);
    hessianComponents.clear();
    hessianBuilderTarget->clear();
    for(int k=0;k<dimension;++k) {
        auto *edit=new QLineEdit; edit->setObjectName("settingsHessianNormal"+QString::number(k+1));
        edit->setAccessibleName("Special normal component c"+QString::number(k+1));
        edit->setPlaceholderText("component "+QString::number(k+1)+", an expression of x1..x"+QString::number(dimension));
        hessianForm->addRow("c"+QString::number(k+1)+":",edit);
        hessianComponents<<edit;
        hessianBuilderTarget->addItem("c"+QString::number(k+1));
    }
}

// 21p: each default lists "engine default", the model's named method
// instances of the element it sums over, then the compiled methods of that
// element (src/lexinit2.c tries an instance name first).
void ModelSettingsPanel::populateMethodChoices()
{
    const auto &model=shell->authorDocument->model();
    const bool string=model.settings.representation=="string";
    auto fill=[&](QComboBox *box,const QString &element) {
        box->clear();
        box->addItem("engine default",QString());
        for(const auto &instance: model.methodInstances) {
            const auto *info=findMethod(instance.method);
            if(info && info->element==element)
                box->addItem(instance.name+"  (method instance: "+info->name+")",instance.name);
        }
        for(const auto &method: methodCatalog())
            if(method.element==element) box->addItem(method.name,method.name);
    };
    fill(lengthMethod,"edge");
    fill(areaMethod,string?"edge":"facet");
    fill(volumeMethod,string && model.settings.spaceDimension==2?"edge":"facet");
}

ModelSettings ModelSettingsPanel::editorSettings() const
{
    ModelSettings result=shell->authorDocument->model().settings;
    result.representation=representation->currentData().toString();
    result.order=order->currentData().toString();
    result.lagrangeOrder=result.order=="lagrange"?lagrangeOrder->value():0;
    result.integralOrder=integralOrder->text();
    result.integralOrder1D=integralOrder1D->text();
    result.integralOrder2D=integralOrder2D->text();
    result.surfaceDimension=result.representation=="simplex"?surfaceDimension->value():2;
    result.keepMacros=keepMacros->isChecked();
    result.keepOriginals=keepOriginals->isChecked();
    result.symmetricContent=symmetricContent->isChecked();
    result.constraintTolerance=constraintTolerance->text().trimmed();   // 21n
    result.scaleLimit=scaleLimit->text().trimmed();
    result.gravityConstant=gravityConstant->text().trimmed();
    result.legacyEnergies.clear();
    for(auto it=legacyEnergyFields.cbegin();it!=legacyEnergyFields.cend();++it)
        if(!it.value()->text().trimmed().isEmpty()) result.legacyEnergies.insert(it.key(),it.value()->text().trimmed());
    if(approximateCurvature->isChecked()) result.legacyEnergies.insert("approximate_curvature",{});
    result.physicalSettings.clear();
    for(auto it=physicalFields.cbegin();it!=physicalFields.cend();++it)
        if(!it.value()->text().trimmed().isEmpty())
            result.physicalSettings.insert(it.key(),it.value()->text().trimmed());
    if(normalCurvature->isChecked()) result.physicalSettings.insert("normal_curvature",{});
    if(boundaryCurvature->isChecked()) result.physicalSettings.insert("boundary_curvature",{});
    result.mobilityTensor.clear();
    bool tensorValue=false;
    for(int row=0;row<mobilityTensor->rowCount();++row) {
        QVector<QString> cells;
        for(int column=0;column<mobilityTensor->columnCount();++column) {
            const auto *item=mobilityTensor->item(row,column);
            const auto value=item?item->text().trimmed():QString();
            tensorValue|=!value.isEmpty(); cells.append(value);
        }
        result.mobilityTensor.append(cells);
    }
    if(!tensorValue) result.mobilityTensor.clear();
    {   // 21u: a blank table omits its setting; a row drops trailing blanks.
        auto &mv=result.metricView;
        auto cells=[](const QTableWidget *t,bool trimRows,bool &any) {
            QVector<QVector<QString>> rows;
            for(int row=0;row<t->rowCount();++row) {
                QVector<QString> values;
                for(int column=0;column<t->columnCount();++column) {
                    const auto *item=t->item(row,column);
                    values.append(item?item->text().trimmed():QString());
                    any|=!values.last().isEmpty();
                }
                if(trimRows) while(!values.isEmpty() && values.last().isEmpty()) values.removeLast();
                rows.append(values);
            }
            return rows;
        };
        mv.metricKind=metricKind->currentData().toString();
        bool any=false;
        mv.metric=mv.metricKind=="metric"?cells(metricTable,false,any):QVector<QVector<QString>>();
        mv.conformalMetric=mv.metricKind=="conformal_metric"?conformalMetric->text().trimmed():QString();
        mv.kleinMetric=kleinMetric->isChecked();
        any=false; mv.viewMatrix=cells(viewMatrixTable,false,any); if(!any) mv.viewMatrix.clear();
        any=false; const auto origin=cells(displayOriginTable,false,any);
        mv.displayOrigin=any?origin.value(0):QVector<QString>();
        any=false; mv.clipCoeff=cells(clipTable,true,any);
        any=false; const auto slice=cells(sliceTable,true,any);
        mv.sliceCoeff=any?slice.value(0):QVector<QString>();
        mv.interpBdryParam=interpBdryParam->isChecked();
        mv.zoomVertex=zoomVertex->currentData().toString();
        mv.zoomRadius=zoomRadius->text().trimmed();
    }
    // 21o: a length or coefficient counts only while its toggle is ticked.
    auto &e=result.evolution;
    e.autopop=evolutionAutopop->isChecked();
    e.autopopQuartic=evolutionAutopopQuartic->isChecked();
    e.autochop=evolutionAutochop->isChecked()?evolutionAutochopLength->text().trimmed():QString();
    e.areaNormalization=evolutionAreaNormalization->isChecked();
    e.effectiveArea=evolutionEffectiveArea->isChecked();
    e.jiggle=evolutionJiggle->isChecked();
    e.rungeKutta=evolutionRungeKutta->isChecked();
    e.diffusion=evolutionDiffusion->isChecked()?evolutionDiffusionCoefficient->text().trimmed():QString();
    e.scale=evolutionScale->text().trimmed();
    e.scaleFixed=evolutionScaleFixed->isChecked();
    // 21p: the method names by choice; the special normal while ticked.
    result.lengthMethodName=lengthMethod->currentData().toString();
    result.areaMethodName=areaMethod->currentData().toString();
    result.volumeMethodName=volumeMethod->currentData().toString();
    result.hessianNormal.clear();
    if(hessianNormal->isChecked()) for(auto *edit: hessianComponents) result.hessianNormal<<edit->text().trimmed();
    result.loadLibraries.clear();
    for(const auto &name:loadLibraries->text().split(';',Qt::SkipEmptyParts))
        if(!name.trimmed().isEmpty()) result.loadLibraries<<name.trimmed();
    // V08-03: the period table is written whenever a torus (or a group that
    // reads the periods) is chosen; display periods only when ticked.
    auto matrix=[](QTableWidget *table) {
        QVector<QVector<QString>> rows;
        for(int i=0;i<table->rowCount();++i) {
            QVector<QString> row;
            for(int j=0;j<table->columnCount();++j) row<<(table->item(i,j)?table->item(i,j)->text():QString());
            rows<<row;
        }
        return rows;
    };
    result.periodic=periodic->currentData().toString();
    result.symmetryGroup=symmetryGroup->currentData().toString();
    const auto *group=findSymmetryGroup(result.symmetryGroup);
    result.periods=!result.periodic.isEmpty() || (group && group->usesPeriods)?matrix(periodTable)
                                                                               :QVector<QVector<QString>>();
    result.displayPeriods=displayPeriods->isChecked()?matrix(displayPeriodTable):QVector<QVector<QString>>();
    result.torusDisplay=torusDisplay->currentData().toString();
    result.viewTransformKind=viewTransformKind->currentData().toString();
    result.viewTransforms.clear(); result.viewSwapColors.clear(); result.viewTransformColors.clear();
    if(!result.viewTransformKind.isEmpty()) {
        const int side=result.spaceDimension+1;
        for(int k=0;k<viewTransformCount->value();++k) {
            QVector<QVector<QString>> values;
            for(int i=0;i<side;++i) {
                QVector<QString> row;
                for(int j=0;j<side;++j)
                    row<< (viewTransformTable->item(k*side+i,j+2)?
                        viewTransformTable->item(k*side+i,j+2)->text().trimmed():QString());
                values<<row;
            }
            result.viewTransforms<<values;
            auto *mode=qobject_cast<QComboBox *>(viewTransformTable->cellWidget(k*side,0));
            const QString choice=mode?mode->currentData().toString():QString();
            result.viewSwapColors<< (choice=="swap");
            const QString color=viewTransformTable->item(k*side,1)?
                viewTransformTable->item(k*side,1)->text().trimmed():QString();
            result.viewTransformColors<< (choice=="color"?(color.isEmpty()?QString(" "):color):QString());
        }
    }
    return result;
}

void ModelSettingsPanel::loadSettings(const ModelSettings &settings)
{
    representation->setCurrentIndex(qMax(0,representation->findData(settings.representation)));
    order->setCurrentIndex(qMax(0,order->findData(settings.order)));
    lagrangeOrder->setValue(qMax(1,settings.lagrangeOrder));
    lagrangeOrder->setEnabled(settings.order=="lagrange");
    integralOrder->setText(settings.integralOrder);
    integralOrder1D->setText(settings.integralOrder1D);
    integralOrder2D->setText(settings.integralOrder2D);
    keepMacros->setChecked(settings.keepMacros);
    keepOriginals->setChecked(settings.keepOriginals);
    symmetricContent->setChecked(settings.symmetricContent);
    constraintTolerance->setText(settings.constraintTolerance);   // 21n
    scaleLimit->setText(settings.scaleLimit);
    gravityConstant->setText(settings.gravityConstant);
    for(auto it=legacyEnergyFields.cbegin();it!=legacyEnergyFields.cend();++it)
        it.value()->setText(settings.legacyEnergies.value(it.key()));
    approximateCurvature->setChecked(settings.legacyEnergies.contains("approximate_curvature"));
    for(auto it=physicalFields.cbegin();it!=physicalFields.cend();++it)
        it.value()->setText(settings.physicalSettings.value(it.key()));
    normalCurvature->setChecked(settings.physicalSettings.contains("normal_curvature"));
    boundaryCurvature->setChecked(settings.physicalSettings.contains("boundary_curvature"));
    const int tensorSize=settings.spaceDimension;
    mobilityTensor->setRowCount(tensorSize); mobilityTensor->setColumnCount(tensorSize);
    QStringList tensorHeaders;
    for(int axis=0;axis<tensorSize;++axis) tensorHeaders<<"x"+QString::number(axis+1);
    mobilityTensor->setHorizontalHeaderLabels(tensorHeaders);
    mobilityTensor->setVerticalHeaderLabels(tensorHeaders);
    for(int row=0;row<tensorSize;++row)
        for(int column=0;column<tensorSize;++column)
            mobilityTensor->setItem(row,column,new QTableWidgetItem(
                row<settings.mobilityTensor.size() && column<settings.mobilityTensor[row].size()?
                    settings.mobilityTensor[row][column]:QString()));
    {   // 21u
        const auto &mv=settings.metricView;
        const int n=settings.spaceDimension;
        QStringList axes,homogeneous;
        for(int axis=0;axis<n;++axis) axes<<"x"+QString::number(axis+1);
        homogeneous=axes; homogeneous<<"w";
        auto fill=[](QTableWidget *t,int rows,int columns,const QStringList &headers,
                     const QVector<QVector<QString>> &values) {
            t->setRowCount(rows); t->setColumnCount(columns);
            t->setHorizontalHeaderLabels(headers);
            for(int row=0;row<rows;++row)
                for(int column=0;column<columns;++column)
                    t->setItem(row,column,new QTableWidgetItem(
                        row<values.size() && column<values[row].size()?values[row][column]:QString()));
        };
        metricKind->setCurrentIndex(qMax(0,metricKind->findData(mv.metricKind)));
        fill(metricTable,n,n,axes,mv.metric); metricTable->setVerticalHeaderLabels(axes);
        conformalMetric->setText(mv.conformalMetric);
        metricTable->setEnabled(mv.metricKind=="metric"); conformalMetric->setEnabled(mv.metricKind=="conformal_metric");
        kleinMetric->setChecked(mv.kleinMetric);
        fill(viewMatrixTable,n+1,n+1,homogeneous,mv.viewMatrix);
        fill(displayOriginTable,1,n,axes,{mv.displayOrigin});
        QStringList plane; for(int axis=0;axis<n;++axis) plane<<"a"+QString::number(axis+1); plane<<"c";
        clipCount->blockSignals(true); clipCount->setValue(qMin(10,int(mv.clipCoeff.size()))); clipCount->blockSignals(false);
        fill(clipTable,clipCount->value(),n+1,plane,mv.clipCoeff);
        fill(sliceTable,1,n+1,plane,{mv.sliceCoeff});
        interpBdryParam->setChecked(mv.interpBdryParam);
        zoomVertex->clear(); zoomVertex->addItem("(none)",QString());
        bool listed=mv.zoomVertex.isEmpty();
        for(const auto &vertex:shell->authorDocument->model().vertices) {
            zoomVertex->addItem("vertex "+vertex.sourceLabel,vertex.sourceLabel);
            listed|=vertex.sourceLabel==mv.zoomVertex;
        }
        if(!listed) zoomVertex->addItem("vertex "+mv.zoomVertex+" (not in the model)",mv.zoomVertex);
        zoomVertex->setCurrentIndex(qMax(0,zoomVertex->findData(mv.zoomVertex)));
        zoomRadius->setText(mv.zoomRadius);
    }
    for(auto it=identityValues.cbegin();it!=identityValues.cend();++it)
        it.value()->setText(settings.identityMetadata.contains(it.key())?
            settings.identityMetadata.value(it.key()):
            settings.identityObservations.value(it.key(),"—"));
    {   // 21o
        const auto &e=settings.evolution;
        evolutionAutopop->setChecked(e.autopop);
        evolutionAutopopQuartic->setChecked(e.autopopQuartic);
        evolutionAutochop->setChecked(!e.autochop.isEmpty());
        evolutionAutochopLength->setText(e.autochop);
        evolutionAutochopLength->setEnabled(!e.autochop.isEmpty());
        evolutionAreaNormalization->setChecked(e.areaNormalization);
        evolutionEffectiveArea->setChecked(e.effectiveArea);
        evolutionJiggle->setChecked(e.jiggle);
        evolutionRungeKutta->setChecked(e.rungeKutta);
        evolutionDiffusion->setChecked(!e.diffusion.isEmpty());
        evolutionDiffusionCoefficient->setText(e.diffusion);
        evolutionDiffusionCoefficient->setEnabled(!e.diffusion.isEmpty());
        evolutionScale->setText(e.scale);
        evolutionScaleFixed->setChecked(e.scaleFixed);
    }
    {   // 21p
        populateMethodChoices();
        auto choose=[](QComboBox *box,const QString &name) {
            int index=box->findData(name);
            if(index<0) {   // a name the lists do not hold stays visible and chosen
                box->addItem(name+" (not a method here)",name);
                index=box->count()-1;
            }
            box->setCurrentIndex(index);
        };
        choose(lengthMethod,settings.lengthMethodName);
        choose(areaMethod,settings.areaMethodName);
        choose(volumeMethod,settings.volumeMethodName);
        shapeHessian(settings.spaceDimension);
        hessianNormal->setChecked(!settings.hessianNormal.isEmpty());
        for(int k=0;k<hessianComponents.size();++k) {
            hessianComponents[k]->setText(settings.hessianNormal.value(k));
            hessianComponents[k]->setEnabled(!settings.hessianNormal.isEmpty());
        }
    }
    loadLibraries->setText(settings.loadLibraries.join("; "));
    loadLibraryState->setText(settings.loadLibraries.isEmpty()?QString():
        shell->dynamicLibraryRefusal().isEmpty()?QString("The engine can load dynamic libraries."):
        "Preview and Apply are refused: "+shell->dynamicLibraryRefusal()+".");
    // V08-03: an empty period list shows the engine's unit cell.
    const int n=settings.spaceDimension;
    surfaceDimension->setRange(1,n);
    surfaceDimension->setValue(settings.representation=="simplex"?settings.surfaceDimension:qMin(2,n));
    surfaceDimension->setEnabled(settings.representation=="simplex");
    shapeProjection(n);
    shapeTables(n);
    auto fill=[n](QTableWidget *table,const QVector<QVector<QString>> &rows) {
        for(int i=0;i<n;++i) for(int j=0;j<n;++j) {
            const QString text=rows.isEmpty()?QString(i==j?"1":"0"):rows.value(i).value(j);
            table->setItem(i,j,new QTableWidgetItem(text));
        }
    };
    periodic->setCurrentIndex(qMax(0,periodic->findData(settings.periodic)));
    symmetryGroup->setCurrentIndex(qMax(0,symmetryGroup->findData(settings.symmetryGroup)));
    fill(periodTable,settings.periods);
    fill(displayPeriodTable,settings.displayPeriods.isEmpty()?settings.periods:settings.displayPeriods);
    displayPeriods->setChecked(!settings.displayPeriods.isEmpty());
    displayPeriodTable->setEnabled(!settings.displayPeriods.isEmpty());
    torusDisplay->setCurrentIndex(qMax(0,torusDisplay->findData(settings.torusDisplay)));
    loadGroupParameters(settings.symmetryGroup);
    viewTransformKind->setCurrentIndex(qMax(0,viewTransformKind->findData(settings.viewTransformKind)));
    viewTransformCount->setValue(settings.viewTransforms.size());
    shapeViewTransforms(settings.viewTransforms.size(),n);
    for(int k=0;k<settings.viewTransforms.size();++k) {
        const int side=n+1;
        auto *mode=qobject_cast<QComboBox *>(viewTransformTable->cellWidget(k*side,0));
        if(mode) mode->setCurrentIndex(settings.viewSwapColors.value(k)?1:
            settings.viewTransformColors.value(k).isEmpty()?0:2);
        viewTransformTable->item(k*side,1)->setText(settings.viewTransformColors.value(k));
        for(int i=0;i<side && i<settings.viewTransforms[k].size();++i)
            for(int j=0;j<side && j<settings.viewTransforms[k][i].size();++j)
                viewTransformTable->item(k*side+i,j+2)->setText(settings.viewTransforms[k][i][j]);
    }
}

QString ModelSettingsPanel::selectedWarningId() const
{
    const auto rows=warningTable->selectionModel()->selectedRows();
    const auto *item=rows.size()==1?warningTable->item(rows[0].row(),0):nullptr;
    return item?item->data(Qt::UserRole).toString():QString();
}

void ModelSettingsPanel::report(bool ok,const QString &done,const QString &why)
{
    shell->renderAuthor();
    status->setText(ok?done:"Refused: "+why);
}

void ModelSettingsPanel::refresh()
{
    if(!shell->authorDocument) return;
    refreshing=true;
    const auto &model=shell->authorDocument->model();
    loadSettings(model.settings);
    domain->setText(model.settingsDomain());

    QHash<AuthorId,QString> labels;
    for(const auto &vertex: model.vertices) labels.insert(vertex.authorId,vertex.sourceLabel);
    const auto midpoints=model.quadraticMidpoints();
    midpointTable->setRowCount(midpoints.size());
    for(int row=0;row<midpoints.size();++row) {
        const auto &midpoint=midpoints[row];
        const Edge *edge=nullptr;
        for(const auto &item: model.edges) if(item.authorId==midpoint.edge) edge=&item;
        const QStringList values{edge?edge->sourceLabel:QString("?"),
            edge?labels.value(edge->tail,"?")+" - "+labels.value(edge->head,"?"):QString(),
            midpoint.label,midpoint.generated?"generated on the chord":"author vertex",
            midpoint.coordinates.join(", ")};
        for(int column=0;column<values.size();++column) {
            auto item=new QTableWidgetItem(values[column]); item->setToolTip(values[column]);
            midpointTable->setItem(row,column,item);
        }
    }
    const bool quadratic=model.settings.order=="quadratic";
    useVertexAsMidpoint->setEnabled(quadratic); generatedMidpoint->setEnabled(quadratic);

    // V08-03: every edge's wrap and the crossing it encodes, with the cell
    // check; the wrap controls show the selected edge's current wrap.
    const auto validation=model.validate();
    periodicDomain->setText(model.periodicDomain());
    const bool periodicModel=model.torus() || !model.settings.symmetryGroup.isEmpty();
    wrapTable->setRowCount(periodicModel?model.edges.size():0);
    for(int row=0;periodicModel && row<model.edges.size();++row) {
        const auto &edge=model.edges[row];
        QStringList problems;
        for(const auto &diagnostic: validation)
            if(diagnostic.authorId==edge.authorId && (diagnostic.field=="wrap" || diagnostic.field=="wrap_code"))
                problems<<QString(diagnostic.severity==Diagnostic::Error?"error: ":"warning: ")+diagnostic.message;
        const QStringList values{edge.sourceLabel,labels.value(edge.tail,"?")+" - "+labels.value(edge.head,"?"),
                                 model.edgeWrapText(edge),problems.isEmpty()?QString("consistent"):problems.join("; ")};
        for(int column=0;column<values.size();++column) {
            auto item=new QTableWidgetItem(values[column]); item->setToolTip(values[column]);
            wrapTable->setItem(row,column,item);
        }
    }
    const auto &selection=shell->authorDocument->selection();
    const Edge *chosen=nullptr;
    if(selection.edges.size()==1) for(const auto &edge: model.edges) if(edge.authorId==selection.edges.first()) chosen=&edge;
    for(int axis=0;axis<wrapAxes.size();++axis)
        wrapAxes[axis]->setCurrentIndex(qMax(0,wrapAxes[axis]->findData(chosen?chosen->wrap.value(axis,0):0)));
    wrapCode->setText(chosen?chosen->wrapCode:QString());
    for(auto *axis: wrapAxes) axis->setEnabled(model.torus());
    setWrap->setEnabled(periodicModel);

    // V08-04: the space, the projection and every simplex facet.
    dimensionDomain->setText(model.dimensionDomain());
    {
        QStringList shown,hidden;
        const char *names[3]={"X","Y","Z"};
        for(int view=0;view<3;++view) {
            const int axis=shell->authorProjection.value(view,-1);
            shown<<QString("%1 = %2").arg(names[view],axis<0?QString("0"):"x"+QString::number(axis+1));
        }
        for(int axis=0;axis<model.settings.spaceDimension;++axis)
            if(!shell->authorProjection.contains(axis)) hidden<<"x"+QString::number(axis+1);
        projectionText->setText("Viewport "+shown.join(", ")+(hidden.isEmpty()?QString("; every axis is shown"):
            "; not shown: "+hidden.join(", ")+" (edited exactly in the vertex table)"));
    }
    const bool simplexModel=model.simplex();
    const auto facetReport=shell->authorDocument->report();
    simplexTable->setRowCount(simplexModel?model.facets.size():0);
    for(int row=0;simplexModel && row<model.facets.size();++row) {
        const auto &item=facetReport.facets.value(row);
        const QStringList values{model.facets[row].sourceLabel,item.vertices,item.orientation,
            item.content?QString::number(*item.content,'g',6):QString("not numeric / not a hypersurface"),
            item.valid?QString("valid"):item.problem};
        for(int column=0;column<values.size();++column) {
            auto cell=new QTableWidgetItem(values[column]); cell->setToolTip(values[column]);
            simplexTable->setItem(row,column,cell);
        }
    }
    for(auto *button:{addSimplexFacet,setSimplexFacet,useSelectedVertices}) button->setEnabled(simplexModel);

    // 21n: the warning lines in order, what each does, and the list the
    // engine holds after them.
    {
        const auto keep=selectedWarningId();
        const auto &controls=model.warningControls;
        warningTable->setRowCount(controls.size());
        QVector<int> list;
        for(int row=0;row<controls.size();++row) {
            const auto &item=controls[row];
            QString effect;
            if(item.suppress) {
                effect=list.contains(item.number)?"already suppressed (listed twice)":"suppressed from here on";
                if(list.size()<100) list.append(item.number);
            } else {
                const int at=list.indexOf(item.number);
                effect=at<0?"not suppressed here: no effect":"printed again from here on";
                if(at>=0) { list[at]=list.last(); list.removeLast(); }
            }
            const QStringList values{QString::number(row+1),
                                     QString(item.suppress?"suppress_warning ":"unsuppress_warning ")+QString::number(item.number),
                                     effect};
            for(int column=0;column<values.size();++column) {
                auto cell=new QTableWidgetItem(values[column]);
                cell->setData(Qt::UserRole,item.authorId); cell->setToolTip(values[column]);
                warningTable->setItem(row,column,cell);
            }
            if(item.authorId==keep) warningTable->selectRow(row);
        }
        QStringList numbers;
        for(const int number: model.suppressedWarnings()) numbers<<QString::number(number);
        suppressedWarnings->setText(numbers.isEmpty()?QString("No warning is suppressed."):
                                    "The engine suppresses warning(s) "+numbers.join(", ")+
                                    " while it reads the datafile and afterwards.");
    }

    diagnostics->clear();
    QSet<AuthorId> edges,facets;
    for(const auto &edge: model.edges) edges.insert(edge.authorId);
    if(simplexModel) {
        for(const auto &facet: model.facets) facets.insert(facet.authorId);
        for(const auto &body: model.bodies) facets.insert(body.authorId);
    }
    for(const auto &item: model.warningControls) facets.insert(item.authorId);   // 21n
    for(const auto &diagnostic: validation) {
        if(diagnostic.authorId!=model.authorId && !facets.contains(diagnostic.authorId) &&
                !(edges.contains(diagnostic.authorId) &&
                (diagnostic.field=="midpoint" || diagnostic.field=="wrap" || diagnostic.field=="wrap_code"))) continue;
        diagnostics->addItem(QString(diagnostic.severity==Diagnostic::Error?"error: ":"warning: ")+
                             diagnostic.message);
    }
    if(diagnostics->count()==0) diagnostics->addItem("No settings diagnostics");

    sourceMap->clear();
    const auto emission=model.emitCanonical();
    for(const auto &span: emission.fields) {
        if(span.authorId!=model.authorId && !span.role.startsWith("midpoint_coordinate:") &&
                !span.role.startsWith("wrap") && !span.role.startsWith("vertex:")) continue;
        sourceMap->addItem(QString("line %1 bytes %2-%3 %4 = %5").arg(span.line).arg(span.byteBegin)
            .arg(span.byteEnd).arg(span.role,QString::fromUtf8(emission.source.mid(span.byteBegin,
                                                             span.byteEnd-span.byteBegin))));
    }
    refreshing=false;
}

void Shell::buildModelSettingsPanel()
{
    if(settingsDock) return;
    settingsPanel=new ModelSettingsPanel(this);
    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(settingsPanel);
    settingsDock=new QDockWidget("Model settings - author document",this);
    settingsDock->setObjectName("modelSettings");
    settingsDock->setWidget(scroll);
    addDockWidget(Qt::LeftDockWidgetArea,settingsDock);
    if(authorDock) tabifyDockWidget(authorDock,settingsDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),settingsDock->toggleViewAction());
    settingsDock->setVisible(false);
}
