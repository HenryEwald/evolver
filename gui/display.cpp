// Phase 17 - advanced display fidelity.
//
// This panel is the display half of the same thin-client rule the rest of the
// GUI follows. It changes no picture by itself: every control sends one
// existing Evolver command through `Shell::dispatch` (D-031) from the shared
// action registry (D-038), and every box and field is reconciled from the
// engine's published `display` block (D-055). The engine then redraws, the
// snapshot arrives, and the viewport shows it.
//
// The transformation boundary is unchanged (D-026). Clipping, slicing, torus
// wrapping, symmetry copy expansion and curved-element tessellation are done
// once, inside `graphgen()`, before the snapshot is captured. Nothing here
// repeats any of them; what the renderer does with the result is limited to
// the per-primitive appearance rules the legacy screen backend applies at the
// same point (`src/glutgraph.c` Oglz_facet): front and back colours, the
// facet_colors and shading flags, back-face culling, interpolated normals,
// the UNSHOWN and CLEAR colour words, the INVISIBLE_EDGE rule, and labels.
#include "theme.h"
#include "shell.h"
#include "responsive.h"
#include "constraintview.h"
#include "actions.h"
#include "engine.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <cmath>

namespace {

// The published display block, or an empty object when the engine has not
// published one. Empty means unknown, never a default (D-055).
QJsonObject displayBlock(Engine *engine)
{
    return engine && engine->haveState
        ? engine->stateValues.value("display").toObject() : QJsonObject();
}

// The toggles whose state the panel shows as a check box, paired with the
// registry action that changes them. The engine word is the published key.
const QList<QPair<QString,QString>> &checkToggles()
{
    static const QList<QPair<QString,QString>> items={
        // published key, registry action id
        {"facet_colors","display.facet_colors"},
        {"rgb_colors","display.rgb_colors"},
        {"shading","display.shading"},
        {"backcull","display.backcull"},
        {"interp_normals","display.interp_normals"},
        {"colormap","display.colormap"},
        {"thicken","display.thicken"},
        {"show_inner","display.show_inner"},
        {"show_outer","display.show_outer"},
        {"full_bounding_box","display.full_bounding_box"},
        {"visibility_test","display.visibility_test"},
        {"view_4d","display.view_4d"},
        {"smooth_graph","display.smooth_graph"},
        {"bezier_basis","display.bezier_basis"},
        {"circular_arc_draw","display.circular_arc_draw"},
        {"grid_lines","display.grid_lines"},
        {"crossings","display.crossings"},
        {"ps_colors","display.ps_colors"},
        {"clip_view","display.clip_view"},
        {"slice_view","display.slice_view"},
        {"transforms","display.transforms"}};
    return items;
}

// The `show_trans` keys: each flips one engine flag, so the button is shown
// with the flag's published state beside it rather than as a setter.
const QList<QPair<QString,QString>> &flipKeys()
{
    static const QList<QPair<QString,QString>> items={
        // published key, registry action id
        {"edges_shown","display.edges"},
        {"triple_edges_shown","display.triple_edges"},
        {"bounding_box","display.bounding_box"},
        {"boundary_facets","display.boundary_facets"},
        {"no_wall","display.wall_facets"},
        {"ridge_colors","display.ridge_colors"}};
    return items;
}

} // namespace

