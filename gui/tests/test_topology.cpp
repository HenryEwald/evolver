#include "unit.h"
#include "fluid/topology.h"
#include <stdexcept>
namespace {
using namespace Fluid;
TopologyInput tank()
{
    TopologyInput in; in.boxMin={-1,-1,-1}; in.boxMax={1,1,1}; in.drain={0,0,-0.7};
    in.insideTank=[](const Vec3 &p) { return dot(p,p)<=1; };
    in.wallDistance=[](const Vec3 &p) { return 1-norm(p); }; return in;
}
void revolve(TopologyInput &in,const QVector<QPair<double,double>> &rows,Vec3 centre,Vec3 low,Vec3 high,int sides=144)
{
    for(const auto &row:rows) for(int j=0;j<sides;++j) {
        const double angle=2*M_PI*(j+0.25)/sides;
        in.gasVertices.append(centre+Vec3{row.first*std::cos(angle),row.first*std::sin(angle),row.second});
    }
    for(int i=0;i+1<rows.size();++i) for(int j=0;j<sides;++j) {
        const int a=i*sides+j,b=i*sides+(j+1)%sides,c=b+sides,d=a+sides;
        in.gasFacets.append({a,b,c}); in.gasFacets.append({a,c,d});
    }
    const int bottom=in.gasVertices.size(),top=bottom+1; in.gasVertices.append(centre+low); in.gasVertices.append(centre+high);
    for(int j=0;j<sides;++j) {
        in.gasFacets.append({bottom,(j+1)%sides,j});
        in.gasFacets.append({top,(static_cast<int>(rows.size())-1)*sides+j,(static_cast<int>(rows.size())-1)*sides+(j+1)%sides});
    }
}
void sphere(TopologyInput &in,double radius,Vec3 centre={})
{
    QVector<QPair<double,double>> rows;
    for(int k=1;k<36;++k) { const double angle=-M_PI/2+M_PI*k/36; rows.append({radius*std::cos(angle),radius*std::sin(angle)}); }
    revolve(in,rows,centre,{0,0,-radius},{0,0,radius});
}
void disk(TopologyInput &in,double h)
{
    QVector<QPair<double,double>> rows;
    for(int k=0;k<=16;++k) { const double z=-h+2*h*k/16; rows.append({std::sqrt(1-z*z),z}); }
    revolve(in,rows,{}, {0,0,-h},{0,0,h});
}
}
UNIT_SUITE(topology)
{
    using namespace Fluid;
    auto in=tank(); sphere(in,0.25); auto result=classifyTopology(in);
    u.check(result.regions.size()==1 && !result.severed && result.contactVertices==0 && !result.ringClosed,"centred gas: one connected liquid region, no contact");
    u.near(result.regions[0].volume,4*M_PI*(1-std::pow(0.25,3))/3,0.02*4*M_PI*(1-std::pow(0.25,3))/3,"centred gas liquid volume within fixed2percent");
    u.check(result.regions[0].hasDrain && result.reachableFraction==1,"whole liquid reachable");
    u.near(result.voxelSize,2.0/96,0,"published cubic voxel size");
    in=tank(); disk(in,0.2); result=classifyTopology(in);
    u.check(result.regions.size()==2 && result.severed && result.ringClosed && result.ringCoverage==1,"spanning gas disk: two regions and closed contact ring");
    const double cap=M_PI*(2.0/3-0.2+std::pow(0.2,3)/3);
    if(result.regions.size()==2) for(const auto &region:result.regions) u.near(region.volume,cap,0.02*cap,"disk-separated cap volume within fixed2percent");
    u.near(result.reachableFraction,0.5,0.01,"one of two equal caps reaches drain");
    in.barriers={{{0,0,-1},{1,0,-1},{1,0,1},{0,0,1}}};
    result=classifyTopology(in);
    u.check(result.regions.size()==2 && result.severed && result.ringClosed,"radial vane half-plane leaves two cap regions");
    if(result.regions.size()==2) for(const auto &region:result.regions) u.near(region.volume,cap,0.02*cap,"vane cap volume within fixed2percent");
    in=tank(); sphere(in,0.25,{0,0,0.75}); result=classifyTopology(in);
    u.check(result.regions.size()==1 && result.contactVertices>0 && !result.ringClosed,"point contact: one region and open ring");
    u.near(result.regions[0].volume,4*M_PI*(1-std::pow(0.25,3))/3,0.02*4*M_PI*(1-std::pow(0.25,3))/3,"tangent gas liquid volume within fixed2percent");
    // A complete wall-to-wall barrier does split the liquid (unlike a radial vane).
    in=tank(); in.voxels=32; in.drain={0,-0.7,0}; in.barriers={{{-1,0,-1},{1,0,-1},{1,0,1},{-1,0,1}}};
    result=classifyTopology(in); u.check(result.regions.size()==2 && result.severed,"full plane blocks six-neighbour crossing");
    u.near(result.reachableFraction,0.5,0.01,"full plane drain partition");
    in.voxels=33; result=classifyTopology(in);
    u.check(result.regions.size()==2,"plane through voxel centres does not create a spurious third region");
    std::reverse(in.barriers[0].begin(),in.barriers[0].end()); const auto flipped=classifyTopology(in);
    u.check(flipped.reachableFraction==result.reachableFraction,"centre tie is independent of barrier winding");
    in.drain={0,2,0}; result=classifyTopology(in); u.check(result.reachableFraction==0,"outside drain is not snapped into a region");
    in=tank(); in.voxels=48; disk(in,0.2);
    for(auto &p:in.gasVertices) p={p.z,p.y,-p.x};
    in.axis={1,0,0}; in.drain={-0.7,0,0}; result=classifyTopology(in);
    u.check(result.regions.size()==2 && result.ringClosed,"contact ring uses the supplied axis");
    // Three near-wall planes isolate four pieces below the 0.1% tank cutoff.
    in=tank(); in.voxels=32; in.insideTank=[](const Vec3 &p) { return std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})<=1; };
    in.barriers={{{0.9375,-1,-1},{0.9375,1,-1},{0.9375,1,1},{0.9375,-1,1}},
        {{-1,0.9375,-1},{1,0.9375,-1},{1,0.9375,1},{-1,0.9375,1}},
        {{-1,-1,0.9375},{1,-1,0.9375},{1,1,0.9375},{-1,1,0.9375}}};
    result=classifyTopology(in); u.check(result.regions.size()==4,"regions below0.1percent of sampled tank volume dropped");
    u.near(result.reachableFraction,std::pow(31.0/32,3),1e-15,"reachability denominator retains all liquid, including dropped islands");
    in=tank(); in.voxels=32; in.drain={0,0,0}; sphere(in,0.25);
    result=classifyTopology(in); u.check(result.reachableFraction==0,"drain inside gas is unreachable");
    // Closed parity is independent of triangle orientation and order.
    auto reversed=in; std::reverse(reversed.gasFacets.begin(),reversed.gasFacets.end());
    for(auto &f:reversed.gasFacets) std::swap(f[0],f[2]);
    const auto again=classifyTopology(reversed);
    u.check(again.regions.size()==result.regions.size() && again.regions[0].volume==result.regions[0].volume,"facet order/orientation does not change parity");
    const auto rejected=[&](TopologyInput bad,const QString &what) {
        bool refused=false; try { classifyTopology(bad); } catch(const std::invalid_argument &) { refused=true; }
        u.check(refused,what);
    };
    auto bad=in; bad.gasFacets.removeLast(); rejected(bad,"open gas surface refused");
    bad=in; bad.gasFacets[0][0]=-1; rejected(bad,"bad facet index refused");
    bad=in; bad.voxels=0; rejected(bad,"invalid voxel resolution refused");
    bad=in; bad.axis={}; rejected(bad,"zero axis refused");
    bad=in; bad.boxMax=bad.boxMin; rejected(bad,"empty box refused");
    bad=in; bad.barriers={{{0,0,0},{1,0,0},{1,1,0},{0,1,0.1}}}; rejected(bad,"nonplanar barrier refused");
    bad=in; bad.wallDistance=[](const Vec3 &) { return std::numeric_limits<double>::quiet_NaN(); }; rejected(bad,"nonfinite wall distance refused");
}
