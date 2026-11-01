#include "meniscus.h"
#include <array>
#include <cmath>
#include <optional>
#include <utility>
// Meridian ODE of CC-15, sigma = 1, symmetric about z = 0. dE/dV = +K for the
// bridge (liquid inside) and -K for the sleeve (liquid outside). The sign of
// dphi/ds is cos(phi)/rho - K, which has the first integral rho cos(phi) =
// K rho^2/2 + c; the card's opposite sign has none (R-54).
namespace Fluid {
namespace {
struct Problem { bool sleeve=false; double L=1,target=0,condition=0,cosine=0; };
enum {Rho,Z,Phi,Volume,Area,Size};
const double Coarse=30;   // scan step multiple; roots always refine at ds
using State=std::array<double,Size>;
State rate(const Problem &p,double K,const State &y){
    const double sine=std::sin(y[Phi]),cosine=std::cos(y[Phi]);
    const double width=p.sleeve?p.L*p.L-y[Rho]*y[Rho]:y[Rho]*y[Rho];
    return {sine,cosine,cosine/y[Rho]-K,2*M_PI*width*cosine,4*M_PI*y[Rho]};
}
State step(const Problem &p,double K,const State &y,double h){
    const auto shifted=[](const State &a,const State &b,double t){State c;for(int i=0;i<Size;++i)c[i]=a[i]+t*b[i];return c;};
    const auto a=rate(p,K,y),b=rate(p,K,shifted(y,a,h/2)),c=rate(p,K,shifted(y,b,h/2)),d=rate(p,K,shifted(y,c,h));
    State out;for(int i=0;i<Size;++i)out[i]=y[i]+h/6*(a[i]+2*b[i]+2*c[i]+d[i]);return out;
}
double stopValue(const Problem &p,const State &y){return p.sleeve?y[Rho]-p.L:y[Z]-p.L/2;}
// Integrate to the stop event; the last step is shortened to land on it.
std::optional<State> shoot(const Problem &p,double rho0,double K,double scale){
    const double ds=scale*1e-4*p.L;State y{rho0,0,0,0,0};
    for(long k=0;k*ds<50*p.L;++k){
        const auto next=step(p,K,y,ds);
        if(!(next[Rho]>1e-6*p.L)||std::fabs(next[Phi])>M_PI)return {};
        if(stopValue(p,next)>=0){
            double h=-ds*stopValue(p,y)/(stopValue(p,next)-stopValue(p,y));
            for(int pass=0;pass<3;++pass){const auto trial=step(p,K,y,h);h*=-stopValue(p,y)/(stopValue(p,trial)-stopValue(p,y));}
            return step(p,K,y,h);
        }
        y=next;
    }
    return {};
}
std::optional<double> misfit(const Problem &p,double rho0,double K,double scale,State *end=nullptr){
    const auto y=shoot(p,rho0,K,scale);if(!y)return {};
    if(end)*end=*y;
    return (*y)[Phi]-p.condition;
}
template<class F> double bisect(F &&f,double lo,double flo,double hi,int steps){
    for(int i=0;i<steps;++i){const double mid=(lo+hi)/2,fmid=f(mid);if(flo*fmid<=0)hi=mid;else{lo=mid;flo=fmid;}if(std::fabs(hi-lo)<=1e-15*std::fabs(mid))break;}
    return (lo+hi)/2;
}
// First sign change in a coarse K scan; refinement uses the requested step and
// the residual check rejects jumps.
std::optional<std::pair<double,State>> innerRoot(const Problem &p,double rho0,double scale){
    const int N=200;double previousK=0;std::optional<double> previous;
    for(int k=0;k<=N;++k){
        const double K=(-4+8.0*k/N)/rho0;const auto value=misfit(p,rho0,K,Coarse);
        if(value&&previous&&*previous**value<=0){
            auto f=[&](double x){return misfit(p,rho0,x,scale).value_or(*previous);};
            const double root=bisect(f,previousK,f(previousK),K,80);State end;
            const auto residual=misfit(p,rho0,root,scale,&end);
            if(residual&&std::fabs(*residual)<1e-7)return std::make_pair(root,end);
        }
        previous=value;previousK=K;
    }
    return {};
}
MeniscusSolution solution(const Problem &p,double rho0,double K,const State &y){
    MeniscusSolution s;s.rho0=rho0;s.curvature=K;s.volume=y[Volume];s.freeArea=y[Area];s.contactZ=y[Z];
    s.wettedArea=p.sleeve?4*M_PI*p.L*y[Z]:2*M_PI*y[Rho]*y[Rho];s.energy=s.freeArea-p.cosine*s.wettedArea;return s;
}
QVector<MeniscusSolution> solve(const Problem &p,double lo,double hi){
    auto gap=[&](double rho,double scale)->std::optional<double>{const auto root=innerRoot(p,rho,scale);if(!root)return {};return root->second[Volume]-p.target;};
    QVector<MeniscusSolution> roots;const int N=400;double previousRho=0;std::optional<double> previous;
    for(int k=0;k<=N;++k){
        const double rho=lo+(hi-lo)*k/N;const auto value=gap(rho,Coarse);
        if(value&&previous&&*previous**value<=0){
            auto f=[&](double x){return gap(x,1).value_or(*previous);};
            const double rho0=bisect(f,previousRho,f(previousRho),rho,60);
            const auto root=innerRoot(p,rho0,1);
            if(root&&std::fabs(root->second[Volume]-p.target)<=1e-7*p.target)roots.append(solution(p,rho0,root->first,root->second));
        }
        previous=value;previousRho=rho;
    }
    return roots;
}
}
QVector<MeniscusSolution> plateBridge(double H,double volume,double thetaDegrees){
    const double theta=thetaDegrees*M_PI/180;Problem p;p.L=H;p.target=volume;p.condition=M_PI/2-theta;p.cosine=std::cos(theta);
    return solve(p,0.02*H,5*H);
}
QVector<MeniscusSolution> tubeSleeve(double R,double volume,double thetaDegrees){
    const double theta=thetaDegrees*M_PI/180;Problem p;p.sleeve=true;p.L=R;p.target=volume;p.condition=theta;p.cosine=std::cos(theta);
    return solve(p,0.02*R,0.999*R);
}
}