void Shell::buildDisplayPanel()
{
    auto page=new QWidget;
    auto outer=new QVBoxLayout(page);
    outer->addWidget(buildConstraintView(*this));
    auto note=new QLabel(
        "Engine controls send one Evolver display command through the "
        "shared dispatcher; the values shown are the engine's own published "
        "display state. Clipping, slicing, periodic wrapping, symmetry copies "
        "and curved tessellation are done once, by the engine, before the "
        "snapshot is captured. Local presentation controls change this window only.");
    note->setWordWrap(true); note->setObjectName("displayNote"); outer->addWidget(note);

    // The actual context is known only after initializeGL, after this panel
    // is built. Update on the first real frame and on any context recreation.
    auto antialias = new QLabel("Antialiasing unavailable on this graphics context");
    antialias->setObjectName("displayAntialiasNotice");
    antialias->setWordWrap(true);
    antialias->setVisible(viewport->grantedSamples == 0);
    outer->addWidget(antialias);
    connect(viewport, &QOpenGLWidget::frameSwapped, antialias, [this, antialias] {
        antialias->setVisible(viewport->grantedSamples == 0);
    });
    auto local=new QGroupBox("Local presentation - this window only");
    auto localForm=new QFormLayout(local);
    auto preset=new QComboBox; preset->setObjectName("presentationPreset");preset->addItems({"Studio","Legacy"});
    localForm->addRow("Preset",preset);
    connect(preset,&QComboBox::activated,this,[this](int i){viewport->setPresentation(i?ViewPresentation::legacy():ViewPresentation::studio());});
    auto style=new QComboBox;style->setObjectName("presentationStyle");
    style->addItems({"Engine","Shaded","Shaded with edges","Wireframe","Hidden line"});
    localForm->addRow("Visual style",style);
    connect(style,&QComboBox::activated,this,[this](int i){auto p=viewport->presentation;p.style=ViewPresentation::Style(i);viewport->setPresentation(p);});
    auto lighting=new QComboBox;lighting->setObjectName("presentationLighting");lighting->addItems({"Studio","Legacy"});localForm->addRow("Lighting",lighting);
    connect(lighting,&QComboBox::activated,this,[this](int i){auto p=viewport->presentation;p.lighting=ViewPresentation::Lighting(i);viewport->setPresentation(p);});
    using Flag=bool ViewPresentation::*;
    for(const auto &entry:QList<QPair<QString,Flag>>{{"Gradient background",&ViewPresentation::gradientBackground},{"Edge classes",&ViewPresentation::edgeClasses},
        {"Vertex markers",&ViewPresentation::vertexMarkers},{"Orientation tint",&ViewPresentation::orientationTint},{"X-ray",&ViewPresentation::xray},{"Ground grid",&ViewPresentation::grid}}) {
        auto box=new QCheckBox(entry.first);box->setObjectName("presentation"+QString(entry.first).remove(' ').remove('-'));
        const auto field=entry.second;box->setChecked(viewport->presentation.*field);localForm->addRow(box);
        connect(box,&QCheckBox::toggled,this,[this,field](bool on){auto p=viewport->presentation;p.*field=on;viewport->setPresentation(p);});
        connect(viewport,&QOpenGLWidget::frameSwapped,box,[this,box,field]{QSignalBlocker block(box);if(box->isChecked()!=viewport->presentation.*field)box->setChecked(viewport->presentation.*field);});
    }
    auto shrink=new QDoubleSpinBox;shrink->setObjectName("presentationShrink");shrink->setRange(0,.3);shrink->setSingleStep(.05);localForm->addRow("Element shrink",shrink);
    connect(shrink,&QDoubleSpinBox::valueChanged,this,[this](double value){auto p=viewport->presentation;p.shrink=value;viewport->setPresentation(p);});
    auto localNotice=new QLabel;localNotice->setObjectName("presentationNotice");localNotice->setWordWrap(true);localForm->addRow(localNotice);
    connect(viewport,&QOpenGLWidget::frameSwapped,local,[this,style,lighting,shrink,localNotice] {
        QSignalBlocker a(style),b(lighting),c(shrink);
        // Do not repaint controls at every composition: setValue can invalidate
        // its editor even when the rounded value is unchanged, feeding another
        // frameSwapped and delaying the engine's socket/stdout events.
        if(style->currentIndex()!=int(viewport->presentation.style))style->setCurrentIndex(int(viewport->presentation.style));
        if(lighting->currentIndex()!=int(viewport->presentation.lighting))lighting->setCurrentIndex(int(viewport->presentation.lighting));
        const double shownShrink=std::round(viewport->presentation.shrink*100)/100;
        if(shrink->value()!=shownShrink)shrink->setValue(shownShrink);
        const QString text=viewport->presentationNotice();if(localNotice->text()!=text)localNotice->setText(text);
    });
    outer->addWidget(local);
    auto summary=new QLabel("-"); summary->setObjectName("displaySummary");
    summary->setWordWrap(true); outer->addWidget(summary);

    auto predicates=new QGroupBox("Engine display and shown elements");
    auto predicateBox=new QVBoxLayout(predicates);
    for(const auto &id : QStringList{"display.open","display.show","display.show_expr",
                                    "display.show_default","display.show_expr_default",
                                    "display.text_add","display.text_delete","display.colorfile",
                                    "display.close_show","display.show_off","display.transform_color"}) {
        const auto *spec=Actions::find(id);
        auto button=new QPushButton(spec->title);
        button->setObjectName("displayControl_"+id);
        button->setToolTip(spec->summary);
        connect(button,&QPushButton::clicked,this,[this,id] {
            if(Actions::find(id)->parameters.isEmpty()) runDisplayAction(id,{},"Display panel");
            else openActionForm(id);
        });
        Theme::setListRow(button,spec->icon.isEmpty()?"eye":spec->icon);
        auto row=new QHBoxLayout; row->setSpacing(6); row->addWidget(button,1);
        predicateBox->addLayout(row);
        auto manual=new QLabel("<a href=\""+Actions::manualUrl(*spec,Actions::documentationRoot())+"\">Manual</a>");
        manual->setToolTip(spec->manualAnchor);manual->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        manual->setObjectName("displayManual_"+id);
        manual->setOpenExternalLinks(true);
        manual->setProperty("manualUrl",Actions::manualUrl(*spec,Actions::documentationRoot()));
        predicateBox->addWidget(manual);
    }
    auto predicateNote=new QLabel("Show predicates change the engine's displayed edges or facets. "
        "Open engine graphics prompt enters Graphics command; q returns and publishes the picture. "
        "show_expr redraws an active autodisplay, but does not open graphics. "
        "Restoring edges selects the engine's special edges, rather than every edge.");
    predicateNote->setWordWrap(true); predicateBox->addWidget(predicateNote);
    outer->addWidget(predicates);
    auto captions=new QLabel;
    captions->setObjectName("displayTexts"); captions->setWordWrap(true);
    captions->setTextFormat(Qt::PlainText);
    captions->setTextInteractionFlags(Qt::TextSelectableByMouse);
    outer->addWidget(captions);
    auto backend=new QGroupBox("Read-only engine backend arrays");
    auto backendBox=new QVBoxLayout(backend);
    auto backendValues=new QLabel;
    backendValues->setObjectName("displayBackendValues");
    backendValues->setWordWrap(true); backendValues->setTextFormat(Qt::PlainText);
    backendValues->setTextInteractionFlags(Qt::TextSelectableByMouse);
    backendBox->addWidget(backendValues);
    for(const auto &pair : QList<QPair<QString,QString>>{
        {"graphics.htm","view_transform_parity"},{"graphics.htm","view_transform_swap_colors"},
        {"syntax.htm","torus_periods"},{"syntax.htm","inverse_periods"}}) {
        ActionSpec spec; spec.manualFile=pair.first; spec.manualAnchor=pair.second;
        auto manual=new QLabel("<a href=\""+Actions::manualUrl(spec,Actions::documentationRoot())+
            "\">Manual</a>");
        manual->setToolTip(pair.second);manual->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        manual->setObjectName("displayManual_"+pair.second);
        manual->setOpenExternalLinks(true);
        manual->setProperty("manualUrl",Actions::manualUrl(spec,Actions::documentationRoot()));
        backendBox->addWidget(manual);
    }
    outer->addWidget(backend);
    auto navigation=new QGroupBox("Camera commands");
    auto navigationBox=new QVBoxLayout(navigation);
    for(const auto &id : QStringList{"display.rotate_u","display.rotate_d","display.rotate_r",
        "display.rotate_l","display.rotate_c","display.rotate_C","display.navigate","display.surface_zoom"}) {
        const auto *spec=Actions::find(id);
        auto button=new QPushButton(spec->title);
        button->setObjectName("displayControl_"+id); button->setToolTip(spec->summary);
        connect(button,&QPushButton::clicked,this,[this,id] {
            if(Actions::find(id)->parameters.isEmpty()) runDisplayAction(id,{},"Display panel");
            else openActionForm(id);
        });
        Theme::setListRow(button,spec->icon.isEmpty()?"rotate-3d":spec->icon);
        auto row=new QHBoxLayout; row->setSpacing(6); row->addWidget(button,1);
        navigationBox->addLayout(row);
        auto manual=new QLabel("<a href=\""+Actions::manualUrl(*spec,Actions::documentationRoot())+"\">Manual</a>");
        manual->setToolTip(spec->manualAnchor);manual->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        manual->setObjectName("displayManual_"+id); manual->setOpenExternalLinks(true);
        manual->setProperty("manualUrl",Actions::manualUrl(*spec,Actions::documentationRoot()));
        navigationBox->addWidget(manual);
    }
    outer->addWidget(navigation);

    // ---- clipping and slicing ---------------------------------------------
    auto clipping=new QGroupBox("Clipping and slicing");
    auto clipBox=new QVBoxLayout(clipping);
    auto clipGrid=new QFormLayout;
    auto plane=new QSpinBox; plane->setObjectName("displayClipPlane");
    plane->setRange(1,10); plane->setPrefix("plane ");
    auto coefficient=new QSpinBox; coefficient->setObjectName("displayClipIndex");
    coefficient->setRange(1,9); coefficient->setPrefix("coefficient ");
    auto clipValue=new QLineEdit("0"); clipValue->setObjectName("displayClipValue");
    auto clipApply=new QPushButton("Set clip coefficient");
    clipApply->setObjectName("displayClipApply");
    connect(clipApply,&QPushButton::clicked,this,[this,plane,coefficient,clipValue] {
        runDisplayAction("display.clip_coeff",
            {{"plane",QString::number(plane->value())},
             {"index",QString::number(coefficient->value())},
             {"value",clipValue->text()}},"Display panel");
    });
    auto sliceIndex=new QSpinBox; sliceIndex->setObjectName("displaySliceIndex");
    sliceIndex->setRange(1,9); sliceIndex->setPrefix("coefficient ");
    auto sliceValue=new QLineEdit("0"); sliceValue->setObjectName("displaySliceValue");
    auto sliceApply=new QPushButton("Set slice coefficient");
    sliceApply->setObjectName("displaySliceApply");
    connect(sliceApply,&QPushButton::clicked,this,[this,sliceIndex,sliceValue] {
        runDisplayAction("display.slice_coeff",
            {{"index",QString::number(sliceIndex->value())},
             {"value",sliceValue->text()}},"Display panel");
    });
    auto clipChoice=new QWidget;auto clipChoices=new FlowLayout(clipChoice);
    clipChoices->setContentsMargins(0,0,0,0);clipChoices->addWidget(plane);clipChoices->addWidget(coefficient);
    clipGrid->addRow("Clip plane and index:",clipChoice);
    // D-253: each value takes an apply suffix; the value just sent is the new reference.
    clipValue->setAccessibleName("Clip coefficient"); clipApply->setAccessibleName("Set clip coefficient");
    sliceValue->setAccessibleName("Slice coefficient"); sliceApply->setAccessibleName("Set slice coefficient");
    clipGrid->addRow("Clip coefficient:",Theme::fusedRow(clipValue,clipApply));
    clipGrid->addRow("Slice index:",sliceIndex);clipGrid->addRow("Slice coefficient:",Theme::fusedRow(sliceValue,sliceApply));
    Theme::setPublished(clipValue,clipValue->text()); Theme::setPublished(sliceValue,sliceValue->text());
    connect(clipApply,&QPushButton::clicked,clipValue,[clipValue] { Theme::setPublished(clipValue,clipValue->text()); });
    connect(sliceApply,&QPushButton::clicked,sliceValue,[sliceValue] { Theme::setPublished(sliceValue,sliceValue->text()); });
    clipBox->addLayout(clipGrid);
    auto planes=new QLabel("-"); planes->setObjectName("displayPlanes");
    planes->setWordWrap(true); planes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    clipBox->addWidget(planes);
    outer->addWidget(clipping);

    // ---- periodic and symmetry copies -------------------------------------
    auto periodic=new QGroupBox("Periodic and symmetry copies");
    auto periodicForm=new QFormLayout(periodic);
    auto mode=new QComboBox; mode->setObjectName("displayTorusMode");
    mode->addItems({"raw_cells","clipped_cells","connected_cells"});
    auto modeApply=new QPushButton("Apply periodic mode");
    modeApply->setObjectName("displayTorusApply");
    connect(modeApply,&QPushButton::clicked,this,[this,mode] {
        runDisplayAction("display.torus_mode",{{"mode",mode->currentText()}},"Display panel");
    });
    periodicForm->addRow("Periodic mode:",mode);
    Theme::setRole(modeApply,"command","check");
    periodicForm->addRow(modeApply);
    auto depth=new QSpinBox; depth->setObjectName("displayTransformDepth");
    depth->setRange(0,12);
    // A value the user changed is not overwritten by the next snapshot
    // until its own Apply sends it (renderDisplay).
    connect(depth,&QSpinBox::valueChanged,this,[this,depth] {
        if(!displayRefreshing) depth->setProperty("userEdited",true);
    });
    auto depthApply=new QPushButton("Generate transforms");
    depthApply->setObjectName("displayTransformDepthApply");
    connect(depthApply,&QPushButton::clicked,this,[this,depth] {
        depth->setProperty("userEdited",false);
        runDisplayAction("display.transform_depth",
            {{"depth",QString::number(depth->value())}},"Display panel");
    });
    periodicForm->addRow("Transform depth:",depth);
    Theme::setRole(depthApply,"command","layers");
    periodicForm->addRow(depthApply);
    auto expression=new QLineEdit; expression->setObjectName("displayTransformExpr");
    auto exprApply=new QPushButton("Generate from expression");
    exprApply->setObjectName("displayTransformExprApply");
    connect(exprApply,&QPushButton::clicked,this,[this,expression] {
        expression->setModified(false);
        runDisplayAction("display.transform_expr",
            {{"expression",expression->text()}},"Display panel");
    });
    periodicForm->addRow("Transform expression:",expression);
    Theme::setRole(exprApply,"command","layers");
    periodicForm->addRow(exprApply);
    auto copies=new QLabel("-"); copies->setObjectName("displayCopies");
    copies->setWordWrap(true); periodicForm->addRow(copies);
    outer->addWidget(periodic);

    // ---- visibility, flipped by the engine's own graphics keys ------------
    auto visibility=new QGroupBox("Element visibility (show_trans)");
    auto visGrid=new QGridLayout(visibility);
    int row=0;
    for(const auto &item : flipKeys()) {
        const auto id=item.second;
        const auto *spec=Actions::find(id);
        auto button=new QPushButton(spec?spec->title:id);
        button->setObjectName("displayFlip_"+item.first);
        connect(button,&QPushButton::clicked,this,[this,id] {
            runDisplayAction(id,{},"Display panel");
        });
        auto state=new QLabel("-"); state->setObjectName("displayFlipState_"+item.first);
        Theme::setListRow(button,"eye");
        visGrid->addWidget(button,row,0); visGrid->addWidget(state,row,1);
        ++row;
    }
    auto centre=new QPushButton("Centre on the surface");
    centre->setObjectName("displayCentre");
    connect(centre,&QPushButton::clicked,this,[this] {
        runDisplayAction("display.center",{},"Display panel");
    });
    Theme::setRole(centre,"command","focus");
    visGrid->addWidget(centre,row,0,1,2,Qt::AlignLeft);
    outer->addWidget(visibility);

    // ---- colours, labels and higher-order display -------------------------
    auto appearance=new QGroupBox("Colours, labels and curved display");
    auto appearanceBox=new QVBoxLayout(appearance);
    auto labels=new QComboBox; labels->setObjectName("displayLabels");
    labels->addItems({"off","on"});
    connect(labels,&QComboBox::currentIndexChanged,this,[this,labels] {
        if(!displayRefreshing) labels->setProperty("userEdited",true);
    });
    auto labelApply=new QPushButton("Apply labels"); labelApply->setObjectName("displayLabelsApply");
    connect(labelApply,&QPushButton::clicked,this,[this,labels] {
        labels->setProperty("userEdited",false);
        runDisplayAction("display.labels",{{"state",labels->currentText()}},"Display panel");
    });
    auto labelRow=new QFormLayout;
    labelRow->addRow("Element-number labels:",labels);
    Theme::setRole(labelApply,"command","check");
    labelRow->addRow(labelApply);
    auto colorSelector=new QLineEdit("facet[1]");
    colorSelector->setObjectName("displayColorSelector");
    auto colorAttribute=new QComboBox; colorAttribute->setObjectName("displayColorAttribute");
    colorAttribute->addItems({"color","frontcolor","backcolor"});
    auto colorValue=new QComboBox; colorValue->setObjectName("displayColorValue");
    colorValue->addItems(evolverColorNames());
    auto colorApply=new QPushButton("Set element colour");
    colorApply->setObjectName("displayColorApply");
    connect(colorApply,&QPushButton::clicked,this,
            [this,colorSelector,colorAttribute,colorValue] {
        runDisplayAction("display.element_color",
            {{"selector",colorSelector->text()},
             {"attribute",colorAttribute->currentText()},
             {"color",colorValue->currentText()}},"Display panel");
    });
    labelRow->addRow("Elements:",colorSelector);
    labelRow->addRow("Colour attribute:",colorAttribute);
    labelRow->addRow("Colour:",colorValue);
    Theme::setRole(colorApply,"command","check");
    labelRow->addRow(colorApply);
    auto thickness=new QLineEdit("0.001"); thickness->setObjectName("displayThickness");
    auto thicknessApply=new QPushButton("Set back thickness");
    thicknessApply->setObjectName("displayThicknessApply");
    connect(thicknessApply,&QPushButton::clicked,this,[this,thickness] {
        thickness->setModified(false);
        runDisplayAction("display.thickness",{{"value",thickness->text()}},"Display panel");
    });
    thickness->setAccessibleName("Facet back thickness"); thicknessApply->setAccessibleName("Set back thickness");
    labelRow->addRow("Facet back thickness:",Theme::fusedRow(thickness,thicknessApply));
    auto tolerance=new QLineEdit("2"); tolerance->setObjectName("displayCurveTolerance");
    auto toleranceApply=new QPushButton("Set curved-edge tolerance");
    toleranceApply->setObjectName("displayCurveToleranceApply");
    connect(toleranceApply,&QPushButton::clicked,this,[this,tolerance] {
        tolerance->setModified(false);
        runDisplayAction("display.string_curve_tolerance",
            {{"value",tolerance->text()}},"Display panel");
    });
    tolerance->setAccessibleName("Curved-edge tolerance"); toleranceApply->setAccessibleName("Set curved-edge tolerance");
    labelRow->addRow("Curved-edge tolerance (deg):",Theme::fusedRow(tolerance,toleranceApply));
    appearanceBox->addLayout(labelRow);
    for(const auto &item : checkToggles()) {
        const auto id=item.second;
        const auto *spec=Actions::find(id);
        auto box=new QCheckBox(spec?spec->title:id);
        box->setObjectName("displayToggle_"+item.first);
        connect(box,&QCheckBox::clicked,this,[this,id](bool on) {
            if(displayRefreshing) return;
            runDisplayAction(id,{{"state",on?"on":"off"}},"Display panel");
        });
        appearanceBox->addWidget(box);
    }
    outer->addWidget(appearance);

    auto unsupported=new QGroupBox("Not reproduced by this renderer");
    auto unsupportedBox=new QVBoxLayout(unsupported);
    auto list=new QLabel(" - "+Viewport::unsupportedDisplayFeatures().join("\n - "));
    list->setObjectName("displayUnsupported"); list->setWordWrap(true);
    list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    unsupportedBox->addWidget(list);
    outer->addWidget(unsupported);
    outer->addStretch(1);

    auto scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());
    displayDock=new QDockWidget("Display",this);
    displayDock->setObjectName("displayPanel"); displayDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,displayDock);
    if(analysisDock) { tabifyDockWidget(analysisDock,displayDock); analysisDock->raise(); }
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->addAction(displayDock->toggleViewAction());
    renderDisplay();
}

