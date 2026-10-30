#include "prismfield.h"
#include "vecmath.h"
namespace Fluid {
namespace {
QString number(double x){return QString::number(x,'g',17);}
using TextVector=std::array<QString,3>;
TextVector text(Vec3 v){return {number(v.x),number(v.y),number(v.z)};}
QString sum(const QVector<QString> &terms){QStringList parts;for(const auto &term:terms)if(term!="0")parts<<term;return parts.isEmpty()?QString("0"):"("+parts.join('+')+")";}
QString product(QString a,QString b){if(a=="0"||b=="0")return "0";return "("+a+"*("+b+"))";}
QString power(QString a,int exponent){return a=="0"?QString("0"):"("+a+")^"+QString::number(exponent);}
QString dotText(Vec3 d,const TextVector &x){QVector<QString> terms;const double v[]={d.x,d.y,d.z};for(int i=0;i<3;++i)if(v[i]!=0)terms<<product(number(v[i]),x[i]);return sum(terms);}
QString dotText(const TextVector &d,const TextVector &x){QVector<QString> terms;for(int i=0;i<3;++i){const auto t=product(d[i],x[i]);if(t!="0")terms<<t;}return sum(terms);}
}
FieldText prismField(Density density,const PrismProfile &p,double scale,const Vec3 &g,bool runtimeGravity,const GradientField &gg){
    const auto q=scaledPrism(p,scale);FieldText f;
    f.evaluate=[=](const Vec3 &x){
        const Vec3 n=prismNormal(q,x);const double w=dot(q.a,x-q.c);double G=0;
        auto cubic=[&](const Vec3 &d){const double gam=dot(d,q.a),s=dot(d,x)-gam*w;return -dot(d,n)/2*(s*s*w+s*gam*w*w+gam*gam*w*w*w/3);};
        auto quartic=[&](double s,double k){return s*s*s*w+1.5*s*s*k*w*w+s*k*k*w*w*w+k*k*k*w*w*w*w/4;};
        switch(density){
        case Density::Wetting:G=w;break;
        case Density::Content:G=w*dot(x,n)/3;break;
        case Density::Gravity:G=cubic(g);break;
        case Density::Pin:G=-cubic(g);break;
        case Density::GravityGradient:{const auto y=x-gg.centre;const double al=dot(gg.axis,q.a),be=dot(gg.normal,q.a);G=-gg.coefficient*dot(gg.axis,n)*quartic(dot(gg.axis,y)-al*w,al)+gg.tidal*dot(gg.normal,n)*quartic(dot(gg.normal,y)-be*w,be)/6;break;}
        }
        return cross(n,q.a)*G;
    };
    const auto n=prismNormalText(p,scale);const QString w=prismAxialText(p,scale);const TextVector x={"x","y","z"};QString G;
    switch(density){
    case Density::Wetting:G=w;break;
    case Density::Content:G=product(w,"("+dotText(n,x)+"/3)");break;
    case Density::Gravity:case Density::Pin:{
        const auto d=runtimeGravity?TextVector{"gx","gy","gz"}:text(g);const QString gam=runtimeGravity?dotText(q.a,d):number(dot(g,q.a));
        const QString s="("+dotText(d,x)+"-"+product(gam,w)+")";
        const QString integral=sum({product(power(s,2),w),product(product(s,gam),power(w,2)),product(power(gam,2),"("+power(w,3)+"/3)")});
        G=product("("+dotText(d,n)+"/"+(density==Density::Pin?QString("2"):QString("(-2)"))+")",integral);break;
    }
    case Density::GravityGradient:{
        TextVector y;const double centre[]={gg.centre.x,gg.centre.y,gg.centre.z};for(int i=0;i<3;++i)y[i]="("+x[i]+"-("+number(centre[i])+"))";
        auto quartic=[&](Vec3 d){const double k=dot(d,q.a);const QString s="("+dotText(d,y)+"-"+product(number(k),w)+")";
            return sum({product(power(s,3),w),product(number(1.5*k),product(power(s,2),power(w,2))),product(number(k*k),product(s,power(w,3))),product(number(k*k*k/4),power(w,4))});};
        G=sum({product(number(-gg.coefficient),product(dotText(gg.axis,n),quartic(gg.axis))),product(number(gg.tidal/6),product(dotText(gg.normal,n),quartic(gg.normal)))});break;
    }
    }
    const double a[]={q.a.x,q.a.y,q.a.z};for(int i=0;i<3;++i){const int j=(i+1)%3,k=(i+2)%3;QVector<QString> terms;if(a[k]!=0)terms<<product(number(a[k]),n[j]);if(a[j]!=0)terms<<product(number(-a[j]),n[k]);f.c[i]=product(sum(terms),G);}return f;
}
}
