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
inline PlaneFrame frame(Vec3 origin,Vec3 n){n=unit(n);auto eu=unit(cross(std::fabs(n.z)<0.9?Vec3{0,0,1}:Vec3{0,1,0},n));return {origin,eu,cross(n,eu),n};}
}
