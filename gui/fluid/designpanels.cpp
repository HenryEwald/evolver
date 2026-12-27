#include "newtonsolve.h"
#include "checksmodel.h"
#include "../shell.h"
#include "accelerationpanel.h"
#include "criticalfillpanel.h"
#include "limitsearchpanel.h"
#include "meshtargetpanel.h"
#include "casequeuepanel.h"
#include "regimepanel.h"
#include "designdockscroll.h"
#include <QStackedWidget>
#include "../docktitle.h"
#include "../theme.h"
#include "../responsive.h"
#include "../actions.h"
#include "../help/controlhelp.h"
#include "../ribbon.h"
#include "evaluator.h"
#include "designscene.h"
#include "vecmath.h"
#include "units.h"
#include "fieldlabels.h"
#include "lifecycle.h"
#include <QApplication>
#include <QHeaderView>
#include <QPainter>
#include <QStyleOptionHeader>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QHash>
#include <QScrollArea>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>

namespace {
class FluidSetupHeader : public QHeaderView {
public:
    explicit FluidSetupHeader(QWidget *parent) : QHeaderView(Qt::Horizontal,parent) {}
    QSize sizeHint() const override {
        auto size=QHeaderView::sizeHint();
        size.setHeight(qMax(size.height(),fontMetrics().height()*2+12));
        return size;
    }
protected:
    void paintSection(QPainter *painter,const QRect &rect,int section) const override {
        QStyleOptionHeader option;
        initStyleOption(&option);option.rect=rect;option.section=section;option.text.clear();
        painter->save();
        style()->drawControl(QStyle::CE_Header,&option,painter,this);
        painter->restore();
        painter->save();
        painter->setPen(Theme::tokens(Theme::current()).text);
        painter->setFont(font());
        painter->drawText(rect.adjusted(4,2,-4,-2),Qt::AlignLeft|Qt::AlignVCenter|Qt::TextWordWrap,
            model()->headerData(section,Qt::Horizontal,Qt::DisplayRole).toString());
        painter->restore();
    }
};
}

QDockWidget *Shell::designPanelDock(const QString &title, const QString &objectName)
{
    auto dock = new QDockWidget(title, this);
    dock->setObjectName(objectName);
    auto scroll = new DesignDockScroll;
    Responsive::makeVerticalScroll(scroll);
    dock->setWidget(scroll);
    DockTitle::install(dock);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    tabifyDockWidget(propertiesDock, dock);
    dock->hide();
    connect(dock, &QDockWidget::visibilityChanged, this, [this,dock](bool visible) {
        // QWidget::isVisible() also holds for a covered dock tab. Qt's dock
        // visibility signal identifies the tab whose controls are exposed.
        dock->setProperty("designPanelExposed",visible);
        if (visible) {
            syncDesignTask(dock);
            const auto revision=dock->property("designPanelRenderRevision").toULongLong();
            QTimer::singleShot(0, this, [this,dock,revision] {
                if(dock->property("designPanelRenderRevision").toULongLong()==revision)refreshDesignPanels();
            });
        }
    });
    return dock;
}

bool Shell::showDesignPanel(const QString &name)
{
    if (!browser)
    buildDesignWorkspace();
    QDockWidget *dock = nullptr;
    if (name == "Fluid setup")
    dock = designFluidDock;
    else if (name == "Mesh")
    dock = designMeshDock;
    else if (name == "Study")
    dock = designStudyDock;
    else if (name == "Results")
    dock = designResultsDock;
    else if (name == "Research")
    dock = designResearchDock;
    if (!dock)
    return false;
    // FIX-439: tables lay themselves out in zero timers, which Qt runs after a
    // repaint. The whole window was painted, laid out again and painted again
    // in one turn of the event loop. Hold the first paint until they have run:
    // the first round starts them, the second runs them, and the third is ours.
    if (isVisible() && updatesEnabled()) {
        setUpdatesEnabled(false);
        auto settle = new QTimer(this);
        connect(settle, &QTimer::timeout, this, [this, settle, rounds = 0]() mutable {
            if (++rounds < 3) return;
            settle->stop();
            settle->deleteLater();
            setUpdatesEnabled(true);
        });
        settle->start(0);
    }
    dock->show();
    dock->raise();
    refreshDesignPanels();
    return true;
}

void Shell::refreshDesignPanels()
{
    const bool before = designPanelsKeepDrafts;
    designPanelsKeepDrafts = true;
    renderDesignPanels();
    designPanelsKeepDrafts = before;
}

