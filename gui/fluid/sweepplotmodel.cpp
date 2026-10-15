#include "sweepplot.h"
#include <QMap>
#include <algorithm>
#include <cmath>
namespace Fluid {
SweepPlotModel sweepPlotModel(const QVector<SweepRow> &rows,int column)
{
    SweepPlotModel model;
    if(column<0||column>6)return model;
    QMap<double,QMap<QString,double>> values;
    for(const auto &row:rows) {
        const double columns[]={row.liquidCentroid.x,row.liquidCentroid.y,row.liquidCentroid.z,
            row.gasCentroid.x,row.gasCentroid.y,row.gasCentroid.z,row.energy};
        const double y=columns[column];
        if(!std::isfinite(row.value)||!std::isfinite(y))continue;
        auto series=std::find_if(model.series.begin(),model.series.end(),[&](const auto &s){return s.start==row.start;});
        if(series==model.series.end()) { model.series.append({row.start,{}});series=model.series.end()-1; }
        series->points.append({row.value,y});
        values[row.value][row.start]=y;
    }
    for(auto &series:model.series)
        std::stable_sort(series.points.begin(),series.points.end(),[](auto a,auto b){return a.x()<b.x();});
    for(auto it=values.cbegin();it!=values.cend();++it)if(it->size()>1) {
        const auto bounds=std::minmax_element(it->cbegin(),it->cend());
        model.bands.append({it.key(),*bounds.first,*bounds.second});
    }
    return model;
}
QByteArray sweepCsv(const QVector<SweepRow> &rows)
{
    QByteArray csv="value [swept units],Bond [1],start,gas volume [model length^3],gas x [model length],gas y [model length],gas z [model length],liquid x [model length],liquid y [model length],liquid z [model length],energy [model energy],crossings [count],iterations [count]\n";
    auto n=[](double v){return QString::number(v,'g',17);};
    for(const auto &r:rows) {
        QString start=r.start;start.replace('"',"\"\"");
        const QStringList fields{n(r.value),n(r.bond),'"'+start+'"',n(r.vGas),n(r.gasCentroid.x),n(r.gasCentroid.y),n(r.gasCentroid.z),n(r.liquidCentroid.x),n(r.liquidCentroid.y),n(r.liquidCentroid.z),n(r.energy),QString::number(r.crossings),QString::number(r.iterations)};
        csv+=fields.join(',').toUtf8()+'\n';
    }
    return csv;
}
}
