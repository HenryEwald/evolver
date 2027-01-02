#include "../motion.h"
#include "../motionwidgets.h"
#include "../learn/recordstage.h"
#include "../learn/share.h"
#include "studytransaction.h"
#include "designpreparation.h"
#include "../appsettings.h"
#include "../settings/settingsstore.h"
#include "theme.h"
#include "../tutorial/player.h"
#include "ide/feeditor.h"
#include "ide/editorworkspace.h"
#include "ide/documentstate.h"
#include "ide/programrunner.h"
#include <QSet>
#include <QGuiApplication>
#include "placefluid.h"
#include "tankfamily.h"
#include "tankfamilypanel.h"
#include "../cad/planarcavitypanel.h"
#include "checkspanel.h"
#include "checksmodel.h"
#include "placefluidpanel.h"
#include "regimepanel.h"
#include "regimeview.h"
#include "commandwiring.h"
#include "historybar.h"
#include "../shell.h"
#include "../cad/cadshell.h"
#include "../cad/facespanel.h"
#include "designcommands.h"
#include "constraintrole.h"
#include "datafiledoc.h"
#include "datafilepanel.h"
#include "saveprompt.h"
#include "vanefield.h"
#include <QApplication>
namespace { void finishDesignInput(Shell &); }
#include "browseroverlay.h"
#include "evaluator.h"
#include "designscene.h"
#include "designsketchscene.h"
#include "vecmath.h"
#include "units.h"
#include "sketchsolver.h"
#include "sketchgeom.h"
#include "profiles.h"
#include <QQuaternion>
#include <QMessageBox>
#include <QCryptographicHash>
#include <QDateTime>
#include "../theme.h"
#include "../responsive.h"
#include "fieldlabels.h"
#include <QGridLayout>
#include "../docktitle.h"
#include "../ribbon.h"
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QDropEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QToolBar>
#include <QToolButton>
#include <QTableWidget>
#include <QTabBar>
#include <QCheckBox>
#include <QPushButton>
#include <QFileDialog>
#include <QFileInfo>
#include "../atomicwrite.h"
#include <QJsonDocument>
#include <QFile>
#include <QTimer>
#include "generator.h"
#include "templates.h"
#include "savereview.h"
#include <QSettings>
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include "../engine.h"
#include "../authoring/editordocument.h"
#include "../authoring/validation.h"
#include "../testwritepolicy.h"

namespace {
const QStringList roles={"Liquid","Gas","Wall","Pinned edge","Ghost","Film","Boundary curve","Constraint","Obstacle"};
const QStringList kinds={"Box","Cylinder","Sphere","Spherical cap","Plate","Rod","Ring","Cylindrical tank","Box tank","Extrude","Revolve","Domed tank","Fluid shape","Patch"};
const QStringList icons={"ev-liquid","ev-bubble","ev-wall","ev-pinned","ev-ghost","ev-film","ev-boundary-curve","ev-constraint","ev-obstacle"};
}

void Shell::applyDesignEdit(const Fluid::FluidDesign &after,const QString &what,int mergeId)
{
    if(after.sameDocument(design)) return;
    if(seedSweepRunning()) {
        setProperty("fluidSeedSweepHistorical",true);
        cancelSeedSweep();fluidSweepStatus="Design changed; seed results are historical; stopping private run.";
    }
    fluidResults.reset();fluidResultsSource.reset();fluidResultsStatus="Design changed; Apply and Update report explicitly.";
    if(designUndo.index()==designMergeStop) mergeId=-1;   // D-297: a tutorial's edits stay apart from the user's own
    designUndo.push(new SetDesignCommand(design,design,after,what,[this]{renderDesign();},mergeId));
    if(tutorial) tutorial->designChanged();   // D-251: design.valueChanged, after the edit is committed
    if(recordStage) recordStage->designEdited(what);
}

void Shell::pickDesignFace(const Fluid::DesignPick &pick)
{
    viewport->setProperty("designPickCount", viewport->property("designPickCount").toInt() + 1);
    viewport->setProperty("designPickLast", QString("%1 %2 face %3").arg(pick.hit).arg(pick.feature).arg(pick.face));
    if(!pick.hit)return;
    if(pick.feature=="datafile") {
        showDatafileOwner(datafilePickOwners.value(pick.face),true);
        updateDatafileScene();
        return;
    }
    // D-259 Task 9: a click on a reference selects its recognised face (Ctrl toggles).
    if(!placeFluidPanel&&!(commandDialog&&!commandDialog->activeSelection().isEmpty())&&Cad::pickReferenceFace(*this,pick,QGuiApplication::keyboardModifiers()&Qt::ControlModifier))
        return;
    // Task 37: a click on the Place fluid host wall sets the anchor.
    // The candidate's preview covers the wall; any picked point projects to the nearest wall point.
    if(placeFluidPanel&&pick.hit&&pick.feature!="datafile") {
        placeFluidPanel->picked(pick.point);
        return;
    }
    const QString key=commandDialog?commandDialog->activeSelection():QString();
    if(!key.isEmpty()) {
        QString why;
        const auto routed=Fluid::routePick(commandDialog->session().kind(),key,design,commandDialog->session().context(),{pick.feature,pick.face},&why);
        if(!routed) {
            notify(why);
            return;
        }
        commandDialog->setContext(*routed);
        return;
    }
    designMovingFace=pick;designSelection=pick.feature;renderDesign();
}

// The datafile text the Design view draws is the whole file the Datafile dock
// shows for the current design.  Coordinates are metres per design length
// unit, or the generated L0 scaling when the design has features.  The
// generated part comes from the shared cache; while the current design is not
// in it, the previous geometry stays and datafileGenerated() refreshes it.
// Returns true when the drawn scene changed.
bool Shell::refreshDatafileScene()
{
    if(design.userText.isEmpty()) {
        const bool had=!datafileSceneKey.isEmpty();
        datafileDrawn=Fluid::DatafileScene();
        datafileSceneKey.clear();
        return had;
    }
    const auto scheme=Theme::current();
    QByteArray key=design.serialize();
    key+=char(31);
    key+=design.userText;
    key+=char(31);
    key+=QByteArray::number(int(scheme));
    if(key==datafileSceneKey)
        return false;
    double scale=Fluid::datafileUnitScale(Fluid::effectiveUnits(design.units).length);
    Fluid::GeneratedText generated;
    if(!design.features.isEmpty()) {
        const auto *hit=generatedCache.find(design.sha256Hex());
        if(!hit) {
            scheduleDatafileRegeneration();
            return false;
        }
        generated=*hit;
        if(generated.errors.isEmpty())
            scale=generated.l0;
    }
    // FIX-508: reading a fine text back takes a while. The earlier drawing
    // stays until datafileGenerated() runs with the result for this key.
    const auto snapshot=design;
    const auto candidate=preparation().scene.get(key,[snapshot,generated,scale,tokens=Theme::tokens(scheme)] {
        QStringList ignored;
        auto scene=Fluid::datafileScene(Fluid::composeDatafile(snapshot,generated,&ignored),tokens);
        if(scene.problems.isEmpty()) Fluid::scaleDatafileScene(scene,scale);
        Fluid::listOwners(scene);
        return scene;
    },designWaitMs);
    showPreparing();
    if(!candidate)
        return false;
    datafileSceneKey=key;
    if(!candidate->problems.isEmpty()) {
        notify("Datafile geometry: "+candidate->problems.join("; "));
        return false;
    }
    datafileDrawn=*candidate;
    return true;
}

QStringList Shell::datafileTreeSignature() const
{
    return datafileDrawn.treeSignature;   // made in the background with the scene
}

// The shared cache gained the current design: refresh the scene without a
// full renderDesign unless the Browser's counts or declarations changed.
void Shell::datafileGenerated()
{
    if(!refreshDatafileScene())
        return;
    if(datafileTreeSignature()!=datafileTreeShown) {
        renderDesign();
        return;
    }
    updateDatafileScene();
}

// Appends the drawn datafile to `scene` and records how much of `scene` was
// not the datafile, so updateDatafileScene can take it off again.
void Shell::appendDatafileScene(Fluid::DesignScene &scene)
{
    datafilePickOwners.clear();
    datafileBase.triangles=int(scene.triangles.size());
    datafileBase.lines=int(scene.lines.size());
    datafileBase.pinned=int(scene.pinnedLines.size());
    datafileBase.picks=int(scene.pickEdges.size());
    for(int k=0;k<3;++k) {
        datafileBase.low[k]=scene.low[k];
        datafileBase.high[k]=scene.high[k];
    }
    if(design.userText.isEmpty())
        return;
    if(!designDatafileGeometry)
        return;
    const auto &drawn=datafileDrawn;
    const auto selection=Theme::tokens(Theme::current()).selection;
    bool have=datafileBase.triangles>0||datafileBase.lines>0||datafileBase.pinned>0;
    auto bound=[&](const float *p) {
        for(int k=0;k<3;++k) {
            const double v=p[k];
            if(!have) {
                scene.low[k]=v;
                scene.high[k]=v;
            } else {
                scene.low[k]=qMin(scene.low[k],v);
                scene.high[k]=qMax(scene.high[k],v);
            }
        }
        have=true;
    };
    for(int i=0;i<drawn.scene.triangles.size();++i) {
        auto t=drawn.scene.triangles[i];
        for(int j=0;j<3;++j)
            bound(t.p[j]);
        t.face=int(datafilePickOwners.size());
        const auto owner=drawn.triangleOwner.value(i);
        if(!datafileOwnerShown.isEmpty()&&owner==datafileOwnerShown) {
            t.rgba[0]=float(selection.redF());
            t.rgba[1]=float(selection.greenF());
            t.rgba[2]=float(selection.blueF());
            t.rgba[3]=0.6f;
        }
        datafilePickOwners<<owner;
        scene.triangles<<t;
    }
    for(int i=0;i<drawn.scene.lines.size();++i) {
        const auto line=drawn.scene.lines[i];
        bound(line.data());
        bound(line.data()+3);
        const auto owner=drawn.lineOwner.value(i);
        scene.pickEdges.append({line,"datafile",int(datafilePickOwners.size())});
        datafilePickOwners<<owner;
        if(!datafileOwnerShown.isEmpty()&&owner==datafileOwnerShown)
            scene.pinnedLines<<line;
        else
            scene.lines<<line;
    }
}

// Redraws only the datafile part of the viewport scene: the highlight, the
// geometry check and a refreshed text.  No tree, properties or tessellation.
void Shell::updateDatafileScene()
{
    if(!designMode||!viewport)
        return;
    auto scene=viewport->designScene();
    if(scene.triangles.size()>datafileBase.triangles)
        scene.triangles.resize(datafileBase.triangles);
    if(scene.lines.size()>datafileBase.lines)
        scene.lines.resize(datafileBase.lines);
    if(scene.pinnedLines.size()>datafileBase.pinned)
        scene.pinnedLines.resize(datafileBase.pinned);
    if(scene.pickEdges.size()>datafileBase.picks)
        scene.pickEdges.resize(datafileBase.picks);
    for(int k=0;k<3;++k) {
        scene.low[k]=datafileBase.low[k];
        scene.high[k]=datafileBase.high[k];
    }
    appendDatafileScene(scene);
    viewport->setDesignScene(scene);
}