void Shell::renderDesignPanels()
{
    // U1 step 1: one entry per rebuilt dock with the reason (keep or show the
    // design), the focused field, drafts kept or dropped and the Undo index.
    QStringList draftLog;
    QElapsedTimer renderClock;renderClock.start();QStringList renderTimings;
    if(ribbon)ribbon->setActionEnabled("design.study_run_sweep",canRunSweep(),"Apply the configured design before Run sweep; wait for the engine to be ready.");
    // Hidden docks retain their controls while their form rebuild is deferred.
    // Keep cancellation available across workspace changes as activity changes.
    const bool running=designFacts().running;
    if(auto stop=findChild<QPushButton *>("designStudy_stop"))stop->setEnabled(running);
    if(ribbon)ribbon->setActionEnabled("design.study_stop",running,running?"Stop the running solve or sweep safely.":"No solve or sweep is running.");
    for (auto dock : {designFluidDock, designMeshDock, designStudyDock, designResultsDock}) {
        if (!dock || !dock->isVisible() || !dock->property("designPanelExposed").toBool())
        continue;
        const auto start=renderClock.elapsed();
        auto scroll = static_cast<QScrollArea *>(dock->widget());
        // Replacing a visible form otherwise queues separate repaints for its
        // removed controls, new controls and layout. Paint the completed form
        // together; re-enable immediately so normal event-loop timing includes it.
        // The panel's own setting: updatesEnabled() is also false while the
        // window is held (showDesignPanel, a History step), and restoring that
        // would leave the panel frozen.
        const bool updates=!scroll->testAttribute(Qt::WA_ForceUpdatesDisabled);
        scroll->setUpdatesEnabled(false);
        // A rebuild replaces every control; keep the reader's place and focus.
        const auto view = Responsive::saveView(scroll);
        // A rebuild caused by engine activity or a sweep refresh, not by a
        // design edit, keeps a value the user is still typing. After a design
        // edit the fields show the design, so a refused value reverts.
        // U1: a draft is the text of a modified field plus the accepted value
        // the field showed when it was built ("designDraftBase") and the
        // document it belongs to. It is carried over only when the accepted
        // value and the document are still the same, so an edit from
        // elsewhere (agent, Undo, another field) is shown, never overwritten.
        struct Draft { QString text, base; int cursor = 0; };
        QHash<QString, Draft> typed;
        QStringList dropped, kept;
        QString focused;
        if (scroll->widget()) {
            if (auto *f = qobject_cast<QWidget *>(QApplication::focusWidget()); f && scroll->widget()->isAncestorOf(f))
                focused = f->objectName();
            const bool sameDocument = scroll->widget()->property("designDraftDocument").toString() == design.id;
            for (auto *field : scroll->widget()->findChildren<QLineEdit *>()) {
                if (field->objectName().isEmpty() || field->isReadOnly() || !field->isModified()) continue;
                if (designPanelsKeepDrafts && sameDocument)
                    typed.insert(field->objectName(), {field->text(), field->property("designDraftBase").toString(), field->cursorPosition()});
                else
                    dropped << field->objectName();
            }
            // takeWidget() moves the focus out of the field being typed in,
            // and its editingFinished then committed the half-typed value to
            // the design (with an Undo entry) before the loop below could
            // disconnect it. Disconnect first, for every rebuild: no rebuild
            // accepts a draft; only the user's own Enter or focus change does.
            for (auto child : scroll->widget()->findChildren<QObject *>())
                QObject::disconnect(child, nullptr, this, nullptr);
        }
        auto old = scroll->takeWidget();
        if (old) {
            for (auto child : old->findChildren<QObject *>()) {
                QObject::disconnect(child, nullptr, this, nullptr);
                child->setObjectName(QString());
            }
            old->hide();
            old->deleteLater();
        }
        auto page = new QWidget;
        auto form = new QFormLayout(page);
        form->setProperty("compactNumericRows",true);
        if (dock == designFluidDock)
        buildFluidSetupForm(form);
        else if (dock == designMeshDock)
        buildMeshForm(form);
        else if (dock == designStudyDock)
        buildStudyForm(form);
        else if (dock == designResultsDock) {
            form->addRow(buildFluidResults());
        }
        Responsive::tame(page,scroll->viewport());
        // Attach the finished form once, rather than laying out the visible
        // scroll area again for each control added during a sweep refresh.
        scroll->setWidget(page);
        if (auto pinned = dynamic_cast<DesignDockScroll *>(scroll)) pinned->sync();
        page->setProperty("designDraftDocument", design.id);
        for (auto *field : page->findChildren<QLineEdit *>()) {
            field->setProperty("designDraftBase", field->text());
            const auto it = typed.constFind(field->objectName());
            if (it == typed.cend()) continue;
            if (field->isReadOnly() || field->text() != it->base) { dropped << it.key(); continue; }
            if (field->text() != it->text) { field->setText(it->text); field->setModified(true); }
            field->setCursorPosition(qMin(it->cursor, int(field->text().size())));
            kept << it.key();
        }
        for (auto it = typed.cbegin(); it != typed.cend(); ++it)
            if (!kept.contains(it.key()) && !dropped.contains(it.key())) dropped << it.key();
        draftLog << QString("%1 %2 focus=%3 kept=%4 dropped=%5 undo=%6")
            .arg(dock->objectName(), designPanelsKeepDrafts ? "keep" : "show", focused.isEmpty() ? "-" : focused,
                 kept.join(','), dropped.join(','))
            .arg(designUndo.index());
        Responsive::restoreView(scroll, view);
        scroll->setUpdatesEnabled(updates);
        renderTimings<<QString("%1 %2 ms exposed %3").arg(dock->objectName()).arg(renderClock.elapsed()-start).arg(!dock->visibleRegion().isEmpty());
        dock->setProperty("designPanelRenderRevision",dock->property("designPanelRenderRevision").toULongLong()+qulonglong(1));
    }
    setProperty("fluidPanelRenderTimings",renderTimings.join("; "));
    if (!draftLog.isEmpty()) setProperty("designPanelDraftLog", draftLog.join("; "));
    if(designMeshPreview && designMode) {
        const auto hash=design.sha256Hex();
        const auto colour=Theme::tokens(Theme::current()).accent.name(QColor::HexArgb);
        auto scene=viewport->designScene();
        if(generatedStudy && generatedDesignHash==hash && generatedStudy->errors.isEmpty() && !scene.meshLines.isEmpty() &&
           viewport->property("designMeshPreviewHash").toString()==hash && viewport->property("designMeshPreviewColour").toString()==colour) {
            if(auto label=findChild<QLabel *>("designMeshDiagnostics"))label->setText(generatedStudy->warnings.join('\n'));
            return;
        }
        // Sweep progress changes presentation, not the design. Reuse the study
        // already generated for this hash instead of re-importing its complete
        // typed Program on every refresh. Pending edits still get a fresh preview.
        std::optional<Fluid::GeneratedStudy> preview;
        if(!generatedStudy || generatedDesignHash!=hash)preview=Fluid::generate(design);
        const auto &generated=preview?*preview:*generatedStudy;
        scene.meshLines.clear();
        scene.contactLines.clear();
        scene.meshTriangles.clear();
        QStringList errors=generated.errors+generated.warnings;
        if(generated.errors.isEmpty()) {
            QMap<Fluid::Id,Fluid::Vec3> vertices;
            for(const auto &v:generated.model.vertices) {
                auto coordinates=generated.model.vertexPosition(v);
                double values[3];
                for(int k=0;k<3;++k)values[k]=generated.model.advisoryValue(coordinates.value(k)).value_or(0)*generated.scales.L0;
                vertices[v.authorId]={values[0],values[1],values[2]};
            }
            for(const auto &edge:generated.model.edges) {
                const auto a=vertices.value(edge.tail),b=vertices.value(edge.head);
                std::array<float,6> line={float(a.x),float(a.y),float(a.z),float(b.x),float(b.y),float(b.z)};
                scene.meshLines<<line;
                // One-sided guard constraints cover the free mesh as well.
                // Only two-sided contact constraints belong to the contact line.
                bool contact=false;
                for(const auto &id:edge.properties.constraints)if(const auto c=generated.model.constraint(id))contact|=!c->nonnegative&&!c->nonpositive;
                if(contact)scene.contactLines<<line;
            }
            QMap<Fluid::Id,Authoring::Edge> edges;
            for(const auto &edge:generated.model.edges)edges[edge.authorId]=edge;
            const auto color=Theme::tokens(Theme::current()).accent;
            for(const auto &facet:generated.model.facets)if(facet.boundary.size()==3) {
                Fluid::DesignTriangle t{};
                Fluid::Vec3 points[3];
                for(int i=0;i<3;++i) {
                    const auto ref=facet.boundary[i];
                    const auto edge=edges.value(ref.target);
                    points[i]=vertices.value(ref.reversed?edge.head:edge.tail);
                    t.p[i][0]=float(points[i].x);
                    t.p[i][1]=float(points[i].y);
                    t.p[i][2]=float(points[i].z);
                }
                const auto n=Fluid::unit(Fluid::cross(points[1]-points[0],points[2]-points[0]));
                t.n[0]=float(n.x);
                t.n[1]=float(n.y);
                t.n[2]=float(n.z);
                t.rgba[0]=float(color.redF());
                t.rgba[1]=float(color.greenF());
                t.rgba[2]=float(color.blueF());
                t.rgba[3]=0.15f;
                scene.meshTriangles<<t;
            }
        }
        viewport->setDesignScene(scene);
        viewport->setProperty("designMeshPreviewHash",hash);
        viewport->setProperty("designMeshPreviewColour",colour);
        if(auto label=findChild<QLabel *>("designMeshDiagnostics"))label->setText(errors.join('\n'));
    }
}

