#include "detailregion.h"

DetailRegion::Planes DetailRegion::sides(const QMatrix4x4 &clip,double margin)
{
    Planes planes;
    for(int axis=0;axis<2;++axis)for(int sign:{1,-1}) {
        // sign*x <= margin*w
        double plane[4];
        for(int k=0;k<4;++k)plane[k]=sign*double(clip(axis,k))-margin*double(clip(3,k));
        planes.append({plane[0],plane[1],plane[2],-plane[3]});
    }
    return planes;
}
bool DetailRegion::contains(const Planes &planes,const double point[3])
{
    for(const auto &p:planes)
        if(p[0]*point[0]+p[1]*point[1]+p[2]*point[2]>p[3])return false;
    return true;
}
bool DetailRegion::real(const Snapshot &scene,const Snapshot::Facet &facet)
{
    if(!scene.simplified)return true;
    if(!scene.regionExact)return false;
    for(const auto &point:facet.point)if(!contains(scene.detailRegion,point))return false;
    return true;
}
bool DetailRegion::covers(const Snapshot &scene,const QMatrix4x4 &clip)
{
    if(!scene.simplified)return true;
    if(!scene.regionExact)return false;
    const auto view=sides(clip,1);
    const qsizetype step=qMax<qsizetype>(1,scene.facets.size()/20000);
    for(qsizetype i=0;i<scene.facets.size();i+=step)for(const auto &point:scene.facets[i].point)
        if(!contains(scene.detailRegion,point)&&contains(view,point))return false;
    return true;
}
std::optional<DetailRegion::Planes> DetailRegion::wanted(const Snapshot &scene,const QMatrix4x4 &clip)
{
    if(!scene.simplified)return std::nullopt;
    const auto view=sides(clip,1),ask=sides(clip,1.25);
    qint64 all=0,seen=0,held=0,asked=0;bool uncovered=false;
    auto count=[&](const double (*point)[3],int corners) {
        bool inView=false,inHeld=false,inAsk=false;
        for(int i=0;i<corners;++i) {
            const bool have=contains(scene.detailRegion,point[i]);
            inHeld|=have;
            if(contains(view,point[i])) {inView=true;uncovered|=!have;}
            inAsk|=contains(ask,point[i]);
        }
        ++all;seen+=inView;held+=inHeld;asked+=inAsk;
    };
    for(const auto &f:scene.facets)count(f.point,3);
    for(const auto &e:scene.edges)count(e.point,2);
    if(!seen)return std::nullopt;
    if(uncovered)return asked>=0.9*all?Planes():ask;
    // Detail is spent on parts out of view: a tighter region draws finer.
    if(!scene.regionExact && asked<0.7*held)return ask;
    return std::nullopt;
}
