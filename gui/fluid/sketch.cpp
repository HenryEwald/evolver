#include "sketch.h"
#include <QJsonArray>
#include <QSet>
#include <cmath>
#include <limits>
namespace Fluid {
static const QStringList planes={"xy","xz","yz","face"};
static const QStringList kinds={"line","arc","circle","spline","ellipse"};
static const QStringList constraintNames={"coincident","horizontal","vertical","parallel","perpendicular","tangent","equal","symmetric","fixed",
    "point_on_entity","distance","horizontal_distance","vertical_distance","radius","diameter","angle",
    "midpoint","concentric","collinear","curvature"};
QString constraintName(ConstraintKind k) {return constraintNames.value(int(k));}
// R4: a spline's fit and handle points. Returns why it is malformed, or empty.
static QString readSpline(const QJsonObject &e, const QSet<int> &pointIds, SketchEntity *x)
{
    if (!e["fit"].isArray() || !e["handles"].isArray())
        return "spline needs fit and handles arrays";
    for (const auto &v : e["fit"].toArray())
        x->fit.append(v.toInt(-1));
    for (const auto &v : e["handles"].toArray())
        x->handles.append(v.toInt(-2));
    if (x->fit.size() < 2)
        return "spline needs at least two fit points";
    if (x->handles.size() != x->fit.size())
        return "spline needs one handle entry per fit point";
    for (int id : x->fit)
        if (!pointIds.contains(id))
            return "spline refers to a missing fit point";
    for (int id : x->handles)
        if (id != -1 && !pointIds.contains(id))
            return "spline refers to a missing handle point";
    if (x->a != x->fit.first() || x->b != x->fit.last())
        return "spline ends must be its first and last fit points";
    const bool closed = x->a == x->b;
    QSet<int> seen;
    for (int i = 0; i < x->fit.size(); ++i) {
        if (closed && i == x->fit.size() - 1)
            break;
        if (seen.contains(x->fit[i]))
            return "spline repeats a fit point";
        seen.insert(x->fit[i]);
    }
    if (closed && seen.size() < 3)
        return "a closed spline needs three distinct fit points";
    return {};
}
bool constraintRefIsPoint(ConstraintKind k, int j)
{
    if (k == ConstraintKind::Coincident || k == ConstraintKind::Fixed || k == ConstraintKind::Distance)
        return true;
    if (k == ConstraintKind::HorizontalDistance || k == ConstraintKind::VerticalDistance)
        return true;
    if (k == ConstraintKind::Symmetric && j < 2)
        return true;
    if (k == ConstraintKind::PointOnEntity && j == 0)
        return true;
    return k == ConstraintKind::Midpoint && j == 0;
}
QJsonObject Sketch::toJson() const {
    QJsonArray ps,es,cs;
    for(const auto &p:points)ps.append(QJsonObject{{"id",p.id},{"x",p.x},{"y",p.y}});
    for (const auto &e : entities) {
        QJsonObject entity{{"id",e.id},{"kind",kinds.value(int(e.kind))},{"a",e.a},{"b",e.b},{"centre",e.centre},{"radius",e.radius},{"construction",e.construction}};
        // R4: written only when used, so earlier sketches keep their bytes.
        if (e.kind == EntityKind::Spline) {
            QJsonArray fit;
            for (int id : e.fit)
                fit.append(id);
            QJsonArray handles;
            for (int id : e.handles)
                handles.append(id);
            entity["fit"] = fit;
            entity["handles"] = handles;
        }
        if (e.projected)
            entity["projected"] = true;
        es.append(entity);
    }
    for(const auto &c:constraints){QJsonArray refs;for(int r:c.refs)refs.append(r);
        QJsonObject constraint{{"id",c.id},{"kind",constraintName(c.kind)},{"refs",refs},{"expression",c.expression}};
        if (c.driven)
            constraint["driven"] = true;
        if (c.label)
            constraint["label"] = QJsonArray{c.label->x(), c.label->y()};
        cs.append(constraint);
    }
    QJsonObject out{{"id",id},{"name",name},{"plane",planes.value(int(plane))},{"offset",offset},{"face_feature",faceFeature},{"face_index",faceIndex},{"points",ps},{"entities",es},{"constraints",cs}};
    // R5: written only when set, so earlier sketches keep their bytes.
    if (!planeRef.isEmpty())
        out["plane_ref"] = planeRef;
    if (!source.isEmpty()) {
        QJsonObject from;
        if (!source.reference.isEmpty())
            from["reference"] = source.reference;
        from["kind"] = source.kind;
        if (!source.plane.isEmpty())
            from["plane"] = source.plane;
        out["source"] = from;
    }
    return out;
}
std::optional<Sketch> Sketch::fromJson(const QJsonObject &o,QString *error) {
    if(error)error->clear();
    auto fail=[&](QString why)->std::optional<Sketch>{if(error)*error="Sketch: "+why;return {};};
    auto integer=[](const QJsonValue &v){return v.isDouble()&&v.toDouble()>=0&&v.toDouble()<=std::numeric_limits<int>::max()&&std::floor(v.toDouble())==v.toDouble();};
    Sketch s;s.id=o["id"].toString();s.name=o["name"].toString();
    const int p=planes.indexOf(o["plane"].toString("xy"));if(p<0)return fail("unknown plane");s.plane=SketchPlane(p);
    if(s.id.isEmpty())return fail("missing id");
    s.offset=o["offset"].toString("0");s.faceFeature=o["face_feature"].toString();s.faceIndex=o["face_index"].toInt(-1);
    s.planeRef=o["plane_ref"].toString();
    if (o.contains("source")) {
        const QJsonObject from = o["source"].toObject();
        if (!o["source"].isObject() || !from["kind"].isString())
            return fail("malformed source (kind)");
        for (const QString key : {"reference", "plane"})
            if (from.contains(key) && !from[key].isString())
                return fail("malformed source (" + key + ")");
        s.source = {from["reference"].toString(), from["kind"].toString(), from["plane"].toString()};
        if (!QStringList{"section", "profile", "dxf"}.contains(s.source.kind))
            return fail("unknown source kind " + s.source.kind);
    }
    if(s.plane==SketchPlane::Face&&(s.faceFeature.isEmpty()||s.faceIndex<0))return fail("missing face reference");
    for(const QString key:{"points","entities","constraints"})if(!o[key].isArray())return fail("malformed "+key);
    QSet<int> pointIds,entityIds,constraintIds;
    for(const auto &v:o["points"].toArray()){
        auto p=v.toObject();if(!v.isObject()||!integer(p["id"])||!p["x"].isDouble()||!p["y"].isDouble()||!std::isfinite(p["x"].toDouble())||!std::isfinite(p["y"].toDouble()))return fail("malformed point");
        int id=p["id"].toInt();if(pointIds.contains(id))return fail("duplicate point id");pointIds.insert(id);s.points.append({id,p["x"].toDouble(),p["y"].toDouble()});
    }
    for(const auto &v:o["entities"].toArray()){
        auto e=v.toObject();const int kind=kinds.indexOf(e["kind"].toString());if(!v.isObject()||!integer(e["id"])||kind<0)return fail("malformed entity");
        const int id=e["id"].toInt();if(entityIds.contains(id))return fail("duplicate entity id");entityIds.insert(id);
        SketchEntity x{id,EntityKind(kind),e["a"].toInt(-1),e["b"].toInt(-1),e["centre"].toInt(-1),e["radius"].toDouble(),e["construction"].toBool()};
        x.projected = e["projected"].toBool();
        if (x.kind == EntityKind::Spline) {
            const QString why = readSpline(e, pointIds, &x);
            if (!why.isEmpty())
                return fail(why);
            s.entities.append(x);
            continue;
        }
        if(x.kind==EntityKind::Ellipse){
            if(!pointIds.contains(x.centre)||!pointIds.contains(x.a)||!(x.radius>0)||!std::isfinite(x.radius))return fail("ellipse refers to missing centre or axis point or invalid minor radius");
            QPointF centre,axis;for(const auto &p:s.points){if(p.id==x.centre)centre={p.x,p.y};if(p.id==x.a)axis={p.x,p.y};}
            const double major=std::hypot(axis.x()-centre.x(),axis.y()-centre.y());
            if(!(major>0)||!std::isfinite(major))return fail("ellipse needs a nonzero major axis");
            if(x.radius>major)return fail("the minor radius must not exceed the major radius");
            s.entities.append(x);continue;
        }
        if(x.kind!=EntityKind::Circle&&(!pointIds.contains(x.a)||!pointIds.contains(x.b)||x.a==x.b))return fail("entity refers to missing or identical endpoint point");
        if(x.kind!=EntityKind::Line&&(!pointIds.contains(x.centre)||!(x.radius>0)||!std::isfinite(x.radius)))return fail("entity refers to missing centre point or invalid radius");
        s.entities.append(x);
    }
    for(const auto &v:o["constraints"].toArray()){
        auto c=v.toObject();int kind=constraintNames.indexOf(c["kind"].toString());if(!v.isObject()||!integer(c["id"])||kind<0||!c["refs"].isArray())return fail("malformed constraint");
        const int id=c["id"].toInt();if(constraintIds.contains(id))return fail("duplicate constraint id");constraintIds.insert(id);
        SketchConstraint x{id,ConstraintKind(kind),{},c["expression"].toString()};
        for(auto r:c["refs"].toArray()){if(!integer(r))return fail("malformed constraint reference");x.refs.append(r.toInt());}
        x.driven = c["driven"].toBool();
        if (c.contains("label")) {
            const QJsonArray label = c["label"].toArray();
            if (label.size() != 2 || !label[0].isDouble() || !label[1].isDouble())
                return fail("malformed constraint label");
            x.label = QPointF(label[0].toDouble(), label[1].toDouble());
        }
        const auto k=x.kind;const int count=k==ConstraintKind::Symmetric?3:(k==ConstraintKind::Fixed||k==ConstraintKind::Horizontal||k==ConstraintKind::Vertical||k==ConstraintKind::Radius||k==ConstraintKind::Diameter?1:2);
        if(x.refs.size()!=count)return fail("constraint reference count");
        for(int j=0;j<count;++j){const bool point=constraintRefIsPoint(k,j);
            if(!(point?pointIds:entityIds).contains(x.refs[j]))return fail("constraint refers to missing point or entity");}
        if(k==ConstraintKind::Tangent||k==ConstraintKind::Equal||k==ConstraintKind::Concentric)
            for(const auto &en:s.entities)if(en.kind==EntityKind::Ellipse&&x.refs.contains(en.id))return fail("not supported for ellipses yet");
        s.constraints.append(x);
    }
    return s;
}
}
