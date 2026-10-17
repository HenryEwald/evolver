#include "sweepinternal.h"
#include "obstacleunion.h"
#include "obstacleprojection.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace SweepDetail {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
QString crossingArguments(const QString &edge)
{
    const QString prefix=edge.isEmpty()?QString():edge+".";
    QStringList args;
    for(int endpoint=1;endpoint<=2;++endpoint)
        for(const auto &axis:QStringList{"x","y","z"})
            args.append(prefix+"vertex["+QString::number(endpoint)+"]."+axis);
    return args.join(",");
}
QString wrapExpression(const QString &source)
{
    // Break only between complete tokens, preserving exponents and two-character operators.
    const QRegularExpression tokens("(?:[A-Za-z_][A-Za-z_0-9]*|(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?|<=|>=|==|!=|&&|\\|\\||[^\\s])");
    QString result;
    int width=0;
    auto matches=tokens.globalMatch(source);
    while(matches.hasNext()) {
        const auto token=matches.next().captured();
        if(width+token.size()+1>700) {
            result+="\n    ";
            width=4;
        }
        if(width>0) {
            result+=' ';
            ++width;
        }
        result+=token;
        width+=token.size();
    }
    return result;
}
}
QString obstacleProcedureText(const GeneratedStudy &study,double,int facetBudget)
{
    using namespace SweepDetail;
    if(study.obstacles.isEmpty()||facetBudget<=0)
        return {};
    QStringList errors;
    const auto groups=obstacleCrossingGroups(study.obstacles,&errors);
    if(!errors.isEmpty()||groups.size()!=study.obstacles.size())
        return {};
    QString text="fluid_obstacle_crossings := 0;\nfluid_obstacle_deepest := 0;\n";
    QStringList cuts;
    const QRegularExpression coordinate("\\b([xyz])([12])\\b");
    for(int k=0;k<study.obstacles.size();++k) {
        const auto index=QString::number(k+1);
        text+="function real fluid_obstacle_dist_"+index+"(real xx,real yy,real zz) {\n return "+
            wrapExpression(plateDistanceText(study.obstacles[k],{"xx","yy","zz"}))+";\n};\n";
        const auto raw=crossingDepthText(groups[k]);
        QString depth;
        int end=0;
        auto matches=coordinate.globalMatch(raw);
        while(matches.hasNext()) {
            const auto match=matches.next();
            depth+=raw.mid(end,match.capturedStart()-end)+"a"+match.captured();
            end=match.capturedEnd();
        }
        depth+=raw.mid(end);
        text+="function real fluid_obstacle_depth_"+index+"(real ax1,real ay1,real az1,real ax2,real ay2,real az2) {\n return "+wrapExpression(depth)+";\n};\n";
        cuts.append("fluid_obstacle_depth_"+index+"(ax1,ay1,az1,ax2,ay2,az2)>"+number(study.obstacles[k].halfThickness));
    }
    text+="function real fluid_obstacle_cuts(real ax1,real ay1,real az1,real ax2,real ay2,real az2) {\n return "+wrapExpression(cuts.join(" or "))+";\n};\n";
    const auto projection = obstacleProjectionText(study);
    if (projection.isEmpty())
        return {};
    text += projection;
    text+="define edge attribute fluid_obstacle_near integer\nprocedure fluid_obstacle_refine() {\n local pass,nlong,cuts,chord,skipped,available,used,limited,oldfacets,midvertex,parenttail,parenthead;\n";
    text+=" for(pass:=1;pass<=3;pass+=1) {\n  if breakflag != 0 then return;\n  if facet_count >= "+QString::number(facetBudget)+" then { printf \"WARNING: obstacle facet budget reached; refinement stopped\\n\"; break; };\n";
    text+="  available:="+QString::number(facetBudget)+"-facet_count; used:=0; limited:=0; skipped:=0;\n";
    double shortestEdge = INFINITY;
    for (const auto &obstacle : study.obstacles)
        shortestEdge = std::min(shortestEdge, 1.8 * obstacle.halfThickness);
    // Straight chord length from the endpoint coordinates. The engine's edge
    // length attribute calls calc_edge(), which re-integrates every constraint
    // energy/content on the edge; in wetted tanks that made this scan dominate
    // a gate (about 0.9 ms per read). The chord is the linear edge length and
    // only feeds this refinement heuristic.
    // An edge below every length threshold cannot be selected. Avoid the
    // physical-union crossing calculation for those already-refined edges.
    text+="  foreach edge ee do {\n   cuts:=1;\n   ee.fluid_obstacle_near:=0;\n"
        "   chord:=sqrt((ee.vertex[2].x-ee.vertex[1].x)^2+(ee.vertex[2].y-ee.vertex[1].y)^2+(ee.vertex[2].z-ee.vertex[1].z)^2);\n";
    text += "   if chord > " + number(shortestEdge) + " then cuts:=fluid_obstacle_cuts(" + crossingArguments("ee") + ");\n";
    for(int k=0;k<study.obstacles.size();++k) {
        const auto h=study.obstacles[k].halfThickness;
        text+="   if cuts == 0 and chord > "+number(1.8*h)+" and\n    fluid_obstacle_dist_"+QString::number(k+1)+
            "((ee.vertex[1].x+ee.vertex[2].x)/2,(ee.vertex[1].y+ee.vertex[2].y)/2,(ee.vertex[1].z+ee.vertex[2].z)/2)-("+
            number(h)+") < "+number(4*h)+"+chord/2 then ee.fluid_obstacle_near:=1;\n";
    }
    // Each selected edge adds at most its incident facet count. Reserve that
    // growth before marking, including nonmanifold interfaces with valence >2.
    text+="   if ee.fluid_obstacle_near then {\n    if used+ee.valence <= available then used+=ee.valence\n    else { ee.fluid_obstacle_near:=0; limited:=1; };\n   };\n";
    text+="  };\n  if limited then printf \"WARNING: obstacle facet budget limits this refinement pass\\n\";\n  nlong:=sum(edge,fluid_obstacle_near);\n  if nlong == 0 then break;\n";
    // The midpoint is computed and audited before changing topology. Clear the
    // selection before dividing: children inherit attributes and must not be
    // revisited by this dynamic foreach pass or consume an unreserved budget.
    text += "  oldfacets:=facet_count;\n"
        "  foreach edge fluid_obstacle_edge where fluid_obstacle_edge.fluid_obstacle_near do {\n"
        "   fluid_obstacle_edge.fluid_obstacle_near:=0;\n"
        "   if fluid_obstacle_cuts(" + crossingArguments("fluid_obstacle_edge") + ")==0 then {\n"
        "    fluid_obstacle_midpoint(fluid_obstacle_edge.id,\n"
        "     (fluid_obstacle_edge.vertex[1].x+fluid_obstacle_edge.vertex[2].x)/2,\n"
        "     (fluid_obstacle_edge.vertex[1].y+fluid_obstacle_edge.vertex[2].y)/2,\n"
        "     (fluid_obstacle_edge.vertex[1].z+fluid_obstacle_edge.vertex[2].z)/2);\n"
        "    if fluid_obstacle_mid_valid == 0 and fluid_obstacle_mid_fold == 0 then { printf \"ERROR: obstacle rounded midpoint is incompatible with active constraints; refinement refused\\n\"; abort; };\n"
        // A divider that would fold or flatten an incident facet leaves this
        // non-crossing edge undivided: its chord is a valid discretization of
        // the rounded rim, and later equiangulation may replace it.
        "    if fluid_obstacle_mid_fold then skipped+=1;\n"
        "    if fluid_obstacle_mid_valid then {\n"
        "    if facet_count+fluid_obstacle_edge.valence > " + QString::number(facetBudget)
        + " then { printf \"WARNING: obstacle facet budget reached; refinement stopped\\n\"; set edge fluid_obstacle_near 0; return; };\n"
        "    parenttail:=fluid_obstacle_edge.vertex[1].id; parenthead:=fluid_obstacle_edge.vertex[2].id;\n"
        "    refine edge[fluid_obstacle_edge.id];\n"
        "    midvertex:=fluid_obstacle_edge.vertex[2].id;\n"
        "    if midvertex == parenttail or midvertex == parenthead then { printf \"ERROR: obstacle refinement did not preserve divider identity\\n\"; abort; };\n"
        "    if fluid_obstacle_mid_changed then {\n"
        "     vertex[midvertex].x:=fluid_obstacle_mid_x;\n"
        "     vertex[midvertex].y:=fluid_obstacle_mid_y;\n"
        "     vertex[midvertex].z:=fluid_obstacle_mid_z;\n"
        "     fluid_obstacle_mid_x:=vertex[midvertex].x; fluid_obstacle_mid_y:=vertex[midvertex].y; fluid_obstacle_mid_z:=vertex[midvertex].z;\n"
        "     fluid_obstacle_mid_audit(fluid_obstacle_edge.id);\n"
        "     if fluid_obstacle_mid_valid == 0 then { printf \"ERROR: obstacle midpoint failed its active constraint audit\\n\"; abort; };\n"
        "     foreach vertex[midvertex].facet fluid_obstacle_facet do {\n"
        "      if not (fluid_obstacle_tri_area(fluid_obstacle_facet.id) > 0) then { printf \"ERROR: obstacle rounded midpoint produces a degenerate facet\\n\"; abort; };\n"
        "     };\n"
        "    };\n"
        "    };\n"
        "   };\n"
        "  };\n  if skipped > 0 then printf \"WARNING: obstacle refinement skipped %d edges whose divider would fold a facet\\n\",skipped;\n"
        // Fold skips do not change the mesh. Repeated equiangulation in that
        // case perturbs relaxation even though no refinement took place.
        "  if facet_count == oldfacets then break;\n  u;\n };\n};\n";
    text+="procedure fluid_obstacle_check() {\n local cuts,depth;\n fluid_obstacle_crossings:=0; fluid_obstacle_deepest:=0;\n foreach edge ee do {\n  cuts:=0;\n";
    for(int k=0;k<study.obstacles.size();++k)
        text+="  depth:=fluid_obstacle_depth_"+QString::number(k+1)+"("+crossingArguments("ee")+");\n  if depth > "+number(study.obstacles[k].halfThickness)+
            " then { cuts:=1; fluid_obstacle_deepest:=maximum(fluid_obstacle_deepest,depth); };\n";
    text+="  fluid_obstacle_crossings+=cuts;\n };\n printf \"fluid_report obstacle_crossings %d deepest %.6g\\n\",fluid_obstacle_crossings,fluid_obstacle_deepest;\n};\n";
    // A post-refine check cannot protect the parent. Preserve the global r topology
    // by refusing that whole pass before it splits an already-crossing edge.
    text+="procedure fluid_obstacle_budget_guard(real extra) {\n if breakflag != 0 then abort;\n if facet_count+extra > "+QString::number(facetBudget)+" then { printf \"WARNING: obstacle facet budget reached; scheduled refinement refused\\n\"; abort; };\n};\n";
    text+="procedure fluid_obstacle_guard() {\n if breakflag != 0 then abort;\n fluid_obstacle_check();\n if fluid_obstacle_crossings > 0 then { printf \"ERROR: global refinement refused: obstacle crossing parent\\n\"; abort; };\n fluid_obstacle_budget_guard(3*facet_count);\n};\n";
    return text;
}
QVector<SweepRow> parseSweep(const QString &transcript)
{
    QVector<SweepRow> rows;
    for(const auto &line:transcript.split('\n')) {
        const auto fields=line.trimmed().split(',');
        if(fields.size()!=14||fields[0]!="FLUID_SWEEP")
            continue;
        bool valid=!fields[3].trimmed().isEmpty();
        auto real=[&](int index) {
            bool ok=false;
            const double value=fields[index].toDouble(&ok);
            valid&=ok&&std::isfinite(value);
            return value;
        };
        auto integer=[&](int index) {
            bool ok=false;
            const int value=fields[index].toInt(&ok);
            valid&=ok&&value>=0;
            return value;
        };
        SweepRow row;
        row.value=real(1);
        row.bond=real(2);
        row.start=fields[3].trimmed();
        row.vGas=real(4);
        row.gasCentroid={real(5),real(6),real(7)};
        row.liquidCentroid={real(8),real(9),real(10)};
        row.energy=real(11);
        row.crossings=integer(12);
        row.iterations=integer(13);
        if(valid)
            rows.append(row);
    }
    return rows;
}
void SeamRowCollector::missing()
{
    if (pending >= 0) {
        collected[pending].state = "missing audit";
        pending = -1;
    }
}
void SeamRowCollector::line(const QString &raw)
{
    const auto text = raw.trimmed();
    if (ended) return;
    if (text == "SWEEP_BEGIN_" + context.runId) {
        if (started) { missing(); messages.append("duplicate begin marker"); }
        started = true;
        return;
    }
    if (!started) return;
    if (text == "SWEEP_END_" + context.runId) {
        missing(); ended = receivedEnd = true; return;
    }
    if (text.startsWith("SWEEP_BEGIN_") || text.startsWith("SWEEP_END_")) {
        missing(); messages.append("foreign run marker"); ended = true; return;
    }
    if (text.startsWith("FLUID_SWEEP")) {
        missing();
        const auto parsed = parseSweep(text);
        if (parsed.size() != 1) { messages.append("malformed sweep row"); return; }
        auto row = parsed[0];
        row.seam = true; row.seed = context.seed; row.runId = context.runId;
        row.expectedEuler = context.expectedEuler; row.meshTarget = context.meshTarget;
        row.postPush = context.postPushStarts.contains(row.start);
        row.state = "pending audit";
        collected.append(row); pending = collected.size() - 1;
        return;
    }
    if (!text.startsWith("FLUID_SEAM_AUDIT")) return;
    if (pending < 0) { messages.append("orphan or duplicate audit"); return; }
    auto &row = collected[pending];
    const auto audit = parseSeamAudit(text);
    if (!audit || audit->seed != context.seed) {
        row.state = audit ? "seed mismatch" : "malformed audit";
        messages.append(row.state); pending = -1; return;
    }
    row.audit = audit;
    const auto tankCentroid = context.tankVolume > 0 ? context.tankMoment * (1 / context.tankVolume) : Vec3{};
    row.state = audit->euler != context.expectedEuler ? "topology" :
        seamRowState(*audit, context.meshTarget, row.bond, context.acceleration, tankCentroid,
                     row.gasCentroid, row.liquidCentroid, row.vGas);
    if (row.state == "valid" && audit->facets < 3000) row.state = "mesh";
    if (row.state == "valid" && !(row.vGas > 0 && row.vGas < context.tankVolume)) row.state = "volume";
    if (row.state == "valid" && row.crossings) row.state = "constraint";
    if (row.state == "valid" && row.bond != context.bond) row.state = "Bond mismatch";
    pending = -1;
}
void SeamRowCollector::append(const QString &chunk)
{
    if (ended) return;
    // Bound storage even when a producer never emits a newline. Discard the
    // entire overlong line so a trailing audit cannot certify a partial row.
    for (const auto c : chunk) {
        if (c == '\n') {
            if (!discarding) line(buffer);
            buffer.clear(); discarding = false;
            if (ended) break;
        } else if (!discarding) {
            if (buffer.size() >= 65536) {
                buffer.clear(); discarding = true; missing(); messages.append("output line exceeded 64KiB");
            } else buffer += c;
        }
    }
}
void SeamRowCollector::finish()
{
    missing(); buffer.clear(); discarding = false; ended = true;
}
}
