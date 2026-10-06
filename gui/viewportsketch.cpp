#include "viewport.h"
#include "fluid/profiles.h"
#include "fluid/vecmath.h"
#include <QPainter>
QPointF Viewport::sketchPixel(QPointF p) const {
    auto q=sketchFrame.origin+sketchFrame.eu*(p.x()*sketchUnit)+sketchFrame.ev*(p.y()*sketchUnit);double xyz[]={q.x,q.y,q.z};QPointF pixel;projectPoint(xyz,&pixel);return pixel;
}
QPointF Viewport::sketchCoordinate(QPointF pixel) const {
    bool ok=false;auto inverse=(projectionMatrix()*camera.modelView()).inverted(&ok);if(!ok)return {NAN,NAN};
    auto point=[&](float z){auto p=inverse*QVector4D(float(2*pixel.x()/width()-1),float(1-2*pixel.y()/height()),z,1);return Fluid::Vec3{p.x()/p.w(),p.y()/p.w(),p.z()/p.w()};};
    auto a=point(-1),b=point(1),direction=b-a;double d=Fluid::dot(direction,sketchFrame.n);if(std::fabs(d)<1e-20)return {NAN,NAN};auto p=a+direction*(Fluid::dot(sketchFrame.origin-a,sketchFrame.n)/d)-sketchFrame.origin;
    return {Fluid::dot(p,sketchFrame.eu)/sketchUnit,Fluid::dot(p,sketchFrame.ev)/sketchUnit};
}
void Viewport::paintSketch(QPainter &painter) {
    if(!sketchOverlay)return;using namespace Fluid;const auto &s=*sketchOverlay;
    painter.save();painter.setRenderHint(QPainter::Antialiasing);QMap<int,QPointF> points;for(auto p:s.points)points[p.id]={p.x,p.y};
    auto low=sketchCoordinate({0,double(height())}),high=sketchCoordinate({double(width()),0});
    if(std::isfinite(low.x())&&std::isfinite(high.x())){
        double x0=qMin(low.x(),high.x()),x1=qMax(low.x(),high.x()),y0=qMin(low.y(),high.y()),y1=qMax(low.y(),high.y());double step=qMax(0.1,std::pow(10,std::ceil(std::log10(qMax(x1-x0,y1-y0)/60))));
        painter.setPen(QPen(QColor(120,140,160,70),1));for(double x=std::ceil(x0/step)*step;x<=x1;x+=step)painter.drawLine(sketchPixel({x,y0}),sketchPixel({x,y1}));for(double y=std::ceil(y0/step)*step;y<=y1;y+=step)painter.drawLine(sketchPixel({x0,y}),sketchPixel({x1,y}));
    }
    const QColor color=sketchResult.status==SketchStatus::Conflicting?QColor("#ff4545"):sketchResult.freedoms?QColor("#438dff"):QColor(Qt::white);
    setProperty("sketchColour",color);painter.setPen(QPen(color,2));
    for(auto en:s.entities){ProfileSegment segment{en.kind,points.value(en.a),points.value(en.b),points.value(en.centre),en.radius,true};if(en.kind==EntityKind::Circle)segment.a=segment.b=segment.centre+QPointF(en.radius,0);painter.setPen(QPen(color,2,en.construction?Qt::DashLine:Qt::SolidLine));
        int count=en.kind==EntityKind::Line?1:96;QPolygonF polygon;for(int i=0;i<=count;++i)polygon.append(sketchPixel(profilePoint(segment,double(i)/count)));painter.drawPolyline(polygon);painter.drawText(sketchPixel(profilePoint(segment,0.5))+QPointF(5,-5),QString("e%1").arg(en.id));}
    for(auto p:s.points){auto pixel=sketchPixel({p.x,p.y});painter.setPen(color);painter.setBrush(sketchResult.freePoints.contains(p.id)?QColor("#438dff"):color);painter.drawEllipse(pixel,sketchResult.freePoints.contains(p.id)?5:3,sketchResult.freePoints.contains(p.id)?5:3);painter.drawText(pixel+QPointF(5,12),QString("p%1").arg(p.id));}
    painter.setPen(color);painter.drawText(12,height()-35,sketchStatusName(sketchResult.status)+QString(" - %1 free degrees of freedom").arg(sketchResult.freedoms));painter.restore();
}
