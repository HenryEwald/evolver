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

// The rim method is integrated on straight chords, with the orientation of
// the missing wall. Pull back the cylinder primitive and add the flux
// through the ruled strip from each chord to its radial lift.
FieldText circularRimField(Density density, const PrismProfile &q, const Vec3 &g,
                           bool runtimeGravity)
{
    const Vec3 centre = q.c+q.eu*q.m.x()+q.ev*q.m.y();
    const double radius = q.r;
    const double inverseSqrt3 = 1/std::sqrt(3.0);
    FieldText field;
    field.evaluate = [=](const Vec3 &x) {
        const Vec3 relative = x-centre;
        const double w = dot(q.a,relative);
        const Vec3 radial = relative-q.a*w;
        const double rho = norm(radial);
        const Vec3 n = radial*(1/rho);
        const Vec3 tangent = cross(q.a,n);
        const double halfGap = (radius-rho)/2;
        double angular = radius*w;
        double axial = 0;
        if (density == Density::Content) {
            angular = angular*(radius+dot(centre,n))/3
                + (w+dot(centre,q.a))*halfGap*(radius+rho)/3;
            axial = -2*halfGap*dot(centre,tangent)/3;
        } else if (density == Density::Gravity) {
            const double beta = dot(g,n);
            const double gamma = dot(g,q.a);
            const double height = gamma*w;
            const double s = dot(g,centre)+beta*radius;
            double radialFlux = 0;
            double transverseFlux = 0;
            // Two Gauss points integrate the strip flux polynomial exactly.
            for (double node : {-inverseSqrt3,inverseSqrt3}) {
                const double r = radius-halfGap*(1+node);
                const double head = dot(g,centre)+height+beta*r;
                radialFlux += r*head*head;
                transverseFlux += head*head;
            }
            angular = -radius*beta*w*(s*s+s*height+height*height/3)/2
                - gamma*halfGap*radialFlux/2;
            axial = dot(g,tangent)*halfGap*transverseFlux/2;
        }
        return tangent*(-angular/rho)-q.a*axial;
    };

    const TextVector x = {"x","y","z"};
    const TextVector a = text(q.a);
    const TextVector minusA = text(q.a*(-1));
    const TextVector centreText = text(centre);
    TextVector relative, radial, angularDirection, tangent;
    for (int i=0; i<3; ++i)
        relative[i] = centreText[i] == "0" ? x[i] : "("+x[i]+"-("+centreText[i]+"))";
    const QString w = dotText(q.a,relative);
    const QString u = dotText(q.eu,relative);
    const QString v = dotText(q.ev,relative);
    const auto eu = text(q.eu);
    const auto ev = text(q.ev);
    for (int i=0; i<3; ++i)
        radial[i] = sum({product(eu[i],u),product(ev[i],v)});
    const QString rho2 = sum({power(u,2),power(v,2)});
    const QString rho = "sqrt("+rho2+")";
    for (int i=0; i<3; ++i) {
        const int j = (i+1)%3, k = (i+2)%3;
        angularDirection[i] = sum({product(radial[j],a[k]),product(minusA[j],radial[k])});
        tangent[i] = product("(-1/"+rho+")",angularDirection[i]);
    }
    const QString r = number(radius);
    const QString halfGap = "(("+r+"-"+rho+")/2)";
    QString angular = product(r,w);
    QString axial = "0";
    if (density == Density::Content) {
        const QString normalCentre = dotText(centre,radial)+"/"+rho;
        angular = sum({product(angular,"("+r+"+"+normalCentre+")/3"),
                       product(halfGap,product("("+w+"+"+number(dot(centre,q.a))+")/3",
                                               "("+r+"+"+rho+")"))});
        axial = product("(-2*"+halfGap+"/3)",dotText(centre,tangent));
    } else if (density == Density::Gravity) {
        const TextVector d = runtimeGravity ? TextVector{"gx","gy","gz"} : text(g);
        const QString gamma = dotText(q.a,d);
        const QString beta = "("+dotText(d,radial)+"/"+rho+")";
        const QString centreHead = dotText(centre,d);
        const QString height = product(gamma,w);
        const QString s = sum({centreHead,product(beta,r)});
        QVector<QString> radialFlux, transverseFlux;
        for (double node : {-inverseSqrt3,inverseSqrt3}) {
            const QString rr = "("+r+"-"+product(halfGap,number(1+node))+")";
            const QString head2 = power(sum({centreHead,height,product(beta,rr)}),2);
            radialFlux << product(rr,head2);
            transverseFlux << head2;
        }
        angular = sum({product("(-"+r+"/2)",product(beta,product(w,
                           sum({power(s,2),product(s,height),power(height,2)+"/3"})))),
                       product("(-"+halfGap+"/2)",product(gamma,sum(radialFlux)))});
        axial = product("("+halfGap+"/2)",product(dotText(d,tangent),sum(transverseFlux)));
    }
    for (int i=0; i<3; ++i)
        field.c[i] = sum({product(angularDirection[i],angular+"/"+rho2),
                          product(minusA[i],axial)});
    return field;
}
}
FieldText prismField(Density density,const PrismProfile &p,double scale,const Vec3 &g,bool runtimeGravity,const GradientField &gg){
    const auto q=scaledPrism(p,scale);FieldText f;
    if(q.closeCircularRim && (density==Density::Wetting || density==Density::Content ||
                             density==Density::Gravity))
        return circularRimField(density,q,g,runtimeGravity);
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
