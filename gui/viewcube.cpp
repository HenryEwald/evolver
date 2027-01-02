#include "viewcube.h"
#include <cmath>
#include <algorithm>
#include <QFontMetricsF>
#include <QTransform>

// VD-3: view x points toward the viewer, y right, z up.
ViewCube::Basis ViewCube::basisFrom(const double d[3])
{
    Basis b{};
    const double n = std::hypot(d[0], d[1], d[2]);
    if (!(n > 0) || !std::isfinite(n)) { const double front[3]={1,0,0}; return basisFrom(front); }
    for (int k=0;k<3;++k) b.from[k]=d[k]/n;
    if (std::fabs(b.from[2]) > 1-1e-12) b.up[0]=b.from[2]>0?-1:1;
    else {
        const double z=b.from[2];
        double u[3]={-z*b.from[0],-z*b.from[1],1-z*z};
        const double m=std::hypot(u[0],u[1],u[2]);
        for(int k=0;k<3;++k) b.up[k]=u[k]/m;
    }
    for(int k=0;k<3;++k) b.right[k]=b.up[(k+1)%3]*b.from[(k+2)%3]-b.up[(k+2)%3]*b.from[(k+1)%3];
    return b;
}
void ViewCube::rotationFromBasis(const Basis &b,double r[3][3])
{ for(int k=0;k<3;++k) { r[0][k]=b.from[k]; r[1][k]=b.right[k]; r[2][k]=b.up[k]; } }
QVector<std::array<double,3>> ViewCube::targets()
{
    QVector<std::array<double,3>> result;
    for(int x=-1;x<=1;++x) for(int y=-1;y<=1;++y) for(int z=-1;z<=1;++z) {
        if(!x&&!y&&!z) continue;
        double n=std::sqrt(double(x*x+y*y+z*z)); result.append({x/n,y/n,z/n});
    }
    return result;
}
ViewCube::Layout ViewCube::layout(const QRectF &w)
{
    Layout l; l.cube=QRectF(w.right()-112,w.top()+16,96,96);
    // 0.8: room inside the 96 px box for the X/Y/Z axes on the origin corner.
    l.pixelsPerUnit=96/(2*std::sqrt(3.0))*0.8;
    // Home and the two rolls stand in a column left of the cube box, out of
    // reach of the axes drawn on the cube origin corner.
    l.home=QRectF(l.cube.left()-24,w.top()+16,20,20);
    l.rollLeft=QRectF(l.cube.left()-24,w.top()+40,20,20);
    l.rollRight=QRectF(l.cube.left()-24,w.top()+64,20,20);
    return l;
}
namespace {
struct Cell { QPolygonF polygon; double depth=0; ViewCube::Hit hit; int axis,sign; QPointF centre; };
QVector<Cell> cells(const double r[3][3],const ViewCube::Layout &l)
{
    QVector<Cell> result;
    const double cuts[]={-1,-1.0/3,1.0/3,1};
    for(int k=0;k<3;++k) for(int s : {-1,1}) {
        if(s*r[0][k]<=1e-12) continue;
        int a=(k+1)%3,b=(k+2)%3;
        for(int ia=0;ia<3;++ia) for(int ib=0;ib<3;++ib) {
            Cell c; c.axis=k;c.sign=s;c.hit.kind=ViewCube::HitKind::Target;
            double d[3]={0,0,0};d[k]=s;d[a]=ia-1;d[b]=ib-1;
            auto basis=ViewCube::basisFrom(d);for(int j=0;j<3;++j)c.hit.direction[j]=basis.from[j];
            for(auto ij : {QPoint(ia,ib),QPoint(ia+1,ib),QPoint(ia+1,ib+1),QPoint(ia,ib+1)}) {
                double p[3]={0,0,0};p[k]=s;p[a]=cuts[ij.x()];p[b]=cuts[ij.y()];
                double v[3]={0,0,0};for(int i=0;i<3;++i)for(int j=0;j<3;++j)v[i]+=r[i][j]*p[j];
                QPointF pixel=l.cube.center()+QPointF(v[1],-v[2])*l.pixelsPerUnit;
                c.polygon<<pixel;c.centre+=pixel/4;c.depth+=v[0]/4;
            }
            result<<c;
        }
    }
    std::sort(result.begin(),result.end(),[](const Cell&a,const Cell&b){return a.depth<b.depth;});
    return result;
}
bool same(const ViewCube::Hit &a,const ViewCube::Hit &b)
{ if(a.kind!=b.kind)return false;for(int k=0;k<3;++k)if(std::fabs(a.direction[k]-b.direction[k])>1e-12)return false;return true; }
}
ViewCube::Hit ViewCube::hitTest(const double r[3][3],const Layout &l,const QPointF &p)
{
    if(l.home.contains(p))return {HitKind::Home,{0,0,0}};
    if(l.rollLeft.contains(p))return {HitKind::RollLeft,{0,0,0}};
    if(l.rollRight.contains(p))return {HitKind::RollRight,{0,0,0}};
    Hit hit;
    for(const auto &c:cells(r,l))if(c.polygon.containsPoint(p,Qt::OddEvenFill))hit=c.hit;
    return hit;
}
namespace {
// Pixel offset of a world vector under the cube's orthographic projection.
QPointF projected(const double r[3][3],const ViewCube::Layout &l,const double v[3])
{
    double y=0,z=0;for(int j=0;j<3;++j){y+=r[1][j]*v[j];z+=r[2][j]*v[j];}
    return QPointF(y,-z)*l.pixelsPerUnit;
}
// Visibility of the face with outward normal sign*e_axis: its normal's view x.
double facing(const double r[3][3],int axis,int sign) { return sign*r[0][axis]; }
// The X/Y/Z axes run along the three cube edges from the (-1,-1,-1) corner
// and past it, so the cube and the triad read as one gadget.  An axis whose
// edge has no visible adjacent face lies behind the cube and is drawn first.
void paintCubeAxes(QPainter &p,const double r[3][3],const ViewCube::Layout &l,const Theme::Tokens &t,bool front,double grown=1)
{
    const QColor colors[]={t.axisX,t.axisY,t.axisZ};
    const double corner[3]={-1,-1,-1};
    const QPointF origin=l.cube.center()+projected(r,l,corner);
    QFont font=p.font();font.setPixelSize(11);font.setBold(true);p.setFont(font);
    for(int k=0;k<3;++k) {
        const int a=(k+1)%3,b=(k+2)%3;
        const bool visible=facing(r,a,-1)>1e-9||facing(r,b,-1)>1e-9;
        if(visible!=front)continue;
        // While the cube arrives, the axes grow out of their corner (D-313).
        double tip[3]={-1,-1,-1};tip[k]=-1+2.5*grown;
        const QPointF end=l.cube.center()+projected(r,l,tip);
        p.setPen(QPen(colors[k],2.2,Qt::SolidLine,Qt::RoundCap));p.drawLine(origin,end);
        // The label sits just beyond the tip, along the axis's screen direction.
        QPointF dir=end-origin;const double n=std::hypot(dir.x(),dir.y());
        if(n<6)continue;   // seen end-on: no line, and its letter would sit on the corner
        dir/=n;
        if(grown<1) {QColor ink=colors[k];ink.setAlphaF(grown*grown);p.setPen(ink);}
        p.drawText(QRectF(end+dir*7-QPointF(7,7),QSizeF(14,14)),Qt::AlignCenter,QString(QChar('X'+k)));
    }
}
}
void ViewCube::paint(QPainter &p,const double rest[3][3],const Layout &l,const Theme::Tokens &t,const Hit &hover,bool axes,
                     const Entrance::Frame *arrival)
{
    // D-313: the cube turns into the camera's orientation about its own up
    // axis while its faces close in on it.
    double r[3][3];
    const double turn=arrival && arrival->sweep?-50*M_PI/180*(1-arrival->spin):0;
    const double c0=std::cos(turn),s0=std::sin(turn);
    for(int i=0;i<3;++i) {
        r[i][0]=rest[i][0]*c0+rest[i][1]*s0;
        r[i][1]=rest[i][1]*c0-rest[i][0]*s0;
        r[i][2]=rest[i][2];
    }
    const double opacity=p.opacity(),grown=arrival?arrival->axes:1;
    p.save();p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::TextAntialiasing);
    const QFont buttonsFont=p.font();
    const auto drawAxes=[&](bool front) {
        if(!axes || grown<=0)return;
        if(arrival && !arrival->sweep)p.setOpacity(opacity*grown);
        paintCubeAxes(p,r,l,t,front,arrival && arrival->sweep?grown:1);
        p.setOpacity(opacity);
    };
    const auto away=[&](int axis,int sign) {
        // How far a face still stands off the cube, in cube half-widths.
        double v[3]={0,0,0};v[axis]=sign*(arrival && arrival->sweep?.9*(1-arrival->faces[axis]):0);
        return projected(r,l,v);
    };
    drawAxes(false);
    for(auto c:cells(r,l)) {
        if(arrival) {p.setOpacity(opacity*arrival->faces[c.axis]);c.polygon.translate(away(c.axis,c.sign));}
        p.setPen(t.border);p.setBrush(same(c.hit,hover)?t.hover:t.raised);p.drawPolygon(c.polygon);
    }
    p.setOpacity(opacity);
    // Face names are drawn after every cell, in the plane of their face, so
    // no neighbouring cell paints over them.  A face seen nearly edge-on gets
    // no name: its text would be a sliver.
    const char *names[3][2]={{"BACK","FRONT"},{"LEFT","RIGHT"},{"BOTTOM","TOP"}};
    QFont faceFont=buttonsFont;faceFont.setPixelSize(23);faceFont.setBold(true);
    faceFont.setLetterSpacing(QFont::PercentageSpacing,96);
    const QFontMetricsF metrics(faceFont);
    p.setFont(faceFont);
    for(int k=0;k<3;++k) for(int s : {-1,1}) {
        const double f=facing(r,k,s);
        if(f<0.28)continue;
        double normal[3]={0,0,0};normal[k]=s;
        const auto basis=basisFrom(normal);
        // Local text units: the face spans -48..48 in both directions.
        const QPointF right=projected(r,l,basis.right)/48, down=-projected(r,l,basis.up)/48;
        const QPointF centre=l.cube.center()+projected(r,l,normal)+away(k,s);
        const QString name=names[k][s>0];
        const double scale=std::min(1.0,86.0/std::max(1.0,metrics.horizontalAdvance(name)));
        p.save();
        p.setTransform(QTransform(right.x()*scale,right.y()*scale,down.x()*scale,down.y()*scale,centre.x(),centre.y()),true);
        QColor ink=t.text;ink.setAlphaF(std::min(1.0,(f-0.28)/0.3)*(arrival?arrival->names:1));
        p.setPen(ink);
        p.drawText(QRectF(-60,-16,120,32),Qt::AlignCenter,name);
        p.restore();
    }
    drawAxes(true);
    p.setFont(buttonsFont);
    auto button=[&](QRectF box,HitKind kind,const QString &glyph) {
        if(arrival) {
            const double shown=arrival->buttons[kind==HitKind::Home?0:kind==HitKind::RollLeft?1:2];
            p.setOpacity(opacity*shown);
            if(arrival->sweep)box.translate(6*(1-shown),0);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(hover.kind==kind?t.hover:t.raised);
        p.drawRoundedRect(box,4,4);
        p.setPen(t.text);
        p.drawText(box,Qt::AlignCenter,glyph);
    };
    button(l.home,HitKind::Home,"⌂");
    button(l.rollLeft,HitKind::RollLeft,"↶");
    button(l.rollRight,HitKind::RollRight,"↷");
    p.restore();
}
void ViewCube::paintTriad(QPainter &p,const double r[3][3],const QRectF &w,const Theme::Tokens &t,bool planar)
{
    p.save();const QPointF origin(w.left()+40,w.bottom()-40);const QColor colors[]={t.axisX,t.axisY,t.axisZ};
    for(int k=0;k<(planar?2:3);++k) {
        QPointF delta=planar?(k==0?QPointF(28,0):QPointF(0,-28)):QPointF(r[1][k],-r[2][k])*28;
        QPointF end=origin+delta;p.setPen(QPen(colors[k],2));p.drawLine(origin,end);p.drawEllipse(end,2,2);
        p.drawText(end+QPointF(3,-3),QString(QChar('X'+k)));
    }p.restore();
}
