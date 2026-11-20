#include "unit.h"
#include "fluid/prismfield.h"
#include "fluid/vecmath.h"
#include <QRegularExpression>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QFile>
using namespace Fluid;
namespace {
QVector<QPair<double,double>> gauss(int count){
    QVector<QPair<double,double>> rule;for(int i=0;i<count;++i){double x=std::cos(M_PI*(i+0.75)/(count+0.5)),derivative=0;
        for(int step=0;step<30;++step){double p0=1,p1=x;for(int n=2;n<=count;++n){const double p=((2*n-1)*x*p1-(n-1)*p0)/n;p0=p1;p1=p;}derivative=count*(x*p1-p0)/(x*x-1);const double next=x-p1/derivative;if(std::fabs(next-x)<1e-15){x=next;break;}x=next;}
        rule<<qMakePair(x,2/((1-x*x)*derivative*derivative));}return rule;
}
double expression(QString text,Vec3 x,Vec3 g){auto model=Authoring::ModelDocument::linearSoapFilm();
    for(const auto &entry:QVector<QPair<QString,double>>{{"px",x.x},{"py",x.y},{"pz",x.z},{"gx",g.x},{"gy",g.y},{"gz",g.z}}){Authoring::Parameter p;p.authorId=Authoring::newAuthorId();p.name=entry.first;p.value=QString::number(entry.second,'g',17);model.parameters<<p;}
    text.replace(QRegularExpression("\\bx\\b"),"px");text.replace(QRegularExpression("\\by\\b"),"py");text.replace(QRegularExpression("\\bz\\b"),"pz");return model.advisoryValue(text).value_or(NAN);
}
Profile slot(){return {{
    {EntityKind::Line,{-0.6,-0.4},{0.6,-0.4}},
    {EntityKind::Arc,{0.6,-0.4},{0.6,0.4},{0.6,0},0.4},
    {EntityKind::Line,{0.6,0.4},{-0.6,0.4}},
    {EntityKind::Arc,{-0.6,0.4},{-0.6,-0.4},{-0.6,0},0.4}},{}};}
}
UNIT_SUITE(prismfield){
    QJsonArray oracleCases;
    const auto basis=frame({0.2,-0.1,0.3},unit(Vec3{0.2,-0.1,1}));const double angle=20*M_PI/180;
    ProfileSegment ellipse{EntityKind::Ellipse,{1.2*std::cos(angle),1.2*std::sin(angle)},{1.2*std::cos(angle),1.2*std::sin(angle)},{0,0},1.2};ellipse.minor=0.7;ellipse.axis={std::cos(angle),std::sin(angle)};
    const QVector<Profile> profiles={slot(),{{ellipse},{}},{{{EntityKind::Circle,{1,0},{1,0},{0,0},1}}, {}}};
    const Vec3 gravity=unit(Vec3{0.3,-0.2,-0.93}),pin=unit(Vec3{1,1,0});const GradientField gg{unit(Vec3{1,0.2,0.1}),unit(Vec3{0,1,-0.2}),{0.1,0,0.3},0.5,1};
    const auto sRule=gauss(64),checkRule=gauss(32),wRule=gauss(16);
    for(int shape=0;shape<profiles.size();++shape){QStringList errors;const auto result=prismProfile(profiles[shape],basis,1,&errors);u.check(bool(result),"field profile recognized: "+errors.join(';'));if(!result)continue;const auto &p=*result;
        const auto scaled=scaledPrism(p,1000);u.near(norm(prismPoint(scaled,0.173,370)-prismPoint(p,0.173,0.37)*1000),0,1e-12,"scaledPrism scales every length and origin");
        u.near(norm(scaled.a-p.a)+norm(scaled.eu-p.eu)+norm(scaled.ev-p.ev),0,0,"scaledPrism retains directions");u.near(scaled.inradius,p.inradius*1000,1e-12,"scaled inradius");
        // A flat/cap join is not a smooth quadrature interval. Keep the rule
        // order and tolerance, but integrate each smooth segment separately.
        QVector<double> cuts{0.10};double fraction=0;for(const auto &segment:p.segments){fraction+=segmentLength(segment)/prismPerimeter(p);if(fraction>0.10&&fraction<0.35)cuts<<fraction;}cuts<<0.35;
        auto samples=[&](const auto &rule){QVector<QPair<Vec3,double>> result;for(int piece=1;piece<cuts.size();++piece){const double half=(cuts[piece]-cuts[piece-1])/2,mid=(cuts[piece]+cuts[piece-1])/2;
            for(const auto &s:rule)for(const auto &w:wRule)result<<qMakePair(prismPoint(p,mid+half*s.first,0.2+0.5*w.first),prismPerimeter(p)*half*0.5*s.second*w.second);}return result;};
        const auto reference=samples(sRule),coarse=samples(checkRule);
        // The original 400 chords miss the small elliptic gradient flux at
        // 1e-5 relative. Resolve the same boundary, without widening the gate.
        const int chords=1600;QVector<Vec3> lower,upper;for(int i=0;i<=chords;++i){const double s=0.10+0.25*i/chords;lower<<prismPoint(p,s,-0.3);upper<<prismPoint(p,s,0.7);}
        for(const auto density:{Density::Wetting,Density::Content,Density::Gravity,Density::GravityGradient,Density::Pin}){
            const Vec3 g=density==Density::Pin?pin:gravity;const auto field=prismField(density,p,1,g,false,gg);double boundary=0;
            for(int i=0;i<chords;++i){boundary+=lineIntegral(field,lower[i],lower[i+1]);boundary+=lineIntegral(field,upper[i+1],upper[i]);}
            boundary+=lineIntegral(field,prismPoint(p,0.35,-0.3),prismPoint(p,0.35,0.7))+lineIntegral(field,prismPoint(p,0.10,0.7),prismPoint(p,0.10,-0.3));
            auto fluxFor=[&](const auto &points){double flux=0;for(const auto &at:points)flux+=densityAt(density,at.first,prismNormal(p,at.first),g,gg)*at.second;return flux;};const double flux=fluxFor(reference);
            u.near(fluxFor(coarse),flux,std::fabs(flux)*1e-10,QString("shape%1 density%2 reference32/64 convergence").arg(shape).arg(int(density)));
            u.near(boundary,flux,std::fabs(flux)*1e-5,QString("shape%1 density%2 Stokes64x16 per segment vs1600 chords").arg(shape).arg(int(density)));
            double textError=0;bool finite=true;for(int i=0;i<10;++i){const auto x=prismPoint(p,(i+0.27)/10,-0.3+i/9.0),value=field.evaluate(x);const Vec3 typed{expression(field.c[0],x,g),expression(field.c[1],x,g),expression(field.c[2],x,g)};finite=finite&&std::isfinite(norm(typed));textError=std::max(textError,norm(typed-value));
                if(i==0){const double v[]={value.x,value.y,value.z};for(int k=0;k<3;++k)oracleCases<<QJsonObject{{"shape",shape},{"density",int(density)},{"expression",field.c[k]},{"point",QJsonArray{x.x,x.y,x.z}},{"expected",v[k]}};}}
            u.check(finite&&textError<=1e-12,QString("shape%1 density%2 ten wall text points max%3").arg(shape).arg(int(density)).arg(textError,0,'g',17));
            if(density==Density::Gravity||density==Density::Pin){const auto runtime=prismField(density,p,1,g,true,gg);double error=0;bool valid=true;for(int i=0;i<10;++i){const auto x=prismPoint(p,(i+0.31)/10,0.1+i/20.0);const Vec3 typed{expression(runtime.c[0],x,g),expression(runtime.c[1],x,g),expression(runtime.c[2],x,g)};valid=valid&&std::isfinite(norm(typed));error=std::max(error,norm(typed-runtime.evaluate(x)));}u.check(valid&&error<=1e-12,"runtime gravity symbols agree with evaluator");}
        }
        const auto axial=prismField(Density::Pin,p,1,p.a);double axialError=0;for(int i=0;i<10;++i)axialError=std::max(axialError,norm(axial.evaluate(prismPoint(p,(i+0.1)/10,-0.3+i/9.0))));u.check(axialError<=1e-15,"axial Pin wall field is zero");
    }
    auto planar=prismProfile(profiles[0],{{0,0,0},{1,0,0},{0,1,0},{0,0,1}},1,nullptr);u.check(planar&&prismField(Density::Wetting,*planar,1,gravity).c[2]=="0","exact zero tangent component omitted");
    const auto output=qEnvironmentVariable("EVOLVER_PRISM_FIELD_FIXTURE");if(!output.isEmpty()){QDir().mkpath(output);QFile file(QDir(output).filePath("cases.json"));const auto bytes=QJsonDocument(oracleCases).toJson();u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"write actual generated expressions for native CLI parity");}
}
