#include "viewporthud.h"
#include "appsettings.h"
#include "viewport.h"
#include "theme.h"
#include "actions.h"
#include "shell.h"
#include <QAction>
#include <QActionGroup>
#include "settings/settingbinding.h"
#include "settings/settingsstore.h"
#include <QMenu>
#include <QToolButton>
#include <QHBoxLayout>
#include <QPainter>
#include <QSettings>
#include <QTimer>

ViewportHud::ViewportHud(Viewport *parent) : QWidget(parent), viewport(parent)
{
    setObjectName("viewportHud");setAccessibleName("Viewport controls");
    auto row=new QHBoxLayout(this);row->setSizeConstraint(QLayout::SetNoConstraint);row->setContentsMargins(6,4,6,4);row->setSpacing(2);
    hide();
}

QToolButton *ViewportHud::button(QAction *action,const QString &icon)
{
    Theme::themed(action,icon);
    const auto title=action->text().remove('&');
    action->setToolTip(title+(action->shortcut().isEmpty()?" (View menu)":" ("+action->shortcut().toString()+")"));
    auto control=new QToolButton(this);control->setDefaultAction(action);
    control->setToolButtonStyle(Qt::ToolButtonIconOnly);control->setAccessibleName(title);
    control->setObjectName("hud_"+action->objectName());
    if(action->menu())control->setPopupMode(QToolButton::InstantPopup);
    const QHash<QString,QString> navigation={{"viewport.home","home"},{"fitViewAction","fit"},
        {"viewport.selection","zoom_selection"},{"viewport.perspective","perspective"}};
    if(navigation.contains(action->objectName())) {
        const auto command=navigation.value(action->objectName());
        connect(action,&QAction::triggered,this,[this,command]{if(triggered)triggered(command);});
    }
    if(groupNext){control->setProperty("hudGroupStart",true);static_cast<QBoxLayout *>(layout())->addSpacing(GroupGap);groupNext=false;}
    layout()->addWidget(control);controls<<control;return control;
}

// Critique F5: a group boundary before the next control. The divider is
// painted in the gap, so hidden trailing controls leave no stray line.
void ViewportHud::group()
{
    groupNext=true;
}

