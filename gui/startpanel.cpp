// gui/startpanel.cpp
// D-310: what Evolve shows with no model: one card with a drawing of a cube
// relaxing to a sphere, the two main choices, a line of links and three
// example models.
#include "shell.h"
#include "engine.h"
#include "help/controllocator.h"
#include "install.h"
#include "theme.h"
#include "tutorial/cardstyle.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVector3D>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {
using Tutorial::CardStyle::mix;
using Tutorial::CardStyle::rgba;
using Tutorial::CardStyle::withAlpha;
constexpr double Pi=3.14159265358979323846;

QColor accentColor() { return qApp->palette().color(QPalette::Highlight); }

struct Triangle { QVector3D a,b,c; };
using Mesh=QVector<Triangle>;

// A grid of points as triangles, the way the engine meshes a surface.
Mesh grid(int rows,int columns,const std::function<QVector3D(double,double)> &at)
{
    Mesh mesh;
    for(int i=0;i<rows;++i) for(int j=0;j<columns;++j) {
        const double u0=double(i)/rows,u1=double(i+1)/rows,v0=double(j)/columns,v1=double(j+1)/columns;
        const auto p=at(u0,v0),q=at(u1,v0),r=at(u1,v1),s=at(u0,v1);
        if((i+j)%2) mesh<<Triangle{p,q,r}<<Triangle{p,r,s};
        else mesh<<Triangle{p,q,s}<<Triangle{q,r,s};
    }
    return mesh;
}

// A unit-volume cube moved a fraction t of the way to the unit-volume sphere.
Mesh relaxedCube(double t)
{
    const double radius=std::cbrt(3/(4*Pi));
    Mesh mesh;
    for(int face=0;face<6;++face)
        mesh+=grid(4,4,[=](double u,double v) {
            const float a=float(u-0.5),b=float(v-0.5),c=face%2?0.5f:-0.5f;
            const QVector3D p=face/2==0?QVector3D(c,a,b):face/2==1?QVector3D(a,c,b):QVector3D(a,b,c);
            return p*float(1-t)+p.normalized()*float(radius*t);
        });
    return mesh;
}

// A surface of revolution: radius and height along u, with the axis moved by
// `shift` from bottom to top.
Mesh revolved(const std::function<double(double)> &radius,double low,double high,double shift=0)
{
    return grid(6,18,[=](double u,double v) {
        const double r=radius(u),a=2*Pi*v;
        return QVector3D(float(r*std::cos(a)),float(r*std::sin(a)+shift*(u-0.5)),float(low+(high-low)*u));
    });
}

Mesh catenoid() { return revolved([](double u) { return 0.35*std::cosh((u-0.5)*2.2); },-0.38,0.38); }
Mesh drop()
{
    return grid(6,18,[](double u,double v) {
        const double tilt=u*Pi/2,a=2*Pi*v;
        return QVector3D(float(0.62*std::cos(tilt)*std::cos(a)),float(0.62*std::cos(tilt)*std::sin(a)),float(0.6*std::sin(tilt)-0.25));
    });
}
Mesh column() { return revolved([](double u) { return 0.44-0.13*std::sin(Pi*u); },-0.42,0.42,0.3); }

