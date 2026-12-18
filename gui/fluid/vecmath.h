#pragma once
#include "wallfields.h"
#include <cmath>
namespace Fluid {
inline Vec3 operator+(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 operator-(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec3 operator*(Vec3 a,double s){return {a.x*s,a.y*s,a.z*s};}
inline double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double norm(Vec3 a){return std::sqrt(dot(a,a));}
inline Vec3 unit(Vec3 a){const double n=norm(a);return n>0?a*(1/n):Vec3{};}
// Cosine and sine of an angle in radians. A multiple of a quarter turn (within
// a few ulps of k*pi/2) gives exact 0 and +-1, so generated constraint formulas
// for 90-degree rotations do not carry 6.1e-17 round-off (FIX-008).
inline void cosSin(double radians,double &c,double &s){
    const double quarter=std::acos(-1.0)/2;const double k=std::nearbyint(radians/quarter);
    if(std::isfinite(k)&&std::fabs(radians-k*quarter)<=8e-16*std::fmax(1.0,std::fabs(radians))){
        const int q=int(std::fmod(std::fmod(k,4.0)+4.0,4.0));
        c=q==0?1:q==2?-1:0;s=q==1?1:q==3?-1:0;return;}
    c=std::cos(radians);s=std::sin(radians);}
// Rodrigues rotation of p about the unit axis by radians.
inline Vec3 rotateAxisAngle(Vec3 p,Vec3 axis,double radians){
    double c,s;cosSin(radians,c,s);return p*c+cross(axis,p)*s+axis*(dot(axis,p)*(1-c));}
inline PlaneFrame frame(Vec3 origin,Vec3 n){n=unit(n);auto eu=unit(cross(std::fabs(n.z)<0.9?Vec3{0,0,1}:Vec3{0,1,0},n));return {origin,eu,cross(n,eu),n};}
}
