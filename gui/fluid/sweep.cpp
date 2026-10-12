#include "sweepinternal.h"
#include "obstacleunion.h"
#include <QRegularExpression>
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
    text+="define edge attribute fluid_obstacle_near integer\nprocedure fluid_obstacle_refine() {\n local pass,nlong,cuts,available,used,limited;\n";
    text+=" for(pass:=1;pass<=3;pass+=1) {\n  if breakflag != 0 then return;\n  if facet_count >= "+QString::number(facetBudget)+" then { printf \"WARNING: obstacle facet budget reached; refinement stopped\\n\"; break; };\n";
    text+="  available:="+QString::number(facetBudget)+"-facet_count; used:=0; limited:=0;\n";
    text+="  foreach edge ee do {\n   cuts:=fluid_obstacle_cuts("+crossingArguments("ee")+");\n   ee.fluid_obstacle_near:=0;\n";
    for(int k=0;k<study.obstacles.size();++k) {
        const auto h=study.obstacles[k].halfThickness;
        text+="   if cuts == 0 and ee.length > "+number(1.8*h)+" and\n    fluid_obstacle_dist_"+QString::number(k+1)+
            "((ee.vertex[1].x+ee.vertex[2].x)/2,(ee.vertex[1].y+ee.vertex[2].y)/2,(ee.vertex[1].z+ee.vertex[2].z)/2)-("+
            number(h)+") < "+number(4*h)+"+ee.length/2 then ee.fluid_obstacle_near:=1;\n";
    }
    // Each selected edge adds at most its incident facet count. Reserve that
    // growth before marking, including nonmanifold interfaces with valence >2.
    text+="   if ee.fluid_obstacle_near then {\n    if used+ee.valence <= available then used+=ee.valence\n    else { ee.fluid_obstacle_near:=0; limited:=1; };\n   };\n";
    text+="  };\n  if limited then printf \"WARNING: obstacle facet budget limits this refinement pass\\n\";\n  nlong:=sum(edge,fluid_obstacle_near);\n  if nlong == 0 then break;\n  refine edge fluid_obstacle_edge where fluid_obstacle_edge.fluid_obstacle_near and fluid_obstacle_cuts("+crossingArguments("fluid_obstacle_edge")+")==0;\n  u;\n };\n};\n";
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
}
