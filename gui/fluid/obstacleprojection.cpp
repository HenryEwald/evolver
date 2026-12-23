#include "obstacleprojection.h"
#include "obstacleunion.h"
#include "sweepinternal.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
namespace Fluid {
namespace {
bool inside(const PlateObstacle &o, QPointF p)
{
    for (const auto &piece : o.pieces) {
        bool contains = piece.size() >= 3;
        for (int k = 0; k < piece.size(); ++k) {
            const QPointF a = piece[k];
            const QPointF delta = piece[(k + 1) % piece.size()] - a;
            contains = contains && delta.x() * (p.y() - a.y()) - delta.y() * (p.x() - a.x()) >= 0;
        }
        if (contains)
            return true;
    }
    return false;
}
QString number(double value)
{
    return SweepDetail::number(value);
}
QString coordinate(Vec3 axis, Vec3 origin, const QStringList &names)
{
    QStringList terms;
    const double coefficients[] = {axis.x, axis.y, axis.z};
    const double offsets[] = {origin.x, origin.y, origin.z};
    for (int k = 0; k < 3; ++k) {
        if (coefficients[k] == 0)
            continue;
        terms.append("(" + number(coefficients[k]) + ")*(" + names[k] + "-(" + number(offsets[k]) + "))");
    }
    return terms.isEmpty() ? QString("0") : "(" + terms.join('+') + ")";
}
QString insideExpression(const PlateObstacle &o)
{
    QStringList pieces;
    for (const auto &piece : o.pieces) {
        QStringList sides;
        for (int k = 0; k < piece.size(); ++k) {
            const QPointF a = piece[k];
            const QPointF delta = piece[(k + 1) % piece.size()] - a;
            sides.append("(" + number(delta.x()) + "*(rimv-(" + number(a.y()) + "))-("
                + number(delta.y()) + ")*(rimu-(" + number(a.x()) + "))>=0)");
        }
        pieces.append("(" + sides.join(" and ") + ")");
    }
    return "(" + pieces.join(" or ") + ")";
}
QString rimProcedure(const PlateObstacle &o, int index)
{
    const bool ring = o.ringOuter > 0;
    const auto edges = ring ? QVector<PlateBoundaryEdge>() : plateBoundary(o);
    if (edges.isEmpty() && !ring)
        return {};
    const QString suffix = QString::number(index);
    const QStringList world{"fluid_obstacle_mid_x", "fluid_obstacle_mid_y", "fluid_obstacle_mid_z"};
    QString text = "procedure fluid_obstacle_rim_" + suffix + "() {\n"
        " local rimu,rimv,rimnormal,bestu,bestv,bestdist,outu,outv,tt,qu,qv,delta,radial,distance,isinside;\n";
    text += " if " + SweepDetail::wrapExpression(plateDistanceText(o, world)) + " >= (" + number(o.halfThickness) + ") then return;\n";
    text += " rimu:=" + coordinate(o.eu, o.origin, world) + ";\n";
    text += " rimv:=" + coordinate(o.ev, o.origin, world) + ";\n";
    text += " rimnormal:=" + coordinate(o.n, o.origin, world) + ";\n";
    if (ring) {
        // The nearest point of the nearer rim circle, exactly.
        const QString opening = "(" + number(o.ringOpening) + ")", outer = "(" + number(o.ringOuter) + ")";
        text += " radial:=sqrt(rimu^2+rimv^2);\n isinside:=(radial >= " + opening + " and radial <= " + outer + ");\n"
            " delta:=(radial-" + opening + " <= " + outer + "-radial ? " + opening + " : " + outer + ");\n"
            " outu:=(radial > 0 ? rimu/radial : 1); outv:=(radial > 0 ? rimv/radial : 0);\n"
            " bestu:=delta*outu; bestv:=delta*outv; bestdist:=(radial-delta)^2;\n"
            " if delta == " + opening + " then { outu:=-outu; outv:=-outv; };\n";
    } else
        text += " isinside:=" + SweepDetail::wrapExpression(insideExpression(o)) + ";\n bestdist:=-1;\n";
    for (const auto &edge : edges) {
        const QPointF direction = edge.b - edge.a;
        const double squared = QPointF::dotProduct(direction, direction);
        const double length = std::sqrt(squared);
        text += " tt:=minimum(1,maximum(0,((rimu-(" + number(edge.a.x()) + "))*(" + number(direction.x())
            + ")+(rimv-(" + number(edge.a.y()) + "))*(" + number(direction.y()) + "))/(" + number(squared) + ")));\n";
        text += " qu:=(tt==0 ? (" + number(edge.a.x()) + ") : (tt==1 ? (" + number(edge.b.x())
            + ") : (" + number(edge.a.x()) + ")+tt*(" + number(direction.x()) + ")));\n";
        text += " qv:=(tt==0 ? (" + number(edge.a.y()) + ") : (tt==1 ? (" + number(edge.b.y())
            + ") : (" + number(edge.a.y()) + ")+tt*(" + number(direction.y()) + ")));\n";
        text += " delta:=(qu-rimu)^2+(qv-rimv)^2;\n if bestdist < 0 or delta < bestdist then {\n"
            "  bestdist:=delta; bestu:=qu; bestv:=qv;\n";
        text += "  outu:=(" + number(direction.y() / length) + "); outv:=(" + number(-direction.x() / length) + ");\n };\n";
    }
    const double origins[] = {o.origin.x, o.origin.y, o.origin.z};
    const double eu[] = {o.eu.x, o.eu.y, o.eu.z};
    const double ev[] = {o.ev.x, o.ev.y, o.ev.z};
    const double normal[] = {o.n.x, o.n.y, o.n.z};
    auto place = [&]() {
        QString placed;
        for (int k = 0; k < 3; ++k)
            placed += " " + world[k] + ":=(" + number(origins[k]) + ")+(" + number(eu[k]) + ")*rimu+("
                + number(ev[k]) + ")*rimv+(" + number(normal[k]) + ")*rimnormal;\n";
        return placed;
    };
    // For any inside point with n!=0 the face (straight along the normal,
    // keeping (u,v)) is the true nearest feasible point. The rim is still
    // preferred when the rim distance d <= h-|n|: near the rim a normal move
    // can fold the divider onto an endpoint already on the face.
    text += " distance:=sqrt(bestdist);\n if isinside and rimnormal != 0 and (" + number(o.halfThickness)
        + ")-abs(rimnormal) < distance then {\n  rimnormal:=(rimnormal > 0 ? (" + number(o.halfThickness)
        + ") : -(" + number(o.halfThickness) + "));\n" + place() + "  fluid_obstacle_mid_changed:=1; return;\n };\n";
    text += " if isinside and distance > (" + number(o.halfThickness) + ") then {\n"
        "  fluid_obstacle_mid_valid:=0; return;\n };\n";
    text += " if distance > 0 then {\n"
        "  outu:=(isinside ? bestu-rimu : rimu-bestu)/distance;\n"
        "  outv:=(isinside ? bestv-rimv : rimv-bestv)/distance;\n };\n";
    text += " radial:=sqrt(maximum(0,(" + number(o.halfThickness) + ")^2-rimnormal^2));\n"
        " rimu:=bestu+radial*outu; rimv:=bestv+radial*outv;\n";
    return text + place() + " fluid_obstacle_mid_changed:=1;\n};\n";
}
QString atCandidate(QString formula)
{
    formula.remove(QRegularExpression("\\s*=\\s*0\\s*$"));
    const QRegularExpression coordinates("\\b([xyz])\\b");
    QString result;
    int end = 0;
    auto matches = coordinates.globalMatch(formula);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += formula.mid(end, match.capturedStart() - end) + "fluid_obstacle_mid_" + match.captured(1);
        end = match.capturedEnd();
    }
    result += formula.mid(end);
    return SweepDetail::wrapExpression(result);
}
}
std::optional<Vec3> obstacleRimPoint(const PlateObstacle &o, Vec3 midpoint)
{
    if (plateDistance(o, midpoint) >= o.halfThickness)
        return midpoint;
    const Vec3 offset = midpoint - o.origin;
    const double normal = dot(offset, o.n);
    const QPointF p(dot(offset, o.eu), dot(offset, o.ev));
    QPointF nearest, outward;
    double best = INFINITY;
    const bool ring = o.ringOuter > 0;
    const double rho = std::hypot(p.x(), p.y());
    if (ring) {
        const bool opening = rho - o.ringOpening <= o.ringOuter - rho;
        const QPointF away = rho > 0 ? p / rho : QPointF(1, 0);
        const double radius = opening ? o.ringOpening : o.ringOuter;
        nearest = away * radius;
        outward = opening ? -away : away;
        best = (rho - radius) * (rho - radius);
    }
    for (const auto &edge : ring ? QVector<PlateBoundaryEdge>() : plateBoundary(o)) {
        const QPointF direction = edge.b - edge.a;
        const double squared = QPointF::dotProduct(direction, direction);
        const double t = std::clamp(QPointF::dotProduct(p - edge.a, direction) / squared, 0.0, 1.0);
        const QPointF q = t == 0 ? edge.a : t == 1 ? edge.b : edge.a + direction * t;
        const double distance = QPointF::dotProduct(q - p, q - p);
        if (distance < best) {
            best = distance;
            nearest = q;
            outward = QPointF(direction.y(), -direction.x()) / std::sqrt(squared);
        }
    }
    const double distance = std::sqrt(best);
    const bool inRegion = ring ? rho >= o.ringOpening && rho <= o.ringOuter : inside(o, p);
    if (!std::isfinite(distance))
        return {};
    if (inRegion && normal != 0 && o.halfThickness - std::fabs(normal) < distance) {
        const Vec3 result = o.origin + o.eu * p.x() + o.ev * p.y()
            + o.n * (normal > 0 ? o.halfThickness : -o.halfThickness);
        return std::isfinite(norm(result)) ? std::optional<Vec3>(result) : std::nullopt;
    }
    if (inRegion && distance > o.halfThickness)
        return {};
    if (distance > 0)
        outward = (inRegion ? nearest - p : p - nearest) / distance;
    const double radial = std::sqrt(std::max(0.0, o.halfThickness * o.halfThickness - normal * normal));
    const QPointF rim = nearest + outward * radial;
    const Vec3 result = o.origin + o.eu * rim.x() + o.ev * rim.y() + o.n * normal;
    if (!std::isfinite(norm(result)))
        return {};
    return result;
}
double obstacleMidpointTolerance(const PlateObstacle &o)
{
    return std::min(1e-10, o.halfThickness * 1e-8);
}
std::optional<Vec3> obstacleMidpoint(const QVector<PlateObstacle> &groups, Vec3 midpoint)
{
    // Mirrors fluid_obstacle_midpoint: three passes over every group, then
    // the same clearance audit that the emitted procedure applies.
    Vec3 point = midpoint;
    bool changed = false;
    for (int pass = 0; pass < 3; ++pass) {
        for (const auto &group : groups) {
            if (plateDistance(group, point) >= group.halfThickness)
                continue;
            const auto moved = obstacleRimPoint(group, point);
            if (!moved)
                return {};
            point = *moved;
            changed = true;
        }
    }
    if (!changed)
        return point;
    for (const auto &group : groups)
        if (plateDistance(group, point) < group.halfThickness - obstacleMidpointTolerance(group))
            return {};
    return point;
}
QVector<PlateObstacle> obstacleProjectionGroups(const GeneratedStudy &study)
{
    QStringList errors;
    const auto copies = obstacleCrossingGroups(study.obstacles, &errors);
    if (!errors.isEmpty())
        return {};
    QVector<PlateObstacle> groups;
    QSet<QString> formulas;
    for (const auto &copy : copies) {
        const QString formula = plateFormula(copy);
        if (!formulas.contains(formula)) {
            formulas.insert(formula);
            groups.append(copy);
        }
    }
    return groups;
}
QString obstacleProjectionText(const GeneratedStudy &study)
{
    const auto groups = obstacleProjectionGroups(study);
    if (groups.isEmpty())
        return {};
    QString text = "fluid_obstacle_mid_x:=0; fluid_obstacle_mid_y:=0; fluid_obstacle_mid_z:=0;\n"
        "fluid_obstacle_mid_valid:=1; fluid_obstacle_mid_changed:=0; fluid_obstacle_mid_fold:=0;\n";
    text += "function real fluid_obstacle_tri_area(integer facetid) {\n local ax,ay,az,bx,by,bz;\n";
    for (int k = 0; k < 3; ++k) {
        const QString axis = QStringList{"x", "y", "z"}[k];
        text += " a" + axis + ":=facet[facetid].vertex[2]." + axis + "-facet[facetid].vertex[1]." + axis + ";\n";
        text += " b" + axis + ":=facet[facetid].vertex[3]." + axis + "-facet[facetid].vertex[1]." + axis + ";\n";
    }
    text += " return (ay*bz-az*by)^2+(az*bx-ax*bz)^2+(ax*by-ay*bx)^2;\n};\n";
    text += "function real fluid_obstacle_child_area(real ax,real ay,real az,real bx,real by,real bz,real cx,real cy,real cz) {\n"
        " local ux,uy,uz,vx,vy,vz;\n"
        " ux:=bx-ax; uy:=by-ay; uz:=bz-az;\n"
        " vx:=cx-ax; vy:=cy-ay; vz:=cz-az;\n"
        " return (uy*vz-uz*vy)^2+(uz*vx-ux*vz)^2+(ux*vy-uy*vx)^2;\n};\n";
    text += "function real fluid_obstacle_child_orient(real ax,real ay,real az,real bx,real by,real bz,real rx,real ry,real rz,real cx,real cy,real cz) {\n"
        " local ux,uy,uz,vx,vy,vz,nx,ny,nz,firstdot,seconddot;\n"
        " ux:=bx-ax; uy:=by-ay; uz:=bz-az;\n"
        " vx:=cx-ax; vy:=cy-ay; vz:=cz-az;\n"
        " nx:=uy*vz-uz*vy; ny:=uz*vx-ux*vz; nz:=ux*vy-uy*vx;\n"
        " ux:=rx-ax; uy:=ry-ay; uz:=rz-az;\n"
        " firstdot:=(uy*vz-uz*vy)*nx+(uz*vx-ux*vz)*ny+(ux*vy-uy*vx)*nz;\n"
        " ux:=bx-rx; uy:=by-ry; uz:=bz-rz;\n"
        " vx:=cx-rx; vy:=cy-ry; vz:=cz-rz;\n"
        " seconddot:=(uy*vz-uz*vy)*nx+(uz*vx-ux*vz)*ny+(ux*vy-uy*vx)*nz;\n"
        " return minimum(firstdot,seconddot);\n};\n";
    for (int k = 0; k < groups.size(); ++k) {
        const auto procedure = rimProcedure(groups[k], k + 1);
        if (procedure.isEmpty())
            return {};
        text += procedure;
    }
    text += "procedure fluid_obstacle_mid_audit(integer parent) {\n";
    const QStringList world{"fluid_obstacle_mid_x", "fluid_obstacle_mid_y", "fluid_obstacle_mid_z"};
    for (const auto &group : groups)
        text += " if " + SweepDetail::wrapExpression(plateDistanceText(group, world)) + " < (" + number(group.halfThickness)
            + ")-(" + number(obstacleMidpointTolerance(group)) + ") then fluid_obstacle_mid_valid:=0;\n";
    text += " if edge[parent].fixed then fluid_obstacle_mid_valid:=0;\n";
    for (const auto &boundary : study.model.boundaries)
        text += " if edge[parent].on_boundary " + boundary.sourceLabel + " then fluid_obstacle_mid_valid:=0;\n";
    for (const auto &constraint : study.model.constraints) {
        if (!study.freeConstraintIds.contains(constraint.authorId)) {
            // A contact-line/boundary initializer needs that representation's
            // own parameters. Refuse it rather than silently moving the line.
            text += " if " + (constraint.global ? QString("1") : "edge[parent].on_constraint " + constraint.sourceLabel)
                + " then fluid_obstacle_mid_valid:=0;\n";
            continue;
        }
        // The divider inherits its parent edge's constraints.
        const QString scope = constraint.global ? QString("1")
            : "edge[parent].on_constraint " + constraint.sourceLabel;
        text += " if " + scope + " and (" + atCandidate(constraint.formula) + ") < -1e-10 then fluid_obstacle_mid_valid:=0;\n";
    }
    text += "};\nprocedure fluid_obstacle_midpoint(integer parent,real mx,real my,real mz) {\n local pass,tailid,headid;\n"
        " fluid_obstacle_mid_x:=mx; fluid_obstacle_mid_y:=my; fluid_obstacle_mid_z:=mz;\n"
        " fluid_obstacle_mid_valid:=1; fluid_obstacle_mid_changed:=0; fluid_obstacle_mid_fold:=0;\n"
        " for(pass:=1;pass<=3;pass+=1) {\n";
    for (int k = 0; k < groups.size(); ++k)
        text += "  fluid_obstacle_rim_" + QString::number(k + 1) + "();\n  if fluid_obstacle_mid_valid == 0 then return;\n";
    text += " };\n if fluid_obstacle_mid_changed == 0 then return;\n";
    // A moved divider is defined only for flat linear, non-wrapped edges:
    // quadratic/Lagrange midpoints and periodic or quotient wraps are refused.
    if (study.model.settings.order != "linear" || !study.model.settings.periodic.isEmpty()
        || !study.model.settings.symmetryGroup.isEmpty())
        text += " printf \"ERROR: obstacle divider cannot move in a nonlinear or wrapped model; refinement refused\\n\"; abort;\n";
    // A non-finite divider passes every comparison-based audit. Refuse it
    // as a hard (non-fold) failure before any audit can misclassify it.
    text += " if not (fluid_obstacle_mid_x == fluid_obstacle_mid_x and fluid_obstacle_mid_y == fluid_obstacle_mid_y"
        " and fluid_obstacle_mid_z == fluid_obstacle_mid_z) then {\n  fluid_obstacle_mid_valid:=0; return;\n };\n";
    text += " fluid_obstacle_mid_audit(parent);\n if fluid_obstacle_mid_valid == 0 then return;\n"
        " tailid:=edge[parent].vertex[1].id; headid:=edge[parent].vertex[2].id;\n"
        " foreach edge[parent].facet fluid_obstacle_parent_facet do {\n"
        // An already-degenerate parent is a hard failure, never a fold skip.
        "  if not (fluid_obstacle_tri_area(fluid_obstacle_parent_facet.id) > 0) then {\n"
        "   fluid_obstacle_mid_valid:=0; return;\n  };\n"
        "  foreach fluid_obstacle_parent_facet.vertex fluid_obstacle_third do {\n"
        "   if fluid_obstacle_third.id != tailid and fluid_obstacle_third.id != headid then {\n";
    for (const QString &endpoint : {QString("tailid"), QString("headid")}) {
        QStringList args;
        for (const QString &axis : {QString("x"), QString("y"), QString("z")})
            args.append("vertex[" + endpoint + "]." + axis);
        args += world;
        for (const QString &axis : {QString("x"), QString("y"), QString("z")})
            args.append("fluid_obstacle_third." + axis);
        text += "    if not (fluid_obstacle_child_area(" + args.join(',') + ") > 0) then { fluid_obstacle_mid_valid:=0; fluid_obstacle_mid_fold:=1; };\n";
    }
    QStringList oriented;
    for (const QString &endpoint : {QString("tailid"), QString("headid")})
        for (const QString &axis : {QString("x"), QString("y"), QString("z")})
            oriented.append("vertex[" + endpoint + "]." + axis);
    oriented += world;
    for (const QString &axis : {QString("x"), QString("y"), QString("z")})
        oriented.append("fluid_obstacle_third." + axis);
    text += "    if not (fluid_obstacle_child_orient(" + oriented.join(',') + ") > 0) then { fluid_obstacle_mid_valid:=0; fluid_obstacle_mid_fold:=1; };\n";
    return text + "   };\n  };\n };\n};\n";
}
}