void Shell::buildFluidSetupForm(QFormLayout *form)
{
    auto section=[&](const QString &title) {
        auto row=new QWidget;auto layout=new QVBoxLayout(row);
        layout->setContentsMargins(0,16,0,0);
        auto label=new QLabel(title);auto font=label->font();font.setBold(true);label->setFont(font);
        label->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));
        layout->addWidget(label);form->addRow(row);
    };
    auto text=[&](QString label,QString key,QString value,std::function<void(Fluid::FluidDesign &,QString)> setter,bool optional=false) {
        auto row=new QWidget;
        auto layout=new QVBoxLayout(row);
        layout->setContentsMargins(0,0,0,0);
        auto input=new QLineEdit(value);
        Responsive::alignNumericInput(input);
        input->setObjectName("design_"+key);
        auto error=new QLabel;
        error->setWordWrap(true);
        layout->addWidget(input);
        layout->addWidget(error);
        form->addRow(label,row);
        auto validate=[this,input,error,optional] {
            QString why;
            if(!optional||!input->text().isEmpty())Fluid::Evaluator(design).value(input->text(),&why);
            error->setText(why);
        };
        connect(input,&QLineEdit::textChanged,this,[validate] {
            validate();
        });
        validate();
        connect(input,&QLineEdit::editingFinished,this,[this,input,key,setter] {
            auto after=design;
            setter(after,input->text());
            applyDesignEdit(after,"Edit "+key,designFieldId(design.id,key));
        });
        return input;
    };

    section("Units");
    const bool dimensionless=design.units.system=="dimensionless";
    auto system=new QComboBox;
    system->setObjectName("designUnitSystem");
    system->addItem("SI","si");
    system->addItem("Dimensionless","dimensionless");
    system->setCurrentIndex(dimensionless?1:0);
    form->addRow("Units / System",system);
    connect(system,&QComboBox::activated,this,[this,system](int) {
        auto after=design;
        after.units.system=system->currentData().toString();
        if(after.units.system=="dimensionless"&&after.gravity.bond.isEmpty())after.gravity.bond="0";
        applyDesignEdit(after,"Set unit system");
    });
    auto unit=[&](QString label,QString key,Fluid::Quantity quantity,QString Fluid::Units::*member) {
        auto combo=new QComboBox;
        combo->setObjectName("designUnit_"+key);
        combo->addItems(Fluid::unitsFor(quantity));
        combo->setCurrentText(Fluid::effectiveUnits(design.units).*member);
        combo->setEnabled(!dimensionless);
        form->addRow(label,combo);
        connect(combo,&QComboBox::activated,this,[this,combo,member](int) {
            auto after=design;
            after.units.*member=combo->currentText();
            applyDesignEdit(after,"Set display unit");
        });
    };
    unit("Length","length",Fluid::Quantity::Length,&Fluid::Units::length);
    unit("Tension","tension",Fluid::Quantity::Tension,&Fluid::Units::tension);
    unit("Density","density",Fluid::Quantity::Density,&Fluid::Units::density);
    unit("Pressure","pressure",Fluid::Quantity::Pressure,&Fluid::Units::pressure);
    unit("Force","force",Fluid::Quantity::Force,&Fluid::Units::force);
    auto unitHint=new QLabel("Changing the system or display units keeps entered numbers; review material values and dimensions.");
    unitHint->setObjectName("designUnitsHint");
    unitHint->setWordWrap(true);
    form->addRow(unitHint);
    if(dimensionless)text("Length scale","lengthScale",design.units.lengthScale,[](auto &d,QString v) {
        d.units.lengthScale=v;
    })->setObjectName("designLengthScale");

    section("Fill tank");
    auto tanks=new QComboBox;
    tanks->setObjectName("designFillTank");
    for(const auto &f:design.features)if(Fluid::fillableWall(f)&&f.kind!=Fluid::FeatureKind::DomedTank)tanks->addItem(f.name,f.id);   // FIX-012: Revolve walls too
    auto fluids=new QComboBox;
    fluids->setObjectName("designFillFluid");
    for(const auto &f:design.fluids)if(!f.ambient)fluids->addItem(f.name,f.id);
    auto height=new QLineEdit("0.5");
    height->setObjectName("designFillHeight");
    auto fraction=new QCheckBox("Fill fraction");
    fraction->setObjectName("designFillFraction");
    fraction->setChecked(true);
    auto fill=new QPushButton("Fill tank");
    fill->setObjectName("designFillTankButton");
    fill->setEnabled(tanks->count()>0);
    form->addRow("Tank",tanks);
    form->addRow("Fill fluid",fluids);
    form->addRow("Fill height ("+Fluid::effectiveUnits(design.units).length+") / fraction",height);
    form->addRow(fraction);
    Theme::setRole(fill,"command","droplet");
    form->addRow(fill);
    connect(fill,&QPushButton::clicked,this,[this] {
        fillTankFromPanel();
    });
    if(const auto selected=design.feature(designSelection)) {
        section("Selected feature");
        auto role=new QComboBox;
        role->setObjectName("designFluid_role");
        role->addItems({"Liquid", "Gas", "Wall", "Pinned edge", "Ghost", "Film", "Boundary curve", "Constraint", "Obstacle"});
        role->setCurrentIndex(int(selected->role));
        form->addRow("Selected role",role);
        const auto id=selected->id;
        connect(role,&QComboBox::activated,this,[this,id](int i) {
            if(Fluid::Role(i)==Fluid::Role::Obstacle) {
                runDesignAction("design.role_obstacle");
                return;
            }
            auto d=design;
            for(auto &f:d.features)if(f.id==id)f.role=Fluid::Role(i);
            applyDesignEdit(d,"Set role");
        });
        if(selected->role==Fluid::Role::Gas) {
            auto gas=new QComboBox;
            gas->setObjectName("designGasModel");
            gas->addItem("Fixed volume","fixed_volume");
            gas->addItem("Ideal gas","ideal_gas");
            gas->setCurrentIndex(selected->gasModel=="ideal_gas"?1:0);
            form->addRow("Bubble model",gas);
            connect(gas,&QComboBox::activated,this,[this,id,gas] {
                auto after=design;
                for(auto &f:after.features)if(f.id==id)f.gasModel=gas->currentData().toString();
                applyDesignEdit(after,"Set gas model");
            });
            text("Ambient pressure ("+Fluid::effectiveUnits(design.units).pressure+")","ambientPressure",selected->dims.value("ambient_pressure",QString::number(design.units.system=="dimensionless"?1:Fluid::fromSI(Fluid::Quantity::Pressure,Fluid::effectiveUnits(design.units).pressure,101325),'g',17)),[id](auto &d,QString v) {
                for(auto &f:d.features)if(f.id==id)f.dims["ambient_pressure"]=v;
            });
        }
    }
    section("Materials");
    auto table=new QTableWidget(int(design.fluids.size()),4);
    table->setObjectName("designFluids");
    table->setHorizontalHeader(new FluidSetupHeader(table));
    table->verticalHeader()->hide();
    table->setHorizontalHeaderLabels({"Name","Tension\n("+Fluid::effectiveUnits(design.units).tension+")","Density\n("+Fluid::effectiveUnits(design.units).density+")","Source"});
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    for(int column=1;column<4;++column)table->horizontalHeader()->setSectionResizeMode(column,QHeaderView::ResizeToContents);
    for(int column:{1,2}) table->horizontalHeaderItem(column)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    for(int row=0;row<design.fluids.size();++row) {
        const auto &f=design.fluids[row];
        const QStringList values={f.name,f.tension,f.density,f.source};
        for(int col=0;col<4;++col) {
            auto item=new QTableWidgetItem(values[col]);
            if(col==1 || col==2)item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if(col==3)item->setFlags(item->flags()&~Qt::ItemIsEditable);
            table->setItem(row,col,item);
        }}
    table->setMaximumHeight(160);
    form->addRow(table);
    connect(table,&QTableWidget::cellChanged,this,[this,table](int row,int col) {
        if(row>=design.fluids.size()||col==3)return;
        auto after=design;
        auto &f=after.fluids[row];
        const auto v=table->item(row,col)->text();
        if(col==0)f.name=v;
        else if(col==1)f.tension=v;
        else f.density=v;
        applyDesignEdit(after,"Edit fluid",designFieldId(f.id,QString::number(col)));
    });
    auto library=new QComboBox;
    library->setObjectName("designFluidLibrary");
    for(const auto &f:Fluid::library())library->addItem(f.name);
    auto add=new QPushButton("Add from library");
    add->setObjectName("designAddLibraryFluid");
    auto custom=new QPushButton("Add custom fluid");
    custom->setObjectName("designAddCustomFluid");
    auto removeFluid=new QPushButton("Remove fluid");
    removeFluid->setObjectName("designRemoveFluid");
    auto row=new QWidget;
    auto layout=new FlowLayout(row,6);
    layout->addWidget(library);
    Theme::setRole(add,"command","droplets");Theme::setRole(custom,"command","pen-line");Theme::setRole(removeFluid,"caution","trash-2");
    layout->addWidget(add);
    layout->addWidget(custom);
    layout->addWidget(removeFluid);
    form->addRow(row);
    // Only an unused, non-ambient fluid can be removed; its angles and pair tensions go with it.
    connect(removeFluid,&QPushButton::clicked,this,[this,table] {
        const int row=table->currentRow();
        if(row<0||row>=design.fluids.size())return;
        designSelection=design.fluids[row].id;
        runDesignAction("design.remove_fluid");
    });
    form->addRow(new QLabel("Reference value; verify for your material"));
    connect(add,&QPushButton::clicked,this,[this,library] {
        auto values=Fluid::library();
        if(library->currentIndex()<0)return;
        auto f=values[library->currentIndex()];
        auto d=design;
        d.fluids.append({Authoring::newAuthorId(),f.name,QString::number(Fluid::fromSI(Fluid::Quantity::Tension,Fluid::effectiveUnits(d.units).tension,f.tension),'g',17),QString::number(Fluid::fromSI(Fluid::Quantity::Density,Fluid::effectiveUnits(d.units).density,f.density),'g',17),f.source,false});
        applyDesignEdit(d,"Add library fluid");
    });
    connect(custom,&QPushButton::clicked,this,[this] {
        auto d=design;
        d.fluids.append({Authoring::newAuthorId(),"Custom",QString::number(Fluid::fromSI(Fluid::Quantity::Tension,Fluid::effectiveUnits(d.units).tension,0.07275),'g',17),QString::number(Fluid::fromSI(Fluid::Quantity::Density,Fluid::effectiveUnits(d.units).density,998.21),'g',17),"User supplied",false});
        applyDesignEdit(d,"Add custom fluid");
    });
    section("Interfaces and contact angles");
    for(int i=0;i<design.fluids.size();++i)for(int j=i+1;j<design.fluids.size();++j)if(!design.fluids[i].ambient&&!design.fluids[j].ambient) {
        const auto a=design.fluids[i].id,b=design.fluids[j].id;
        QString tension;
        for(auto t:design.tensions)if((t.a==a&&t.b==b)||(t.a==b&&t.b==a))tension=t.tension;
        text(design.fluids[i].name+" / "+design.fluids[j].name+" ("+Fluid::effectiveUnits(design.units).tension+")","interface_"+a+"_"+b,tension,[a,b](auto &d,QString v) {
            for(auto &t:d.tensions)if((t.a==a&&t.b==b)||(t.a==b&&t.b==a)) {
                t.tension=v;
                return;
            }
            d.tensions.append({a,b,v});
        },true)->setProperty(Help::HelpObjectProperty,"design_interface");
    }
    for(const auto &wall:design.features)if(wall.role==Fluid::Role::Wall)for(const auto &liquid:design.fluids)if(!liquid.ambient) {
        const auto wid=wall.id,fid=liquid.id;
        QString theta="90";
        for(const auto &a:design.angles)if(a.wall==wid&&a.fluid==fid)theta=a.degrees;
        auto angle=text(liquid.name+" / "+wall.name+" (deg)","theta_"+wid+"_"+fid,theta,[wid,fid](auto &d,QString v) {
            for(auto &a:d.angles)if(a.wall==wid&&a.fluid==fid) {
                a.degrees=v;
                return;
            }
            d.angles.append({fid,wid,v});
        });
        angle->setProperty(Help::HelpObjectProperty,"design_theta");
        angle->setToolTip("0 = film-separated: no contact line; the wall holds the body by containment");
    }
    Fluid::buildAccelerationPanel(*this,form);
    section("Scales");
    Fluid::Evaluator e(design);
    QString why;
    QStringList diagnostics;
    const auto solids=Fluid::evaluate(design,&diagnostics);
    double volume=0;
    for(const auto &s:solids)if(s.role==Fluid::Role::Liquid)volume+=s.volume;
    const Fluid::FluidSpec *liquid=nullptr;
    for(const auto &s:solids)if(s.role==Fluid::Role::Liquid) {
        liquid=design.fluid(design.feature(s.feature)->fluid);
        break;
    }
    if(!liquid)for(const auto &f:design.fluids)if(!f.ambient) {
        liquid=&f;
        break;
    }
    auto numeric=[&](QString s) {
        return e.value(s,&why).value_or(NAN);
    };
    if(liquid&&design.ambient()&&design.units.system=="dimensionless") {
        const double scale = numeric(design.units.lengthScale);
        const double ambient = numeric(design.ambient()->density);
        double reference = 0;
        for (const auto &fluid : design.fluids)
            reference = qMax(reference, numeric(fluid.density));
        const bool direct = !design.gravity.bond.isEmpty();
        const double input = numeric(direct ? design.gravity.bond : design.gravity.magnitude);
        QStringList summary;
        summary << QString("sigma0: 1\nL0: %1\nCapillary length: not applicable").arg(scale, 0, 'g', 17);
        for (const auto &fluid : design.fluids) {
            if (fluid.ambient)
                continue;
            const double difference = numeric(fluid.density) - ambient;
            const double requested = direct ? input * (difference / reference) : difference * input * scale * scale;
            const double current = design.gravity.enabled ? requested : 0;
            summary << QString("%1 Bond: %2").arg(fluid.name).arg(current, 0, 'g', 17);
        }
        auto live = new QLabel(summary.join('\n'));
        live->setObjectName("designScales");
        const double difference = numeric(liquid->density) - ambient;
        live->setProperty("bond", design.gravity.enabled ? (direct ? input * (difference / reference) : difference * input * scale * scale) : 0);
        live->setWordWrap(true);
        live->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(live);
    } else if(liquid&&design.ambient()) {
        const double sigma=Fluid::toSI(Fluid::Quantity::Tension,Fluid::effectiveUnits(design.units).tension,numeric(liquid->tension));
        const double rho=Fluid::toSI(Fluid::Quantity::Density,Fluid::effectiveUnits(design.units).density,numeric(liquid->density)),ambient=Fluid::toSI(Fluid::Quantity::Density,Fluid::effectiveUnits(design.units).density,numeric(design.ambient()->density)),acceleration=numeric(design.gravity.magnitude);
        const auto scales=Fluid::scales(sigma,rho,ambient,acceleration,design.gravity.enabled,volume);
        QStringList summary;
        summary<<QString("sigma0: %1 N/m\nL0: %2 m\nCapillary length: %3 m").arg(scales.sigma0,0,'g',17).arg(scales.L0,0,'g',17).arg(std::sqrt(sigma/(std::fabs(rho-ambient)*acceleration)),0,'g',17);
        for(const auto &f:design.fluids)if(!f.ambient) {
            const double dr=Fluid::toSI(Fluid::Quantity::Density,Fluid::effectiveUnits(design.units).density,numeric(f.density))-ambient;
            const double b=Fluid::bond(dr,design.gravity.enabled?acceleration:0,scales.L0,Fluid::toSI(Fluid::Quantity::Tension,Fluid::effectiveUnits(design.units).tension,numeric(f.tension)));
            const double geometric=Fluid::bond(dr,design.gravity.enabled?acceleration:0,std::cbrt(volume),Fluid::toSI(Fluid::Quantity::Tension,Fluid::effectiveUnits(design.units).tension,numeric(f.tension)));
            summary<<QString("%1 Bond (L0): %2\nGeometry Bond (cube root of liquid volume): %3").arg(f.name).arg(b,0,'g',17).arg(geometric,0,'g',17);
            if(volume>0)summary<<Fluid::bondWarnings(geometric);
        }
        auto live=new QLabel(summary.join('\n'));
        live->setObjectName("designScales");
        live->setProperty("bond",Fluid::bond(rho-ambient,scales.g,scales.L0,scales.sigma0));
        live->setWordWrap(true);
        live->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(live);
    }

}

