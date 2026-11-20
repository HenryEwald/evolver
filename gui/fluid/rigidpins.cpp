#include "rigidpins.h"
#include "vecmath.h"
#include <cmath>
namespace Fluid {
namespace {
bool straight(const PrismProfile &p,int patch){return p.patchKinds.value(patch,-1)==PatchFlat&&patch<p.segments.size();}
}
QStringList rigidPins(const PrismProfile &p,const QVector<int> &patches){
    QStringList pins{"axis"};
    if(patches.size()==1&&straight(p,patches[0]))pins<<"flat";
    if(p.shape==PrismProfile::Shape::Circle)pins<<"turn";
    return pins;
}
bool hasFlatDirection(const PrismProfile &p){for(int i=0;i<p.patchKinds.size();++i)if(straight(p,i))return true;return false;}
Vec3 flatDirection(const PrismProfile &p,int patch){
    int index=patch;if(!straight(p,index))for(index=0;index<p.patchKinds.size()&&!straight(p,index);++index){}
    if(!straight(p,index))return {};
    const auto t=profileDerivative(p.segments[index],0.5);const Vec3 d=p.eu*t.x()+p.ev*t.y();return d*(1/norm(d));
}
}