bool Shell::runDisplayAction(const QString &id,const QMap<QString,QString> &values,
                             const QString &origin)
{
    const bool sent=runAction(id,values,origin);
    renderDisplay();
    return sent;
}

void Shell::renderDisplay()
{
    refreshConstraintView(*this);
    if(!displayDock) return;
    displayRefreshing=true;
    for(auto child : children())
        if(child->objectName()=="actionForm_display.text_delete" || child->objectName()=="actionForm_display.transform_color")
            if(auto form=dynamic_cast<ActionForm *>(child)) form->refresh();
    const auto block=displayBlock(engine);
    const bool have=!block.isEmpty();
    // Current owner view is newer than a geometry capture when no redisplay
    // occurred. Keep the local drag preview until it is committed.
    Camera current;
    current.dimension=block.value("view_dimension").toString().toInt();
    bool valid=current.dimension>=2 && current.dimension<=100;
    const auto entries=block.value("view_matrix").toArray();
    valid &= entries.size()==current.dimension*current.dimension;
    for(const auto &entry : entries) {
        bool ok=false; const double value=entry.toString().toDouble(&ok);
        valid &= ok && std::isfinite(value); current.view.append(value);
    }
    // An empty model's collapsed view_matrix is drawn through the identity,
    // as Viewport::setSnapshot does.
    if(valid && current.degenerate()) current.setIdentity(current.dimension);
    if(valid) {
        viewport->published=current;
        viewport->committed=current;
        // D-211: published engine state must not replace the Design camera.
        if(viewport->cameraMode==CameraMode::Engine&&!viewport->previewing) {
            const bool changed=viewport->camera.dimension!=current.dimension || viewport->camera.view!=current.view;
            viewport->camera=current;
            if(changed) viewport->update();
        }
    }
    for(const auto &id : QStringList{"display.open","display.show","display.show_expr",
                                    "display.show_default","display.show_expr_default",
                                    "display.text_add","display.text_delete","display.colorfile",
                                    "display.close_show","display.show_off","display.transform_color",
                                    "display.rotate_u","display.rotate_d","display.rotate_r","display.rotate_l",
                                    "display.rotate_c","display.rotate_C","display.navigate","display.surface_zoom"}) {
        const auto status=Actions::availability(*Actions::find(id),publishedValues(),haveEngineState());
        auto button=persistentControl<QPushButton *>("displayControl_"+id);
        button->setEnabled(status.usable());
        button->setToolTip(status.usable()?Actions::find(id)->summary:status.explanation);
    }
    const auto caps=engine&&engine->haveState
        ? engine->stateValues.value("capabilities").toObject() : QJsonObject();
    QStringList backendLines;
    backendLines << "Read-only engine values (indexes start at 1).";
    backendLines << caps.value("close_native_display_reason").toString();
    backendLines << caps.value("transform_parity_array_reason").toString();
    backendLines << "view_transform_swap_colors: documented read-only; measured indexed writes are accepted. Values: 0 same, 1 swap.";
    const auto colors=block.value("view_transform_swap_colors").toArray();
    for(int i=0;i<colors.size();++i) backendLines << QString("[%1] = %2").arg(i+1).arg(colors[i].toString());
    if(block.value("transform_colors_truncated").toBool()) backendLines << "Some color entries exceed the publication budget and are omitted.";
    if(!block.value("periods_available").toBool()) backendLines << "Period arrays require a torus model.";
    else if(block.value("periods_truncated").toBool()) backendLines << "Period matrices exceed the publication budget and are omitted.";
    else for(const auto *name : {"torus_periods","inverse_periods"}) {
        backendLines << name;
        for(const auto &value : block.value(name).toArray()) {
            QStringList cells;
            for(const auto &cell : value.toArray()) cells << cell.toString();
            backendLines << cells.join("  ");
        }
    }
    persistentControl<QLabel *>("displayBackendValues")->setText(have?backendLines.join("\n"):"No model backend arrays.");

    // Hand the renderer exactly what the engine published; a field the engine
    // did not publish is left at its previous value and `known` says so.
    DisplayState state;
    state.known=have;
    if(have) {
        auto flag=[&](const char *key,bool fallback) {
            const auto value=block.value(QLatin1String(key));
            return value.isBool()?value.toBool():fallback;
        };
        state.facetColors=flag("facet_colors",true);
        state.shading=flag("shading",true);
        state.backcull=flag("backcull",false);
        state.interpNormals=flag("interp_normals",false);
        state.hiddenSurface=flag("hidden_surface",true);
        state.edgesShown=flag("edges_shown",true);
        state.thicken=flag("thicken",false);
        state.thickness=block.value("thickness").toString().toDouble();
        state.labels=block.value("labels").toString();
        state.idOffsetBits=caps.value("element_id_offset_bits").toString().toInt();
        state.idValidBit=caps.value("element_id_valid_bit").toString().toInt();
        state.textsTruncated=block.value("texts_truncated").toBool();
        for(const auto &value : block.value("texts").toArray()) {
            const auto entry=value.toObject();
            state.texts.append({entry.value("id").toString().toInt(),entry.value("text").toString(),
                entry.value("x").toString().toDouble(),entry.value("y").toString().toDouble(),
                entry.contains("size")?entry.value("size").toString().toDouble():qQNaN()});
        }
    }
    viewport->setDisplay(state);
    QStringList captions;
    for(const auto &value : block.value("texts").toArray()) {
        const auto entry=value.toObject();
        captions << QString("ID %1 at (%2, %3): %4").arg(entry.value("id").toString(),
            entry.value("x").toString(),entry.value("y").toString(),entry.value("text").toString());
    }
    if(state.textsTruncated) captions << "Some engine annotations exceed the publication budget and are omitted.";
    captions << "Backend colorfile: "+block.value("colorfile").toString();
    captions << caps.value("display_colormap_reason").toString();
    persistentControl<QLabel *>("displayTexts")->setText(have?captions.join("\n"):"No model annotations.");

    auto summary=persistentControl<QLabel *>("displaySummary");
    if(!have) summary->setText("The engine has published no display state.");
    else summary->setText(QString(
        "Periodic mode %1, %2 view transform(s)%3, clip_view %4, slice_view %5, "
        "labels %6. Rendering approximation: coordinates are model display "
        "space, already clipped, wrapped, expanded and tessellated once by the "
        "engine.")
        .arg(block.value("torus_display_mode").toString())
        .arg(block.value("transform_count").toString())
        .arg(block.value("transforms").toBool()?" shown":" hidden")
        .arg(block.value("clip_view").toBool()?"on":"off")
        .arg(block.value("slice_view").toBool()?"on":"off")
        .arg(block.value("labels").toString()));

    // The clipping planes exactly as published, one row per plane, with the
    // engine's own decimal strings.
    QStringList rows;
    const auto clip=block.value("clip_coeff").toArray();
    viewport->syncSection(clip,block.value("clip_view").toBool());
    for(int i=0;i<clip.size();++i) {
        QStringList values;
        bool any=false;
        for(const auto &entry : clip.at(i).toArray()) {
            values << entry.toString();
            if(entry.toString().toDouble()!=0.0) any=true;
        }
        if(any) rows << QString("clip_coeff[%1] = {%2}").arg(i+1).arg(values.join(", "));
    }
    QStringList sliceValues;
    for(const auto &entry : block.value("slice_coeff").toArray())
        sliceValues << entry.toString();
    if(!sliceValues.isEmpty())
        rows << "slice_coeff = {"+sliceValues.join(", ")+"}";
    persistentControl<QLabel *>("displayPlanes")->setText(rows.isEmpty()
        ? "No clipping or slicing coefficients published."
        : rows.join("\n"));

    persistentControl<QLabel *>("displayCopies")->setText(!have?"-":QString(
        "transform_count %1, transform_depth %2, generators %3, expression \"%4\"%5")
        .arg(block.value("transform_count").toString())
        .arg(block.value("transform_depth").toString())
        .arg(block.value("transform_generator_count").toString())
        .arg(block.value("transform_expr").toString())
        .arg(block.value("transform_swap_colors").toBool()
             ? ", some transforms swap front and back colours" : ""));

    auto mode=persistentControl<QComboBox *>("displayTorusMode");
    const auto published=block.value("torus_display_mode").toString();
    const QString spelled=published=="raw"?"raw_cells":
        published=="clipped"?"clipped_cells":
        published=="connected"?"connected_cells":QString();
    if(!spelled.isEmpty() && mode->findText(spelled)>=0) mode->setCurrentText(spelled);
    const bool torus=caps.value("torus").toBool();
    mode->setEnabled(torus);
    auto modeApply=persistentControl<QPushButton *>("displayTorusApply");
    modeApply->setEnabled(torus);
    modeApply->setToolTip(torus?"Sends the engine's own periodic display command."
        :"Unavailable: capability torus is false for the loaded model.");

    if(have) {
        // A field the user has changed since the last snapshot keeps its value
        // until its Apply sends it; otherwise it shows the published value.
        auto showText=[&](const char *name,const char *key) {
            auto field=persistentControl<QLineEdit *>(name);
            const QString value=block.value(QLatin1String(key)).toString();
            Theme::setPublished(field,value);
            if(!field->isModified()) field->setText(value);
        };
        auto depth=persistentControl<QSpinBox *>("displayTransformDepth");
        if(!depth->property("userEdited").toBool())
            depth->setValue(block.value("transform_depth").toString().toInt());
        showText("displayTransformExpr","transform_expr");
        showText("displayThickness","thickness");
        showText("displayCurveTolerance","string_curve_tolerance");
        auto labels=persistentControl<QComboBox *>("displayLabels");
        if(!labels->property("userEdited").toBool())
            labels->setCurrentText(block.value("labels").toString()=="id"?"on":"off");
    }

    for(const auto &item : checkToggles()) {
        auto box=persistentControl<QCheckBox *>("displayToggle_"+item.first);
        if(!box) continue;
        const auto value=block.value(item.first);
        box->setChecked(value.isBool() && value.toBool());
        const auto status=Actions::availability(*Actions::find(item.second),
            engine?engine->stateValues:QJsonObject(),engine&&engine->haveState);
        box->setEnabled(have && status.usable());
        box->setToolTip(status.usable()
            ? "Sends: "+Actions::find(item.second)->commandTemplate
            : status.explanation);
    }
    for(const auto &item : flipKeys()) {
        auto label=persistentControl<QLabel *>("displayFlipState_"+item.first);
        auto button=persistentControl<QPushButton *>("displayFlip_"+item.first);
        const auto value=block.value(item.first);
        if(label) label->setText(!value.isBool()?"unknown"
            :value.toBool()?"now on":"now off");
        if(button) {
            button->setEnabled(have);
            button->setToolTip("Sends: "+Actions::find(item.second)->commandTemplate);
        }
    }
    for(const auto &name : {"displayClipApply","displaySliceApply","displayColorApply",
                            "displayThicknessApply","displayCurveToleranceApply",
                            "displayLabelsApply","displayTransformDepthApply",
                            "displayTransformExprApply","displayCentre"})
        if(auto button=persistentControl<QPushButton *>(name)) button->setEnabled(have);
    displayRefreshing=false;
}
