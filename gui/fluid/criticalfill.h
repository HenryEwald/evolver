#pragma once
#include <QString>
#include <QVector>
namespace Fluid {
struct FillProbe { double fill=0; enum Event { Unknown, Yes, No, Failed } event=Unknown; QString runId; };
struct CriticalFillPlan {
    double lo=0,hi=1,tolerance=0.0025; int perRound=4;
    QVector<FillProbe> probes;
    QString state="running";
};
QVector<double> nextFills(const CriticalFillPlan &);
void recordProbe(CriticalFillPlan &,const FillProbe &);
}
