#include "unit.h"
#include "detailregion.h"

// A flat 20 x 20 grid of small facets over [-1,1]^2.
static Snapshot grid()
{
    Snapshot s;s.simplified=true;
    for(int i=0;i<20;++i)for(int j=0;j<20;++j) {
        Snapshot::Facet f{};const double x=-1+i*.1,y=-1+j*.1;
        const double p[3][3]={{x,y,0},{x+.1,y,0},{x,y+.1,0}};
        for(int c=0;c<3;++c)for(int k=0;k<3;++k)f.point[c][k]=p[c][k];
        s.facets.append(f);
    }
    return s;
}

UNIT_SUITE(detailRegion)
{
    auto scene=grid();
    QMatrix4x4 whole;whole.scale(.8f);
    QMatrix4x4 near;near.scale(5);
    QMatrix4x4 aside;aside.scale(5);aside.translate(-.6f,0,0);
    const double middle[3]={0,0,0},edge[3]={.3,0,0};
    u.check(DetailRegion::contains(DetailRegion::sides(near,1),middle) &&
            !DetailRegion::contains(DetailRegion::sides(near,1),edge),"the view keeps its centre and leaves out what is off screen");
    u.check(!DetailRegion::wanted(scene,whole),"the whole model in view needs no region");
    const auto zoomed=DetailRegion::wanted(scene,near);
    u.check(zoomed && zoomed->size()==4,"zooming in asks for the part in view");
    scene.detailRegion=*zoomed;
    u.check(!DetailRegion::wanted(scene,near),"the same view does not ask twice");
    QMatrix4x4 nudged;nudged.scale(5);nudged.translate(-.03f,0,0);
    u.check(!DetailRegion::wanted(scene,nudged),"a small pan stays inside the margin");
    const auto panned=DetailRegion::wanted(scene,aside);
    u.check(panned && !panned->isEmpty(),"a pan out of the region asks again");
    const auto back=DetailRegion::wanted(scene,whole);
    u.check(back && back->isEmpty(),"zooming out asks for the whole model");
    QMatrix4x4 closer;closer.scale(20);
    u.check(DetailRegion::wanted(scene,closer).has_value(),"a merged region is narrowed on a closer zoom");
    scene.regionExact=true;
    u.check(!DetailRegion::wanted(scene,closer),"a region with every facet is not asked for again");
    u.check(DetailRegion::covers(scene,near) && !DetailRegion::covers(scene,whole),"detail covers the view it was asked for, not a wider one");
    int real=0;for(const auto &f:scene.facets)real+=DetailRegion::real(scene,f);
    u.check(real>0 && real<scene.facets.size(),"only facets inside the region count as mesh facets");
    QMatrix4x4 empty;empty.scale(5);empty.translate(9,0,0);
    u.check(!DetailRegion::wanted(scene,empty),"an empty view asks for nothing");
    scene.simplified=false;
    u.check(!DetailRegion::wanted(scene,whole),"a complete snapshot never asks");
}