void Shell::buildMeshForm(QFormLayout *form)
{
    auto text=[&](QString label,QString key,QString value,std::function<void(Fluid::FluidDesign &,QString)> setter,bool optional=false) {
        auto row=new QWidget;
        auto layout=new QVBoxLayout(row);
        layout->setContentsMargins(0,0,0,0);
        auto input=new QLineEdit(value);
        Responsive::alignNumericInput(input);
        input->setObjectName("design_"+key);
        auto error=new QLabel;
        error->setWordWrap(true);
        layout->addWidget(input);
        layout->addWidget(error);
        form->addRow(label,row);
        auto validate=[this,input,error,optional] {
            QString why;
            if(!optional||!input->text().isEmpty())Fluid::Evaluator(design).value(input->text(),&why);
            error->setText(why);
        };
        connect(input,&QLineEdit::textChanged,this,[validate] {
            validate();
        });
        validate();
        connect(input,&QLineEdit::editingFinished,this,[this,input,key,setter] {
            auto after=design;
            setter(after,input->text());
            applyDesignEdit(after,"Edit "+key,designFieldId(design.id,key));
        });
    };

    text("Target edge length ("+Fluid::effectiveUnits(design.units).length+")","meshLength",design.mesh.targetLength,[](auto &d,QString v) {
        d.mesh.targetLength=v;
    });
    if(const auto f=design.feature(designSelection)) {
        const auto id=f->id;
        text("Feature override","meshOverride",f->meshLength,[id](auto &d,QString v) {
            for(auto &f:d.features)if(f.id==id)f.meshLength=v;
        },true);
    }
    auto order=new QComboBox;
    order->setObjectName("designMeshOrder");
    order->addItems({"linear","quadratic","lagrange"});
    order->setCurrentText(design.mesh.order);
    form->addRow("Element order",order);
    connect(order,&QComboBox::activated,this,[this,order](int) {
        auto d=design;
        d.mesh.order=order->currentText();
        applyDesignEdit(d,"Set mesh order");
    });
    auto preview=new QPushButton("Preview mesh");
    preview->setObjectName("designPreviewMesh");
    Theme::setRole(preview,"command","grid-2x2");
    form->addRow(preview);
    connect(preview,&QPushButton::clicked,this,[this] {
        runDesignAction("design.preview_mesh");
    });
    auto diagnostics=new QLabel;
    diagnostics->setObjectName("designMeshDiagnostics");
    diagnostics->setWordWrap(true);
    form->addRow(diagnostics);
    buildMeshTargetForm(*this,form);

}