void ViewportHud::populate(QMenu *view,QToolButton *section,Shell &shell)
{
    if(collapse)return;
    auto action=[&](const QString &id,const QString &title,const QString &icon) {
        auto a=new QAction(title,viewport);a->setObjectName(id);a->setProperty("navigationId",id);
        const auto spec=Actions::find(id);const auto resource=spec&&!spec->icon.isEmpty()?spec->icon:icon;
        Theme::themed(a,resource);view->addAction(a);return a;
    };
    button(viewport->navigationActions[7],"house");
    for(auto a:view->actions())if(a->objectName()=="fitViewAction")button(a,"maximize");
    button(viewport->navigationActions[9],"focus");
    group();   // view: Home, Fit, Focus | camera: standard views, perspective
    for(auto a:view->actions())if(a->menu() && a->text()=="Standard views")
        button(a,"view-cube")->setObjectName("hud_viewport.standard_views");   // FIX-016: the menu action has no name
    button(viewport->navigationActions[8],"camera");
    group();   // appearance: style, lighting, layers
    // D-275 Task 10: style, lighting and the flags are bound to the Window
    // keys; Shell::applySetting moves them into the viewport.
    auto &store=*shell.settingsStore;
    collapsed=store.value("viewport/hudCollapsed").toBool();   // D-275 Task 11; defaults while verifying
    auto styles=view->addMenu("Visual style");
    styles->setObjectName("visualStyleMenu");
    const QStringList styleTitles={"Engine display","Shaded","Shaded with edges","Wireframe","Hidden line"};
    auto styleGroup=new QActionGroup(styles);
    for(int i=0;i<5;++i) {
        auto a=action("viewport.style_"+QString::number(i),styleTitles[i],"eye");
        view->removeAction(a);styles->addAction(a);a->setCheckable(true);a->setData(styleName(ViewPresentation::Style(i)));styleGroup->addAction(a);
        connect(a,&QAction::triggered,this,[this,i]{if(triggered)triggered("style:"+styleName(ViewPresentation::Style(i)));});
    }
    Settings::bind(styleGroup,"viewport/style",store);
    button(styles->menuAction(),"eye")->setObjectName("hud_viewport.visual_style");
    auto lights=view->addMenu("Lighting");
    lights->setObjectName("lightingMenu");
    auto lightGroup=new QActionGroup(lights);
    for(int i=0;i<2;++i) {
        auto a=action("viewport.lighting_"+QString::number(i),i?"Legacy":"Studio","sun");
        view->removeAction(a);lights->addAction(a);a->setCheckable(true);a->setData(i?"legacy":"studio");lightGroup->addAction(a);
        connect(a,&QAction::triggered,this,[this,i]{if(triggered)triggered(i?"lighting:Legacy":"lighting:Studio");});
    }
    Settings::bind(lightGroup,"viewport/lighting",store);
    button(lights->menuAction(),"lamp")->setObjectName("hud_viewport.lighting");
    for(auto a:view->actions())if(a->objectName()=="action_display.constraints")
        button(a,"layers");
    group();   // section and overlays: section, X-ray, grid, display options
    // Reuse the VP4 action and options, including the route's stable object name.
    section->setParent(this);
    section->setProperty("hudGroupStart",true);static_cast<QBoxLayout *>(layout())->addSpacing(GroupGap);groupNext=false;
    layout()->addWidget(section);controls<<section;
    section->setToolButtonStyle(Qt::ToolButtonIconOnly);
    // The user's change request: the section options open like every other
    // HUD menu (the small corner caret), not from a separate arrow box. A
    // click still toggles the plane; press and hold, or right-click, opens
    // the X / Y / Z / Align / Flip choices.
    section->setPopupMode(QToolButton::DelayedPopup);
    section->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(section,&QWidget::customContextMenuRequested,section,[section](const QPoint &at) {
        if(section->menu())section->menu()->popup(section->mapToGlobal(at));
    });
    Theme::themed(section->defaultAction(),"scissors");
    connect(section->defaultAction(),&QAction::triggered,this,[this]{if(triggered)triggered("section");});
    auto options=view->addMenu("Display options");
    options->setObjectName("displayOptionsMenu");
    const QStringList keys={"xray","grid","edgeClasses","vertexMarkers","orientationTint"};
    const QStringList ids={"xray","grid","edges","vertices","tint"},titles={"X-ray","Ground grid","Edge classes","Vertex markers","Orientation tint"},icons={"ghost","grid-3x3","grid-2x2","circle-dot","eye"};
    for(int i=0;i<keys.size();++i) {
        auto a=action("viewport."+ids[i],titles[i],icons[i]);a->setCheckable(true);
        if(i<2)button(a,icons[i]);else {view->removeAction(a);options->addAction(a);}
        Settings::bind(a,"viewport/"+keys[i],store);
        // The same action as Evolve's toolbar button, beside the other overlays.
        if(i==1)for(auto field:view->actions())if(field->objectName()=="actionAccelerationField")button(field,"ev-gravity");
        const auto command=ids[i];connect(a,&QAction::triggered,this,[this,command]{if(triggered)triggered(command);});
    }
    auto shrink=action("viewport.shrink","Element shrink (0.15)","box");shrink->setCheckable(true);view->removeAction(shrink);options->addAction(shrink);
    connect(shrink,&QAction::triggered,this,[s=&store](bool on){s->setValue("viewport/shrink",on?.15:0.0,"page");});
    connect(shrink,&QAction::triggered,this,[this]{if(triggered)triggered("shrink");});
    button(options->menuAction(),"layers-2")->setObjectName("hud_viewport.display_options");
    group();   // collapse
    view->addSeparator();
    auto copy=action("viewport.copy_image","Copy viewport image","copy");
    connect(copy,&QAction::triggered,&shell,&Shell::copyViewportImage);
    auto shot=action("viewport.screenshot","Save viewport image...","image");
    viewport->addAction(shot);   // the coach can ring the viewport for this menu action
    connect(shot,&QAction::triggered,&shell,&Shell::chooseViewportImagePath);
    view->addSeparator();
    collapseAction=action("viewport.collapse","Collapse viewport controls","chevron-down");collapseAction->setCheckable(true);
    collapse=button(collapseAction,"chevron-down");controls.removeOne(collapse);
    connect(collapseAction,&QAction::triggered,this,[this,s=&store](bool on){
        setCollapsed(on);
        // D-275 Task 11: the store owns the key; applySetting re-applies the same value.
        if(s->value("viewport/hudCollapsed").toBool()!=on)s->setValue("viewport/hudCollapsed",on,"page");
        if(triggered)triggered("collapse");
    });
}

void ViewportHud::setCollapsed(bool on)
{
    if(!collapse)return;
    collapsed=on;
    sync(viewport->presentation,viewport->presentsModel(),viewport->snapshot().spaceDimension,false);
    if(designLayout&&layoutRequested)layoutRequested();
}

