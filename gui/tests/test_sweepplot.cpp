#include "unit.h"
#include "fluid/sweepplot.h"
using namespace Fluid;
UNIT_SUITE(sweepPlot)
{
    QVector<SweepRow> rows;
    for(int x=3;x>=1;--x)for(int start=0;start<2;++start) {
        SweepRow row;row.value=x;row.start=QString::number(start);row.liquidCentroid={double(x+start),double(2*x+start),double(3*x+start)};
        row.gasCentroid={double(4*x+start),double(5*x+start),double(6*x+start)};row.energy=7*x+start;rows.append(row);
    }
    for(int c=0;c<7;++c) {
        const auto model=sweepPlotModel(rows,c);
        u.check(model.series.size()==2&&model.bands.size()==3,"two starts, three range bands");
        for(int k=0;k<3;++k) {
            u.near(model.series[0].points[k].x(),k+1,0,"ascending values");
            u.near(model.series[1].points[k].y(),(c+1)*(k+1)+1,0,"selected engine column");
            u.near(model.bands[k].low,(c+1)*(k+1),0,"band minimum");
            u.near(model.bands[k].high,(c+1)*(k+1)+1,0,"band maximum");
        }
    }
    u.check(sweepPlotModel({rows[0]},0).bands.isEmpty(),"single start has no range band");
    u.check(sweepPlotModel(rows,-1).series.isEmpty(),"invalid column refused");
    auto invalid=rows[0];invalid.energy=NAN;
    u.check(sweepPlotModel({invalid},6).series.isEmpty(),"nonfinite samples omitted");
    rows[0].start="a,\"b";
    const auto csv=sweepCsv(rows);
    u.check(csv.count('\n')==7&&csv.contains("\"a,\"\"b\"")&&csv.contains("model length^3"),"CSV quotes labels and records all rows with units");
}
