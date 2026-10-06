#include "sectiontool.h"
#include <cmath>
namespace Section {
int choosePlane(const QJsonArray &coefficients)
{
    for(int i=0;i<10;++i) {
        if(i>=coefficients.size())return i+1;
        const auto row=coefficients[i].toArray();
        bool zero=row.size()>=4;
        for(int j=0;j<4 && zero;++j) {
            bool ok=row[j].isDouble();
            const double v=ok?row[j].toDouble():row[j].toString().toDouble(&ok);
            zero=ok && std::isfinite(v) && v==0;
        }
        if(zero)return i+1;
    }
    return 0;
}
SectionPlane axisPlane(int axis,const double low[3],const double high[3])
{
    SectionPlane p; for(double &v:p.normal)v=0;
    if(axis>=0 && axis<3){p.normal[axis]=1;p.offset=(low[axis]+high[axis])/2;}
    return p;
}
SectionPlane flipped(const SectionPlane &p)
{
    SectionPlane f=p;for(double &v:f.normal)v=-v;f.offset=-f.offset;return f;
}
SectionPlane alignedToView(const double direction[3],const double centre[3])
{
    SectionPlane p;p.offset=0;
    for(int k=0;k<3;++k){p.normal[k]=direction[k];p.offset+=direction[k]*centre[k];}
    return p;
}
QString commitCommands(int plane,const SectionPlane &p)
{
    if(plane<1 || plane>10)return {};
    QStringList parts;
    for(int k=0;k<4;++k) {
        const double v=k<3?p.normal[k]:p.offset;
        if(!std::isfinite(v))return {};
        parts<<QString("clip_coeff[%1][%2] := %3").arg(plane).arg(k+1).arg(QString::number(v==0?0:v,'g',17));
    }
    parts<<"clip_view on";return parts.join("; ");
}
QString offCommand(){return "clip_view off";}
bool kept(const SectionPlane &p,const double point[3])
{
    return p.normal[0]*point[0]+p.normal[1]*point[1]+p.normal[2]*point[2]<=p.offset;
}
}