// Highlights `owner` in the viewport (on the next scene update) and, when
// asked, its lines in the Datafile dock.  Never sends an engine command.
void Shell::showDatafileOwner(const QString &owner,bool moveEditor)
{
    datafileOwnerShown=owner;
    if(!moveEditor||!datafilePanel||owner.isEmpty())
        return;
    const auto range=datafileDrawn.ownerLines.value(owner,qMakePair(-1,-1));
    if(range.first>=0)
        datafilePanel->highlightLines(range.first,range.second);
}

void Shell::renderDesign()
{
    if(!browser) return;
    refreshDesignChecks(*this);
    refreshDatafileScene();
    if (ribbon) {
        refreshWorkspaceBar();
        auto tabs = ribbon->findChild<QTabBar *>("designRibbonTabs");
        bool visible = false;
        for (int i = 0; tabs && i < tabs->count(); ++i)
            visible |= tabs->tabText(i) == "SKETCH";
        const bool editing = !sketchEditing.isEmpty();
        if (visible != editing)
            ribbon->setContextualVisible("SKETCH", editing);
    }
    auto tree=browser->tree();
    tree->blockSignals(true);
    tree->clear();
    for(const auto &name:QStringList{"Parameters","Fluids","Sketches","Features"}) {
        auto item=new QTreeWidgetItem(tree,{name});
        item->setFlags(item->flags()&~Qt::ItemIsDragEnabled);
    }
    tree->topLevelItem(0)->setIcon(0,Theme::icon("ev-parameter"));
    tree->topLevelItem(1)->setIcon(0,Theme::icon("ev-fluids"));
    tree->topLevelItem(2)->setIcon(0,Theme::icon("ev-sketch"));
    auto add=[&](int group,const QString &name,const Fluid::Id &id) {
        auto item=new QTreeWidgetItem(tree->topLevelItem(group),{name}); item->setData(0,Qt::UserRole,id);
        if(id==designSelection) tree->setCurrentItem(item);
        return item;
    };
    for(const auto &p:design.parameters) add(0,p.name,p.id);
    for(const auto &f:design.fluids) add(1,f.name,f.id);
    for(const auto &s:design.sketches) {
        auto item = add(2, s.name, s.id);
        item->setCheckState(0, designHidden.contains(s.id) ? Qt::Unchecked : Qt::Checked);
    }
    // Task 39: FluidShapes on a Tube wall sit under it in "Starting shapes",
    // with a radio for the one active shape (CC-20).
    const auto shapeGroups=Fluid::startingShapeGroups(design);
    QSet<Fluid::Id> grouped;
    for(const auto &g:shapeGroups)for(const auto &s:g.shapes)grouped.insert(s.id);
    for(const auto &f:design.features) {
        if(grouped.contains(f.id))continue;
        auto item=add(3,f.name+(f.suppressed?" (suppressed)":""),f.id);
        item->setIcon(0, Theme::icon(icons.value(int(f.role))));
        item->setCheckState(0,designHidden.contains(f.id)?Qt::Unchecked:Qt::Checked);
        for(const auto &g:shapeGroups) {
            if(g.host!=f.id)continue;
            auto shapes=new QTreeWidgetItem(item,{"Starting shapes"});
            shapes->setFlags(shapes->flags()&~Qt::ItemIsDragEnabled);
            for(const auto &s:g.shapes) {
                auto child=new QTreeWidgetItem(shapes,{s.name});
                child->setData(0,Qt::UserRole,s.id);
                // The check box is the radio: checking a shape activates it and suppresses the others.
                if(s.active)child->setIcon(0,Theme::icon("circle-dot"));
                child->setToolTip(0,s.active?"Active starting shape":"Check to make this the active starting shape");
                child->setData(0,Qt::UserRole+1,"starting_shape");
                child->setCheckState(0,s.active?Qt::Checked:Qt::Unchecked);
                if(s.id==designSelection)tree->setCurrentItem(child);
            }
        }
    }
    Cad::addBrowserRows(*this, tree);   // D-259: References, after Features (group 3 stays Features)
    if(!design.userText.isEmpty()) {
        auto group=new QTreeWidgetItem(tree,{"Datafile"});
        group->setFlags(group->flags()&~Qt::ItemIsDragEnabled);
        auto show=new QTreeWidgetItem(group,{"Show geometry"});
        show->setData(0,Qt::UserRole,"datafile/geometry");
        show->setCheckState(0,designDatafileGeometry?Qt::Checked:Qt::Unchecked);
        datafileTreeShown=datafileTreeSignature();
        for(const auto &line:datafileDrawn.summary)
            new QTreeWidgetItem(group,{line});
        for(const auto &owner:datafileDrawn.declared) {
            auto item=new QTreeWidgetItem(group,{owner});
            item->setData(0,Qt::UserRole,"datafile/"+owner);
            if(owner==datafileOwnerShown)tree->setCurrentItem(item);
        }
    }
    tree->expandAll(); tree->blockSignals(false);
    if(historyBar)historyBar->refresh();
    auto scroll = propertiesScroll;
    // Keep scroll and focus across edits to the same item; a new item starts at the top.
    const QString shownKey=QString(sketchEditing.isEmpty()?designSelection:sketchEditing)+"|"+QString(sketchEditing);
    const bool sameItem=scroll->property("designShownKey").toString()==shownKey;
    scroll->setProperty("designShownKey",shownKey);
    const auto view=sameItem?Responsive::saveView(scroll):Responsive::ViewState{};
    auto old=scroll->widget();
    if(old)for(auto child:old->findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);
    scroll->takeWidget();if(old) old->deleteLater();
    if(old) {old->hide();for(auto child:old->findChildren<QObject *>())child->setObjectName(QString());}
    auto panel=new QWidget; auto form=new QFormLayout(panel); scroll->setWidget(panel);
    form->setProperty("compactNumericRows",true);
    // SE-FIT D1: an open tank draft takes the form; "tank-family" names no record, so no other rows follow.
    // SE-FIT D2: so does an open planar cavity draft.
    const bool cavityForm=Cad::buildPlanarCavityForm(*this,form);
    const bool tankForm=cavityForm||buildTankFamilyForm(*this,form);
    const auto selected=tankForm?Fluid::Id("tank-family"):sketchEditing.isEmpty()?designSelection:sketchEditing;
    if(!sketchEditing.isEmpty())for(const auto &sketch:design.sketches)if(sketch.id==sketchEditing) {
        auto heading=new QLabel("Editing "+sketch.name);
        heading->setObjectName("designEditingSketch");heading->setWordWrap(true);
        auto font=heading->font();font.setBold(true);heading->setFont(font);form->addRow(heading);
        QString plane=QStringList{"XY","XZ","YZ","Face"}.value(int(sketch.plane));
        if(!sketch.planeRef.isEmpty())for(const auto &p:design.planes)if(p.id==sketch.planeRef)plane=p.name;
        if(sketch.plane==Fluid::SketchPlane::Face)if(const auto feature=design.feature(sketch.faceFeature))
            plane=feature->name+QString(" face %1").arg(sketch.faceIndex);
        auto caption=new QLabel("Plane: "+plane);caption->setObjectName("designEditingSketchPlane");caption->setWordWrap(true);
        caption->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));form->addRow(caption);
    }
    QGridLayout *placementGrid=nullptr;
    int placementColumn=0;
    auto section=[&](const QString &title) {
        auto box=new QWidget;
        auto layout=new QVBoxLayout(box);
        layout->setContentsMargins(0,16,0,0);
        auto label=new QLabel(title);
        auto font=label->font();font.setBold(true);label->setFont(font);
        label->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));
        layout->addWidget(label);form->addRow(box);
    };
    auto text=[&](const QString &label,const QString &key,const QString &value,
                  std::function<void(Fluid::FluidDesign &,const QString &)> setter,bool expression=true,bool optional=false) {
        auto row=new QWidget; auto layout=new QVBoxLayout(row); layout->setContentsMargins(0,0,0,0);
        auto input=new QLineEdit(value); input->setObjectName("designProperty_"+key);
        if(expression && !placementGrid) Responsive::alignNumericInput(input);
        auto error=new QLabel; error->setObjectName(input->objectName()+"_error"); error->setWordWrap(true);
        layout->addWidget(input); layout->addWidget(error);
        const QString fieldKey=key.startsWith("dim_")?key.mid(4):key;
        const bool friendly=key.startsWith("dim_")||QStringList{"origin_x","origin_y","origin_z","axis_x","axis_y","axis_z","angle","mesh","distance","revolve_degrees","target_volume","support_radius","inner_radius","top_shift_x","top_shift_y"}.contains(key);
        auto caption=new QLabel(friendly?Fluid::fieldLabel(fieldKey):label);
        input->setMinimumWidth(Responsive::FieldMin);
        caption->setToolTip(Fluid::fieldTooltip(fieldKey));
        input->setToolTip(Fluid::fieldTooltip(fieldKey));
        if(optional)input->setPlaceholderText(fieldKey=="target_volume"?"optional, "+design.units.length+"^3":"optional");
        if(placementGrid) {
            input->setMinimumWidth(key.startsWith("origin_")||key.startsWith("axis_")?64:Responsive::FieldMin);
            placementGrid->addWidget(caption,0,placementColumn);
            placementGrid->addWidget(row,1,placementColumn);
            placementGrid->setColumnStretch(placementColumn++,1);
        } else form->addRow(caption,row);
        auto validate=[this,input,error,expression,optional] {
            QString why; if(expression && !(optional&&input->text().isEmpty())) Fluid::Evaluator(design).value(input->text(),&why);
            error->setText(why); input->setProperty("expressionError",why); return why.isEmpty();
        };
        connect(input,&QLineEdit::textChanged,this,[validate]{validate();}); validate();
        connect(input,&QLineEdit::editingFinished,this,[this,input,setter,key,selected] {
            auto after=design; setter(after,input->text()); applyDesignEdit(after,"Edit "+key,designFieldId(selected,key));
        });
    };
    if(const auto f=design.feature(selected)) {
        section("Feature");
        text("Name","name",f->name,[selected](auto &d,const auto &v){for(auto &x:d.features) if(x.id==selected)x.name=v;},false);
        auto kind=new QLabel(kinds.value(int(f->kind),"Feature"));kind->setWordWrap(true);kind->setTextInteractionFlags(Qt::TextSelectableByMouse);form->addRow("Kind",kind);
        if(f->kind==Fluid::FeatureKind::Extrude){const QString extentMode=f->dims.value("extent","distance");
            // D-207: a volume or fill extent is edited in the Extrude dialog; its unused distance is not shown as an error.
            if(extentMode=="distance")text("Distance","distance",f->distance,[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.distance=v;});
            else{auto extentLabel=new QLabel((extentMode=="fill"?QString("Liquid fill fraction "):QString("Gas volume "))+f->dims.value("extent_value")+" (edit with the Extrude command)");extentLabel->setObjectName("designExtrudeExtent");extentLabel->setWordWrap(true);extentLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);form->addRow("Extent",extentLabel);}
            auto symmetric=new QCheckBox("Symmetric extrusion");symmetric->setObjectName("designExtrudeSymmetric");symmetric->setChecked(f->symmetric);form->addRow(symmetric);connect(symmetric,&QCheckBox::toggled,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.symmetric=on;applyDesignEdit(after,"Symmetric extrusion");});}
        if (f->kind == Fluid::FeatureKind::Revolve) {
            text("Angle (degrees)", "revolve_degrees", f->revolveDegrees, [selected](auto &d, const auto &v) {
                for (auto &x : d.features)
                    if (x.id == selected)
                        x.revolveDegrees = v;
            });
            auto axis = new QComboBox;
            axis->setObjectName("designRevolveAxis");
            for (const auto &global : Fluid::globalRevolveAxes())
                axis->addItem(global.name, global.id);
            for (const auto &named : design.axes)
                axis->addItem(named.name, named.id);
            for (const auto &sketch : design.sketches)
                if (sketch.id == f->sketch)
                    for (const auto &entity : sketch.entities)
                        if (entity.kind == Fluid::EntityKind::Line)
                            axis->addItem(Fluid::sketchLineDescription(sketch, entity.id), entity.id);
            const QVariant current = f->axisEntity >= 0 ? QVariant(f->axisEntity) : QVariant(f->axisRef);
            axis->setCurrentIndex(axis->findData(current));
            form->addRow("Axis", axis);
            connect(axis, &QComboBox::activated, this, [this, axis, selected, current](int i) {
                auto after = design;
                for (auto &x : after.features)
                    if (x.id == selected) {
                        const auto choice = axis->itemData(i);
                        const bool isLine = choice.typeId() == QMetaType::Int;
                        x.axisEntity = isLine ? choice.toInt() : -1;
                        x.axisRef = isLine ? Fluid::Id() : choice.toString();
                        QStringList errors;
                        if (!Fluid::sketchSolid(after, x, Fluid::Evaluator(after), &errors)) {
                            axis->setCurrentIndex(axis->findData(current));
                            notify(errors.join('\n'));
                            return;
                        }
                    }
                applyDesignEdit(after, "Revolve axis");
            });
        }

        // D-259: a Patch keeps the exact surface it was converted from; its parameters are read-only (role and contact angle stay editable).
        static const QStringList patchKeys={"surface","px","py","pz","ax","ay","az","radius","k","s0","minor"};
        if(f->kind==Fluid::FeatureKind::Patch){QStringList parts;parts<<f->dims.value("surface","?");
            for(const auto &key:patchKeys.mid(1))if(f->dims.contains(key))parts<<key+" "+f->dims.value(key);
            parts<<(f->loops.size()==1?QString("1 loop"):QString("%1 loops").arg(f->loops.size()));
            auto surface=new QLabel(parts.join(", "));surface->setObjectName("designPatchSurface");surface->setWordWrap(true);surface->setTextInteractionFlags(Qt::TextSelectableByMouse);
            surface->setToolTip("The exact surface of this face. Edit the CAD model and import it again to change it.");form->addRow("Surface",surface);}
        // D-259 Tasks 25-26: the pattern kind and split side are words, shown as one line; their numbers stay editable below.
        static const QStringList modifierWords={"pattern","pattern_axis","split_plane","split_keep"};
        if(f->dims.contains("pattern")||f->dims.contains("split_plane")){QStringList parts;
            if(f->dims.contains("pattern"))parts<<"Pattern "+f->dims.value("pattern")+(f->dims.contains("pattern_axis")?" "+f->dims.value("pattern_axis").toUpper():QString());
            if(f->dims.contains("split_plane"))parts<<"Split at "+f->dims.value("split_plane").toUpper()+", keep "+f->dims.value("split_keep","positive");
            auto modifiers=new QLabel(parts.join("; "));modifiers->setObjectName("designModifiers");modifiers->setWordWrap(true);
            modifiers->setToolTip("Change these with DESIGN > SHAPE > Pattern or Split body.");form->addRow("Modify",modifiers);}
        if(!Fluid::tankFamilyOf(design,f->id).isEmpty()){
            auto configure=new QPushButton("Configure tank...");configure->setObjectName("designConfigureTank");Theme::setRole(configure,"command");
            configure->setToolTip("Edit the ends, ring baffle and gas start together");form->addRow(configure);
            connect(configure,&QPushButton::clicked,this,[this]{QMetaObject::invokeMethod(this,[this]{openTankFamily(*this);},Qt::QueuedConnection);});
        }
        const QStringList roleKeys=Shell::constraintDimKeys();
        for(auto it=f->dims.cbegin();it!=f->dims.cend();++it) {
            const auto key=it.key();
            if(modifierWords.contains(key)||key=="baffle_of"||key=="start_of"||key=="start"||key=="axial_offset"||key=="cavity")
                continue;
            if(f->role==Fluid::Role::Obstacle && QStringList{"thickness","half_thickness","copies","copy_axis_point","copy_axis_dir"}.contains(key))
                continue;
            if(f->role==Fluid::Role::Gas && (key=="seed_state"||key=="seed_variants"))
                continue;
            if(f->kind==Fluid::FeatureKind::Extrude && (key=="extent"||key=="extent_value"))
                continue;
            if(f->role==Fluid::Role::Film&&key=="tension")
                continue;
            if(f->kind==Fluid::FeatureKind::FluidShape&&(key=="shape"||key=="host"||key=="volume_mode"||key=="source"))
                continue;
            if(f->role==Fluid::Role::Constraint&&roleKeys.contains(key))
                continue;
            if(f->kind==Fluid::FeatureKind::Patch&&patchKeys.contains(key))
                continue;
            text(key,"dim_"+key,it.value(),[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.dims[key]=v;});
        }
        if(f->kind==Fluid::FeatureKind::SphericalCap&&!f->dims.contains("support_radius"))text("Spherical support radius (optional)","support_radius",{},[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove("support_radius");else x.dims["support_radius"]=v;}},true,true);
        if(f->kind==Fluid::FeatureKind::Cylinder)for(const auto &key:QStringList{"inner_radius","top_shift_x","top_shift_y"})if(!f->dims.contains(key))text(key+" (optional)",key,{},[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove(key);else x.dims[key]=v;}},true,true);
        if((f->role==Fluid::Role::Liquid||f->role==Fluid::Role::Gas)&&!f->dims.contains("target_volume"))text("Target volume (cubed length units, optional)","target_volume",{},[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove("target_volume");else x.dims["target_volume"]=v;}},true,true);
        section("Placement");
        for(const auto &key:QStringList{"origin_x","origin_y","origin_z","axis_x","axis_y","axis_z","angle","mesh"}) {
            if(key=="origin_x"||key=="axis_x"||key=="angle") {
                auto group=new QWidget;placementGrid=new QGridLayout(group);
                placementGrid->setContentsMargins(0,0,0,0);placementGrid->setHorizontalSpacing(8);
                placementColumn=0;form->addRow(group);
            }
            const auto v=key=="origin_x"?f->origin.x:key=="origin_y"?f->origin.y:key=="origin_z"?f->origin.z:
                         key=="axis_x"?f->rotationAxis.x:key=="axis_y"?f->rotationAxis.y:key=="axis_z"?f->rotationAxis.z:key=="angle"?f->rotationDegrees:f->meshLength;
            text(key,key,v,[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){
                if(key=="origin_x")x.origin.x=v;else if(key=="origin_y")x.origin.y=v;else if(key=="origin_z")x.origin.z=v;
                else if(key=="axis_x")x.rotationAxis.x=v;else if(key=="axis_y")x.rotationAxis.y=v;else if(key=="axis_z")x.rotationAxis.z=v;
                else if(key=="angle")x.rotationDegrees=v;else x.meshLength=v;
            }},true,key=="mesh");
        }
        placementGrid=nullptr;
        section("Role");
        auto role=new QComboBox; role->setObjectName("designProperty_role"); role->addItems(roles);role->setCurrentIndex(int(f->role));form->addRow("Role",role);
        connect(role,&QComboBox::activated,this,[this,selected](int i){if(Fluid::Role(i)==Fluid::Role::Obstacle){runDesignAction("design.role_obstacle");return;}auto d=design;for(auto &x:d.features)if(x.id==selected)x.role=Fluid::Role(i);applyDesignEdit(d,"Set role");});
        auto fluid=new QComboBox;fluid->setObjectName("designProperty_fluid");for(const auto &x:design.fluids)if(!x.ambient)fluid->addItem(x.name,x.id);
        fluid->setCurrentIndex(fluid->findData(f->fluid));form->addRow("Fluid",fluid);
        connect(fluid,&QComboBox::activated,this,[this,selected,fluid](int i){auto d=design;for(auto &x:d.features)if(x.id==selected)x.fluid=fluid->itemData(i).toString();applyDesignEdit(d,"Set fluid");});
        if(f->role==Fluid::Role::Wall){auto convex=new QCheckBox("CONVEX gap energy");convex->setChecked(f->convex);convex->setObjectName("designWallConvex");form->addRow(convex);connect(convex,&QCheckBox::clicked,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.convex=on;applyDesignEdit(after,"Set wall convex");});
            auto offset=new QCheckBox("Variable wall offset (virtual work)");offset->setObjectName("designWallVariableOffset");offset->setChecked(!f->variableOffset.isEmpty());form->addRow(offset);connect(offset,&QCheckBox::toggled,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.variableOffset=on?"enabled":"";applyDesignEdit(after,"Set variable wall offset");});}
        addRoleProperties(form,*f,text);
        if(f->role==Fluid::Role::Wall) for(const auto &liquid:design.fluids) if(!liquid.ambient) {
            QString theta="90";for(const auto &a:design.angles)if(a.wall==selected&&a.fluid==liquid.id)theta=a.degrees;
            const auto fid=liquid.id;
            text(liquid.name+" contact angle (deg)","theta_"+fid,theta,[selected,fid](auto &d,const auto &v){
                for(auto &a:d.angles)if(a.wall==selected&&a.fluid==fid){a.degrees=v;return;}
                d.angles.append({fid,selected,v});
            });
            if(auto angle=panel->findChild<QLineEdit *>("designProperty_theta_"+fid))
                angle->setToolTip("0 = film-separated: no contact line; the wall holds the body by containment");
        }
    } else if(const auto f=design.fluid(selected)) {
        for(const auto &key:QStringList{"name","tension","density"}) text(key,key,key=="name"?f->name:key=="tension"?f->tension:f->density,
            [selected,key](auto &d,const auto &v){for(auto &x:d.fluids)if(x.id==selected){if(key=="name")x.name=v;else if(key=="tension")x.tension=v;else x.density=v;}},key!="name");
        form->addRow("Source",new QLabel(f->source));
    } else for(const auto &p:design.parameters) if(p.id==selected) {
        text("Name","name",p.name,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.name=v;},false);
        text("Expression","expression",p.expression,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.expression=v;});
        // D-251: the tutorial target design.parameter:NAME rings this field.
        if(auto in=panel->findChild<QLineEdit *>("designProperty_expression")) in->setObjectName("designParameter_"+p.name);
        auto runtime=new QCheckBox("Runtime parameter");
        runtime->setObjectName("designParameterRuntime");
        runtime->setToolTip("Declare this parameter in the datafile so that a sweep or limit search may vary it");
        runtime->setChecked(p.runtime);
        form->addRow(runtime);
        connect(runtime,&QCheckBox::clicked,this,[this,selected](bool on){
            auto after=design;
            for(auto &x:after.parameters)if(x.id==selected)x.runtime=on;
            applyDesignEdit(after,"Edit runtime parameter");
        });
    }
    if(!tankForm&&!design.feature(selected)&&!design.fluid(selected)&&std::none_of(design.parameters.cbegin(),design.parameters.cend(),[&](const auto &p){return p.id==selected;})&&std::none_of(design.sketches.cbegin(),design.sketches.cend(),[&](const auto &s){return s.id==selected;}))
        text("Design name","design_name",design.name,[](auto &d,const auto &v){d.name=v;},false);
    for(auto s:design.sketches)if(s.id==selected){auto result=Fluid::solve(s,Fluid::Evaluator(design));QStringList ids;for(int id:result.conflicting)ids<<QString::number(id);auto status=new QLabel(Fluid::sketchStatusName(result.status)+QString("; %1 free degrees of freedom; constraints: %2").arg(result.freedoms).arg(ids.join(", ")));status->setObjectName("sketchPropertyStatus");status->setWordWrap(true);form->addRow(status);
        text("Sketch name","sketch_name",s.name,[selected](auto &d,const auto &v){for(auto &x:d.sketches)if(x.id==selected)x.name=v;},false);
        text("Plane offset","sketch_offset",s.offset,[selected](auto &d,const auto &v){for(auto &x:d.sketches)if(x.id==selected)x.offset=v;});
        QStringList users;for(const auto &feature:design.features)if(feature.sketch==s.id)users<<feature.name;
        auto usedBy=new QLabel(users.isEmpty()?"None":users.join(", "));usedBy->setObjectName("designSketchUsedBy");usedBy->setWordWrap(true);form->addRow("Used by",usedBy);
        if(!sketchEditing.isEmpty())if(const auto feature=design.feature(designSelectionBeforeSketch)) {
            auto retained=new QLabel(feature->name+" stays selected underneath and returns when you finish the sketch.");
            retained->setObjectName("designSketchSelectionReturn");retained->setWordWrap(true);
            retained->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));form->addRow(retained);
        }
    }
    Responsive::tame(panel,propertiesScroll->viewport());
    Responsive::restoreView(scroll,view);
    viewport->update();
    auto diagnostic=new QLabel(Fluid::Evaluator(design).diagnostics().join('\n'));diagnostic->setObjectName("designPropertiesDiagnostics");diagnostic->setWordWrap(true);form->addRow(diagnostic);
    refreshWorkspaceBar();
    if(designMode) {
        QStringList errors;
        const auto scene=designViewScene(design,&errors);
        designPreviewing=false;
        diagnostic->setText((Fluid::Evaluator(design).diagnostics()+errors).join('\n'));
        viewport->setDesignScene(scene);
        if(commandDialog)
            commandDialog->refreshPreview();
        if(cavityForm)
            Cad::refreshPlanarCavityPreview(*this);
        else if(tankForm)
            refreshTankFamilyPreview(*this);
        viewport->designSelected=sketchEditing.isEmpty()?designSelection:QString();
        viewport->designGizmoEnabled = sketchEditing.isEmpty() && design.feature(designSelection) && !placeFluidPanel;   // Task 37: clicks place fluid, not drag the host
        if(const auto f=design.feature(designSelection)) {
            Fluid::Evaluator e(design);QString why;
            viewport->designAnchor={e.length(f->origin.x,&why).value_or(0),e.length(f->origin.y,&why).value_or(0),e.length(f->origin.z,&why).value_or(0)};
        }
    }
    renderDesignPanels();
    browser->updateMask();
    scheduleDatafileRegeneration();
    refreshDesignStatus();
}

