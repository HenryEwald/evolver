#include "gizmo.h"
#include "vecmath.h"
#include <QQuaternion>
namespace Fluid {
DesignPick pickDesign(const DesignScene &scene,const QMatrix4x4 &clip,const QSize &pixels,const QPointF &pixel, bool facesOnly)
{
    DesignPick best;if(pixels.width()<=0||pixels.height()<=0)return best;
    bool ok=false;const auto inverse=clip.inverted(&ok);if(!ok)return best;
    const float x=float(2*pixel.x()/pixels.width()-1),y=float(1-2*pixel.y()/pixels.height());
    auto a=inverse*QVector4D(x,y,-1,1),b=inverse*QVector4D(x,y,1,1);if(!a.w()||!b.w())return best;
    a/=a.w();b/=b.w();Vec3 origin{a.x(),a.y(),a.z()},direction{b.x()-a.x(),b.y()-a.y(),b.z()-a.z()};double nearest=INFINITY;
    // Two-sided ray triangles: transparent liquids still own selectable faces.
    for(const auto &t:scene.triangles) {
        Vec3 p{t.p[0][0],t.p[0][1],t.p[0][2]},q{t.p[1][0],t.p[1][1],t.p[1][2]},r{t.p[2][0],t.p[2][1],t.p[2][2]};
        const auto e1=q-p,e2=r-p,h=cross(direction,e2);const double det=dot(e1,h);
        if(std::fabs(det)<=1e-14*norm(e1)*norm(e2)*norm(direction))continue;
        const auto s=origin-p;const double u=dot(s,h)/det;if(u<0||u>1)continue;
        const auto v=cross(s,e1);const double w=dot(direction,v)/det;if(w<0||u+w>1)continue;
        const double distance=dot(e2,v)/det;if(distance<0||distance>1||distance>=nearest)continue;
        nearest=distance;best={true,t.feature,t.face,origin+direction*distance,{t.n[0],t.n[1],t.n[2]}};
    }
    if (facesOnly)
        return best;
    for(const auto &e:scene.pickEdges) {
        QVector4D points[2];QPointF projected[2];bool visible=true;
        for(int i=0;i<2;++i){points[i]=clip*QVector4D(e.p[i*3],e.p[i*3+1],e.p[i*3+2],1);if(points[i].w()<=0){visible=false;break;}
            points[i]/=points[i].w();projected[i]={(points[i].x()+1)*pixels.width()/2,(1-points[i].y())*pixels.height()/2};}
        if(!visible)continue;const auto delta=projected[1]-projected[0];const double length=QPointF::dotProduct(delta,delta);if(length<1e-10)continue;
        const double t=qBound(0.0,QPointF::dotProduct(pixel-projected[0],delta)/length,1.0);
        const auto error=pixel-projected[0]-delta*t;const double depth=(points[0].z()*(1-t)+points[1].z()*t+1)/2;
        if(std::hypot(error.x(),error.y())<=6&&depth<=nearest+1e-6){nearest=depth;best={true,e.feature,e.face,
            {e.p[0]*(1-t)+e.p[3]*t,e.p[1]*(1-t)+e.p[4]*t,e.p[2]*(1-t)+e.p[5]*t},{0,0,1}};}
    }
    // Finished sketches are painted as an annotation layer. Pick the nearest
    // visible curve in that same layer, including coplanar screen-pixel error.
    double sketchDistance = 6;
    for (const auto &edge : scene.sketchEdges) {
        QPointF projected[2];
        bool visible = true;
        for (int i = 0; i < 2; ++i) {
            auto p = clip * QVector4D(edge.p[i * 3], edge.p[i * 3 + 1], edge.p[i * 3 + 2], 1);
            if (p.w() <= 0 || p.z() / p.w() < -1 || p.z() / p.w() > 1) {
                visible = false;
                break;
            }
            projected[i] = {(p.x() / p.w() + 1) * pixels.width() / 2, (1 - p.y() / p.w()) * pixels.height() / 2};
        }
        if (!visible)
            continue;
        const auto delta = projected[1] - projected[0];
        const double length = QPointF::dotProduct(delta, delta);
        const double t = length > 1e-10 ? qBound(0.0, QPointF::dotProduct(pixel - projected[0], delta) / length, 1.0) : 0;
        const auto error = pixel - projected[0] - delta * t;
        const double distance = std::hypot(error.x(), error.y());
        if (distance < sketchDistance) {
            sketchDistance = distance;
            best = {true, edge.feature, edge.face,
                    {edge.p[0] * (1 - t) + edge.p[3] * t, edge.p[1] * (1 - t) + edge.p[4] * t, edge.p[2] * (1 - t) + edge.p[5] * t}, {0, 0, 1}};
        }
    }
    return best;
}
Placement placeOnFace(const Feature &feature,const Face &moving,const Face &target,const Vec3 &targetPoint)
{
    const auto from=unit(moving.outward),to=unit(target.outward)*(-1);
    Vec3 turn=cross(from,to);double cosine=qBound(-1.0,dot(from,to),1.0);
    double radians=std::atan2(norm(turn),cosine);
    if(norm(turn)<1e-14)turn=cosine<0?frame({},from).eu:Vec3{0,0,1};else turn=unit(turn);
    const auto number=[](const QString &s){return s.toDouble();};
    const double half=number(feature.rotationDegrees)*M_PI/360;
    const auto old=unit(Vec3{number(feature.rotationAxis.x),number(feature.rotationAxis.y),number(feature.rotationAxis.z)})*std::sin(half);
    const auto delta=turn*std::sin(radians/2);
    const double w=std::cos(radians/2)*std::cos(half)-dot(delta,old);
    const auto vector=old*std::cos(radians/2)+delta*std::cos(half)+cross(delta,old);
    const auto axis=norm(vector)>1e-14?unit(vector):Vec3{0,0,1};const double angle=2*std::atan2(norm(vector),w)*180/M_PI;
    Vec3 centre{};if(!moving.loops.isEmpty()) {for(auto p:moving.loops[0].points)centre=centre+p;centre=centre*(1.0/moving.loops[0].points.size());}else centre=moving.surface.point;
    // Face coordinates and returned origin are SI. The caller supplies evaluated expressions.
    Vec3 oldOrigin{number(feature.origin.x),number(feature.origin.y),number(feature.origin.z)};
    const auto offset=centre-oldOrigin;
    const auto rotated=offset*std::cos(radians)+cross(turn,offset)*std::sin(radians)+turn*(dot(turn,offset)*(1-std::cos(radians)));
    return {targetPoint-rotated,axis,angle};
}
double axisDragDistance(const QMatrix4x4 &clip,const QSize &pixels,const Vec3 &anchor,const Vec3 &axis,QPointF from,QPointF to)
{
    auto row=[&](int r,Vec3 p,double w){return double(clip(r,0))*p.x+double(clip(r,1))*p.y+double(clip(r,2))*p.z+double(clip(r,3))*w;};
    const auto direction=unit(axis);const double w=row(3,anchor,1),dw=row(3,direction,0);if(std::fabs(w)<1e-20)return 0;
    const QPointF d((row(0,direction,0)*w-row(0,anchor,1)*dw)/(w*w)*pixels.width()/2,
                   -(row(1,direction,0)*w-row(1,anchor,1)*dw)/(w*w)*pixels.height()/2);
    const double length=QPointF::dotProduct(d,d);if(length<1e-16)return 0;
    const double t=QPointF::dotProduct(to-from,d)/length,denominator=1-dw/w*t;
    return std::fabs(denominator)>1e-12?t/denominator:0;
}
}