// Draws a mesh at `centre`, `scale` px to a unit, far triangles first.
void paintMesh(QPainter &p,const Mesh &mesh,const QPointF &centre,double scale,bool base)
{
    const auto &t=Theme::tokens(Theme::current());
    const QColor accent=accentColor();
    const bool dark=t.window.lightness()<128;
    const QColor shade=mix(accent,dark?QColor(8,14,28):QColor(20,36,70),dark?0.62:0.42);
    const QColor light=mix(accent,QColor(Qt::white),dark?0.5:0.72);
    const double turn=0.62,tip=0.44;
    const auto view=[&](const QVector3D &q) {
        const double x=q.x()*std::cos(turn)-q.y()*std::sin(turn),y=q.x()*std::sin(turn)+q.y()*std::cos(turn);
        return QVector3D(float(x),float(q.z()*std::cos(tip)+y*std::sin(tip)),float(y*std::cos(tip)-q.z()*std::sin(tip)));
    };
    const auto at=[&](const QVector3D &q) { return QPointF(centre.x()+q.x()*scale,centre.y()-q.y()*scale); };
    if(base) {   // the table under a drop
        QPolygonF table;
        for(const auto &q:{QVector3D(-0.85f,-0.85f,-0.25f),QVector3D(0.85f,-0.85f,-0.25f),QVector3D(0.85f,0.85f,-0.25f),QVector3D(-0.85f,0.85f,-0.25f)})
            table<<at(view(q));
        p.setPen(QPen(withAlpha(t.mutedText,0.5),1));
        p.setBrush(withAlpha(t.mutedText,0.14));
        p.drawPolygon(table);
    }
    struct Drawn { QPointF a,b,c; double depth,tone; };
    QVector<Drawn> drawn;
    drawn.reserve(mesh.size());
    const QVector3D lamp=QVector3D(-0.45f,0.75f,-0.65f).normalized();
    for(const auto &m:mesh) {
        const auto a=view(m.a),b=view(m.b),c=view(m.c);
        auto normal=QVector3D::crossProduct(b-a,c-a).normalized();
        if(normal.z()>0) normal=-normal;   // both sides are lit toward the eye
        drawn<<Drawn{at(a),at(b),at(c),(a.z()+b.z()+c.z())/3.0,0.16+0.84*qMax(0.0f,QVector3D::dotProduct(normal,lamp))};
    }
    std::stable_sort(drawn.begin(),drawn.end(),[](const Drawn &a,const Drawn &b) { return a.depth>b.depth; });
    for(const auto &d:drawn) {
        const QColor fill=mix(shade,light,d.tone);
        p.setBrush(fill);
        p.setPen(QPen(mix(fill,shade,0.55),0.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolygon(QPolygonF({d.a,d.b,d.c}));
    }
}

// The cube at four moments of an evolution, joined by arrows.
class EvolutionArt : public QWidget
{
public:
    explicit EvolutionArt(QWidget *parent) : QWidget(parent)
    {
        setObjectName("evolveStartArt");
        setFixedHeight(112);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAccessibleName("A cube evolving into a sphere of the same volume");
        for(double t:{0.0,0.35,0.7,1.0}) stages<<relaxedCube(t);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double cell=double(width())/stages.size();
        const double scale=qMin(height()/1.62,cell/1.72);
        for(int i=0;i<stages.size();++i) {
            const QPointF centre(cell*(i+0.5),height()/2.0);
            paintMesh(p,stages[i],centre,scale,false);
            if(!i) continue;
            const double x=cell*i,y=centre.y();
            p.setPen(QPen(withAlpha(Theme::tokens(Theme::current()).mutedText,0.9),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawLine(QPointF(x-7,y),QPointF(x+7,y));
            p.drawLine(QPointF(x+3,y-4),QPointF(x+7,y));
            p.drawLine(QPointF(x+3,y+4),QPointF(x+7,y));
        }
    }
private:
    QVector<Mesh> stages;
};

// A sample model: a small picture of its surface over a name and what it is.
class ExampleTile : public QPushButton
{
public:
    ExampleTile(const QString &name,const QString &title,const QString &detail,Mesh surface,double zoom,bool onTable,QWidget *parent)
        : QPushButton(parent),heading(title),line(detail),mesh(std::move(surface)),scale(zoom),base(onTable)
    {
        setObjectName(name);
        setAccessibleName(title);
        setAccessibleDescription(detail);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setFixedHeight(66+2*fontMetrics().height()+14);
    }
    QSize sizeHint() const override { return {120,height()}; }
    QSize minimumSizeHint() const override { return {90,height()}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &t=Theme::tokens(Theme::current());
        const QColor accent=accentColor();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot=underMouse() || isDown();
        p.setPen(QPen(hasFocus()?accent:hot?withAlpha(accent,0.7):withAlpha(t.text,0.12),hasFocus()?2:1));
        p.setBrush(isDown()?withAlpha(accent,0.18):withAlpha(t.raised,hot?1.0:0.55));
        p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),10,10);
        paintMesh(p,mesh,QPointF(width()/2.0,38),scale,base);
        auto bold=font();
        bold.setBold(true);
        const int text=fontMetrics().height(),top=height()-2*text-9;
        p.setPen(t.text);
        p.setFont(bold);
        p.drawText(QRect(6,top,width()-12,text),Qt::AlignCenter,QFontMetrics(bold).elidedText(heading,Qt::ElideRight,width()-12));
        p.setFont(font());
        p.setPen(t.mutedText);
        p.drawText(QRect(6,top+text+1,width()-12,text),Qt::AlignCenter,fontMetrics().elidedText(line,Qt::ElideRight,width()-12));
    }
private:
    QString heading,line;
    Mesh mesh;
    double scale;
    bool base;
};

// The card's backdrop: the loaded viewport's gradient, so the empty view and
// the loaded view read as the same surface. It restyles its card on palette
// changes and leaves out the card's lesser parts, one by one, when the view
// is too small for all of them.
// Qt leaves 4 px between a button's icon and its text; the icon carries 4 more.
QIcon spaced(const QIcon &icon)
{
    QIcon result;
    for(const qreal dpr:{1.0,1.5,2.0,3.0}) {
        QPixmap wide(QSize(22,18)*dpr);
        wide.fill(Qt::transparent);
        wide.setDevicePixelRatio(dpr);
        QPainter p(&wide);
        p.drawPixmap(QPointF(0,0),icon.pixmap(QSize(18,18),dpr));
        p.end();
        result.addPixmap(wide);
    }
    return result;
}

class StartBackdrop : public QWidget
{
public:
    explicit StartBackdrop(QWidget *parent) : QWidget(parent) {}
    QFrame *card=nullptr;
    QList<QWidget *> folding;   // the first is the first to go
    void restyle()
    {
        if(styling || !card) return;
        styling=true;
        const auto &t=Theme::tokens(Theme::current());
        const QColor accent=accentColor(),ink=Theme::readableOn(accent);
        card->setStyleSheet(Tutorial::CardStyle::frameRule("QFrame#evolveStartCard",16)+
            QString("QFrame#evolveStartCard QLabel { background: transparent; border: none; }"
                    "QPushButton[startButton=\"true\"] { border-radius: 8px; padding: 0px 16px; font-weight: 600; }"
                    "QPushButton#evolveStartOpen { background: %1; color: %2; border: 1px solid %1; }"
                    "QPushButton#evolveStartOpen:hover { background: %3; border-color: %3; }"
                    "QPushButton#evolveStartOpen:pressed { background: %4; border-color: %4; }"
                    "QPushButton#evolveStartOpen:focus { border: 2px solid %5; }"
                    "QPushButton#evolveStartTutorial { background: %6; color: %5; border: 1px solid %7; }"
                    "QPushButton#evolveStartTutorial:hover { background: %8; border-color: %1; }"
                    "QPushButton#evolveStartTutorial:focus { border: 2px solid %1; }"
                    "QPushButton[startLink=\"true\"] { background: transparent; color: %9; border: 1px solid transparent; border-radius: 4px; padding: 3px 8px; }")
                .arg(accent.name(),ink.name(),mix(accent,ink,0.12).name(),mix(accent,Qt::black,0.14).name(),t.text.name(),
                     rgba(withAlpha(t.raised,0.7)),rgba(withAlpha(t.text,0.22)),t.raised.name(),t.accent.name())+
            QString("QPushButton[startLink=\"true\"]:hover { text-decoration: underline; background: %1; }"
                    "QPushButton[startLink=\"true\"]:focus { border-color: %2; }")
                .arg(rgba(withAlpha(t.text,0.06)),t.accent.name()));
        for(auto label:card->findChildren<QLabel *>())
            if(label->property("startRole").toString()=="muted") label->setStyleSheet(Tutorial::CardStyle::mutedStyle());
        for(auto button:card->findChildren<QPushButton *>())
            if(const auto icon=button->property("iconName").toString(); !icon.isEmpty())
                button->setIcon(spaced(Theme::icon(icon,button->objectName()=="evolveStartOpen"?ink:t.text)));
        if(auto effect=dynamic_cast<Tutorial::CardStyle::Shadow *>(card->graphicsEffect()))
            effect->setColor(Tutorial::CardStyle::Shadow::defaultColor());
        styling=false;
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &t=Theme::tokens(Theme::current());
        QPainter p(this);
        QLinearGradient g(0,0,0,height());
        g.setColorAt(0,t.viewportTop);
        g.setColorAt(1,t.viewportBottom);
        p.fillRect(rect(),g);
    }
    void changeEvent(QEvent *e) override
    {
        QWidget::changeEvent(e);
        if(e->type()==QEvent::PaletteChange || e->type()==QEvent::ApplicationPaletteChange) restyle();
    }
    void resizeEvent(QResizeEvent *e) override { QWidget::resizeEvent(e); fold(); }
    void showEvent(QShowEvent *e) override { QWidget::showEvent(e); fold(); }
private:
    bool styling=false;
    void fold()
    {
        if(!card) return;
        card->setFixedWidth(qBound(280,width()-32,560));
        for(auto w:folding) w->setVisible(true);
        const auto needed=[this] {
            card->layout()->invalidate();
            const int wide=card->width();
            return qMax(card->sizeHint().height(),card->layout()->hasHeightForWidth()?card->layout()->heightForWidth(wide):0);
        };
        for(auto w:folding) {
            if(needed()+32<=height()) break;
            w->setVisible(false);
        }
    }
};
}

QWidget *Shell::buildEvolveStartPanel()
{
    auto panel=new StartBackdrop(viewportCentre);
    panel->setObjectName("evolveStartPanel");
    panel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    auto layout=new QVBoxLayout(panel);
    layout->setContentsMargins(16,16,16,16);
    auto card=new QFrame(panel);
    card->setObjectName("evolveStartCard");
    card->setFixedWidth(560);
    card->setGraphicsEffect(new Tutorial::CardStyle::Shadow(Tutorial::CardStyle::Shadow::defaultColor(),card));
    panel->card=card;
    auto content=new QVBoxLayout(card);
    content->setContentsMargins(24,20,24,18);
    content->setSpacing(0);
    const auto label=[](const QString &text,const char *role,QWidget *parent) {
        auto result=new QLabel(text,parent);
        if(role) result->setProperty("startRole",role);
        result->setTextFormat(Qt::PlainText);
        result->setAttribute(Qt::WA_TransparentForMouseEvents);
        return result;
    };
    // A part that can fold away takes the space above it along.
    const auto part=[&](int above) {
        auto box=new QWidget(card);
        auto column=new QVBoxLayout(box);
        column->setContentsMargins(0,above,0,0);
        column->setSpacing(8);
        content->addWidget(box);
        return box;
    };
    auto art=part(0);
    art->layout()->addWidget(new EvolutionArt(art));
    auto title=label("Start evolving",nullptr,card);
    auto font=title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF()+5);
    title->setFont(font);
    title->setAlignment(Qt::AlignHCenter);
    content->addSpacing(8);
    content->addWidget(title);
    auto about=part(4);
    auto subtitle=label("Load a surface and minimize its energy. At fixed volume, a cube relaxes to a sphere.","muted",about);
    subtitle->setWordWrap(true);
    subtitle->setAlignment(Qt::AlignHCenter);
    about->layout()->addWidget(subtitle);
    content->addSpacing(16);

    const auto button=[&](const char *name,const QString &icon,const QString &text,const QString &tip) {
        auto made=new QPushButton(text,card);
        made->setObjectName(name);
        made->setProperty("startButton",true);
        made->setProperty("iconName",icon);
        made->setIconSize(QSize(22,18));
        made->setAccessibleName(text);
        made->setToolTip(tip);
        made->setCursor(Qt::PointingHandCursor);
        made->setFixedHeight(42);
        made->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        return made;
    };
    auto choices=new QHBoxLayout;
    choices->setSpacing(10);
    auto open=button("evolveStartOpen","folder-open","Open a model","Browse for a .fe datafile or .dmp snapshot (Ctrl+O)");
    connect(open,&QPushButton::clicked,this,[this] { findChild<QAction *>("openModelAction")->trigger(); });
    auto lesson=button("evolveStartTutorial","book-open","Getting Started","The beginner tutorial: a guided first run on a practice copy");
    connect(lesson,&QPushButton::clicked,this,[this] {
        Help::needTutorialActions(this);
        findChild<QAction *>("tutorialOpen.evolve-first-run")->trigger();
    });
    choices->addWidget(open,3);
    choices->addWidget(lesson,2);
    content->addLayout(choices);
    content->addSpacing(8);

    const auto sample=[this](const QString &file,const QString &origin) {
        const auto samples=Install::samplesDirectory();
        const QDir directory(samples.isEmpty()?QDir(engine->workingDirectory()).filePath("fe"):samples);
        const auto path=directory.filePath(file);
        const QFileInfo info(path);
        if(info.isFile() && info.isReadable()) openSharedDatafile(path,origin);
        else notify(file+" is missing from the sample folder. Choose Open a model to browse for a datafile.",8000);
    };
    const auto link=[&](const char *name,const QString &text,const QString &tip) {
        auto made=new QPushButton(text,card);
        made->setObjectName(name);
        made->setProperty("startLink",true);
        made->setAccessibleName(text);
        made->setToolTip(tip);
        made->setCursor(Qt::PointingHandCursor);
        return made;
    };
    auto links=new QHBoxLayout;
    links->setSpacing(2);
    auto cube=link("evolveStartCube","Try the cube","Load the sample cube (cube.fe) and evolve it");
    connect(cube,&QPushButton::clicked,this,[sample] { sample("cube.fe","Try the cube"); });
    auto browse=link("evolveStartBrowse","Browse tutorials","All tutorials, by tool, problem and topic");
    connect(browse,&QPushButton::clicked,this,[this] { showLearn("home"); });
    links->addStretch();
    links->addWidget(cube);
    links->addWidget(label(QString::fromUtf8("\xc2\xb7"),"muted",card));
    links->addWidget(browse);
    links->addStretch();
    content->addLayout(links);

    auto examples=part(14);
    examples->layout()->addWidget(label("Example models","muted",examples));
    auto tiles=new QHBoxLayout;
    tiles->setSpacing(10);
    static_cast<QVBoxLayout *>(examples->layout())->addLayout(tiles);
    const auto tile=[&](const char *name,const QString &heading,const QString &detail,const QString &file,Mesh mesh,double zoom,bool table) {
        auto made=new ExampleTile(name,heading,detail,std::move(mesh),zoom,table,examples);
        made->setToolTip("Load the sample "+file);
        connect(made,&QPushButton::clicked,this,[sample,file,heading] { sample(file,"Example: "+heading); });
        tiles->addWidget(made,1);
    };
    tile("evolveStartCatenoid","Catenoid","Film between two rings","cat.fe",catenoid(),48,false);
    tile("evolveStartDrop","Liquid drop","Drop on a flat table","mound.fe",drop(),43,true);
    tile("evolveStartColumn","Solder column","Liquid joining two pads","column.fe",column(),50,false);

    auto footer=part(12);
    auto hint=label("You can also drop a .fe or .dmp file anywhere on this view.","muted",footer);
    hint->setAlignment(Qt::AlignHCenter);
    hint->setWordWrap(true);
    footer->layout()->addWidget(hint);
    panel->folding={footer,about,examples,art};
    panel->restyle();

    layout->addStretch();
    layout->addWidget(card,0,Qt::AlignHCenter);
    layout->addStretch();
    setTabOrder(open,lesson);
    setTabOrder(lesson,cube);
    setTabOrder(cube,browse);
    return panel;
}
