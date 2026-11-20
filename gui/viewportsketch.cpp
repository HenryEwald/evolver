#include "viewport.h"
#include "fluid/profiles.h"
#include "fluid/sketchgeom.h"
#include "fluid/vecmath.h"
#include "theme.h"
#include "viewporthud.h"
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <cmath>

namespace {
QString glyphIcon(Fluid::ConstraintKind kind)
{
    using Fluid::ConstraintKind;
    switch (kind) {
    case ConstraintKind::Horizontal:
    case ConstraintKind::Vertical: return "ev-c-horizontal";
    case ConstraintKind::Parallel: return "ev-c-parallel";
    case ConstraintKind::Perpendicular: return "ev-c-perpendicular";
    case ConstraintKind::Tangent: return "ev-c-tangent";
    case ConstraintKind::Equal: return "ev-c-equal";
    case ConstraintKind::Symmetric: return "ev-c-symmetric";
    case ConstraintKind::Fixed: return "ev-c-fix";
    case ConstraintKind::PointOnEntity: return "ev-c-on-curve";
    case ConstraintKind::Midpoint: return "ev-c-midpoint";
    case ConstraintKind::Concentric: return "ev-c-concentric";
    case ConstraintKind::Collinear: return "ev-c-collinear";
    case ConstraintKind::Curvature: return "ev-c-curvature";
    default: return "ev-c-coincident";
    }
}
}

void Viewport::paintDesignSketches(QPainter &painter)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto &edge : designGeometry.sketchEdges) {
        if (sketchController && edge.feature == sketchController->sketch().id)
            continue;
        QPointF a, b;
        const double from[] = {edge.p[0], edge.p[1], edge.p[2]};
        const double to[] = {edge.p[3], edge.p[4], edge.p[5]};
        if (!projectPoint(from, &a) || !projectPoint(to, &b))
            continue;
        const QColor color = edge.feature == designSelected ? Theme::tokens(Theme::current()).selection :
            edge.construction ? QColor("#f0a24a") : QColor("#7fb2ff");
        painter.setPen(QPen(color, 2, edge.construction ? Qt::DashLine : Qt::SolidLine));
        if (a == b) {
            painter.drawLine(a + QPointF(-4, 0), a + QPointF(4, 0));
            painter.drawLine(a + QPointF(0, -4), a + QPointF(0, 4));
        } else {
            painter.drawLine(a, b);
        }
    }
    painter.restore();
}

QPointF Viewport::sketchPixel(QPointF p) const
{
    const auto q=sketchFrame.origin+sketchFrame.eu*(p.x()*sketchUnit)+sketchFrame.ev*(p.y()*sketchUnit);
    double xyz[]={q.x,q.y,q.z};
    QPointF pixel;
    projectPoint(xyz,&pixel);
    return pixel;
}

QPointF Viewport::sketchCoordinate(QPointF pixel) const
{
    bool ok=false;
    const auto inverse=(projectionMatrix()*camera.modelView()).inverted(&ok);
    if(!ok || width()<=0 || height()<=0 || sketchUnit<=0)
        return {NAN,NAN};
    const auto point=[&](float z) {
        const auto p=inverse*QVector4D(float(2*pixel.x()/width()-1),float(1-2*pixel.y()/height()),z,1);
        return Fluid::Vec3{p.x()/p.w(),p.y()/p.w(),p.z()/p.w()};
    };
    const auto a=point(-1);
    const auto b=point(1);
    const auto direction=b-a;
    const double d=Fluid::dot(direction,sketchFrame.n);
    if(std::fabs(d)<1e-20)
        return {NAN,NAN};
    const auto p=a+direction*(Fluid::dot(sketchFrame.origin-a,sketchFrame.n)/d)-sketchFrame.origin;
    return {Fluid::dot(p,sketchFrame.eu)/sketchUnit,Fluid::dot(p,sketchFrame.ev)/sketchUnit};
}

double Viewport::sketchPixelsPerUnit() const
{
    return QLineF(sketchPixel({0,0}),sketchPixel({1,0})).length();
}

void Viewport::updateSketchScale()
{
    if(!sketchController)
        return;
    const double ppu=sketchPixelsPerUnit();
    if(std::isfinite(ppu) && ppu>0 &&
       std::fabs(ppu-sketchController->pixelsPerUnit())>sketchController->pixelsPerUnit()*0.001)
        sketchController->setPixelsPerUnit(ppu);
}

