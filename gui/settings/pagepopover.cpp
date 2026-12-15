// gui/settings/pagepopover.cpp: D-275 Task 23, a page's settings beside its gear.
#include "settings/pagepopover.h"
#include "settings/settingsstore.h"
#include "motion.h"
#include <QCursor>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

namespace Settings {

PagePopover::PagePopover(const QString &page,const PopoverHooks &given,QWidget *parent)
    : QFrame(parent,Qt::Popup|Qt::FramelessWindowHint),pageName(page),hooks(given)
{
    setObjectName("pageSettingsPopover");
    setProperty("settingsPage",page);
    setAttribute(Qt::WA_DeleteOnClose);
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setAccessibleName(page.section(QStringLiteral(" › "),-1)+" settings");

    auto layout=new QVBoxLayout(this);
    layout->setContentsMargins(8,8,8,6);
    layout->setSpacing(4);
    auto heading=new QLabel(accessibleName(),this);
    heading->setObjectName("pageSettingsTitle");
    QFont font=heading->font();font.setBold(true);heading->setFont(font);
    layout->addWidget(heading);

    auto body=new QWidget;
    auto rowsLayout=new QVBoxLayout(body);
    rowsLayout->setContentsMargins(0,0,0,0);
    rowsLayout->setSpacing(2);
    for(const auto *spec : onPage(page)) {
        auto row=new SettingRow(*spec,hooks.store,body);
        if(spec->scope==Scope::Engine) {
            if(hooks.engineNote) row->setEngineNote(hooks.engineNote);
            if(hooks.engineState) row->setEngineState(hooks.engineState);
        }
        if(hooks.actions.contains(spec->key)) {
            const auto action=hooks.actions.value(spec->key);
            row->setAction(action.first,[this,run=action.second] { close(); if(run) run(); });
        }
        list.append(row);
        rowsLayout->addWidget(row);
    }
    if(list.isEmpty()) {
        auto none=new QLabel("No settings on this page.",body);
        none->setObjectName("pageSettingsEmpty");
        rowsLayout->addWidget(none);
    }
    rowsLayout->addStretch();
    auto scroll=new QScrollArea(this);
    scroll->setObjectName("pageSettingsScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(body);
    layout->addWidget(scroll,1);

    auto footer=new QHBoxLayout;
    footer->addStretch();
    allLink=new QToolButton(this);
    allLink->setObjectName("pageSettingsAll");
    allLink->setText(QStringLiteral("All settings ›"));
    allLink->setAccessibleName("All settings");
    allLink->setToolTip("Open the Settings window at this page's category");
    allLink->setAutoRaise(true);
    allLink->setCursor(Qt::PointingHandCursor);
    connect(allLink,&QToolButton::clicked,this,[this] {
        const QString category=firstCategory();
        auto open=hooks.openAll;
        close();
        if(open) open(category);
    });
    footer->addWidget(allLink);
    layout->addLayout(footer);

    // Rows wider than the popover would hide their reset button.
    const int wide=420;
    body->setMinimumWidth(wide-24);
    setMinimumWidth(wide);
}

SettingRow *PagePopover::row(const QString &key) const
{
    for(auto *r : list) if(r->spec().key==key) return r;
    return nullptr;
}

QString PagePopover::firstCategory() const
{
    return list.isEmpty()?QString():list.first()->spec().category;
}

void PagePopover::refresh()
{
    for(auto *r : std::as_const(list)) r->refresh();
}

void PagePopover::popup(QWidget *anchor)
{
    refresh();
    adjustSize();
    QScreen *screen=anchor?anchor->screen():QGuiApplication::primaryScreen();
    const QRect area=screen?screen->availableGeometry():QRect(0,0,1600,1000);
    // Room for every row up to two thirds of the screen; the rest scrolls.
    const int height=qMin(sizeHint().height()+list.size()*4,area.height()*2/3);
    resize(qMax(width(),minimumWidth()),qMax(height,120));
    QPoint at=anchor?anchor->mapToGlobal(QPoint(anchor->width()-width(),anchor->height())):QCursor::pos();
    // Kept on the anchor's screen; an anchor off every screen (a minimized
    // verification window) keeps its own position so routes stay off-desktop.
    if(anchor && area.intersects(QRect(anchor->mapToGlobal(QPoint()),anchor->size()))) {
        at.setX(qBound(area.left(),at.x(),area.right()-width()));
        if(at.y()+this->height()>area.bottom())
            at.setY(qMax(area.top(),anchor->mapToGlobal(QPoint()).y()-this->height()));
    }
    move(at);
    setWindowOpacity(0);
    show();
    Motion::animate(this,"opacity",0.0,1.0,Motion::duration(Motion::Fast),Motion::out(),
                    [this](const QVariant &v) { setWindowOpacity(v.toDouble()); });
    if(!list.isEmpty() && list.first()->control()) list.first()->control()->setFocus(Qt::PopupFocusReason);
}

} // namespace Settings