// The viewport scene of `shown`: its tessellation in the stable fluid
// palette plus the datafile geometry of the current design.
Fluid::DesignScene Shell::designViewScene(const Fluid::FluidDesign &shown,QStringList *errors)
{
    auto scene=Fluid::tessellateDesign(shown,Theme::tokens(Theme::current()),designHidden,designSelection,errors);
    Fluid::appendSketchScene(scene, shown, designHidden, sketchEditing, errors);
    viewport->designAxisHighlights.clear();
    if (commandDialog && commandDialog->session().kind() == Fluid::CommandKind::Revolve) {
        const auto &context = commandDialog->session().context();
        for (const auto &sketch : shown.sketches) {
            if (sketch.id != context.sketch)
                continue;
            QString why;
            const auto frame = Fluid::sketchPlaneFrame(shown, sketch, &why);
            if (!frame)
                continue;
            const double scale = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(shown.units).length, 1);
            for (const auto &entity : sketch.entities) {
                if (entity.kind != Fluid::EntityKind::Line)
                    continue;
                const auto a = Fluid::pointAt(sketch, entity.a);
                const auto b = Fluid::pointAt(sketch, entity.b);
                const auto from = frame->origin + frame->eu * (a.x() * scale) + frame->ev * (a.y() * scale);
                const auto to = frame->origin + frame->eu * (b.x() * scale) + frame->ev * (b.y() * scale);
                const std::array<float, 6> line = {float(from.x), float(from.y), float(from.z), float(to.x), float(to.y), float(to.z)};
                if (context.axisEntity == entity.id && context.axisRef.isEmpty())
                    viewport->designAxisHighlights.append(line);
            }
        }
    }
    // Stable palette per fluid, so changing feature order does not change its material colour.
    for(auto &t:scene.triangles) {
        const auto f=shown.feature(t.feature);
        if(!f)
            continue;
        if((f->role!=Fluid::Role::Liquid&&f->role!=Fluid::Role::Gas)||f->operation=="cut"||f->operation=="intersect")   // D-259: tool ghosts keep their colour
            continue;
        // Zero-vane closed-crossing caps (face -2) keep their amber tint (D-207).
        if(t.feature==designSelection||t.face==-2)
            continue;
        const auto color=QColor::fromHsv(int(qHash(f->fluid)%360),145,210);
        t.rgba[0]=float(color.redF());
        t.rgba[1]=float(color.greenF());
        t.rgba[2]=float(color.blueF());
    }
    for(auto &t:scene.triangles) {
        for(const auto &h:designHighlights) {
            if(t.feature!=h.feature||(h.index>=0&&t.face!=h.index))
                continue;
            const auto color=Theme::tokens(Theme::current()).selection;
            t.rgba[0]=float(color.redF());
            t.rgba[1]=float(color.greenF());
            t.rgba[2]=float(color.blueF());
        }
    }
    // CC-6: a starting shape sits inside its Tube wall, so an opaque wall hides
    // it. A Tube wall that hosts a shown, unsuppressed shape is drawn at the
    // sketch-edit transparency. Picking ignores alpha, so the wall stays clickable.
    QSet<Fluid::Id> shapeHosts;
    for(const auto &f:shown.features)
        if(f.kind==Fluid::FeatureKind::FluidShape&&!f.suppressed&&!designHidden.contains(f.id))
            shapeHosts<<f.dims.value("host");
    for(auto &t:scene.triangles) {
        if(!shapeHosts.contains(t.feature))
            continue;
        const auto f=shown.feature(t.feature);
        if(f&&f->kind==Fluid::FeatureKind::Extrude&&f->role==Fluid::Role::Wall&&f->dims.value("tube")=="inside")
            t.rgba[3]=0.35f;
    }
    if(!sketchEditing.isEmpty()) {
        bool wallVisible=false;
        for(const auto &feature:shown.features)
            wallVisible|=feature.role==Fluid::Role::Wall&&!feature.suppressed&&!designHidden.contains(feature.id);
        if(wallVisible) {
            for(auto &triangle:scene.triangles)if(shown.feature(triangle.feature))triangle.rgba[3]=0.35f;
            for(auto &triangle:scene.meshTriangles)if(shown.feature(triangle.feature))triangle.rgba[3]=0.35f;
        }
    }
    Cad::appendReferenceScene(*this, scene, shown);   // D-259: display only
    appendDatafileScene(scene);
    return scene;
}

