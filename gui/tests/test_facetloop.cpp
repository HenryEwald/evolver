#include "unit.h"
#include "selection.h"
#include <QJsonArray>
// FIX-228: a facet entry as src/bridge.c writes it for a string loop of n edges
// from edge ordinal 1, with vertex k at the tail of edge k.
namespace {
QJsonObject ref(quint64 base,int ordinal) { return {{"id",QString::number(base+ordinal-1)},{"ordinal",QString::number(ordinal)}}; }
QJsonObject loop(int n,const QString &digest,bool complete=true)
{
    QJsonArray corners; QStringList vertices,edges;
    for(int i=1;i<=n;++i) {
        if(i<=12) corners.append(QJsonObject{{"vertex",ref(0x10000000,i)},{"edge",ref(0x30000000,i)}});
        vertices<<QString::number(i); edges<<(i==13?"-":"")+QString::number(i);
    }
    QJsonObject e{{"type","facet"},{"valid",true},{"original","1342177280"},{"corners",corners}};
    if(n>12) {
        e["corner_count"]=QString::number(n); e["corner_digest"]=digest; e["corners_open"]=false; e["corners_complete"]=complete;
        if(complete) { e["corner_vertices"]=vertices.join(' '); e["corner_edges"]=edges.join(' '); }
    }
    return e;
}
}
UNIT_SUITE(stringFacetLoop)
{
    bool complete=false;
    u.check(facetLoop(loop(12,{}),"vertex",&complete).size()==12 && complete,"a short loop is complete from its corner objects");
    u.check(elementFingerprint(loop(12,{}))==elementFingerprint(loop(12,"x")) && !elementFingerprint(loop(12,{})).contains("loop="),"a short loop keeps its fingerprint");
    const auto v=facetLoop(loop(13,"a"),"vertex",&complete), e=facetLoop(loop(13,"a"),"edge");
    u.check(v.size()==13 && complete && v.last()==13 && e.size()==13 && e.last()==13,"thirteen corners, the last edge reversed");
    u.check(facetLoopIds(loop(13,"a"),"edge").last()==0x3000000C && facetLoopIds(loop(13,"a"),"vertex").last()==0x1000000C,"packed IDs of corners beyond the objects");
    u.check(elementFingerprint(loop(13,"a"))!=elementFingerprint(loop(13,"b")),"a change beyond the twelfth corner changes the fingerprint");
    u.check(facetLoop(loop(9000,"a",false),"vertex",&complete).size()==12 && !complete,"a loop too long to list says so");
    u.check(facetLoopIds({},"edge").isEmpty(),"an entry without corners");
}
