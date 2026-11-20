#include "interface.h"
#include "vecmath.h"
#include <QMap>
#include <algorithm>
#include <cmath>
#include <numeric>
namespace Fluid {
namespace {
int findRoot(QVector<int> &parent,int i){while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}return i;}
int windingOf(const InterfaceInput &in,const QVector<int> &loop){
    const auto &p=*in.profile;double sum=0;auto angle=[&](int i){const Vec3 d=in.vertices[i]-p.c;return std::atan2(dot(p.ev,d)-p.m.y(),dot(p.eu,d)-p.m.x());};
    for(int i=0;i<loop.size();++i){double step=angle(loop[(i+1)%loop.size()])-angle(loop[i]);while(step>M_PI)step-=2*M_PI;while(step<=-M_PI)step+=2*M_PI;sum+=step;}
    return int(std::lround(sum/(2*M_PI)));
}
bool flatPatch(const PrismProfile &p,int i){const int kind=p.patchKinds.value(i,-1);return kind==PatchFlat||kind==PatchSide;}
bool capPatch(const PrismProfile &p,int i){const int kind=p.patchKinds.value(i,-1);return kind==PatchCap||kind==PatchEnd;}
QString loopKey(const InterfaceLoop &l){QStringList parts;for(int k:l.patches)parts<<QString::number(k);return QString("%1:%2").arg(l.winding).arg(parts.join(','));}
QString classify(const InterfaceResult &r,const PrismProfile &p,bool *occludes){
    const auto &L=r.loops;auto unit=[](const InterfaceLoop &l){return std::abs(l.winding)==1;};
    if(L.isEmpty())return "Free drop";
    if(r.components==2&&L.size()==2&&L[0].component!=L[1].component&&unit(L[0])&&unit(L[1])){*occludes=true;return "Plug";}
    if(r.components!=1)return "Unclassified";
    if(L.size()==2&&unit(L[0])&&unit(L[1]))return "Sleeve";
    if(L.size()==2&&L[0].winding==0&&L[1].winding==0&&L[0].patches.size()==1&&L[1].patches.size()==1&&prismOppositePatches(p,L[0].patches[0],L[1].patches[0]))return "Bridge";
    if(L.size()!=1||L[0].winding!=0)return "Unclassified";
    const auto &patches=L[0].patches;
    for(int a:patches)for(int b:patches)if(prismOppositePatches(p,a,b))return "Side drop";
    const bool hasFlats=std::any_of(p.patchKinds.begin(),p.patchKinds.end(),[](int kind){return kind==PatchFlat||kind==PatchSide;});
    if(hasFlats&&patches.size()==1&&capPatch(p,patches[0]))return "End-cap drop";
    if(patches.size()==1&&flatPatch(p,patches[0]))return "Flat drop";
    return "Drop";
}
}
InterfaceResult classifyInterface(const InterfaceInput &in){
    InterfaceResult r;r.cls="Unclassified";
    auto fail=[&](const QString &why){r.errors<<why;return r;};
    if(!in.profile)return fail("missing host profile");
    if(in.facets.isEmpty())return fail("no free facets");
    const auto &p=*in.profile;const int n=int(in.facets.size());
    struct Use{int count=0,facet=-1;bool forward=true;};QMap<QPair<int,int>,Use> edges;
    for(int f=0;f<n;++f){const auto &t=in.facets[f];
        for(int k=0;k<3;++k)if(t[k]<0||t[k]>=in.vertices.size())return fail("facet vertex out of range");
        if(t[0]==t[1]||t[1]==t[2]||t[2]==t[0])return fail("degenerate free facet");
        for(int k=0;k<3;++k){const int a=t[k],b=t[(k+1)%3];auto &use=edges[qMakePair(qMin(a,b),qMax(a,b))];++use.count;if(use.facet<0){use.facet=f;use.forward=a<b;}}}
    QVector<int> parent(n);std::iota(parent.begin(),parent.end(),0);QMap<QPair<int,int>,int> first;
    for(int f=0;f<n;++f)for(int k=0;k<3;++k){const int a=in.facets[f][k],b=in.facets[f][(k+1)%3];const auto key=qMakePair(qMin(a,b),qMax(a,b));auto it=first.find(key);if(it==first.end())first.insert(key,f);else parent[findRoot(parent,f)]=findRoot(parent,it.value());}
    QMap<int,int> tails;QMap<int,int> facetOfTail;
    for(auto it=edges.cbegin();it!=edges.cend();++it){
        if(it.value().count>2)return fail("nonmanifold contact loop");
        if(it.value().count!=1)continue;
        const int a=it.value().forward?it.key().first:it.key().second,b=it.value().forward?it.key().second:it.key().first;
        if(tails.contains(a))return fail("nonmanifold contact loop");tails.insert(a,b);facetOfTail.insert(a,it.value().facet);
    }
    QMap<int,int> seen;
    for(auto it=tails.cbegin();it!=tails.cend();++it){
        if(seen.contains(it.key()))continue;
        InterfaceLoop loop;loop.component=findRoot(parent,facetOfTail[it.key()]);int at=it.key();
        do{if(seen.contains(at)||!tails.contains(at))return fail("nonmanifold contact loop");seen.insert(at,1);loop.vertices<<at;at=tails[at];}while(at!=it.key());
        loop.winding=windingOf(in,loop.vertices);
        for(int v:loop.vertices){const int patch=prismPatch(p,in.vertices[v]);if(!loop.patches.contains(patch))loop.patches<<patch;}
        std::sort(loop.patches.begin(),loop.patches.end());r.loops<<loop;
    }
    // Number components by their loop contents; ties are interchangeable in a signature.
    QMap<int,QStringList> keys;for(int f=0;f<n;++f)keys[findRoot(parent,f)];
    for(const auto &loop:r.loops)keys[loop.component]<<loopKey(loop);
    QVector<QPair<QString,int>> order;for(auto it=keys.begin();it!=keys.end();++it){it.value().sort();order<<qMakePair(it.value().join(';'),it.key());}
    std::sort(order.begin(),order.end(),[](const auto &a,const auto &b){return a.first<b.first;});
    QMap<int,int> number;for(int i=0;i<order.size();++i)number.insert(order[i].second,i);
    for(auto &loop:r.loops)loop.component=number[loop.component];
    std::sort(r.loops.begin(),r.loops.end(),[](const InterfaceLoop &a,const InterfaceLoop &b){return qMakePair(a.component,loopKey(a))<qMakePair(b.component,loopKey(b));});
    r.components=int(order.size());r.cls=classify(r,p,&r.occludes);r.signature=interfaceSignature(r,p);
    return r;
}
QString interfaceSignature(const InterfaceResult &r,const PrismProfile &p){
    QStringList parts;
    for(const auto &loop:r.loops){QStringList names;for(int k:loop.patches)names<<p.patchNames.value(k,QString::number(k));parts<<QString("l%1:%2{%3}").arg(loop.component).arg(loop.winding).arg(names.join(','));}
    parts.sort();return QString("c%1 %2").arg(r.components).arg(parts.join(' ')).trimmed();
}
}