#include "unit.h"
#include "snapshot.h"
#include <QtEndian>
#include <cstring>
#include <limits>

UNIT_SUITE(constraintGeometry)
{
    auto put32=[](QByteArray &b,int at,quint32 v){qToBigEndian(v,reinterpret_cast<uchar *>(b.data()+at));};
    auto put64=[](QByteArray &b,int at,quint64 v){qToBigEndian(v,reinterpret_cast<uchar *>(b.data()+at));};
    auto real=[&](QByteArray &b,int at,double v){quint64 bits;memcpy(&bits,&v,8);put64(b,at,bits);};
    auto manifest=[](int stride,int count){return QJsonObject{{"header_bytes","64"},{"edge_record_bytes","88"},{"facet_record_bytes",QString::number(stride)},{"edge_count","0"},{"facet_count",QString::number(count)}};};
    auto packet=[&](bool preview){
        const int stride=preview?256:240,count=preview?2:1;
        QByteArray b(64+stride*count,0);memcpy(b.data(),preview?"EVGEOMS3":"EVGEOMS2",8);
        put32(b,8,64);put32(b,12,3);put32(b,16,3);put32(b,24,88);put32(b,28,stride);put32(b,36,count);put32(b,40,64);put32(b,44,64);
        put64(b,64+216,123);
        if(preview){put64(b,64+stride+240,2);real(b,64+stride,5);real(b,64+stride+72+8,2);real(b,64+stride+144+16,3);}
        return b;
    };
    const auto legacy=Snapshot::decode(packet(false),manifest(240,1));
    u.check(legacy.valid&&legacy.facets.size()==1&&legacy.facets[0].facetId==123&&legacy.constraintFacets.isEmpty(),"v2 preserves selectable model identity");
    const auto bytes=packet(true);const auto scene=Snapshot::decode(bytes,manifest(256,2));
    u.check(scene.valid&&scene.facets.size()==1&&scene.facets[0].facetId==123&&scene.constraintFacets.size()==1&&scene.constraintFacets[0].constraintNumber==1,"v3 separates preview triangles from selectable model facets");
    double low[3],high[3];u.check(scene.bounds(low,high)&&high[0]==5&&high[1]==2&&high[2]==3,"fit bounds include display-only constraints");
    auto forged=bytes;put64(forged,64+256+216,123);
    u.check(!Snapshot::decode(forged,manifest(256,2)).valid,"reject preview forged with model facet identity");
    forged=bytes;put64(forged,64+256+48,123);
    u.check(!Snapshot::decode(forged,manifest(256,2)).valid,"reject preview forged with model vertex identity");
    forged=bytes;put64(forged,64+256+64,123);
    u.check(!Snapshot::decode(forged,manifest(256,2)).valid,"reject preview forged with model edge identity");
    forged=bytes;real(forged,64+256,std::numeric_limits<double>::quiet_NaN());
    u.check(!Snapshot::decode(forged,manifest(256,2)).valid,"reject nonfinite display-only coordinates");
    forged=bytes;put64(forged,64+256+248,1);
    u.check(!Snapshot::decode(forged,manifest(256,2)).valid,"reject unknown v3 tag extension");
    u.check(!Snapshot::decode(bytes.left(bytes.size()-1),manifest(256,2)).valid,"reject partial preview packet");
    u.check(!Snapshot::decode(bytes,manifest(240,2)).valid,"reject manifest and record layout disagreement");
}
