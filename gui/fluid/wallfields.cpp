#include "wallfields.h"
#include "vecmath.h"
namespace Fluid {
static Poly linear(Vec3 a,int n=3) {return Poly::var(n,0)*a.x+Poly::var(n,1)*a.y+Poly::var(n,2)*a.z;}
FieldText planeField(Density d,const PlaneFrame &f,const Vec3 &g) {
    Poly p=Poly::constant(3,1);
    if(d==Density::Content)p=linear(f.n)*(1.0/3);
    if(d==Density::Gravity){const auto gx=linear(g);p=gx*gx*(-dot(g,f.n)/2);}
    const Poly u=Poly::var(2,0),v=Poly::var(2,1);
    const auto c=[&](double o,double eu,double ev){return Poly::constant(2,o)+u*eu+v*ev;};
    const auto P=p.compose({c(f.origin.x,f.eu.x,f.ev.x),c(f.origin.y,f.eu.y,f.ev.y),c(f.origin.z,f.eu.z,f.ev.z)}).integrate(0);
    const auto global=P.compose({linear(f.eu)-Poly::constant(3,dot(f.eu,f.origin)),linear(f.ev)-Poly::constant(3,dot(f.ev,f.origin))});
    FieldText result;result.p[0]=global*f.ev.x;result.p[1]=global*f.ev.y;result.p[2]=global*f.ev.z;
    for(int i=0;i<3;++i)result.c[i]=result.p[i].text({"x","y","z"});
    return result;
}
double densityAt(Density d,const Vec3 &x,const Vec3 &n,const Vec3 &g) {
    if(d==Density::Content)return dot(x,n)/3;
    if(d==Density::Gravity)return -dot(g,x)*dot(g,x)*dot(g,n)/2;
    return 1;
}
double lineIntegral(const FieldText &f,const Vec3 &a,const Vec3 &b) {
    static const double nodes[]={-0.9602898564975363,-0.7966664774136267,-0.5255324099163290,-0.1834346424956498,0.1834346424956498,0.5255324099163290,0.7966664774136267,0.9602898564975363};
    static const double weights[]={0.1012285362903763,0.2223810344533745,0.3137066458778873,0.3626837833783620,0.3626837833783620,0.3137066458778873,0.2223810344533745,0.1012285362903763};
    const Vec3 delta=b-a;double result=0;
    for(int i=0;i<8;++i){const auto x=a+delta*((nodes[i]+1)/2);QVector<double> at{x.x,x.y,x.z};result+=weights[i]*dot({f.p[0].evaluate(at),f.p[1].evaluate(at),f.p[2].evaluate(at)},delta)/2;}
    return result;
}
}
