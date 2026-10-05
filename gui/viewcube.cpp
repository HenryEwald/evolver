#include "viewcube.h"
#include <cmath>
#include <algorithm>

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
    l.pixelsPerUnit=96/(2*std::sqrt(3.0))*0.95;
    l.home=QRectF(l.cube.left(),w.top()+16,20,20);
    l.rollLeft=QRectF(l.cube.right()-20,w.top()+16,20,20);
    l.rollRight=QRectF(l.cube.right()-20,w.top()+40,20,20);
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
void ViewCube::paint(QPainter &p,const double r[3][3],const Layout &l,const Theme::Tokens &t,const Hit &hover)
{
    p.save();p.setRenderHint(QPainter::Antialiasing);
    const QFont buttonsFont=p.font();QFont faceFont=buttonsFont;faceFont.setPixelSize(9);p.setFont(faceFont);
    const char *names[3][2]={{"BACK","FRONT"},{"LEFT","RIGHT"},{"BOTTOM","TOP"}};
    for(const auto &c:cells(r,l)) {
        p.setPen(t.border);p.setBrush(same(c.hit,hover)?t.hover:t.raised);p.drawPolygon(c.polygon);
        if(std::fabs(c.hit.direction[c.axis])>0.99) {p.setPen(t.text);p.drawText(QRectF(c.centre-QPointF(24,8),QSizeF(48,16)),Qt::AlignCenter,names[c.axis][c.sign>0]);}
    }
    p.setFont(buttonsFont);p.setPen(t.text);p.drawText(l.home,Qt::AlignCenter,"⌂");p.drawText(l.rollLeft,Qt::AlignCenter,"↶");p.drawText(l.rollRight,Qt::AlignCenter,"↷");p.restore();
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