void ViewportHud::sync(const ViewPresentation &p,bool hasModel,int dimension,bool sectionAvailable)
{
    Q_UNUSED(dimension);Q_UNUSED(sectionAvailable); // navigation and VP4 own their refusal reasons
    setVisible(hasModel && (!viewport->sketchController||designLayout) && collapse);
    if(!collapse)return;
    for(auto b:controls)b->setVisible(!collapsed&&!designCompact);
    collapseAction->setChecked(collapsed||designCompact);
    const QString title=(collapsed||designCompact)?"Expand viewport controls":"Collapse viewport controls";
    collapseAction->setText(title);collapseAction->setToolTip(title+" (View menu)");collapse->setAccessibleName(title);
    // The flags are bound to the store (Task 10); only shrink is a manual check.
    const QList<QPair<QString,bool>> flags={{"shrink",p.shrink>0}};
    for(const auto &f:flags)if(auto a=viewport->findChild<QAction *>("viewport."+f.first))a->setChecked(f.second);
    if(size()!=sizeHint())reposition();
    else applyArrival();
}

QSize ViewportHud::expandedSizeHint() const
{
    if(collapsed||!collapse)return sizeHint();
    const auto margins=layout()->contentsMargins();
    int width=margins.left()+margins.right(),height=0;
    auto buttons=controls;buttons.append(collapse);
    for(auto button:buttons) {
        const auto hint=button->sizeHint().expandedTo(button->minimumSize()).boundedTo(button->maximumSize());
        width+=hint.width();height=qMax(height,hint.height());
    }
    width+=qMax(0,int(buttons.size())-1)*layout()->spacing();
    for(auto button:buttons)if(button->property("hudGroupStart").toBool())width+=GroupGap+layout()->spacing();
    return QSize(width,height+margins.top()+margins.bottom());
}

void ViewportHud::setDesignCompact(bool compact)
{
    if(designCompact==compact)return;
    designCompact=compact;
    sync(viewport->presentation,viewport->presentsModel(),viewport->snapshot().spaceDimension,false);
}

void ViewportHud::reposition()
{
    if(designLayout&&layoutRequested){layoutRequested();return;}
    // QA-005: a narrow viewport hides the trailing controls that do not fit, so
    // the collapse button stays on screen; every hidden one is also in the View menu.
    if(collapse&&!collapsed&&!designCompact) {
        const int room=viewport->width()-24;int width=expandedSizeHint().width();
        for(int i=int(controls.size())-1;i>=0;--i) {
            const bool fits=width<=room||i==0;
            controls[i]->setVisible(fits);
            if(!fits)width-=controls[i]->sizeHint().expandedTo(controls[i]->minimumSize()).width()+layout()->spacing()+
                            (controls[i]->property("hudGroupStart").toBool()?GroupGap+layout()->spacing():0);
        }
    }
    if(layout())layout()->activate();
    adjustSize();
    resting=QPoint(qMax(0,(viewport->width()-width())/2),qMax(0,viewport->height()-height()-12-bottomInset));
    applyArrival();
}

void ViewportHud::applyArrival()
{
    if(designLayout) return;
    const QPoint at=resting+viewport->barShift()+QPoint(0,qRound(viewport->barDrop()*(height()+12+bottomInset)));
    if(pos()!=at) move(at);
}

void ViewportHud::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // Design skips hidden overlays when it places them, so a HUD shown again
    // (or whose viewport is shown again) after the viewport changed size kept
    // a stale full width: 439 px in a 347 px viewport at 1024x640 and 150%.
    // Deferred: the show may happen inside a Design layout pass.
    QTimer::singleShot(0,this,[this]{if(designLayout&&layoutRequested&&isVisible())layoutRequested();});
}

void ViewportHud::paintEvent(QPaintEvent *)
{
    QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);
    auto background=Theme::tokens(Theme::current()).raised;background.setAlphaF(.85);
    painter.setPen(Qt::NoPen);painter.setBrush(background);painter.drawRoundedRect(rect(),8,8);
    // Critique F5: hairline dividers between the control groups.
    auto line=Theme::tokens(Theme::current()).border;
    painter.setRenderHint(QPainter::Antialiasing,false);
    painter.setPen(line);
    auto buttons=controls;if(collapse)buttons.append(collapse);
    for(auto b:buttons) {
        if(!b->isVisible() || !b->property("hudGroupStart").toBool()) continue;
        const int x=b->geometry().left()-(GroupGap+layout()->spacing())/2-1;
        painter.drawLine(x,b->geometry().top()+6,x,b->geometry().bottom()-6);
    }
}