bool Shell::runDesignAction(const QString &id)
{
    if (id == "design.undo" || id == "design.redo")
        return runRibbonAction(id);
    if (id == "design.show_datafile")
        return showDatafileDock();
    if (id == "design.import_cad")
        return Cad::runImportAction(*this);
    if (id == "design.import_cavity")
        return Cad::runPlanarCavityAction(*this);
    if (id == "design.section_to_sketch") {
        // D-259 Task 15: sections the reference selected in the Browser.
        if (Cad::openSectionCommand(*this))
            return true;
        notify("Select a reference body in the Browser, then Section to sketch.");
        return false;
    }
    if (id == "design.convert") {
        // D-259 Task 22: converts the reference selected in the Browser.
        if (Cad::openConvertBodyCommand(*this))
            return true;
        notify("Select a reference body in the Browser, then Convert body.");
        return false;
    }
    if (id == "design.deviation") {
        // D-259 Task 23: the selected reference against its converted wall.
        QString why;
        if (Cad::openDeviation(*this, &why))
            return true;
        notify(why);
        return false;
    }
    if (id == "design.cad_convert_face" || id == "design.cad_fit_face") {
        // D-259: acts on the Faces panel selection of the selected reference.
        if (Cad::openFaceCommand(*this, id == "design.cad_convert_face" ? Fluid::CommandKind::ConvertFace : Fluid::CommandKind::FitFace))
            return true;
        notify("Select a reference in the Browser, then its faces in the Faces panel or the view.");
        return false;
    }
    if (id == "design.sketch_project_edges" || id == "design.sketch_project_silhouette") {
        // D-259 Task 16: Project from the visible reference bodies.
        QString why;
        const bool done = Cad::projectReferenceEdges(*this, id.endsWith("silhouette"), &why);
        notify(done ? "Projected the reference edges into the sketch" : why);
        if (done && viewport) {
            viewport->sketchChanged();
            viewport->update();
            renderDesign();
        }
        return done;
    }
    if(id.startsWith("design.sketch_")) {
        if(!browser)buildDesignWorkspace();
        selectWorkspace(Workspace::Design);
        return runSketchAction(id);
    }
    if(Fluid::commandForAction(id))
        return openCommandDialog(id);
    if(id.startsWith("design.study_")) {
        if(!browser)buildDesignWorkspace();
        const auto operation=id.mid(13);
        if(operation=="generate") {
            // CC-7: Generate refuses while a design check reports an error.
            const auto block=Fluid::generateBlock(Fluid::checkRows(design));
            if(!block.isEmpty()){notify("Fix the design checks first: "+block);return false;}
            return generateDesignStudy();
        }
        if(operation=="preview"){previewDesignStudy();return true;}
        if(operation=="apply")return previewDesignStudy(true);
        if(operation=="solve")return solveDesignStudy();
        if(operation=="sweep"){showSweepDialog();return true;}
        if(operation=="run_sweep")return runFluidSweep();
        if(operation=="run_regime")return ::runRegimeMap(*this);
        if(operation=="stop"){requestStop();return true;}
        if(operation=="detach")return detachDesignStudy();
        return false;
    }

    if(!browser) buildDesignWorkspace();
    selectWorkspace(Workspace::Design);
    const auto operation=id.section('.',1);
    if (operation.startsWith("role_")) {
        static const QHash<QString, Fluid::Role> roles = {
            {"role_liquid", Fluid::Role::Liquid}, {"role_gas", Fluid::Role::Gas},
            {"role_wall", Fluid::Role::Wall}, {"role_pinned", Fluid::Role::PinnedEdge},
            {"role_film", Fluid::Role::Film}, {"role_boundary_curve", Fluid::Role::BoundaryCurve},
            {"role_constraint", Fluid::Role::Constraint}, {"role_obstacle", Fluid::Role::Obstacle}};
        if (!roles.contains(operation))
            return false;
        auto after = design;
        bool changed = false;
        for (auto &feature : after.features)
            if (feature.id == designSelection) {
                feature.role = roles.value(operation);
                changed = true;
            }
        if (!changed && operation == "role_obstacle") {
            for (const auto &sketch : design.sketches) {
                if (sketch.id != designSelection)
                    continue;
                Fluid::Feature feature;
                feature.id = Authoring::newAuthorId();
                feature.name = sketch.name + " obstacle";
                feature.kind = Fluid::FeatureKind::Plate;
                feature.role = Fluid::Role::Obstacle;
                feature.sketch = sketch.id;
                feature.dims = {{"profile_index", QString::number(sketchProfileIndex)}};
                after.features.append(feature);
                designSelection = feature.id;
                changed = true;
                break;
            }
        }
        if (!changed) {
            notify("Select a feature first");
            return false;
        }
        applyDesignEdit(after, "Set role");
        return true;
    }
    if(operation=="gravity") {
        const auto windowSize=size();const bool shown=showDesignPanel("Fluid setup");
        QTimer::singleShot(50,this,[this,windowSize] { if(!designMode||!designFluidDock||!designFluidDock->isVisible())return;resize(windowSize); auto scroll=qobject_cast<QScrollArea *>(designFluidDock->widget());auto panel=findChild<QWidget *>("accelerationPanel");if(scroll&&panel&&designFluidDock->isVisible()){scroll->widget()->adjustSize();scroll->verticalScrollBar()->setValue(panel->mapTo(scroll->widget(),QPoint()).y());} });
        return shown;
    }
    if (operation == "show_fluid_setup" || operation == "contact_angles")
        return showDesignPanel("Fluid setup");
    if (operation == "show_mesh")
        return showDesignPanel("Mesh");
    if(operation=="critical_fill"||operation=="regime_map"||operation=="limit_search") {
        // Task 41: the regime map is sweep mode 3 of the Study dock.
        const bool limit=operation=="limit_search",map=operation=="regime_map";
        const auto name=limit?QString("limitSearchPanel"):map?QString("regimePanel"):QString("criticalFillPanel");
        const auto windowSize=size();setProperty("designSweepMode",limit?4:map?3:1);const bool shown=showDesignPanel("Study");
        QTimer::singleShot(50,this,[this,windowSize,name]{if(!designMode||!designStudyDock||!designStudyDock->isVisible())return;resize(windowSize);auto scroll=qobject_cast<QScrollArea *>(designStudyDock->widget());auto panel=findChild<QWidget *>(name);if(scroll&&panel){scroll->widget()->adjustSize();scroll->verticalScrollBar()->setValue(panel->mapTo(scroll->widget(),QPoint()).y());}});return shown;
    }
    if(operation=="topology")return showDesignPanel("Results");
    if(operation=="show_regime")return showRegimeMap(*this);
    if(operation=="place_fluid")return showPlaceFluid();
    if(operation=="configure_tank"){Cad::closePlanarCavity(*this);return openTankFamily(*this);}
    if(operation=="checks")return showDesignChecks(*this);
    if (operation == "show_study")
        return showDesignPanel("Study");
    if (operation == "show_results")
        return showDesignPanel("Results");
    if(operation=="new") {
        finishDesignInput(*this);
        if(!designUndo.isClean()&&!SavePrompt::design(*this))return false;
        auto next = Fluid::FluidDesign::created();
        next.userText.clear();
        presentDesignDocument([&] { replaceDesignDocument(next, {}); renderDesign(); }, false);
        return true;
    }
    if(operation=="new_template") {
        // FM7 template library: a modal chooser with thumbnails from tessellate().
        QDialog dialog(this);dialog.setObjectName("designTemplateDialog");dialog.setWindowTitle("New design from template");
        auto layout=new QHBoxLayout(&dialog);auto list=new QListWidget;list->setObjectName("designTemplateList");list->setIconSize(QSize(64,64));list->setMinimumWidth(320);
        auto side=new QVBoxLayout;auto preview=new QLabel;preview->setObjectName("designTemplateThumbnail");preview->setFixedSize(256,256);
        auto description=new QLabel;description->setObjectName("designTemplateDescription");description->setWordWrap(true);description->setMaximumWidth(256);
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);Theme::styleButtonBox(buttons);
        layout->addWidget(list);side->addWidget(preview);side->addWidget(description);side->addStretch();side->addWidget(buttons);layout->addLayout(side);
        const auto library=Fluid::templateLibrary();const auto tokens=Theme::tokens(Theme::current());QVector<QImage> pictures;
        for(const auto &t:library){QString why;const auto d=Fluid::loadTemplate(t.resource,&why);pictures<<(d?Fluid::designThumbnail(*d,tokens,QSize(256,256)):QImage());
            auto item=new QListWidgetItem(QIcon(QPixmap::fromImage(pictures.last().scaled(64,64,Qt::KeepAspectRatio,Qt::SmoothTransformation))),t.title,list);item->setData(Qt::UserRole,t.resource);}
        connect(list,&QListWidget::currentRowChanged,&dialog,[&](int row){if(row<0||row>=library.size())return;preview->setPixmap(QPixmap::fromImage(pictures[row]));description->setText(library[row].description);});
        connect(list,&QListWidget::itemDoubleClicked,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        list->setCurrentRow(0);
        if(dialog.exec()!=QDialog::Accepted||!list->currentItem())return false;
        QString why;const bool ok=newDesignFromTemplate(list->currentItem()->data(Qt::UserRole).toString(),&why);
        if(!ok&&!why.isEmpty())notify(why);
        return ok;
    }
    if(operation=="remove_fluid") {
        // Only an unused, non-ambient fluid can be removed; its angles and pair tensions go with it.
        const auto f=design.fluid(designSelection);if(!f){notify("Select a fluid to remove");return false;}
        if(f->ambient){notify("The ambient fluid cannot be removed");return false;}
        if(std::any_of(design.features.cbegin(),design.features.cend(),[&](const auto &x){return x.fluid==f->id&&(x.role==Fluid::Role::Liquid||x.role==Fluid::Role::Gas);})){notify(f->name+" is used by a feature");return false;}
        const auto id=f->id;auto after=design;after.fluids.removeIf([&](const auto &x){return x.id==id;});after.angles.removeIf([&](const auto &a){return a.fluid==id;});after.tensions.removeIf([&](const auto &t){return t.a==id||t.b==id;});
        for(auto &x:after.features)if(x.fluid==id)x.fluid.clear();designSelection.clear();applyDesignEdit(after,"Remove fluid");return true;
    }
    if(operation=="add_parameter") {
        auto after=design;QStringList names;for(const auto &p:design.parameters)names<<p.name;
        int n=int(design.parameters.size())+1;while(names.contains("parameter_"+QString::number(n)))++n;
        Fluid::DesignParameter parameter{Authoring::newAuthorId(),"parameter_"+QString::number(n),"1",false};after.parameters.append(parameter);
        designSelection=parameter.id;applyDesignEdit(after,"Add parameter");return true;
    }
    if(operation=="open"||operation=="save"||operation=="save_as") {
        if(operation!="open")finishDesignInput(*this);
        QString filter;
        auto path=operation=="open"?QFileDialog::getOpenFileName(this,"Open design",designPath,"Evolver datafiles and designs (*.fe *.evfd);;Shared tutorials (*.evtutorial);;All files (*)"):
            operation=="save"&&!designPath.isEmpty()?designPath:QFileDialog::getSaveFileName(this,"Save design",designPath.isEmpty()?"Untitled.fe":designPath,"Evolver datafile (*.fe);;Fluid design (*.evfd)",&filter);
        if(path.isEmpty())return false;
        if(operation=="open"&&Learn::Share::isShared(path)){Learn::Share::of(*this).import(path);return true;}
        // Another suffix would save a file that Open design does not list;
        // take the chosen type's suffix, as the dialog's filter shows.
        const auto suffix=QFileInfo(path).suffix().toLower();
        if(operation!="open" && suffix!="fe" && suffix!="evfd") {
            path+=filter.contains("evfd")?".evfd":".fe";
            if(QFileInfo::exists(path) &&
               QMessageBox::question(this,"Save design",QDir::toNativeSeparators(path)+" already exists.\n\nReplace it?",
                                     QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return false;
        }
        if(operation!="open"&&!reviewDesignSave(path)){notify("Save cancelled");return false;}
        QString why;const bool ok=operation=="open"?openDesignFile(path,&why):saveDesign(path,&why);
        if(!ok&&!why.isEmpty())notify(why,8000);
        return ok;
    }
    auto after=design;
    if(operation=="duplicate") {
        auto f=design.feature(designSelection);if(!f)return false;auto copy=*f;copy.id=Authoring::newAuthorId();copy.name+=" copy";after.features<<copy;
        for(const auto &a:design.angles)if(a.wall==f->id)after.angles.append({a.fluid,copy.id,a.degrees});
        designSelection=copy.id;
    } else if(operation=="delete") {
        after.parameters.removeIf([&](const auto &p){return p.id==designSelection;});
        after.features.removeIf([&](const auto &f){return f.id==designSelection;});after.angles.removeIf([&](const auto &a){return a.wall==designSelection;});
        Fluid::stripAppliesTo(after,designSelection);
    } else if(operation=="suppress") {
        const auto *feature=design.feature(designSelection);
        if(!feature) return false;
        const auto next=Fluid::setSuppressed(design,designSelection,!feature->suppressed);
        if(!next) return false;
        after=*next;
    }
    else if(operation=="preview_mesh") {designMeshPreview=true;renderDesign();return true;}
    else return false;
    applyDesignEdit(after,operation+" feature");return true;
}

QString Shell::designDisplayName() const
{
    return designPath.isEmpty()?(design.name.isEmpty()?QString("Untitled"):design.name)+QStringLiteral(" \u2014 unsaved"):QFileInfo(designPath).fileName();
}

QByteArray Shell::designFileBytes(QStringList *problems) const
{
    Fluid::GeneratedText generated;
    if(!design.features.isEmpty()) {
        if(!generatedCache.find(design.sha256Hex())) waitForDesign();
        // The background run also made the whole file, for the user text of that moment.
        const auto held=preparation().study.find(design.sha256Hex().toUtf8());
        if(held&&held->fileUserText==design.userText) {
            if(problems)*problems<<held->fileProblems;
            return held->file;
        }
        generated=*generatedCache.find(design.sha256Hex());
    }
    return Fluid::composeDatafile(design,generated,problems);
}

namespace {
// F1 (FIX-081): a generated sibling is replaced only when it holds bytes a
// Design Apply wrote there (recorded per path, across sessions) or bytes equal
// to the new output. A design ID in its header proves nothing about the rest.
QString generatedKey(const QString &path)
{
    const QString normal=QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toLower();
    return "design/generatedOutputs/"+QString::fromLatin1(QCryptographicHash::hash(normal.toUtf8(),QCryptographicHash::Sha256).toHex());
}
QString bytesDigest(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
void rememberGenerated(const QString &path,const QByteArray &bytes)
{
    appSettings().setValue(generatedKey(path),bytesDigest(bytes));
}
// Empty when the target is absent or known; otherwise why it is not.
// *seen receives the bytes found, for the recheck after a question.
QString unknownGenerated(const QString &path,const QByteArray &source,QByteArray *seen)
{
    seen->clear();
    QFile file(path);
    if(!file.exists()) return {};
    if(!file.open(QIODevice::ReadOnly)) return "it cannot be read ("+file.errorString()+")";
    *seen=file.readAll();
    if(*seen==source) return {};
    if(appSettings().value(generatedKey(path)).toString()==bytesDigest(*seen)) return {};
    return "it was not written by Design Apply, or was changed after Apply wrote it";
}
bool writeDesignBytes(const QString &path,const QByteArray &bytes,QString *why)
{
    if(TestWritePolicy::writeRefused(path,why)) return false;
    const QFileInfo target(path);
    const auto fail=[&](const QString &reason,const QString &help) {
        if(why) *why=QString("Could not save \"%1\". %2 %3")
            .arg(QDir::toNativeSeparators(target.absoluteFilePath()),reason,help);
        return false;
    };
    if(target.isDir())
        return fail("This path is a folder.","Choose a different file name with Save As.");
    if(!target.dir().exists())
        return fail("The destination folder does not exist.","Create it or choose an existing folder with Save As.");
    QString problem;
    if(!AtomicWrite::replace(path,bytes,&problem))
        return fail(AtomicWrite::reason(path,problem)+".","Close any application using the file, check write permissions and disk space, or use Save As with another name or folder.");
    return true;
}
}

namespace {
// The ribbon and shortcuts can leave focus in a line edit. Let its normal
// editingFinished handler commit through Design Undo before taking the snapshot.
void finishDesignInput(Shell &shell)
{
    if(!shell.designMode)return;
    auto input=qobject_cast<QLineEdit *>(QApplication::focusWidget());
    if(input && input->isModified() && !input->isReadOnly()) {
        for(auto dock:{shell.designFluidDock,shell.designMeshDock,shell.designStudyDock,shell.propertiesDock})
            if(dock && dock->isAncestorOf(input)) {
                input->clearFocus();
                break; // the handler may already have replaced the form
            }
    }
    if(shell.datafilePanel)shell.datafilePanel->flushPendingEdit();
}
}

bool Shell::saveDesign(const QString &path,QString *why)
{
    const bool asDatafile=QFileInfo(path).suffix().toLower()=="fe";
    const auto existing=fileKind(path);
    const bool allowed=asDatafile?(existing==FileKind::Datafile||existing==FileKind::DatafileWithDesign):existing==FileKind::FluidDesign;
    if(QFileInfo(path).isFile()&&!allowed) {
        if(why)*why=QString("Could not save \"%1\". The existing file is %2. Use Save As with a new %3 file name.")
            .arg(QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()),fileKindName(existing),asDatafile?".fe":".evfd");
        return false;
    }
    QStringList problems;
    const auto bytes=asDatafile?designFileBytes(&problems):design.serialize();
    // F1 (FIX-081): Save onto the design's own file first checks that the
    // file still holds the bytes Design last read or wrote. Another writer's
    // version is replaced only by explicit choice and is kept beside it.
    QString external;
    const QString full=QFileInfo(path).absoluteFilePath();
    if(!designDiskSha256.isEmpty() && !designPath.isEmpty() && QFileInfo(designPath)==QFileInfo(full) &&
       QFileInfo(designDiskPath)==QFileInfo(full)) {
        const QString name=QFileInfo(full).fileName();
        bool exists=false;QByteArray seen;QString readError;
        const auto readDisk=[&] {
            QFile disk(full);exists=disk.exists();seen.clear();readError.clear();
            if(exists&&!disk.open(QIODevice::ReadOnly)) readError=disk.errorString();
            else if(exists) seen=disk.readAll();
        };
        readDisk();
        if(!readError.isEmpty()) {
            if(why)*why="Not saved: "+name+" cannot be read to check for other changes ("+readError+").";
            return false;
        }
        if(!exists || bytesDigest(seen)!=designDiskSha256) {
            const QString what=exists?" changed on disk after Design last read or saved it":
                                      " was deleted or moved after Design last read or saved it";
            const QString question=name+what+". Replace the file on disk with this design?"+
                (exists?" The other version is kept beside it as a .external copy.":QString());
            const bool replace=confirmReplaceFile?confirmReplaceFile(question):
                QMessageBox::question(this,"Save design",question,QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes;
            if(!replace) {
                if(why)*why="Not saved: "+name+what+". Reopen it, or use Save As to keep both.";
                return false;
            }
            const bool existed=exists;const QByteArray reviewed=seen;
            readDisk();
            if(!readError.isEmpty() || exists!=existed || seen!=reviewed) {
                if(why)*why="Not saved: "+name+" changed again while Design asked; nothing was written.";
                return false;
            }
            if(exists) {
                external=AtomicWrite::externalCopyPath(full);
                QString problem;
                if(!writeDesignBytes(external,seen,&problem)) {
                    if(why)*why="Not saved: the other version of "+name+" could not be kept. "+problem;
                    return false;
                }
            }
        }
    }
    // F4 (FIX-086): the reference caches are resolved from the design's
    // current file, checked, and written to <design>.refs before the design
    // itself. A failure at either step puts the replaced caches back, writes no
    // design and leaves designPath and the dirty state alone, so Save retries
    // from the same sources.
    QVector<Cad::ReferenceCopy> referenceCopies;QStringList referenceNotes;
    if(!Cad::prepareReferenceCaches(*this,path,&referenceCopies,&referenceNotes,why))return false;
    QString referenceProblem;
    if(!Cad::commitReferenceCaches(referenceCopies,&referenceProblem)) {
        if(why)*why="Not saved: not every reference cache could be written beside "+QFileInfo(full).fileName()+": "+
                    referenceProblem+". The design file was not written; Save again to retry.";
        return false;
    }
    if(!writeDesignBytes(path,bytes,why)) {
        // FIX-086: the destination keeps its design, so it keeps its caches.
        QString undo;
        if(!Cad::rollbackReferenceCaches(referenceCopies,&undo)&&why)
            *why+=" These reference caches could not be put back: "+undo+".";
        return false;
    }
    Cad::forgetReplacedCaches(referenceCopies);
    designPath=full;designDiskPath=full;designDiskSha256=bytesDigest(bytes);designUndo.setClean();
    // The Design document now has its own file. A shared-datafile sync still
    // pending from an earlier load (queued while the Design workspace did not
    // exist yet) would replace this saved design with the live datafile when
    // the workspace is first built, without asking, because the document is
    // now clean. That sync is for a design that follows the live model.
    if(designDatafilePending && designPath!=QFileInfo(sharedDatafile).absoluteFilePath())
        designDatafilePending=false;
    // A refused Generate leaves only the design block: Explore / Evolve would
    // load an empty model, so the reason stays on screen.
    const bool noModel=asDatafile&&!design.features.isEmpty()&&!bytes.startsWith("// >>> design ")&&!bytes.contains("\n// >>> design ");
    if(noModel)studyStatus="Saved the design only; no model was generated:\n"+problems.join("\n");
    renderDesign();renderFiles();
    if(noModel){refreshDesignPanels();notify("Saved the design only; no model was generated: "+problems.join("; "));}
    else if(!problems.isEmpty())notify("Saved with problems: "+problems.join("; "));
    if(!external.isEmpty())notify("Saved "+QFileInfo(full).fileName()+"; the other version is in "+QFileInfo(external).fileName(),8000);
    if(!referenceNotes.isEmpty())notify("Saved without some reference caches: "+referenceNotes.join("; "),8000);
    return true;
}
bool Shell::reviewDesignSave(const QString &path)
{
    if(design.features.isEmpty())
        return true;
    if(!generatedCache.find(design.sha256Hex())) waitForDesign();
    const Fluid::GeneratedText generated=*generatedCache.find(design.sha256Hex());
    if(generated.errors.isEmpty()&&(generated.warnings.isEmpty()||settingsStore->value("design/skipSaveWarnings").toBool()))
        return true;
    Fluid::SaveReviewDialog review(this,QFileInfo(path).fileName(),QFileInfo(path).suffix().toLower()=="fe",
                                   Fluid::saveIssues(generated.errors,generated.warnings));
    const bool accepted=review.exec()==QDialog::Accepted;
    if(accepted&&review.skipWarningsLater())
        settingsStore->setValue("design/skipSaveWarnings",true,"page");   // D-275 Task 11
    return accepted;
}
bool Shell::openDesignFile(const QString &path,QString *why)
{
    if(QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)!=0)
        return openDesign(path,why);
    if(datafilePanel) datafilePanel->flushPendingEdit();
    const bool dirty=!designUndo.isClean();
    if(dirty && !SavePrompt::design(*this)) return false;
    if(!openSharedDatafile(path,"Design Open",why)) return false;
    sharedDesignDiscard=dirty?design.serialize()+'\0'+design.userText:QByteArray();
    return true;
}

void Shell::syncDesignDatafile()
{
    if(!browser || !engine || !designDatafilePending || treeNamePending ||
       sharedDatafileGeneration!=engine->stateGeneration) return;
    if(datafilePanel) datafilePanel->flushPendingEdit();
    const bool discard=!sharedDesignDiscard.isEmpty() &&
        sharedDesignDiscard==design.serialize()+'\0'+design.userText;
    if(!designUndo.isClean() && !discard) {
        notify("Design has unsaved changes. Open the live datafile after saving them.",8000);
        return;
    }
    designDatafilePending=false;
    QString why;
    if(!openDesign(sharedDatafile,&why,discard) && !why.isEmpty()) notify(why,8000);
}

bool Shell::openDesign(const QString &path,QString *why,bool discard)
{
    if(datafilePanel) datafilePanel->flushPendingEdit();
    QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>8*1024*1024){if(why)*why="Cannot read design (limit 8 MiB): "+file.errorString();return false;}
    const QByteArray bytes=file.readAll();
    std::optional<Fluid::FluidDesign> parsed;
    if(QFileInfo(path).suffix().toLower()=="fe") {
        const auto read=Fluid::readDesignFile(bytes);
        if(read.design) {
            parsed=read.design;
        } else {
            parsed=Fluid::FluidDesign::empty();
            parsed->name=QFileInfo(path).completeBaseName();
        }
        parsed->userText=read.userText;
        if(!read.design)Fluid::importVaneField(*parsed);
        if(!read.problems.isEmpty())
            notify(read.problems.join("; "));
    } else {
        parsed=Fluid::FluidDesign::fromJson(QJsonDocument::fromJson(bytes).object(),why);
    }
    if(!parsed)return false;
    if(!discard && !designUndo.isClean()) {
        file.close();
        if(!SavePrompt::design(*this)) return false;
        // Saving onto the file being opened invalidates the bytes read above.
        if(designUndo.isClean() && QFileInfo(path)==QFileInfo(designPath)) return true;
    }
    presentDesignDocument([&] {
        replaceDesignDocument(*parsed, QFileInfo(path).absoluteFilePath());
        designDiskPath=designPath;designDiskSha256=bytesDigest(bytes);
        renderDesign();refreshDesignGhosts();
    });
    renderFiles();return true;
}

bool Shell::newDesignFromTemplate(const QString &resource,QString *why)
{
    auto loaded=Fluid::loadTemplate(resource,why);if(!loaded)return false;
    finishDesignInput(*this);
    if(!designUndo.isClean()&&!SavePrompt::design(*this))return false;
    if(!browser)buildDesignWorkspace();
    selectWorkspace(Workspace::Design,WorkspaceReason::FileOpen);
    // A template is a new, unsaved design: Save As names it before Apply.
    presentDesignDocument([&] { replaceDesignDocument(*loaded, {});renderDesign();refreshDesignGhosts(); });
    renderFiles();notify("New design from template "+design.name+"; save it before Apply");return true;
}

bool Shell::generateDesignStudy()
{
    // After an error Generate works again: a file the design refers to may be repaired.
    if(const auto held=preparation().study.find(design.sha256Hex().toUtf8());held&&!held->study.errors.isEmpty())
        preparation().study.forget();
    const auto prepared=waitForDesign();
    adoptStudy(*prepared);
    if(generatedStudy->errors.isEmpty()) generatedCache.store(generatedDesignHash,prepared->text);
    studyStatus=(generatedStudy->errors+generatedStudy->warnings).join("\n");
    const bool ok=generatedStudy->errors.isEmpty();
    if(ok){studyStatus="Generated. Preview validates in a disposable engine; Apply loads explicitly.";designMeshPreview=true;}
    refreshDesignPanels();return ok;
}

QString Shell::designApplyBlocker() const
{
    if(!engine || engine->failed || engine->finished)
        return "The engine is stopped. Restart it, then click Apply again.";
    if(seedSweepRunning() || fluidSweepActive)
        return "A sweep is running. Wait for it to finish or stop it before clicking Apply again.";
    if(engine->stopPending())
        return "The engine is stopping the current command. Wait for it to finish, then click Apply again.";
    const auto prompt=engine->inputContext();
    // D-244 uses openModel for both load commands and file-name replies.
    if(prompt=="file_name") return {};
    if(!prompt.isEmpty())
        return QString("Evolve is waiting for input (%1). Open Evolve and answer or exit the prompt in the Console, then click Apply again.").arg(prompt);
    if(!engine->haveState && !engine->ready)
        return "The engine is starting. Wait for Engine ready, then click Apply again.";
    if(!engine->ready || engine->busy() || agentDraining)
        return "The engine is busy. Wait for the current command to finish, or stop it in Evolve, then click Apply again.";
    return {};
}

bool Shell::previewDesignStudy(bool apply,quint64 handoffId)
{
    const auto refuse=[&](const QString &reason) {
        studyStatus=reason;
        refreshDesignPanels();
        if(apply&&!handoffId)notify(studyStatus,8000);
        return false;
    };
    if(studyValidation)
        return refuse("A validation is already running. Wait for it to finish, then try again.");
    finishDesignInput(*this);
    if(apply) {
        if(designPath.isEmpty())
            return refuse("Use Save or Save As to name the design before applying it.");
        const auto blocker=designApplyBlocker();
        if(!blocker.isEmpty())return refuse(blocker);
    }
    if(!engine)return refuse("Start the engine before running Preview.");
    if(design.features.isEmpty()&&!design.references.isEmpty())
        return refuse(Fluid::referenceOnlyMessage(design));
    if(design.features.isEmpty()&&design.sketches.isEmpty()&&design.userText.isEmpty())
        return refuse("This design is empty. Add geometry, open a datafile, or start from a template.");
    QStringList problems;
    const auto source=designFileBytes(&problems);
    if(studyValidation)   // started while this one waited for the text
        return refuse("A validation is already running. Wait for it to finish, then try again.");
    if(!problems.isEmpty()) {
        QStringList details;
        for(const auto &issue:Fluid::saveIssues(problems,{}))
            details << (issue.hint.isEmpty()?issue.detail:issue.detail+" "+issue.hint);
        return refuse("The design could not generate a datafile. Fix these issues and try again.\n"+details.join("\n"));
    }
    const auto hash=design.sha256Hex().toUtf8();
    const auto path=designPath;
    const QPointer<Engine> activeEngine=engine;
    const int loadBefore=modelLoadRecord;
    auto validation=new Authoring::DisposableValidation(this);
    studyValidation=validation;
    validation->completed=[this,validation,apply,source,hash,path,handoffId,activeEngine,loadBefore](const Authoring::ValidationResult &result){
        studyValidation=nullptr;
        bool submitted=false;
        // D-244 stage 5: a request that ended while this validated (Stop, a
        // restart, another model opened) loads nothing. Resolve it against
        // the engine first, so another model opened meanwhile supersedes it
        // even when this completion arrives before the engine's next state.
        if(handoffId)observeHandoff();
        const bool current=!handoffId||(handoff.pending()&&handoff.current().id==handoffId);
        const auto refused=[this,handoffId] {
            if(handoffId&&handoff.pending()&&handoff.current().id==handoffId)
                resolveHandoff(handoff.fail(handoffId,studyStatus));
        };
        if(!current)studyStatus="Apply and open Evolve ended before validation finished; nothing was loaded.";
        else if(design.sha256Hex().toUtf8()!=hash || designPath!=path || designFileBytes(nullptr)!=source)
            studyStatus=apply?"The design changed during validation. Click Apply again to check and load the current design.":
                              "The design changed during validation. Preview the current design again.";
        else if(!result.accepted) {
            QStringList errors;
            for(const auto &diagnostic:result.engineDiagnostics) {
                if(diagnostic.severity!="error")continue;
                QString location;
                if(diagnostic.line>0) {
                    const auto file=QFileInfo(diagnostic.sourceFile).fileName();
                    location=file.isEmpty()||file=="candidate.fe"?
                        QString("Generated datafile line %1. ").arg(diagnostic.line):
                        QString("%1, line %2. ").arg(file).arg(diagnostic.line);
                }
                errors << location+diagnostic.message.trimmed();
            }
            studyStatus=QString(apply?"Validation failed before loading. %1":"Preview failed. %1").arg(result.failure);
            if(!errors.isEmpty())
                studyStatus+="\n"+errors.join("\n")+"\nCheck the reported source. Use Study > Detach to inspect the generated datafile in Editor.";
        }
        else if(!apply)studyStatus="Preview accepted. Active simulation unchanged. Commands in the read section were not run.";
        else if(!activeEngine || engine!=activeEngine.data() || modelLoadRecord!=loadBefore)
            studyStatus="The engine session or live model changed during validation. Click Apply again to load into the current session.";
        else {
            bool inward=false;
            for(const auto &v:result.state.value("bodies").toArray()) {
                auto b=v.toObject();
                inward|=b.value("volume").toString().toDouble()*b.value("target_volume").toString().toDouble()<0;
            }
            const bool asDatafile=QFileInfo(path).suffix().toLower()=="fe";
            const auto target=asDatafile?path:QFileInfo(path).dir().filePath(QFileInfo(path).completeBaseName()+".generated.fe");
            const auto blocker=designApplyBlocker();
            const auto existing=fileKind(target);
            if(inward)studyStatus="A body has a measured volume with the opposite sign from its target. Check shell orientation and body face directions, then try again.";
            else if(!asDatafile&&QFileInfo(target).isFile()&&existing!=FileKind::Datafile&&existing!=FileKind::DatafileWithDesign)
                studyStatus=QString("The generated datafile path \"%1\" contains %2. Use Save As with a different design name to generate a new datafile.")
                    .arg(QDir::toNativeSeparators(target),fileKindName(existing));
            else if(!blocker.isEmpty())studyStatus=blocker;
            else {
                QString why;
                // F1 (FIX-081): an unknown file at the generated sibling is
                // replaced only by explicit choice, rechecked after asking.
                QByteArray seen;
                const QString unknown=asDatafile?QString():unknownGenerated(target,source,&seen);
                bool allowed=unknown.isEmpty();
                if(!allowed) {
                    const QString question=QString("The generated datafile \"%1\" already exists and %2. Replace it with this design's datafile?")
                        .arg(QDir::toNativeSeparators(target),unknown);
                    allowed=confirmReplaceFile?confirmReplaceFile(question):
                        QMessageBox::question(this,"Replace generated datafile",question,
                                              QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes;
                    QByteArray again;
                    if(allowed) { QFile f(target); if(f.open(QIODevice::ReadOnly)) again=f.readAll(); }
                    if(allowed && (again!=seen || design.sha256Hex().toUtf8()!=hash || designPath!=path))
                        { allowed=false; why="The generated datafile or the design changed while Apply asked. Click Apply again."; }
                    else if(!allowed)
                        why=QString("Not applied: \"%1\" already exists and %2. Use Save As with a different design name, or move that file.")
                            .arg(QDir::toNativeSeparators(target),unknown);
                }
                const bool written=allowed&&(asDatafile?saveDesign(target,&why):writeDesignBytes(target,source,&why));
                if(written&&!asDatafile)rememberGenerated(target,source);
                if(written&&applyValidatedSource(target,source,&why)) {
                    submitted=true;
                    loadedDesignPath=path;
                    loadedDesignHash=QString::fromUtf8(hash);
                    studyStatus="Applied design document. Solve runs the Program document.";
                    // Warnings such as a wall the liquid never touches would
                    // otherwise show only after an explicit Generate.
                    if(const auto *generated=generatedCache.find(QString::fromUtf8(hash));generated&&!generated->warnings.isEmpty())
                        studyStatus+="\n"+generated->warnings.join("\n");
                    if(const auto *generated=generatedCache.find(QString::fromUtf8(hash))) {
                        const auto notes=Fluid::renameNotes(generated->text,design.userText);
                        if(!notes.isEmpty())studyStatus+="\n"+notes.join("\n");
                    }
                    if(handoffId)
                        handoff.loadSent(handoffId,QCryptographicHash::hash(source,QCryptographicHash::Sha256).toHex(),modelLoadRecord);
                } else {
                    studyStatus=written?"The datafile was saved. "+why:why;
                }
            }
        }
        if(current&&handoffId&&handoff.pending()&&handoff.current().id==handoffId&&
           handoff.currentPhase()==Handoff::Phase::Validating)
            refused();
        if(apply&&!handoffId&&!submitted)notify(studyStatus,8000);
        validation->deleteLater();
        refreshDesignPanels();
        observeHandoff();
    };
    studyStatus=apply?"Validating before Apply...":"Validating in a disposable engine...";
    refreshDesignPanels();
    validation->startDatafile(source,engine->executablePath(),engine->workingDirectory());
    return true;
}

bool Shell::solveDesignStudy()
{
    if(design.features.isEmpty()) {
        studyStatus=QString::fromUtf8("Use STUDY \xe2\x80\xba RUN, or define fluid_solve in the read section");
        refreshDesignPanels();
        return false;
    }
    waitForDesign();
    refreshDesignGhosts();
    if(!generatedStudy||generatedDesignHash!=design.sha256Hex()||loadedDesignHash!=generatedDesignHash||loadedDesignGeneration!=engine->stateGeneration){studyStatus="Apply this design before Solve.";refreshDesignPanels();return false;}
    // D-238 Task 30: the solve runs through Shell's ProgramRunner, so the
    // Program dock's own program is never replaced.
    // Apply already loaded the typed seam procedures. Re-emitting their large
    // definition tree here also rebuilds Program controls after dispatch, which
    // can starve delivery of live geometry. The hash/generation guard above
    // binds this action to exactly those applied procedures.
    auto program=generatedStudy->seam.enabled?Authoring::ProgramDocument::empty():generatedStudy->program;
    Authoring::Statement run;run.authorId=Authoring::newAuthorId();run.kind=Authoring::Statement::Kind::Action;run.actionId="fluid.solve";program.statements.append(run);
    QString why;const bool ok=programRunner->run(program,&why,ProgramRunner::CheckModel::Loaded);
    studyStatus=ok?"Solve submitted through Program; Stop requests safe cancellation.":"Solve refused: "+why;refreshDesignPanels();return ok;
}

bool Shell::detachDesignStudy()
{
    QStringList problems;
    const auto source=designFileBytes(&problems);
    if(!problems.isEmpty()) {
        studyStatus=problems.join("\n");
        refreshDesignPanels();
        return false;
    }
    // D-238 Task 30: the generated source opens as an untitled Editor
    // document; nothing is loaded until the user applies it.
    buildEditorWorkspace();
    const QString title=(designPath.isEmpty()?QStringLiteral("design"):QFileInfo(designPath).completeBaseName())+".fe";
    const QString text=Ide::DocumentState::fromBytes(source).text();
    editorWorkspace->newDocument(text,false,title);
    loadedDesignHash.clear();loadedDesignPath.clear();loadedDesignGeneration=0;
    ghostCandidatePath.clear();ghostCandidateGeneration=0;ghostCheckedGeneration=0;ghostFileDesignHash.clear();ghostFileHeader.clear();viewport->setGhostScene({});
    selectWorkspace(Workspace::Editor);
    // A tutorial step completes only when the Editor shows exactly this
    // design's source (tutorial plan milestone 4).
    if(tutorial) tutorial->documentDetached(designPath,source,
        editorMode && editorWorkspace->currentEditor() && editorWorkspace->currentEditor()->text()==text);
    return true;
}

Fluid::LifecycleFacts Shell::designFacts() const
{
    Fluid::LifecycleFacts facts;
    facts.hasContent = design.hasGeometry() || !design.userText.isEmpty();
    facts.saved = !designPath.isEmpty();
    facts.appliedMatches = loadedDesignHash == design.sha256Hex() && engine && loadedDesignGeneration == engine->stateGeneration;
    facts.appliedEarlier = !loadedDesignPath.isEmpty() && loadedDesignPath == designPath && !facts.appliedMatches;
    // submit() clears ready before command_started sets busy. Offer the same
    // safe Stop action during that in-flight interval as the Workflow toolbar.
    facts.running = engine && !engine->failed && !engine->finished &&
        (engine->busy() || (engine->haveState && engine->stateValues.value("model_present").toBool() &&
                           !engine->ready && engine->inputContext().isEmpty()));
    facts.reportCurrent = fluidResults && fluidResultsSource && fluidResultsSource->designHash == design.sha256Hex();
    facts.engineReady = engine && engine->ready && !engine->busy() && engine->inputContext().isEmpty();
    // The sweep is part of the design; the study adds only whether its procedure could be generated.
    const bool studied = generatedStudy && generatedStudy->errors.isEmpty() && generatedDesignHash == design.sha256Hex();
    facts.sweepConfigured = !design.sweep.body.isEmpty() && (!studied || generatedStudy->program.variableNamed("fluid_sweep"));
    for (const auto &feature : design.features)
        facts.movableWalls |= !feature.variableOffset.isEmpty();
    return facts;
}

void Shell::refreshDesignGhosts()
{
    if(!engine||!engine->haveState||!engine->stateValues.value("model_present").toBool()) {loadedDesignHash.clear();loadedDesignGeneration=0;viewport->setGhostScene({});return;}
    // Read the loaded file once per model generation. A model that is not
    // this design never sets loadedDesignGeneration, so the file used to be
    // read and parsed again on every published snapshot, including each
    // iteration of a run.
    if(ghostCheckedGeneration!=engine->stateGeneration) {
        ghostCheckedGeneration=engine->stateGeneration;
        ghostFileDesignHash.clear();ghostFileHeader.clear();
        const QString path=ghostCandidateGeneration==engine->stateGeneration?ghostCandidatePath:QString();
        QFile file(path);
        if(!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
            const auto read=Fluid::readDesignFile(file.readAll());
            file.seek(0);
            if(read.design) ghostFileDesignHash=read.design->sha256Hex();
            else ghostFileHeader=QString::fromUtf8(file.readLine(256)).trimmed();
        }
    }
    if(loadedDesignGeneration!=engine->stateGeneration) {
        loadedDesignHash.clear();loadedDesignGeneration=0;
        const bool matches=!ghostFileDesignHash.isEmpty()?ghostFileDesignHash==design.sha256Hex():
            !ghostFileHeader.isEmpty() && ghostFileHeader=="// evolver-fluid-design "+design.id+" sha256 "+design.sha256Hex();
        if(matches) {loadedDesignHash=design.sha256Hex();loadedDesignPath=designPath;loadedDesignGeneration=engine->stateGeneration;}
    }
    if(loadedDesignHash!=design.sha256Hex()||loadedDesignGeneration!=engine->stateGeneration){viewport->setGhostScene({});return;}
    ghostStudyPending=false;
    if(!generatedStudy||generatedDesignHash!=loadedDesignHash) {
        if(!engine->ready||engine->busy()){ghostGeneratePending=true;viewport->setGhostScene({});return;}
        const auto prepared=preparedDesign();
        if(!prepared){ghostStudyPending=true;ghostGeneratePending=false;viewport->setGhostScene({});return;}
        adoptStudy(*prepared);
        // FIX-503: Run sweep and the Results buttons need the study. After Apply without Generate it exists only now.
        refreshDesignPanels();
        refreshFluidResultsButtons();
    }
    ghostGeneratePending=false;
    if(!generatedStudy->errors.isEmpty())return;
    QStringList errors;auto solids=Fluid::evaluate(design,&errors);solids.removeIf([](const Fluid::Solid &s){return s.role!=Fluid::Role::Wall;});
    const double scale=1/generatedStudy->scales.L0;
    for(auto &solid:solids){
        Fluid::Vec3 offset{};for(const auto &wall:generatedStudy->reportWalls)if(wall.face.feature==solid.feature&&!wall.offset.isEmpty())for(auto v:engine->stateValues.value("parameters").toArray()){auto p=v.toObject();if(p["name"].toString()==wall.offset)offset=wall.offsetDirection*p["value"].toString().toDouble()*generatedStudy->scales.L0;}
        for(auto &face:solid.faces){face.surface.point=face.surface.point+offset;for(auto &loop:face.loops)for(auto &p:loop.points)p=p+offset;}
        solid.role=Fluid::Role::Ghost;for(auto &face:solid.faces){face.surface.point=face.surface.point*scale;face.surface.radius*=scale;for(auto &loop:face.loops)for(auto &p:loop.points)p=p*scale;}}
    auto ghost=Fluid::tessellate(solids,Theme::tokens(Theme::current()),{},{});ghost.lines.clear();ghost.pickEdges.clear();viewport->setGhostScene(ghost);
}

// The Fluid setup panel's own Fill tank form; the ribbon opens the dialog.
bool Shell::fillTankFromPanel()
{
    const auto tanks=findChild<QComboBox *>("designFillTank");
    const auto fluids=findChild<QComboBox *>("designFillFluid");
    const auto height=findChild<QLineEdit *>("designFillHeight");
    const auto fraction=findChild<QCheckBox *>("designFillFraction");
    if(!tanks||!fluids||!height||!fraction)
        return false;
    QString why;
    auto fill=Fluid::tankFill(design,tanks->currentData().toString(),fluids->currentData().toString(),height->text(),fraction->isChecked(),&why);
    if(!fill) {
        notify(why);
        return false;
    }
    auto after=design;
    after.features.append(*fill);
    designSelection=fill->id;
    applyDesignEdit(after,"Fill tank");
    return true;
}

// Opens the command dialog an action stands for, over the Design viewport.
bool Shell::openCommandDialog(const QString &actionId)
{
    const auto kind=Fluid::commandForAction(actionId);
    if(!kind)return false;
    if(!browser)buildDesignWorkspace();
    selectWorkspace(Workspace::Design);
    if(commandDialog)
        commandDialog->reject();
    if(*kind==Fluid::CommandKind::Move||*kind==Fluid::CommandKind::Rotate){
        viewport->designRotate=*kind==Fluid::CommandKind::Rotate;
        viewport->update();
    }
    const auto context=Fluid::initialContext(*kind,design,designSelection,sketchProfileIndex);
    if((*kind==Fluid::CommandKind::FillTank)&&context.feature.isEmpty()){
        notify("Add a tank first");
        return false;
    }
    showCommandDialog(*kind,context);
    return true;
}

// Task 47: opens the feature's own command with its values, to replace it in place.
bool Shell::openCommandEdit(const Fluid::Id &feature)
{
    const auto *f=design.feature(feature);
    if(!f)return false;
    if(!browser)buildDesignWorkspace();
    if(commandDialog)
        commandDialog->reject();
    designSelection=feature;
    // Obstacle thickness, copies and copy axis live only in Properties; the Plate dialog has none of them.
    if(f->role==Fluid::Role::Obstacle&&propertiesDock){
        if(propertiesCollapsed)setPropertiesCollapsed(false);
        renderDesign();
        propertiesDock->show();
        propertiesDock->raise();
        return true;
    }
    // FIX-012: a Revolve wall's fill edits with Fill tank, not Revolve.
    if(f->kind==Fluid::FeatureKind::Revolve&&f->dims.contains("fill_of")){
        Fluid::CommandContext context;
        context.edited=feature;
        context.feature=f->dims.value("fill_of");
        showCommandDialog(Fluid::CommandKind::FillTank,context);
        return true;
    }
    showCommandDialog(Fluid::commandForFeature(f->kind),Fluid::editContext(design,feature));
    return true;
}

// Task 37: Place fluid docks over the viewport like a command dialog. The
// host is the selected Tube wall, else the only one.
bool Shell::showPlaceFluid()
{
    if(!browser)buildDesignWorkspace();
    if(commandDialog)commandDialog->reject();
    if(placeFluidPanel)placeFluidPanel->reject();
    const auto hosts=Fluid::placeFluidHosts(design);
    Fluid::Id host=hosts.contains(designSelection)?designSelection:hosts.size()==1?hosts.first():Fluid::Id();
    if(hosts.isEmpty()) {
        // FIX-012: a converted round vessel is a Revolve wall, which Fill tank fills.
        const bool revolve=std::any_of(design.features.cbegin(),design.features.cend(),[](const Fluid::Feature &f){return f.kind==Fluid::FeatureKind::Revolve&&Fluid::fillableWall(f);});
        notify(revolve?"Place fluid needs a closed vessel or Tube wall; fill a Revolve wall with Fill tank":"Place fluid needs a closed vessel or Tube wall");
        return false;
    }
    if(host.isEmpty())host=hosts.first();
    placeFluidPanel=new PlaceFluidPanel(viewportCentre,this,host);
    viewport->designGizmoEnabled=false;viewport->update();
    viewport->designHoverPicked=[this](const Fluid::DesignPick &pick) {
        viewport->setProperty("designHoverLast",QString("%1 %2").arg(pick.hit).arg(pick.feature));
        if(placeFluidPanel)placeFluidPanel->hovered(pick.point,pick.hit&&pick.feature!="datafile");
    };
    placeFluidPanel->finished=[this](bool) {
        viewport->designHoverPicked=nullptr;
        viewport->designMarkers.clear();
        renderDesign();
    };
    return true;
}

void Shell::showCommandDialog(Fluid::CommandKind kind,const Fluid::CommandContext &context)
{
    commandDialog=new CommandDialog(viewportCentre,this,kind,context);
    commandDialog->finished=[this,dialog=QPointer<CommandDialog>(commandDialog)](bool accepted){
        const auto created=dialog?dialog->session().context().newId:Fluid::Id();
        designHighlights.clear();
        if(accepted&&!created.isEmpty()&&design.feature(created))
            designSelection=created;
        renderDesign();
        // Keep the preview camera when accepting a feature, including the first sweep.
    };
    commandDialog->refreshPreview();
}
