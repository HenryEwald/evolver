#include "docktitle.h"
#include "theme.h"
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QAction>
#include <QHash>
#include <QTimer>
#include <QResizeEvent>

DockTitle::DockTitle(QDockWidget *dock,const QString &icon) : QWidget(dock)
{
    setObjectName("dockTitle");
    row=new QHBoxLayout(this);row->setContentsMargins(6,2,2,2);row->setSpacing(4);
    caption=new QWidget(this);
    auto heading=new QHBoxLayout(caption);
    heading->setContentsMargins(0,0,0,0);
    auto picture=new QLabel(caption);picture->setProperty("themeIcon",icon);
    picture->setPixmap(Theme::icon(icon).pixmap(16,16));picture->setAttribute(Qt::WA_TransparentForMouseEvents);
    heading->addWidget(picture);
    auto label=new QLabel(dock->toolTip(),caption);label->setObjectName(dock->objectName()+"Caption");
    label->setMinimumWidth(0);label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);label->setToolTip(dock->toolTip());
    caption->setAttribute(Qt::WA_TransparentForMouseEvents);heading->addWidget(label,1);
    row->addWidget(caption,1);
    for(bool floating:{true,false}) {
        auto a=new QAction(floating?"Float panel":"Close panel",this);
        Theme::themed(a,floating?"copy":"x");
        a->setToolTip(a->text());
        auto b=addControl(a,floating?"dockFloat":"dockClose");
        if(floating) {
            floatButton=b;
            connect(dock,&QDockWidget::topLevelChanged,a,[a,b](bool detached) {
                a->setText(detached?"Dock back":"Float panel");
                a->setToolTip(a->text());
                b->setAccessibleName(a->text());
            });
        } else closeButton=b;
        connect(a,&QAction::triggered,dock,[dock,floating]{
            if(!floating){dock->close();return;}
            const bool docking=dock->isFloating();
            dock->setFloating(!docking);
            // D-244: a panel docked back into a tab group comes back as the
            // current tab, not hidden behind the panel that was shown while
            // it floated.
            if(docking)QTimer::singleShot(0,dock,[dock]{if(!dock->isFloating()&&dock->isVisible())dock->raise();});
        });
    }
}

QToolButton *DockTitle::addControl(QAction *action,const QString &name)
{
    auto button=new QToolButton(this);
    button->setObjectName(name);
    button->setDefaultAction(action);
    button->setAccessibleName(action->text());
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::TabFocus);
    row->addWidget(button);
    return button;
}

QToolButton *DockTitle::addSettingsButton(const QString &page)
{
    auto dock=qobject_cast<QDockWidget *>(parentWidget());
    const QString name="dockSettings_"+(dock?dock->objectName():QString());
    if(auto *existing=findChild<QToolButton *>(name,Qt::FindDirectChildrenOnly)) return existing;
    auto a=new QAction(QString("%1 settings").arg(dock?dock->windowTitle():QString("Page")),this);
    Theme::themed(a,"settings-2");
    a->setToolTip(a->text());
    auto button=addControl(a,name);
    button->setProperty("settingsPage",page);
    // The gear sits before Float and Close, as in the plan's sketch.
    row->removeWidget(button);
    row->insertWidget(row->indexOf(floatButton),button);
    connect(a,&QAction::triggered,button,[button,page] { if(settingsOpener) settingsOpener(button,page); });
    return button;
}

void DockTitle::setLeadingWidget(QWidget *widget)
{
    if(leading==widget) return;
    if(leading) row->removeWidget(leading);
    leading=widget;
    if(leading) row->insertWidget(0,leading,1);
    syncTitle();
}

void DockTitle::setCompact(bool shown)
{
    compact=shown;
    syncTitle();
}

void DockTitle::syncTitle()
{
    caption->setVisible(!compact && !leading);
    floatButton->setVisible(!compact && !tight);
    closeButton->setVisible(!compact && !tight);
}

void DockTitle::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // The name (caption or leading switch) plus every control at full size.
    int need=row->contentsMargins().left()+row->contentsMargins().right();
    if(leading) need+=leading->sizeHint().width()+row->spacing();
    else for(auto label:caption->findChildren<QLabel *>())
        need+=(label->text().isEmpty()?16:label->fontMetrics().horizontalAdvance(label->text()))+row->spacing();
    // Every control at full size, shown or not, so the test does not flicker.
    for(auto b:findChildren<QToolButton *>(QString(),Qt::FindDirectChildrenOnly))
        need+=b->sizeHint().width()+row->spacing();
    const bool next=width()<need;
    if(next!=tight) { tight=next; syncTitle(); }
}

void DockTitle::install(QDockWidget *dock)
{
    if(dynamic_cast<DockTitle *>(dock->titleBarWidget()))return;
    const QHash<QString,QString> names={{"model","Tree"},{"advancedAnalysis","Analysis"},{"author","Author"},
        {"declarations","Constraints"},{"expressions","Expressions"},{"quantities","Quantities"},
        {"modelSettings","Settings"},{"program","Program"},{"console","Console"}};
    const QHash<QString,QString> icons={{"model","list-tree"},{"modelPanel","box"},{"inspector","info"},
        {"console","terminal"},{"history","history"},{"author","pen-line"},{"declarations","pin"},
        {"expressions","settings-2"},{"quantities","droplets"},{"modelSettings","sliders-horizontal"},
        {"program","play"},{"designBrowser","list-tree"},{"designProperties","settings-2"},
        {"designFluidDock","ev-fluids"},{"designMeshDock","ev-mesh"},
        {"designStudyDock","ev-run"},{"designResultsDock","ev-results"},
        {"mesh","ev-mesh"},{"displayPanel","eye"},{"files","folder-open"},{"checkpoints","save"},{"makerDock","pencil"},
        {"selection","target"},{"evolution","step-forward"},{"advancedAnalysis","search"},{"source","terminal"}};
    dock->setToolTip(dock->windowTitle());
    if(names.contains(dock->objectName()))dock->setWindowTitle(names.value(dock->objectName()));
    const auto icon=icons.value(dock->objectName(),"box");
    dock->setProperty("themeIcon",icon);dock->setWindowIcon(Theme::icon(icon));
    auto old=dock->titleBarWidget();dock->setTitleBarWidget(new DockTitle(dock,icon));
    if(old)old->deleteLater();
}