void Viewport::paintSketch(QPainter &painter)
{
    if(!sketchController)
        return;
    updateSketchScale();
    using namespace Fluid;
    const auto &sketch=sketchController->sketch();
    const auto &view=sketchController->view();
    const auto &status=sketchController->status();
    const auto &tokens=Theme::tokens(Theme::current());
    const QColor constrained=Theme::current()==Theme::Scheme::Light?QColor("#141413"):QColor("#f2f4f8");
    const QColor free("#5aa9ff");
    const QColor conflict("#ff6b6b");
    const QColor construction("#f0a24a");
    const QColor pending("#8cc4ff");
    const QColor snapColor("#3ecf8e");
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);

    // Bound the grid in sketch coordinates using all four logical-pixel corners.
    double x0=INFINITY;
    double x1=-INFINITY;
    double y0=INFINITY;
    double y1=-INFINITY;
    bool gridValid=true;
    const QPointF corners[]={{0,0},{double(width()),0},{0,double(height())},{double(width()),double(height())}};
    for(const auto &corner:corners) {
        const auto p=sketchCoordinate(corner);
        if(!std::isfinite(p.x()) || !std::isfinite(p.y())) {
            gridValid=false;
            break;
        }
        x0=qMin(x0,p.x());
        x1=qMax(x1,p.x());
        y0=qMin(y0,p.y());
        y1=qMax(y1,p.y());
    }
    const double step=adaptiveGridStep(sketchController->pixelsPerUnit());
    if(sketchShowGrid && gridValid && std::isfinite(step) && step>0) {
        const auto gridLine=[&](double index,QPointF from,QPointF to) {
            const bool major=std::fabs(std::remainder(index,10.0))<0.1;
            painter.setPen(QPen(QColor(255,255,255,major?26:12),1));
            painter.drawLine(sketchPixel(from),sketchPixel(to));
        };
        // Edge-on cameras can produce unbounded inverse projections.
        if((x1-x0)/step<=10000 && (y1-y0)/step<=10000) {
            for(double i=std::ceil(x0/step);i<=std::floor(x1/step);++i)
                gridLine(i,{i*step,y0},{i*step,y1});
            for(double i=std::ceil(y0/step);i<=std::floor(y1/step);++i)
                gridLine(i,{x0,i*step},{x1,i*step});
        }
        QColor firstAxis("#ff5d5d");
        firstAxis.setAlpha(115);
        painter.setPen(QPen(firstAxis,1));
        painter.drawLine(sketchPixel({x0,0}),sketchPixel({x1,0}));
        const double second[]={std::fabs(sketchFrame.ev.x),std::fabs(sketchFrame.ev.y),std::fabs(sketchFrame.ev.z)};
        int axis=0;
        for(int i=1;i<3;++i)
            if(second[i]>second[axis])
                axis=i;
        QColor axisColor=axis==0?tokens.axisX:axis==1?tokens.axisY:tokens.axisZ;
        axisColor.setAlpha(115);
        painter.setPen(QPen(axisColor,1));
        painter.drawLine(sketchPixel({0,y0}),sketchPixel({0,y1}));
    }

    const auto sampled=[&](const ProfileSegment &segment) {
        QPolygonF polygon;
        const int count=segment.kind==EntityKind::Line?1:96;
        for(int i=0;i<=count;++i)
            polygon.append(sketchPixel(profilePoint(segment,double(i)/count)));
        return polygon;
    };
    QStringList errors;
    QColor profileFill=tokens.accent;
    profileFill.setAlpha(20);
    painter.setPen(Qt::NoPen);
    painter.setBrush(profileFill);
    for(const auto &profile:profiles(sketch,&errors)) {
        if (!sketchShowProfile)
            break;
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        const auto loop=[&](const QVector<ProfileSegment> &segments) {
            QPolygonF polygon;
            for(const auto &segment:segments)
                polygon+=sampled(segment);
            path.addPolygon(polygon);
            path.closeSubpath();
        };
        loop(profile.outer);
        for(const auto &hole:profile.holes)
            loop(hole);
        painter.drawPath(path);
    }

    QMap<int,QPointF> points;
    for(const auto &point:sketch.points)
        points[point.id]={point.x,point.y};
    QSet<int> conflictingEntities;
    QSet<int> conflictingPoints;
    for(const auto &constraint:sketch.constraints) {
        if(!status.conflicting.contains(constraint.id))
            continue;
        for(int i=0;i<constraint.refs.size();++i) {
            if(constraintRefIsPoint(constraint.kind,i))
                conflictingPoints.insert(constraint.refs[i]);
            else
                conflictingEntities.insert(constraint.refs[i]);
        }
    }
    painter.setBrush(Qt::NoBrush);
    const QColor projected("#c9a2f2");
    for(const auto &entity:sketch.entities) {
        QColor color=constrained;
        for(int id:entityPointIds(entity))
            if(status.freePoints.contains(id) && !entity.handles.contains(id))
                color=free;
        if(entity.projected)
            color=projected;
        if(entity.construction)
            color=construction;
        if(conflictingEntities.contains(entity.id) || conflictingPoints.contains(entity.a) ||
           conflictingPoints.contains(entity.b) || conflictingPoints.contains(entity.centre))
            color=conflict;
        double width=view.hoverEntity==entity.id?3:2;
        if(view.selection.entities.contains(entity.id) || view.dimensionEntities.contains(entity.id)) {
            color=tokens.accent;
            width=2.5;
        }
        painter.setPen(QPen(color,width,entity.construction?Qt::DashLine:Qt::SolidLine));
        QPolygonF polyline;
        for(const auto &p:entitySamples(sketch,entity,48))
            polyline.append(sketchPixel(p));
        painter.drawPolyline(polyline);
        // R4: spline tangent handles, a thin line from the fit point to a diamond.
        for(int i=0;i<entity.handles.size();++i) {
            if(entity.handles[i]<0)
                continue;
            const auto from=sketchPixel(points.value(entity.fit.value(i)));
            const auto to=sketchPixel(points.value(entity.handles[i]));
            painter.save();
            painter.setPen(QPen(pending,1));
            painter.drawLine(from,to);
            painter.translate(to);
            painter.rotate(45);
            painter.setBrush(pending);
            painter.drawRect(QRectF(-3,-3,6,6));
            painter.restore();
        }
    }
    // R4: standalone points always draw as a cross; handle points draw as the
    // diamonds above; points used only by projected geometry are purple.
    QSet<int> usedPoints;
    QSet<int> handlePoints;
    QSet<int> ownPoints;
    for(const auto &entity:sketch.entities) {
        for(int id:entityPointIds(entity)) {
            usedPoints.insert(id);
            if(!entity.projected)
                ownPoints.insert(id);
        }
        for(int id:entity.handles)
            handlePoints.insert(id);
    }
    for(const auto &point:sketch.points) {
        if(point.id==0 || usedPoints.contains(point.id) || handlePoints.contains(point.id))
            continue;
        const auto pixel=sketchPixel({point.x,point.y});
        QColor color=status.freePoints.contains(point.id)?free:constrained;
        if(conflictingPoints.contains(point.id))
            color=conflict;
        if(view.selection.points.contains(point.id))
            color=tokens.accent;
        painter.setPen(QPen(color,1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(pixel+QPointF(-5,0),pixel+QPointF(5,0));
        painter.drawLine(pixel+QPointF(0,-5),pixel+QPointF(0,5));
        painter.drawEllipse(pixel,2.5,2.5);
    }
    for(const auto &point:sketch.points) {
        if (!sketchShowPoints)
            break;
        if(point.id!=0 && (!usedPoints.contains(point.id) || handlePoints.contains(point.id)))
            continue;
        const auto pixel=sketchPixel({point.x,point.y});
        if(point.id==0) {
            Theme::icon("ev-origin",constrained).paint(&painter,QRect(qRound(pixel.x())-8,qRound(pixel.y())-8,16,16));
            continue;
        }
        const bool isFree=status.freePoints.contains(point.id);
        QColor color=isFree?free:constrained;
        if(!ownPoints.contains(point.id))
            color=projected;
        if(conflictingPoints.contains(point.id))
            color=conflict;
        if(view.selection.points.contains(point.id))
            color=tokens.accent;
        painter.setPen(QPen(color,1.5));
        painter.setBrush(isFree?QBrush(color):QBrush(Qt::NoBrush));
        painter.drawEllipse(pixel,4,4);
    }

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(pending,2));
    for(const auto &line:view.pendingLines)
        painter.drawLine(sketchPixel(line.p1()),sketchPixel(line.p2()));
    for(const auto &curve:view.pendingCurves) {
        ProfileSegment segment{curve.full?EntityKind::Circle:EntityKind::Arc,curve.start,curve.end,curve.centre,curve.radius,true};
        if(curve.full)
            segment.a=segment.b=curve.centre+QPointF(curve.radius,0);
        painter.drawPolyline(sampled(segment));
    }

    // Picked references stay visible while the dimension follows the cursor.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(tokens.accent,2));
    for (int id : view.dimensionPoints) {
        const auto pixel = sketchPixel(pointPosition(sketch,id));
        painter.drawRect(QRectF(pixel-QPointF(6,6),QSizeF(12,12)));
        painter.drawEllipse(pixel,3,3);
    }
    auto dimensions = sketchShowDimensions ? view.dimensions : QVector<SketchDimensionView>{};
    if (view.dimensionPreview)
        dimensions.append(*view.dimensionPreview);
    for(const auto &dimension:dimensions) {
        painter.save();
        if(dimension.driven)
            painter.setOpacity(150.0/255);
        const bool preview = dimension.constraintId < 0;
        const QColor ink = preview ? tokens.accent : constrained;
        const auto from=sketchPixel(dimension.from);
        const auto to=sketchPixel(dimension.to);
        const auto label=sketchPixel(dimension.label);
        QPointF firstPoint=dimension.from;
        QPointF lastPoint=dimension.to;
        if (dimension.kind == ConstraintKind::HorizontalDistance) {
            firstPoint.setY(dimension.label.y());
            lastPoint.setY(dimension.label.y());
        } else if (dimension.kind == ConstraintKind::VerticalDistance) {
            firstPoint.setX(dimension.label.x());
            lastPoint.setX(dimension.label.x());
        }
        const auto axisFrom=sketchPixel(firstPoint);
        const auto axisTo=sketchPixel(lastPoint);
        const double length=QLineF(axisFrom,axisTo).length();
        const QPointF direction=length>1e-6?(axisTo-axisFrom)/length:QPointF(1,0);
        const QPointF normal(-direction.y(),direction.x());
        const double offset=QPointF::dotProduct(label-axisFrom,normal);
        const auto first=axisFrom+normal*offset;
        const auto last=axisTo+normal*offset;
        painter.setPen(QPen(ink,1,preview?Qt::DashLine:Qt::SolidLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(from,first);
        painter.drawLine(to,last);
        painter.drawLine(first,last);
        const auto arrow=[&](QPointF at,QPointF along) {
            painter.drawLine(at,at+along*7+normal*3);
            painter.drawLine(at,at+along*7-normal*3);
        };
        arrow(first,direction);
        arrow(last,-direction);
        const auto bounds=painter.fontMetrics().boundingRect(dimension.text);
        const QRectF box(label.x()-bounds.width()/2.0-5,label.y()-bounds.height()/2.0-3,bounds.width()+10,bounds.height()+6);
        painter.setBrush(tokens.panel);
        painter.setPen(QPen(tokens.border,1));
        painter.drawRoundedRect(box,3,3);
        painter.setPen(ink);
        painter.drawText(box,Qt::AlignCenter,dimension.text);
        painter.restore();
    }

    const auto glyph=[&](ConstraintKind kind,QPointF pixel,bool hovered,bool inferred) {
        painter.save();
        painter.translate(pixel);
        painter.setBrush(QColor("#2a3344"));
        painter.setPen(QPen(hovered||inferred?tokens.accent:QColor("#4a5874"),1,inferred?Qt::DashLine:Qt::SolidLine));
        painter.drawRoundedRect(QRectF(-8,-8,16,16),3,3);
        if(kind==ConstraintKind::Vertical)
            painter.rotate(90);
        Theme::icon(glyphIcon(kind),QColor("#f2f4f8")).paint(&painter,QRect(-6,-6,12,12));
        painter.restore();
    };
    if (sketchShowConstraints)
        for(const auto &constraint:view.glyphs)
            glyph(constraint.kind,sketchPixel(constraint.anchor),view.hoverConstraint==constraint.constraintId,false);

    if(view.snap.kind!=SnapKind::None && view.snap.kind!=SnapKind::Grid) {
        const auto pixel=sketchPixel(view.snap.point);
        painter.save();
        painter.translate(pixel);
        painter.setPen(QPen(snapColor,1.5));
        painter.setBrush(Qt::NoBrush);
        switch(view.snap.kind) {
        case SnapKind::Endpoint:
            painter.drawRect(QRectF(-4,-4,8,8));
            break;
        case SnapKind::Centre:
            painter.drawEllipse(QPointF(),4,4);
            break;
        case SnapKind::Midpoint:
            painter.drawPolygon(QPolygonF({{0,-5},{5,4},{-5,4}}));
            break;
        case SnapKind::Intersection:
            painter.drawLine(QPointF(-4,-4),QPointF(4,4));
            painter.drawLine(QPointF(-4,4),QPointF(4,-4));
            break;
        case SnapKind::Tangent:
            painter.drawLine(QPointF(-5,-4),QPointF(5,-4));
            painter.drawLine(QPointF(0,-4),QPointF(0,5));
            break;
        case SnapKind::OnCurve:
            painter.drawPolygon(QPolygonF({{-4,-5},{4,-5},{-4,5},{4,5}}));
            break;
        default:
            break;
        }
        painter.drawText(QPointF(12,4),snapName(view.snap.kind));
        painter.restore();
    }
    const auto cursor=sketchPixel(view.cursor);
    if (sketchShowConstraints)
        for(int i=0;i<view.inferred.size();++i)
            glyph(view.inferred[i].kind,cursor+QPointF(18+20*i,-18),false,true);
    // Cursor coordinates in sketch units, snapped when a snap is active, so a
    // point can be placed or checked against a number without typing it.
    if(underMouse()) {
        const QPointF at=view.snap.kind!=SnapKind::None?view.snap.point:view.cursor;
        const QString unit=sketchUnitLabel.isEmpty()?QString():" "+sketchUnitLabel;
        const QString text=QString("x %1   y %2%3").arg(at.x(),0,'g',6).arg(at.y(),0,'g',6).arg(unit);
        painter.save();
        const QFontMetrics metrics(painter.font());
        const QRectF box(0,0,metrics.horizontalAdvance(text)+12,metrics.height()+6);
        QPointF corner=sketchPixel(at)+QPointF(14,16);
        corner.setX(qMin(corner.x(),width()-box.width()-4));
        corner.setY(qMin(corner.y(),height()-box.height()-4));
        QColor back(QColor("#2a3344"));
        back.setAlpha(225);
        painter.setBrush(back);
        painter.setPen(QPen(QColor("#4a5874"),1));
        painter.drawRoundedRect(box.translated(corner),3,3);
        painter.setPen(QColor("#f2f4f8"));
        painter.drawText(box.translated(corner),Qt::AlignCenter,text);
        painter.restore();
    }

    if(view.window) {
        QPolygonF window;
        window<<sketchPixel(view.window->topLeft());
        window<<sketchPixel(view.window->topRight());
        window<<sketchPixel(view.window->bottomRight());
        window<<sketchPixel(view.window->bottomLeft());
        QColor fill=tokens.accent;
        fill.setAlpha(16);
        painter.setBrush(fill);
        painter.setPen(QPen(tokens.accent,1,view.crossing?Qt::DashLine:Qt::SolidLine));
        painter.drawPolygon(window);
    }
    if(sketchShowGrid && std::isfinite(step) && step>0) {
        QColor text=constrained;
        text.setAlpha(190);
        painter.setPen(text);
        painter.setBrush(Qt::NoBrush);
        // The History bar overlays the bottom of the viewport; sit above it.
        const int inset=hud?hud->bottomInset:0;
        painter.drawText(QRectF(8,height()-inset-30,qMax(0,width()-16),18),Qt::AlignRight|Qt::AlignVCenter,
                         QStringLiteral("Grid step: %1").arg(step,0,'g',6));
    }
    painter.restore();
}
