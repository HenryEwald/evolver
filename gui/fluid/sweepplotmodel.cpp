#include "sweepplot.h"
#include <QMap>
#include <algorithm>
#include <cmath>
namespace Fluid {
SweepPlotModel sweepPlotModel(const QVector<SweepRow> &rows,int column)
{
    SweepPlotModel model;
    if(column<0||column>6)return model;
    QMap<double,QMap<double,QVector<double>>> values;
    QMap<double,QMap<double,QMap<QString,double>>> legacyValues;
    QMap<double,QSet<double>> fills;
    struct Group { double bond; QString seed, start; bool seam; QVector<SweepRow> rows; };
    QVector<Group> groups;
    for(const auto &row:rows) {
        if (!std::isfinite(row.bond) || !std::isfinite(row.value)) continue;
        fills[row.bond].insert(row.value);
        auto group = std::find_if(groups.begin(), groups.end(), [&](const auto &g) {
            return g.bond == row.bond && g.seed == row.seed && g.start == row.start && g.seam == row.seam;
        });
        if (group == groups.end()) { groups.append({row.bond,row.seed,row.start,row.seam,{}}); group = groups.end()-1; }
        group->rows.append(row);
    }
    auto ordinate=[&](const SweepRow &row) {
        const double columns[]={row.liquidCentroid.x,row.liquidCentroid.y,row.liquidCentroid.z,
            row.gasCentroid.x,row.gasCentroid.y,row.gasCentroid.z,row.energy};
        return columns[column];
    };
    QSet<double> seamBonds;
    for (auto &group : groups) {
        if (group.seam) seamBonds.insert(group.bond);
        auto domain = fills[group.bond].values(); std::sort(domain.begin(),domain.end());
        int seriesIndex=-1, segment=0;
        for (const double fill : domain) {
            bool present=false;
            for (const auto &row : group.rows) {
                if (row.value != fill) continue;
                const double y=ordinate(row);
                if (!std::isfinite(y) || (row.seam && (row.state != "valid" || !row.postPush || !row.audit))) continue;
                if (seriesIndex < 0) {
                    model.series.append({group.start,{},group.seed,group.bond,segment++}); seriesIndex=model.series.size()-1;
                }
                model.series[seriesIndex].points.append({fill,y});
                if(row.seam)values[row.bond][fill].append(y);
                else legacyValues[row.bond][fill][row.start]=y;
                present=true;
            }
            if (group.seam && !present) seriesIndex=-1;
        }
    }
    for (auto bond=fills.cbegin();bond!=fills.cend();++bond) {
        auto domain=bond->values();std::sort(domain.begin(),domain.end());
        int segment=0;
        for (double fill : domain) {
            auto samples=values.value(bond.key()).value(fill);
            samples += legacyValues.value(bond.key()).value(fill).values();
            if (samples.isEmpty()) { ++segment;continue; }
            if (samples.size()==1 && !seamBonds.contains(bond.key())) continue;
            const auto bounds=std::minmax_element(samples.cbegin(),samples.cend());
            model.bands.append({fill,*bounds.first,*bounds.second,bond.key(),segment});
        }
    }
    return model;
}
QByteArray sweepCsv(const QVector<SweepRow> &rows)
{
    QByteArray csv="value [swept units],Bond [1],start,gas volume [model length^3],gas x [model length],gas y [model length],gas z [model length],liquid x [model length],liquid y [model length],liquid z [model length],energy [model energy],crossings [count],iterations [count],seed,state,post_push [0/1],run_id,audit seed,bad [count],missing [count],degenerate [count],edge ratio [1],area ratio [1],volume error [1],audit iterations [count],converged [0/1],change [1],Euler [count],topology failed [count],wall [count],windows [count],width [model length],collapsed [count],facets [count],area [model length^2]\n";
    auto n=[](double v){return QString::number(v,'g',17);};
    auto quote=[](QString s){s.replace('"',"\"\"");return '"'+s+'"';};
    for(const auto &r:rows) {
        QStringList fields{n(r.value),n(r.bond),quote(r.start),n(r.vGas),n(r.gasCentroid.x),n(r.gasCentroid.y),n(r.gasCentroid.z),n(r.liquidCentroid.x),n(r.liquidCentroid.y),n(r.liquidCentroid.z),n(r.energy),QString::number(r.crossings),QString::number(r.iterations),quote(r.seed),quote(r.state),r.postPush?"1":"0",quote(r.runId)};
        if (r.audit) {
            const auto &a=*r.audit;
            fields += QStringList{quote(a.seed),n(a.bad),n(a.missing),n(a.degenerate),n(a.edgeRatio),n(a.areaRatio),n(a.volumeError),n(a.iterations),n(a.converged),n(a.change),n(a.euler),n(a.topologyFailed),n(a.wall),n(a.windows),n(a.width),n(a.collapsed),n(a.facets),n(a.area)};
        } else for (int i=0;i<18;++i) fields.append(QString());
        csv+=fields.join(',').toUtf8()+'\n';
    }
    return csv;
}
}
