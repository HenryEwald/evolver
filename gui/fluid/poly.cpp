#include "poly.h"
#include <cmath>
namespace Fluid {
Poly Poly::zero(int n) {return {n,{}};}
Poly Poly::constant(int n,double c) {Poly p=zero(n);if(c!=0)p.terms[QVector<int>(n,0)]=c;return p;}
Poly Poly::var(int n,int i) {Q_ASSERT(i>=0&&i<n);Poly p=zero(n);QVector<int> e(n,0);e[i]=1;p.terms[e]=1;return p;}
void Poly::prune(double t) {for(auto i=terms.begin();i!=terms.end();)if(std::fabs(i.value())<=t)i=terms.erase(i);else ++i;}
Poly Poly::operator+(const Poly &b) const {Q_ASSERT(n==b.n);Poly r=*this;for(auto i=b.terms.cbegin();i!=b.terms.cend();++i)r.terms[i.key()]+=i.value();r.prune();return r;}
Poly Poly::operator-(const Poly &b) const {return *this+b*(-1);}
Poly Poly::operator*(double c) const {Poly r=*this;for(auto i=r.terms.begin();i!=r.terms.end();++i)i.value()*=c;r.prune();return r;}
Poly Poly::operator*(const Poly &b) const {
    Q_ASSERT(n==b.n);Poly r=zero(n);
    for(auto i=terms.cbegin();i!=terms.cend();++i)for(auto j=b.terms.cbegin();j!=b.terms.cend();++j) {
        auto e=i.key();for(int k=0;k<n;++k)e[k]+=j.key()[k];r.terms[e]+=i.value()*j.value();
    }
    r.prune();return r;
}
static Poly power(Poly p,int e) {Poly r=Poly::constant(p.n,1);while(e>0){if(e&1)r=r*p;e/=2;if(e)p=p*p;}return r;}
Poly Poly::integrate(int i) const {Q_ASSERT(i>=0&&i<n);Poly r=zero(n);for(auto k=terms.cbegin();k!=terms.cend();++k){auto e=k.key();++e[i];r.terms[e]=k.value()/e[i];}return r;}
Poly Poly::compose(const QVector<Poly> &v) const {
    Q_ASSERT(v.size()==n);const int out=v.isEmpty()?n:v[0].n;Poly r=zero(out);
    for(auto i=terms.cbegin();i!=terms.cend();++i){Poly t=constant(out,i.value());for(int j=0;j<n;++j)t=t*power(v[j],i.key()[j]);r=r+t;}
    return r;
}
Poly Poly::reducePower(int i,int p,const Poly &by) const {
    Q_ASSERT(i>=0&&i<n&&p>0&&by.n==n);Poly r=zero(n);
    for(auto k=terms.cbegin();k!=terms.cend();++k){auto e=k.key();const int count=e[i]/p;e[i]%=p;Poly t=zero(n);t.terms[e]=k.value();r=r+t*power(by,count);}
    return r;
}
double Poly::evaluate(const QVector<double> &v) const {Q_ASSERT(v.size()==n);double r=0;for(auto i=terms.cbegin();i!=terms.cend();++i){double c=i.value();for(int j=0;j<n;++j)c*=std::pow(v[j],i.key()[j]);r+=c;}return r;}
QString Poly::text(const QStringList &names) const {
    Q_ASSERT(names.size()==n);QString r;
    for(auto i=terms.cbegin();i!=terms.cend();++i) {
        if(i.value()==0)continue;
        if(i.value()>0&&!r.isEmpty())r+='+';
        r+=QString::number(i.value(),'g',17);
        for(int j=0;j<n;++j)if(i.key()[j]){r+='*'+names[j];if(i.key()[j]!=1)r+='^'+QString::number(i.key()[j]);}
    }
    return r.isEmpty()?QString("0"):r;
}
static void addMode(TrigPoly &r,int m,const Poly &p,bool sine) {
    double sign=1;if(m<0){m=-m;if(sine)sign=-1;}if(sine&&m==0)return;
    if(!r.modes.contains(m))r.modes[m]={Poly::zero(r.n),Poly::zero(r.n)};
    auto &v=r.modes[m];if(sine)v.second=v.second+p*sign;else v.first=v.first+p*sign;
}
TrigPoly TrigPoly::constant(const Poly &p) {return {p.n,{{0,{p,Poly::zero(p.n)}}}};}
TrigPoly TrigPoly::cosPhi(int n) {return {n,{{1,{Poly::constant(n,1),Poly::zero(n)}}}};}
TrigPoly TrigPoly::sinPhi(int n) {return {n,{{1,{Poly::zero(n),Poly::constant(n,1)}}}};}
TrigPoly TrigPoly::operator+(const TrigPoly &b) const {
    Q_ASSERT(n==b.n);TrigPoly r=*this;for(auto i=b.modes.cbegin();i!=b.modes.cend();++i){addMode(r,i.key(),i.value().first,false);addMode(r,i.key(),i.value().second,true);}return r;
}
TrigPoly TrigPoly::operator*(const Poly &p) const {Q_ASSERT(n==p.n);TrigPoly r=*this;for(auto i=r.modes.begin();i!=r.modes.end();++i){i.value().first=i.value().first*p;i.value().second=i.value().second*p;}return r;}
TrigPoly TrigPoly::operator*(const TrigPoly &b) const {
    Q_ASSERT(n==b.n);TrigPoly r{n,{}};
    for(auto i=modes.cbegin();i!=modes.cend();++i)for(auto j=b.modes.cbegin();j!=b.modes.cend();++j) {
        const int a=i.key(),c=j.key();auto cc=i.value().first*j.value().first*0.5,ss=i.value().second*j.value().second*0.5;
        addMode(r,a-c,cc+ss,false);addMode(r,a+c,cc-ss,false);
        auto sc=i.value().second*j.value().first*0.5,cs=i.value().first*j.value().second*0.5;
        addMode(r,a+c,sc+cs,true);addMode(r,a-c,sc,true);addMode(r,c-a,cs,true);
    }
    return r;
}
Poly TrigPoly::mean() const {return modes.contains(0)?modes[0].first:Poly::zero(n);}
TrigPoly TrigPoly::zeroMeanIntegral() const {TrigPoly r{n,{}};for(auto i=modes.cbegin();i!=modes.cend();++i)if(i.key()>0)r.modes[i.key()]={i.value().second*(-1.0/i.key()),i.value().first*(1.0/i.key())};return r;}
}
