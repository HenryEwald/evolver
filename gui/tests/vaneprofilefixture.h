#pragma once
#include "zerovanefixture.h"
#include "../mcp/designops.h"
#include <QJsonArray>
#include <cmath>
namespace VaneProfileFixture {
inline Fluid::FluidDesign design(int family,QString *error)
{
    using namespace Fluid;
    FluidDesign d;*error=ZeroVaneFixture::build(&d);
    if(!error->isEmpty())return d;
    auto loop=[](const QVector<QPointF> &p){QJsonArray a;for(const auto &v:p)a.append(QJsonArray{v.x(),v.y()});return a;};
    const QJsonArray outer=loop({{0.55,0},{0,0.55},{-0.55,0},{0,-0.55}});
    const QJsonArray hole=loop({{0.15,0},{0,0.15},{-0.15,0},{0,-0.15}});
    QJsonArray vane{loop({{0.7,-0.8},{1.3,-0.8},{1.3,0.8},{0.7,0.8}})};
    if(family==1) {
        QVector<QPointF> opening;
        for(int i=0;i<12;++i){const double a=2*std::acos(-1.0)*i/12;opening.append({0.5+0.45*std::cos(a),0.45*std::sin(a)});}
        vane={loop({{0,-1.3},{1.3,-1.3},{1.3,1.3},{0,1.3}}),loop(opening)};
    }
    QJsonArray ops{
        QJsonObject{{"op","set_parameter"},{"name","SH"},{"value","0.1"}},
        QJsonObject{{"op","update_sketch"},{"name","Gas annulus"},{"plane","xy"},{"loops",QJsonArray{outer,hole}}},
        QJsonObject{{"op","update_sketch"},{"name","Vane outline"},{"plane","xz"},{"loops",vane}},
        QJsonObject{{"op","set_study"},{"refinements",0},{"iterations",50}},
    };
    if(family==2) {
        ops.append(QJsonObject{{"op","update_feature"},{"name","Vanes"},{"dims",QJsonObject{{"copies","2"}}}});
        ops.append(QJsonObject{{"op","add_sketch"},{"name","Other plane"},{"plane","yz"},
            {"loops",QJsonArray{loop({{0.65,-0.7},{1.3,-0.7},{1.3,0.7},{0.65,0.7}})}}});
        ops.append(QJsonObject{{"op","add_feature"},{"name","Other vanes"},{"kind","Plate"},{"role","Obstacle"},
            {"sketch","Other plane"},{"dims",QJsonObject{{"thickness","zero"},{"copies","2"}}}});
    }
    const auto result=Mcp::applyDesignOps(d,ops);
    if(!result.ok)*error=result.error;
    d.name=QStringList{"Bounded vanes","Curved opening","Unequal vanes"}[family];
    return d;
}
}
