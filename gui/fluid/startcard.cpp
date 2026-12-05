#include "theme.h"
#include "startcard.h"
#include "../shell.h"
#include "../theme.h"
#include "templates.h"
#include <QApplication>
#include <QEvent>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

StartCard::StartCard(QWidget *parent, Shell *owner) : QFrame(parent), shell(owner)
{
    setObjectName("designStartCard");setMaximumWidth(360);
    auto layout=new QVBoxLayout(this);layout->setContentsMargins(16,16,16,16);layout->setSpacing(8);
    auto title=new QLabel("Start a design");title->setObjectName("designStartTitle");
    auto titleFont=title->font();titleFont.setBold(true);titleFont.setPointSize(titleFont.pointSize()+2);title->setFont(titleFont);
    layout->addWidget(title);
    auto action=[&](const QString &name,const QString &caption,const QString &description,const QString &id,const QString &icon) {
        auto button=new QPushButton(caption);button->setObjectName(name);
        // D-253: the card's first choice is its one filled action; the others are list rows.
        if(name=="designStartSketch")Theme::setRole(button,"primary",icon);else Theme::setListRow(button,icon);
        button->setSizePolicy(QSizePolicy::Expanding,button->sizePolicy().verticalPolicy());
        layout->addWidget(button);
        auto note=new QLabel(description);note->setProperty("startDescription",true);note->setToolTip(description);
        note->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(note);descriptions<<note;
        connect(button,&QPushButton::clicked,this,[this,id] {shell->runDesignAction(id);shell->layoutDesignOverlays();});
    };
    action("designStartSketch","Sketch on a plane","Draw a profile on an origin or construction plane.","design.sketch_new","ev-sketch");
    // Ribbon exposes no public CREATE-menu route; use the brief's solid fallback.
    action("designStartSolid","Create a solid","Start with a domed tank and edit its dimensions.","design.create_domed_tank","ev-tank-domed");
    action("designStartTemplate","Start from a template",QString("Sessile drop, tanks and vanes: %1 templates.").arg(Fluid::templateLibrary().size()),"design.new_template","ev-library");
    auto dismiss=new QPushButton("Dismiss");dismiss->setObjectName("designStartDismiss");Theme::setRole(dismiss,"help","x");
    layout->addWidget(dismiss,0,Qt::AlignHCenter);
    connect(dismiss,&QPushButton::clicked,this,[this] {sessionDismissed=true;hide();shell->layoutDesignOverlays();});
    refreshTheme();qApp->installEventFilter(this);hide();
}

QSize StartCard::sizeHint() const {return QSize(360,QFrame::sizeHint().height());}

int StartCard::descriptionHeight() const
{
    int height=0;
    for(auto note:descriptions)height+=note->sizeHint().height()+layout()->spacing();
    return height;
}

void StartCard::setCompact(bool on)
{
    if(compactForm==on)return;
    compactForm=on;
    for(auto note:descriptions)note->setVisible(!on);
    layout()->activate();
}

QSize StartCard::formSizeHint(bool compactSize) const
{
    QSize size=sizeHint();
    if(compactSize!=compactForm)size.rheight()+=compactSize?-descriptionHeight():descriptionHeight();
    return size;
}

int StartCard::formMinimumHeight(bool compactSize) const
{
    const int height=minimumSizeHint().height();
    return compactSize==compactForm?height:height+(compactSize?-descriptionHeight():descriptionHeight());
}

void StartCard::refreshTheme()
{
    const auto &tokens=Theme::tokens(Theme::current());auto fill=tokens.raised;fill.setAlphaF(.94);
    const auto css=QString("QFrame#designStartCard { background: %1; border-radius: 8px; } QLabel[startDescription=\"true\"] { color: %2; }")
        .arg(fill.name(QColor::HexArgb),tokens.mutedText.name());
    if(styleSheet()!=css)setStyleSheet(css);
}

void StartCard::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    if(event->type()==QEvent::PaletteChange)refreshTheme();
}

bool StartCard::eventFilter(QObject *object,QEvent *event)
{
    if((event->type()==QEvent::Show||event->type()==QEvent::Hide)&&
       (object->objectName()=="sketchPlaneChooser"||object->objectName()=="commandDialog"))
        QTimer::singleShot(0,this,[this]{shell->layoutDesignOverlays();});
    return false;
}
