#include "regime.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <tuple>
namespace Fluid {
namespace {
QString exact(double x){return QString::number(x,'g',17);}
QJsonObject stringMap(const QMap<QString,QString> &map){QJsonObject o;for(auto i=map.cbegin();i!=map.cend();++i)o[i.key()]=i.value();return o;}
bool readStrings(const QJsonValue &value,QMap<QString,QString> *out){
    if(!value.isObject())return false;
    const auto o=value.toObject();for(auto i=o.begin();i!=o.end();++i){if(!i.value().isString())return false;(*out)[i.key()]=i.value().toString();}
    return true;
}
using BranchKey=std::tuple<QString,double,QString>;   // geometry, theta, family
QMap<BranchKey,QVector<RegimePoint>> branches(const QVector<RegimePoint> &points){
    QMap<BranchKey,QVector<RegimePoint>> out;
    for(const auto &p:points)out[{p.geometry,p.theta,p.family}].append(p);
    for(auto &branch:out)std::stable_sort(branch.begin(),branch.end(),[](const RegimePoint &a,const RegimePoint &b){return a.v<b.v;});
    return out;
}
QByteArray quoted(const QString &text){auto cell=text;cell.replace('"',"\"\"");return '"'+cell.toUtf8()+'"';}
QByteArray table(const QStringList &headers,const QVector<QStringList> &rows){
    QByteArray out;QList<QByteArray> cells;for(const auto &h:headers)cells.append(quoted(h));out+=cells.join(',')+"\n";
    for(const auto &row:rows){cells.clear();for(const auto &c:row)cells.append(quoted(c));out+=cells.join(',')+"\n";}
    return out;
}
}
bool RegimeSettings::isDefault() const {return toJson().isEmpty();}
QJsonObject RegimeSettings::toJson() const {
    const RegimeSettings d;QJsonObject o;
    if(!families.isEmpty())o["families"]=QJsonArray::fromStringList(families);
    const auto text=[&](const char *key,const QString &value,const QString &fallback){if(value!=fallback)o[key]=value;};
    text("angles",angles,d.angles);text("stage",stage,d.stage);text("v_from",vFrom,d.vFrom);text("v_to",vTo,d.vTo);text("v_step",vStep,d.vStep);text("v_min_step",vMinStep,d.vMinStep);
    text("geometry_parameter",geometryParameter,{});text("geometry_values",geometryValues,{});text("tie",tie,d.tie);
    if(!derived.isEmpty())o["derived"]=stringMap(derived);
    if(!seedVolumes.isEmpty())o["seed_volumes"]=stringMap(seedVolumes);
    if(!events.isEmpty()){QJsonObject e;for(auto i=events.cbegin();i!=events.cend();++i)e[i.key()]=i.value();o["events"]=e;}
    return o;
}
std::optional<RegimeSettings> RegimeSettings::fromJson(const QJsonObject &o,QString *error){
    const auto fail=[&](const QString &why)->std::optional<RegimeSettings>{if(error)*error="Malformed regime: "+why;return {};};
    RegimeSettings s;
    if(o.contains("families")){if(!o["families"].isArray())return fail("families");for(const auto &v:o["families"].toArray()){if(!v.isString())return fail("families");s.families.append(v.toString());}}
    for(const auto &[key,field]:QVector<QPair<QString,QString*>>{{"angles",&s.angles},{"stage",&s.stage},{"v_from",&s.vFrom},{"v_to",&s.vTo},{"v_step",&s.vStep},{"v_min_step",&s.vMinStep},{"geometry_parameter",&s.geometryParameter},{"geometry_values",&s.geometryValues},{"tie",&s.tie}})
        if(o.contains(key)){if(!o[key].isString())return fail(key);*field=o[key].toString();}
    if(s.stage!="existence"&&s.stage!="energy")return fail("stage");
    if(o.contains("derived")&&!readStrings(o["derived"],&s.derived))return fail("derived");
    for(const auto &rule:s.derived)if(!rule.startsWith("split:")||rule.size()<7)return fail("derived rule");
    if(o.contains("seed_volumes")&&!readStrings(o["seed_volumes"],&s.seedVolumes))return fail("seed_volumes");
    if(o.contains("events")){
        if(!o["events"].isObject())return fail("events");
        const auto e=o["events"].toObject();for(auto i=e.begin();i!=e.end();++i){if(!i.value().isBool())return fail("events");s.events[i.key()]=i.value().toBool();}
    }
    return s;
}
std::optional<QVector<double>> parseNumberList(const QString &text,QString *why){
    const auto fail=[&](const QString &reason)->std::optional<QVector<double>>{if(why)*why=reason;return {};};
    QVector<double> out;const auto trimmed=text.trimmed();
    if(trimmed.contains(':')){
        const auto parts=trimmed.split(':');if(parts.size()!=3)return fail("expected a:b:c");
        bool a=false,b=false,c=false;const double from=parts[0].toDouble(&a),step=parts[1].toDouble(&b),to=parts[2].toDouble(&c);
        if(!a||!b||!c||!std::isfinite(from)||!std::isfinite(step)||!std::isfinite(to)||!(step>0)||to<from)return fail("a:b:c needs a <= c and a positive step");
        const int count=int(std::floor((to-from+1e-9)/step))+1;if(count>100000)return fail("too many values");
        for(int k=0;k<count;++k)out.append(from+k*step);
        return out;
    }
    for(const auto &part:trimmed.split(',')){bool ok=false;const double x=part.toDouble(&ok);if(!ok||!std::isfinite(x))return fail("not a number: "+part.trimmed());out.append(x);}
    return out;
}
QVector<RegimeWinner> regimeWinners(const QVector<RegimePoint> &points,const QVector<double> &grid,double tieRelative,double tieAbsolute){
    struct Candidate{QString family,cls;double energy=0;};
    QMap<std::tuple<QString,double,double>,QVector<Candidate>> cells;   // geometry, theta, grid v
    const auto all=branches(points);
    for(auto i=all.cbegin();i!=all.cend();++i){
        const auto &b=i.value();
        for(double v:grid){
            if(v<b.first().v-1e-12||v>b.last().v+1e-12)continue;
            int k=0;while(k+2<b.size()&&b[k+1].v<=v)++k;
            const auto &lo=b[k];const auto &hi=b[std::min<int>(k+1,b.size()-1)];
            const double span=hi.v-lo.v,t=span>0?std::clamp((v-lo.v)/span,0.,1.):0;
            const auto &near=t<=0.5?lo:hi;
            cells[{std::get<0>(i.key()),std::get<1>(i.key()),v}].append({std::get<2>(i.key()),near.cls,lo.energy+t*(hi.energy-lo.energy)});
        }
    }
    QVector<RegimeWinner> out;
    for(auto i=cells.begin();i!=cells.end();++i){
        auto &c=i.value();std::stable_sort(c.begin(),c.end(),[](const Candidate &a,const Candidate &b){return a.energy<b.energy;});
        RegimeWinner w;w.geometry=std::get<0>(i.key());w.theta=std::get<1>(i.key());w.v=std::get<2>(i.key());w.cls=c[0].cls;w.family=c[0].family;w.candidates=c.size();
        if(c.size()>1){w.runnerUp=c[1].family;w.margin=c[1].energy-c[0].energy;w.tie=w.margin<=tieRelative*std::max(1.,std::fabs(c[0].energy))+tieAbsolute;}
        out.append(w);
    }
    return out;
}
QVector<RegimePoint> splitBranch(const QVector<RegimePoint> &points,const QString &family,const QString &name){
    QVector<RegimePoint> out;
    for(const auto &p:points){
        if(p.family!=family||p.events.contains("mirror_touch"))continue;
        auto s=p;s.family=name;s.cls="Split sleeve";s.v=2*p.v;s.energy=2*p.energy;s.freeArea=2*p.freeArea;s.wettedArea=2*p.wettedArea;out.append(s);
    }
    return out;
}
QVector<RegimeBoundary> splitBoundaries(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries,const QString &family,const QString &name){
    QMap<std::tuple<QString,double>,QVector<RegimePoint>> byCase;
    for(const auto &p:points)if(p.family==family)byCase[{p.geometry,p.theta}].append(p);
    QVector<RegimeBoundary> out;
    for(auto i=byCase.begin();i!=byCase.end();++i){
        auto &branch=i.value();std::stable_sort(branch.begin(),branch.end(),[](const RegimePoint &a,const RegimePoint &b){return a.v<b.v;});
        const RegimeBoundary *upper=nullptr;
        for(const auto &b:boundaries)if(b.family==family&&b.geometry==std::get<0>(i.key())&&b.theta==std::get<1>(i.key())&&b.cause!="class_change"&&b.vFail>=b.vOk&&(!upper||b.vOk>upper->vOk))upper=&b;
        RegimeBoundary split;split.geometry=std::get<0>(i.key());split.theta=std::get<1>(i.key());split.family=name;split.from=split.to="Split sleeve";
        int mirror=-1;for(int k=0;k<branch.size();++k)if(branch[k].events.contains("mirror_touch")){mirror=k;break;}
        if(mirror>=0&&(!upper||branch[mirror].v<=upper->vFail)){
            split.cause="mirror_touch";split.vFail=2*branch[mirror].v;split.vOk=mirror>0?2*branch[mirror-1].v:split.vFail;out.append(split);
        }else if(upper){
            split.cause=upper->cause;split.terminal=upper->terminal;split.vOk=2*upper->vOk;split.vFail=2*upper->vFail;out.append(split);
        }
    }
    return out;
}
QByteArray regimePointsCsv(const QVector<RegimePoint> &points){
    QVector<QStringList> rows;
    for(const auto &p:points)rows.append({p.geometry,p.family,p.cls,p.signature,exact(p.theta),exact(p.v),exact(p.energy),exact(p.freeArea),exact(p.wettedArea),exact(p.pressure),exact(p.lambdaMin),QString::number(p.negative),QString::number(p.neutral),p.events.join(';'),p.runId,p.dump});
    return table({"geometry [1]","family [1]","class [1]","signature [1]","theta [deg]","v [volume]","energy [energy]","free_area [m^2]","wetted_area [m^2]","pressure [Pa]","lambda_min [1]","negative [1]","neutral [1]","events [1]","run_id [1]","dump [1]"},rows);
}
QByteArray regimeBoundariesCsv(const QVector<RegimeBoundary> &boundaries){
    QVector<QStringList> rows;
    for(const auto &b:boundaries)rows.append({b.geometry,b.family,exact(b.theta),exact(b.vOk),exact(b.vFail),b.cause,b.terminal?"1":"0",b.from,b.to});
    return table({"geometry [1]","family [1]","theta [deg]","v_ok [volume]","v_fail [volume]","cause [1]","terminal [1]","from [1]","to [1]"},rows);
}
namespace {
QVector<QStringList> parseTable(const QByteArray &bytes){
    QVector<QStringList> rows;QStringList row;QString cell;bool inQuotes=false;const auto text=QString::fromUtf8(bytes);
    for(int i=0;i<text.size();++i){
        const QChar c=text[i];
        if(inQuotes){if(c!='"')cell+=c;else if(i+1<text.size()&&text[i+1]=='"'){cell+=c;++i;}else inQuotes=false;}
        else if(c=='"')inQuotes=true;
        else if(c==','){row.append(cell);cell.clear();}
        else if(c=='\n'){row.append(cell);cell.clear();rows.append(row);row.clear();}
    }
    return rows;
}
}
QVector<RegimePoint> regimePointsFromCsv(const QByteArray &bytes){
    QVector<RegimePoint> out;const auto rows=parseTable(bytes);
    for(int i=1;i<rows.size();++i){
        const auto &r=rows[i];if(r.size()!=16)continue;
        RegimePoint p;p.geometry=r[0];p.family=r[1];p.cls=r[2];p.signature=r[3];p.theta=r[4].toDouble();p.v=r[5].toDouble();p.energy=r[6].toDouble();p.freeArea=r[7].toDouble();p.wettedArea=r[8].toDouble();p.pressure=r[9].toDouble();p.lambdaMin=r[10].toDouble();p.negative=r[11].toInt();p.neutral=r[12].toInt();
        if(!r[13].isEmpty())p.events=r[13].split(';');
        p.runId=r[14];p.dump=r[15];out.append(p);
    }
    return out;
}
QVector<RegimeBoundary> regimeBoundariesFromCsv(const QByteArray &bytes){
    QVector<RegimeBoundary> out;const auto rows=parseTable(bytes);
    for(int i=1;i<rows.size();++i){
        const auto &r=rows[i];if(r.size()!=9)continue;
        RegimeBoundary b;b.geometry=r[0];b.family=r[1];b.theta=r[2].toDouble();b.vOk=r[3].toDouble();b.vFail=r[4].toDouble();b.cause=r[5];b.terminal=r[6]=="1";b.from=r[7];b.to=r[8];out.append(b);
    }
    return out;
}
QByteArray regimeWinnersCsv(const QVector<RegimeWinner> &winners){
    QVector<QStringList> rows;
    for(const auto &w:winners)rows.append({w.geometry,exact(w.theta),exact(w.v),w.cls,w.family,w.runnerUp,exact(w.margin),w.tie?"1":"0",QString::number(w.candidates)});
    return table({"geometry [1]","theta [deg]","v [volume]","class [1]","family [1]","runner_up [1]","margin [energy]","tie [1]","candidates [1]"},rows);
}
QVector<RegimeWinner> regimeWinnersFromCsv(const QByteArray &bytes){
    QVector<RegimeWinner> out;const auto rows=parseTable(bytes);
    for(int i=1;i<rows.size();++i){
        const auto &r=rows[i];if(r.size()!=9)continue;
        RegimeWinner w;w.geometry=r[0];w.theta=r[1].toDouble();w.v=r[2].toDouble();w.cls=r[3];w.family=r[4];w.runnerUp=r[5];w.margin=r[6].toDouble();w.tie=r[7]=="1";w.candidates=r[8].toInt();out.append(w);
    }
    return out;
}
QJsonObject regimeSidecar(const QString &name,const FluidDesign &d,const RegimeSettings &s){
    const auto units=d.toJson().value("units");
    return {{"table",name},{"design_sha256",d.sha256Hex()},{"settings",s.toJson()},{"units",units}};
}
}