void Shell::buildStudyForm(QFormLayout *form)
{
    // A short dock must scroll the rebuilt page instead of compressing its
    // controls below their minimum heights, including at high DPI.
    form->setSizeConstraint(QLayout::SetMinAndMaxSize);
    const auto facts=designFacts();
    const auto step=Fluid::nextStep(facts);
    const auto &tokens=Theme::tokens(Theme::current());
    auto card=new QWidget;card->setObjectName("designStudyCard");
    card->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
    card->setStyleSheet(QString("QWidget#designStudyCard { background: %1; border-radius: 6px; }").arg(tokens.raised.name()));
    auto cardLayout=new QVBoxLayout(card);cardLayout->setContentsMargins(12,12,12,12);
    cardLayout->setSizeConstraint(QLayout::SetMinAndMaxSize);
    auto stage=new QLabel(Fluid::stageLabel(Fluid::stageOf(facts)));stage->setObjectName("designStudyStage");
    stage->setStyleSheet(QString("background: %1; color: %2; border-radius: 6px; padding: 4px 8px; font-weight: bold;")
        .arg(tokens.panel.name(),tokens.text.name()));
    cardLayout->addWidget(stage,0,Qt::AlignLeft);
    auto status=new QLabel(studyStatus);status->setObjectName("designStudyStatus");status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto statusPolicy=status->sizePolicy();statusPolicy.setVerticalPolicy(QSizePolicy::Minimum);status->setSizePolicy(statusPolicy);
    cardLayout->addWidget(status);
    auto primary=new QPushButton(step.label,card);primary->setObjectName("designStudyNext");
    primary->setVisible(!step.actionId.isEmpty());primary->setToolTip(step.reason);
    // D-253: the card's next step is the surface's one filled action; Stop is
    // a caution outline, never a red fill.
    const bool stopping=step.actionId=="design.study_stop";
    Theme::setRole(primary,stopping?"caution":"primary",stopping?"octagon-x":"arrow-right");
    if(!stopping)Theme::setTrailingIcon(primary,"arrow-right");
    primary->setSizePolicy(QSizePolicy::Expanding,primary->sizePolicy().verticalPolicy());
    primary->setEnabled(step.actionId!="design.study_apply"||!seedSweepRunning());
    cardLayout->addWidget(primary);form->addRow(card);
    connect(primary,&QPushButton::clicked,this,[this] {
        const auto action=Fluid::nextStep(designFacts()).actionId;
        if(action=="fluid.report")updateFluidReport();
        else if(action.startsWith("design."))runDesignAction(action);
    });
    auto header=[&](const QString &title) {
        auto label=new QLabel;
        Theme::setCaption(label,title);
        form->addRow(label);
    };
    auto studyButton=[&](const QString &id,FlowLayout *row) {
        const auto action=Actions::find("design.study_"+id);
        auto button=new QPushButton(action->title);
        button->setObjectName("designStudy_"+id);
        if(row)row->addWidget(button);else form->addRow(button);
        static const QHash<QString,QString> icons{{"generate","layers"},{"preview","eye"},{"apply","check"},{"solve","play"},{"stop","octagon-x"},{"detach","scissors"}};
        Theme::setRole(button,id=="stop"?"caution":"command",icons.value(id));
        if(id=="apply")button->setEnabled(!seedSweepRunning());
        if(id=="generate") {
            const auto block=Fluid::generateBlock(Fluid::checkRows(design));
            button->setEnabled(block.isEmpty());
            button->setToolTip(block.isEmpty()?QString():"Fix the design checks first: "+block);
        }
        if(id=="stop")button->setEnabled(facts.running);
        connect(button,&QPushButton::clicked,this,[this,id] {
            runDesignAction("design.study_"+id);
        });
    };
    header(QString::fromUtf8("1 · Prepare"));
    auto prepare=new QWidget;auto prepareRow=new FlowLayout(prepare);
    studyButton("generate",prepareRow);studyButton("preview",prepareRow);form->addRow(prepare);
    header(QString::fromUtf8("2 · Run"));
    auto run=new QWidget;auto runRow=new FlowLayout(run);
    studyButton("apply",runRow);studyButton("solve",runRow);studyButton("stop",runRow);form->addRow(run);
    header("Sweep");
    auto mode=new QComboBox;mode->setObjectName("designSweepMode");mode->addItems({"Fill sweep","Critical fill","Parameter grid","Regime map","Limit search","Case queue"});
    mode->setCurrentIndex(property("designSweepMode").toInt());form->addRow("Mode",mode);
    auto critical=criticalFillPanel(*this);form->addRow(critical);critical->setVisible(mode->currentIndex()==1);
    auto map=regimePanel(*this);form->addRow(map);map->setVisible(mode->currentIndex()==3);
    auto limit=limitSearchPanel(*this);form->addRow(limit);limit->setVisible(mode->currentIndex()==4);
    auto queue=caseQueuePanel(*this);form->addRow(queue);queue->setVisible(mode->currentIndex()==5);
    connect(mode,&QComboBox::activated,queue,[mode,queue]{queue->setVisible(mode->currentIndex()==5);});
    connect(mode,&QComboBox::activated,this,[this,mode,critical,map,limit]{limit->setVisible(mode->currentIndex()==4);setProperty("designSweepMode",mode->currentIndex());critical->setVisible(mode->currentIndex()==1);map->setVisible(mode->currentIndex()==3);});

    auto sweep=new QPushButton(Actions::find("design.study_sweep")->title);sweep->setObjectName("designStudySweep");Theme::setRole(sweep,"command","sliders-horizontal");form->addRow(sweep);
    connect(sweep,&QPushButton::clicked,this,[this]{showSweepDialog();});
    sweep->setVisible(mode->currentIndex()==0||mode->currentIndex()==2);connect(mode,&QComboBox::activated,sweep,[mode,sweep]{sweep->setVisible(mode->currentIndex()==0||mode->currentIndex()==2);});
    auto runSweep=new QPushButton(Actions::find("design.study_run_sweep")->title);runSweep->setObjectName("designStudyRunSweep");Theme::setRole(runSweep,"command","play");form->addRow(runSweep);
    runSweep->setEnabled(canRunSweep());runSweep->setToolTip("Apply the configured design before running fluid_sweep() through History. Stop requests safe cancellation.");
    connect(runSweep,&QPushButton::clicked,this,[this]{runFluidSweep();});
    runSweep->setVisible(mode->currentIndex()==0||mode->currentIndex()==2);connect(mode,&QComboBox::activated,runSweep,[mode,runSweep]{runSweep->setVisible(mode->currentIndex()==0||mode->currentIndex()==2);});
    studyButton("detach",nullptr);
    const auto sweepCapability=Actions::availability(*Actions::find("fluid.sweep"),publishedValues(),haveEngineState());
    const QString reason=sweepCapability.state==Actions::Availability::Unknown?QString("Engine capability not yet published"):Fluid::sweepPrerequisite(designFacts());
    auto next=new QLabel(runSweep->isEnabled()?QString():reason);
    next->setObjectName("designStudySweepNextStep");next->setWordWrap(true);
    next->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));
    auto showReason=[mode,next,runSweep]{next->setVisible(mode->currentIndex()<4&&!runSweep->isEnabled()&&!next->text().isEmpty());};
    form->addRow(next);showReason();connect(mode,&QComboBox::activated,next,showReason);
    if(!runSweep->isEnabled()&&!reason.isEmpty())runSweep->setToolTip(reason);
    header("Solver settings");
    // Study settings (design section 5) are part of the document and its Undo.
    auto setting=[&](QString label,QString key,QString value,std::function<bool(Fluid::FluidDesign &,QString)> setter,bool checkbox=false,QString tooltip={}) {
        auto update=[this,key,setter](QString value) {
            auto after=design;
            if(!setter(after,value)) {
                notify("Invalid "+key);
                renderDesignPanels();
                return;
            }
            applyDesignEdit(after,"Edit "+key,designFieldId(design.id,key));
        };
        if(checkbox) {
            auto input=new QCheckBox(label);input->setObjectName(key);input->setChecked(value=="true");
            input->setToolTip(tooltip);
            form->addRow(input);connect(input,&QCheckBox::toggled,this,[update](bool checked){update(checked?"true":"false");});
        } else {
            auto input=new QLineEdit(value);input->setObjectName("design_"+key);form->addRow(label,input);
            Responsive::alignNumericInput(input);
            connect(input,&QLineEdit::editingFinished,this,[input,update]{update(input->text().trimmed());});
        }
    };
    setting("Refinements (0-8)","studyRefinements",QString::number(design.study.refinements),[](auto &d,QString v) {
        bool ok;
        const int n=v.toInt(&ok);
        if(!ok||n<0||n>8)return false;
        d.study.refinements=n;
        return true;
    });
    setting("Iterations per stage","studyIterations",QString::number(design.study.iterations),[](auto &d,QString v) {
        bool ok;
        const int n=v.toInt(&ok);
        if(!ok||n<=0)return false;
        d.study.iterations=n;
        return true;
    });
    setting("Maximum convergence iterations","studyConvergenceIterations",QString::number(design.study.convergenceIterations),[](auto &d,QString v) {
        bool ok=false;const int n=v.toInt(&ok);if(!ok||n<1||n>1000000)return false;
        d.study.convergenceIterations=n;return true;
    });
    // D-284: the solver of the generated fluid_solve.
    auto solver=new QComboBox;solver->setObjectName("studySolver");
    solver->addItem("Newton (solve)","newton");solver->addItem("Gradient (g)","gradient");
    solver->setCurrentIndex(solver->findData(design.study.solver));
    solver->setToolTip("Newton relaxes each mesh level and the final mesh with the engine's solve command, and certifies the result with solve_status. "
        "It falls back to gradient steps where solve fails. Gradient is the earlier schedule. Newton cannot be combined with the three options below; Zero (vane) studies always use their gradient schedule.");
    form->addRow("Solver",solver);
    connect(solver,&QComboBox::activated,this,[this,solver](int index) {
        auto after=design;after.study.solver=solver->itemData(index).toString();
        if(const auto why=Fluid::solverConflict(after.study);!why.isEmpty()){notify(why);renderDesignPanels();return;}
        applyDesignEdit(after,"Edit studySolver",designFieldId(design.id,"studySolver"));
    });
    setting("Conjugate-gradient approach","studyConjugateGradient",design.study.conjugateGradient?"true":"false",[](auto &d,QString v){if(v=="true"&&(d.study.hessianInterleave||d.study.fixedScaleWindow||d.study.solver=="newton"))return false;d.study.conjugateGradient=v=="true";return true;},true,
        "Default off. Approach with conjugate gradients, then use plain gradient for final 40 steps and the unchanged convergence loop. Unavailable for cylinder/box tank contacts, films and Zero (vane) studies; not proof of equilibrium. Cannot be combined with the Newton solver, Hessian interleaving or fixed-scale window.");
    setting("Hessian interleaving (experimental)","studyHessianInterleave",design.study.hessianInterleave?"true":"false",[](auto &d,QString v){if(v=="true"&&(d.study.conjugateGradient||d.study.fixedScaleWindow||d.study.solver=="newton"))return false;d.study.hessianInterleave=v=="true";return true;},true,
        "Default off. Experimental, not scientifically qualified. Only one fixed-volume spherical gas feature and one spherical DomedTank wall (zero length, both dome aspects 1), without explicit nonspherical seeds, other active geometry, a variable wall offset or a sweep. Adds ten cycles of four plain-gradient steps and one Hessian seek with maximum scale 1 after the existing approach. Final 40 steps and convergence remain plain with unchanged tolerance and limit. Cannot be combined with the Newton solver, conjugate gradients or fixed-scale window; not proof of equilibrium.");
    setting("Fixed-scale window (experimental)","studyFixedScaleWindow",design.study.fixedScaleWindow?"true":"false",[](auto &d,QString v){if(v=="true"&&(d.study.conjugateGradient||d.study.hessianInterleave||d.study.solver=="newton"))return false;d.study.fixedScaleWindow=v=="true";return true;},true,
        "Default off. Experimental, not scientifically qualified. Only one fixed-volume spherical gas feature and one spherical zero-length DomedTank wall with dome aspects 1, without other active geometry, explicit seeds, a variable offset or sweep. Fixes scale 0.001 before final 40 plain-gradient steps, then requires the full rolling 11-energy range to meet the existing tolerance within the existing final step cap. Cannot combine with the Newton solver, conjugate gradients or Hessian interleaving. Not proof of equilibrium.");
    setting("Convergence tolerance","studyTolerance",design.study.tolerance,[](auto &d,QString v) {
        bool ok;
        const double t=v.toDouble(&ok);
        if(!ok||!(t>0))return false;
        d.study.tolerance=v;
        return true;
    });

}
