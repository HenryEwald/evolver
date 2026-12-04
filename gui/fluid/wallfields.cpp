#include "wallfields.h"
#include "vecmath.h"
namespace Fluid {
static Poly linear(Vec3 a,int n=3) {return Poly::var(n,0)*a.x+Poly::var(n,1)*a.y+Poly::var(n,2)*a.z;}
FieldText planeField(Density d,const PlaneFrame &f,const Vec3 &g,const GradientField &gg,bool runtimeGradient,const QString &offset,Vec3 direction) {
    Poly p=Poly::constant(3,1);
    if(d==Density::Content)p=linear(f.n)*(1.0/3);
    if(d==Density::Gravity){const auto gx=linear(g);p=gx*gx*(-dot(g,f.n)/2);}
    if(d==Density::GravityGradient) {
        const auto s=linear(gg.axis)-Poly::constant(3,dot(gg.axis,gg.centre));
        const auto m=linear(gg.normal)-Poly::constant(3,dot(gg.normal,gg.centre));
        p=s*s*s*(-gg.coefficient*dot(gg.axis,f.n))+m*m*m*(gg.tidal*dot(gg.normal,f.n)/6);
    }
    const Poly u=Poly::var(2,0),v=Poly::var(2,1);
    const auto c=[&](double o,double eu,double ev){return Poly::constant(2,o)+u*eu+v*ev;};
    const auto P=p.compose({c(f.origin.x,f.eu.x,f.ev.x),c(f.origin.y,f.eu.y,f.ev.y),c(f.origin.z,f.eu.z,f.ev.z)}).integrate(0);
    const auto global=P.compose({linear(f.eu)-Poly::constant(3,dot(f.eu,f.origin)),linear(f.ev)-Poly::constant(3,dot(f.ev,f.origin))});
    FieldText result;result.p[0]=global*f.ev.x;result.p[1]=global*f.ev.y;result.p[2]=global*f.ev.z;
    for(int i=0;i<3;++i)result.c[i]=result.p[i].text({"x","y","z"});
    if(d==Density::GravityGradient && runtimeGradient) {
        // Integrate the cubic normal flux in local u, keeping every
        // field parameter live like the facet ggrad method (D-144).
        auto number=[](double x){return QString::number(x,'g',17);};
        auto dotText=[&](Vec3 e,const QStringList &x){return "("+number(e.x)+"*("+x[0]+")+"+number(e.y)+"*("+x[1]+")+"+number(e.z)+"*("+x[2]+"))";};
        const QStringList a{"gg_ax","gg_ay","gg_az"},n{"gg_nx","gg_ny","gg_nz"};
        const double o[]{f.origin.x,f.origin.y,f.origin.z},dir[]{direction.x,direction.y,direction.z};
        QStringList origin,position; const QStringList xyz{"x","y","z"},cm{"gg_cx","gg_cy","gg_cz"};
        for(int i=0;i<3;++i) {
            const auto shift=offset.isEmpty()?QString():"+("+offset+")*("+number(dir[i])+")";
            origin.append(number(o[i])+shift+"-"+cm[i]);
            position.append(xyz[i]+"-("+number(o[i])+shift+")");
        }
        const auto U=dotText(f.eu,position),V=dotText(f.ev,position);
        auto primitive=[&](const QStringList &axis) {
            const auto base="("+axis[0]+"*("+origin[0]+")+"+axis[1]+"*("+origin[1]+")+"+axis[2]+"*("+origin[2]+")+"+dotText(f.ev,axis)+"*"+V+")";
            const auto slope=dotText(f.eu,axis);
            return "("+base+"^3*"+U+"+1.5*"+base+"^2*"+slope+"*"+U+"^2+"+base+"*"+slope+"^2*"+U+"^3+"+slope+"^3*"+U+"^4/4)";
        };
        const auto integral="(-gg_k*"+dotText(f.n,a)+"*"+primitive(a)+"+gg_t/6*"+dotText(f.n,n)+"*"+primitive(n)+")";
        const double ev[]{f.ev.x,f.ev.y,f.ev.z};
        for(int i=0;i<3;++i)result.c[i]="("+number(ev[i])+")*"+integral;
    }
    return result;
}
// The (s,phi) chart has its normal towards the axis. MD-10 therefore
// uses -sigma in the oriented two-form; content keeps symmetric_content's 1/3.
RevolutionFrame chooseSphereAxis(const RevolutionFrame &f,const Vec3 &mean) {
    auto r=f;const auto basis=frame(f.c0,mean);r.a=basis.eu;
    const auto transverse=frame(f.c0,r.a);r.e1=transverse.eu;r.e2=transverse.ev;return r;
}
static FieldText revolutionComponent(Density d,const RevolutionFrame &f,const Vec3 &g,bool runtimeGravity,const QString &offset,Vec3 direction,Vec3 centre={},const QStringList &names={"gx","gy","gz"}) {
    const int n=6;const Poly s=Poly::var(n,0),F=Poly::var(n,1),G=Poly::var(n,2);
    const Poly ga=Poly::var(n,3),g1=Poly::var(n,4),g2=Poly::var(n,5);
    const Poly one=Poly::constant(n,1),zero=Poly::zero(n);
    const double sigma=f.liquidOutside?-1:1,o=-sigma;
    auto radial=TrigPoly::cosPhi(n)*g1+TrigPoly::sinPhi(n)*g2;
    Poly ffprime=zero;
    if(f.type==SurfaceType::Sphere)ffprime=s*(-1);
    if(f.type==SurfaceType::Cone)ffprime=(s-Poly::constant(n,f.s0))*(f.k*f.k);
    TrigPoly density=TrigPoly::constant(Poly::constant(n,f.R));
    if(d==Density::Wetting&&f.type==SurfaceType::Cone)density=TrigPoly::constant(F*std::sqrt(1+f.k*f.k));
    if(d==Density::Content)density=TrigPoly::constant((F*F-s*ffprime)*(sigma/3));
    if(d==Density::Gravity || d==Density::GravityGradient) {
        auto height=TrigPoly::constant(G+s*ga)+radial*F;
        auto normal=radial*F+TrigPoly::constant(ffprime*ga*(-1));
        density=d==Density::Gravity ? height*height*normal*Poly::constant(n,-sigma/2)
            : height*height*height*normal*Poly::constant(n,sigma);
        // Cubic vector flux h^3*g: multiply by oriented area normal.
        // Split into phi mean and zero-mean modes as for uniform gravity;
        // the quartic trig product requires modes through four.
    }
    auto reduce=[&](const Poly &p){
        if(f.type==SurfaceType::Sphere)return p.reducePower(1,2,Poly::constant(n,f.R*f.R)-s*s);
        QVector<Poly> replacements{s,f.type==SurfaceType::Cone?(s-Poly::constant(n,f.s0))*f.k:Poly::constant(n,f.R),G,ga,g1,g2};
        return p.compose(replacements);
    };
    const Poly A=reduce(density.mean()*o).integrate(0);
    auto B=density.zeroMeanIntegral()*Poly::constant(n,-o);
    for(auto i=B.modes.begin();i!=B.modes.end();++i){i.value().first=reduce(i.value().first);i.value().second=reduce(i.value().second);}
    auto number=[](double v){return QString::number(v,'g',17);};
    auto origin=[&](double c,double dir){return number(c)+(offset.isEmpty()?QString():"+("+number(dir)+")*"+offset);};
    const QString c0[3]={origin(f.c0.x,direction.x),origin(f.c0.y,direction.y),origin(f.c0.z,direction.z)};
    const QString y[3]={"(x-("+c0[0]+"))","(y-("+c0[1]+"))","(z-("+c0[2]+"))"};
    auto dotText=[&](Vec3 v,const QStringList &coords){return "("+number(v.x)+"*"+coords[0]+"+"+number(v.y)+"*"+coords[1]+"+"+number(v.z)+"*"+coords[2]+")";};
    const QString st=dotText(f.a,{y[0],y[1],y[2]});
    const QString r2="("+y[0]+"^2+"+y[1]+"^2+"+y[2]+"^2-("+st+")^2)",rt="sqrt("+r2+")";
    const QString C="("+dotText(f.e1,{y[0],y[1],y[2]})+"/"+rt+")",S="("+dotText(f.e2,{y[0],y[1],y[2]})+"/"+rt+")";
    QStringList vars{st,rt,"("+number(dot(g,f.c0-centre))+")","("+number(dot(g,f.a))+")","("+number(dot(g,f.e1))+")","("+number(dot(g,f.e2))+")"};
    if(runtimeGravity){vars[2]=dotText(f.c0,names);vars[3]=dotText(f.a,names);vars[4]=dotText(f.e1,names);vars[5]=dotText(f.e2,names);}
    if(!offset.isEmpty())vars[2]="("+vars[2]+"+"+offset+"*"+(runtimeGravity?dotText(direction,names):number(dot(g,direction)))+")";
    if(d==Density::GravityGradient && runtimeGravity)vars[2]="("+vars[2]+"-("+names[0]+"*gg_cx+"+names[1]+"*gg_cy+"+names[2]+"*gg_cz))";
    // Group a negative coefficient so 2.70a does not see a decrement token.
    auto subtract=[&](double v){return v<0?"-("+number(v)+")":"-"+number(v);};
    const QString ax[3]={"("+number(f.a.y)+"*"+y[2]+subtract(f.a.z)+"*"+y[1]+")",
                         "("+number(f.a.z)+"*"+y[0]+subtract(f.a.x)+"*"+y[2]+")",
                         "("+number(f.a.x)+"*"+y[1]+subtract(f.a.y)+"*"+y[0]+")"};
    if(f.type==SurfaceType::Sphere && f.capPoleGauge) {
        // A(s)-A(R) removes the circulation about the cap pole. Divide
        // (A(s)-A(R))/(s-R) symbolically, then rho^2 cancels s-R.
        auto quotient=Poly::zero(n);
        for(auto i=A.terms.cbegin();i!=A.terms.cend();++i)
            for(int j=0;j<i.key()[0];++j) {
                auto powers=i.key();powers[0]=j;
                quotient.terms[powers]+=i.value()*std::pow(f.R,i.key()[0]-j-1);
            }
        // Keep the unreduced rho powers until cancelling the angular
        // denominators. This gives a Cartesian polynomial even at rho=0.
        auto bp=Poly::zero(8),real=Poly::constant(8,1),imag=Poly::zero(8);
        const auto X=Poly::var(8,6),Y=Poly::var(8,7);
        const auto raw=density.zeroMeanIntegral()*Poly::constant(n,-o);
        auto cancel=[&](const Poly &p,int mode) {
            auto r=Poly::zero(8);
            for(auto i=p.terms.cbegin();i!=p.terms.cend();++i) {
                auto powers=i.key();powers[1]-=mode;powers.resize(8);
                Q_ASSERT(powers[1]>=0);r.terms[powers]+=i.value();
            }
            return r;
        };
        for(int m=1;m<=4;++m) {
            const auto next=real*X-imag*Y;imag=imag*X+real*Y;real=next;
            if(raw.modes.contains(m))bp=bp+cancel(raw.modes[m].first,m)*real+cancel(raw.modes[m].second,m)*imag;
        }
        const auto sv=Poly::var(8,0);
        bp=bp.reducePower(1,2,Poly::constant(8,f.R*f.R)-sv*sv);
        // Linear Evolver edges are chords. Pull this regular surface form
        // back by radial projection so a chord integrates its spherical arc.
        const auto rr="("+y[0]+"^2+"+y[1]+"^2+"+y[2]+"^2)",radius="sqrt("+rr+")";
        const auto scale="("+number(f.R)+"/"+radius+")",ss="("+scale+"*"+st+")";
        vars[0]=ss;
        vars.append("("+scale+"*"+dotText(f.e1,{y[0],y[1],y[2]})+")");
        vars.append("("+scale+"*"+dotText(f.e2,{y[0],y[1],y[2]})+")");
        FieldText result;const double av[]{f.a.x,f.a.y,f.a.z};
        for(int j=0;j<3;++j) {
            result.p[j]=Poly::zero(3);
            result.c[j]="-"+scale+"^2*("+quotient.text(vars.mid(0,6))+")*"+ax[j]+"/("+number(f.R)+"+"+ss+")+"+scale+"*("+bp.text(vars)+")*("+number(av[j])+"-"+st+"*"+y[j]+"/"+rr+")";
        }
        if(d==Density::Content){result.c[0]+="+"+scale+"^2*(("+c0[1]+")*"+y[2]+"-("+c0[2]+")*"+y[1]+")/6";result.c[1]+="+"+scale+"^2*(("+c0[2]+")*"+y[0]+"-("+c0[0]+")*"+y[2]+")/6";result.c[2]+="+"+scale+"^2*(("+c0[0]+")*"+y[1]+"-("+c0[1]+")*"+y[0]+")/6";}
        result.evaluate=[quotient,bp,f,g,d,centre](const Vec3 &x) {
            const auto y=x-f.c0;const double rr=dot(y,y),scale=f.R/std::sqrt(rr),s=dot(f.a,y)*scale;
            const auto p=y*scale;
            // quotient is in the first six variables, bp in all eight.
            QVector<double> values{s,norm(p-f.a*s),dot(g,f.c0-centre),dot(g,f.a),dot(g,f.e1),dot(g,f.e2),dot(f.e1,p),dot(f.e2,p)};
            auto w=cross(f.a,y)*(-scale*scale*quotient.evaluate(values.mid(0,quotient.n))/(f.R+s))+(f.a-y*(dot(f.a,y)/rr))*(scale*bp.evaluate(values));
            if(d==Density::Content)w=w+cross(f.c0,y)*(scale*scale/6);
            return w;
        };
        return result;
    }
    QString bt="0",cm="1",sm="0";
    for(int m=1;m<=(d==Density::GravityGradient?4:3);++m){auto nextC="("+cm+"*"+C+"-"+sm+"*"+S+")",nextS="("+sm+"*"+C+"+"+cm+"*"+S+")";cm=nextC;sm=nextS;
        if(B.modes.contains(m)){const auto coeff=B.modes[m];if(!coeff.first.terms.isEmpty())bt+="+("+coeff.first.text(vars)+")*"+cm;if(!coeff.second.terms.isEmpty())bt+="+("+coeff.second.text(vars)+")*"+sm;}
    }
    const double av[]={f.a.x,f.a.y,f.a.z};FieldText result;
    for(int j=0;j<3;++j){result.c[j]="("+A.text(vars)+")*"+ax[j]+"/"+r2+"+("+bt+")*"+number(av[j]);result.p[j]=Poly::zero(3);}
    // curl(c0 x x)/6 = c0/3 supplies the translated content term.
    if(d==Density::Content){result.c[0]+="+(("+c0[1]+")*z-("+c0[2]+")*y)/6";result.c[1]+="+(("+c0[2]+")*x-("+c0[0]+")*z)/6";result.c[2]+="+(("+c0[0]+")*y-("+c0[1]+")*x)/6";}
    result.evaluate=[A,B,f,g,d,centre](const Vec3 &x){const auto y=x-f.c0;const double s=dot(f.a,y),rho=norm(y-f.a*s),phi=std::atan2(dot(f.e2,y),dot(f.e1,y));
        QVector<double> vars{s,rho,dot(g,f.c0-centre),dot(g,f.a),dot(g,f.e1),dot(g,f.e2)};double b=0;
        for(auto i=B.modes.cbegin();i!=B.modes.cend();++i)b+=i.value().first.evaluate(vars)*std::cos(i.key()*phi)+i.value().second.evaluate(vars)*std::sin(i.key()*phi);
        Vec3 w=cross(f.a,y)*(A.evaluate(vars)/(rho*rho))+f.a*b;if(d==Density::Content)w=w+cross(f.c0,x)*(1.0/6);return w;};
    return result;
}


FieldText revolutionField(Density d,const RevolutionFrame &f,const Vec3 &g,bool runtime,const QString &offset,Vec3 direction,const GradientField &gg) {
    if(d!=Density::GravityGradient)return revolutionComponent(d,f,g,runtime,offset,direction);
    const auto radial=revolutionComponent(d,f,gg.axis,runtime,offset,direction,gg.centre,{"gg_ax","gg_ay","gg_az"});
    const auto normal=revolutionComponent(d,f,gg.normal,runtime,offset,direction,gg.centre,{"gg_nx","gg_ny","gg_nz"});
    FieldText result;
    for(int j=0;j<3;++j){result.p[j]=Poly::zero(3);result.c[j]="("+(runtime?QString("-gg_k"):QString::number(-gg.coefficient,'g',17))+")*("+radial.c[j]+")+("+(runtime?QString("gg_t/6"):QString::number(gg.tidal/6,'g',17))+")*("+normal.c[j]+")";}
    result.evaluate=[radial,normal,gg](const Vec3 &x){return radial.evaluate(x)*(-gg.coefficient)+normal.evaluate(x)*(gg.tidal/6);};
    return result;
}

double densityAt(Density d,const Vec3 &x,const Vec3 &n,const Vec3 &g,const GradientField &gg) {
    if(d==Density::Content)return dot(x,n)/3;
    if(d==Density::Gravity)return -dot(g,x)*dot(g,x)*dot(g,n)/2;
    if(d==Density::Pin)return dot(g,x)*dot(g,x)*dot(g,n)/2;
    if(d==Density::GravityGradient){const auto y=x-gg.centre;const double s=dot(gg.axis,y),m=dot(gg.normal,y);return -gg.coefficient*s*s*s*dot(gg.axis,n)+gg.tidal*m*m*m*dot(gg.normal,n)/6;}
    return 1;
}
double lineIntegral(const FieldText &f,const Vec3 &a,const Vec3 &b) {
    static const double nodes[]={-0.9602898564975363,-0.7966664774136267,-0.5255324099163290,-0.1834346424956498,0.1834346424956498,0.5255324099163290,0.7966664774136267,0.9602898564975363};
    static const double weights[]={0.1012285362903763,0.2223810344533745,0.3137066458778873,0.3626837833783620,0.3626837833783620,0.3137066458778873,0.2223810344533745,0.1012285362903763};
    const Vec3 delta=b-a;double result=0;
    for(int i=0;i<8;++i){const auto x=a+delta*((nodes[i]+1)/2);QVector<double> at{x.x,x.y,x.z};const Vec3 w=f.evaluate?f.evaluate(x):Vec3{f.p[0].evaluate(at),f.p[1].evaluate(at),f.p[2].evaluate(at)};result+=weights[i]*dot(w,delta)/2;}
    return result;
}
}
