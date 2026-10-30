#include "unit.h"
#include "fluid/prismwall.h"
#include "fluid/vecmath.h"
#include <QRegularExpression>
using namespace Fluid;
namespace {
ProfileSegment line(QPointF a,QPointF b){return {EntityKind::Line,a,b};}
ProfileSegment arc(QPointF a,QPointF b,QPointF c,double r){return {EntityKind::Arc,a,b,c,r};}
Profile slot(){const double l=0.6,r=0.4;return {{{line({-l,-r},{l,-r}),arc({l,-r},{l,r},{l,0},r),line({l,r},{-l,r}),arc({-l,r},{-l,-r},{-l,0},r)}},{}};}
Profile circle(){return {{{EntityKind::Circle,{1,0},{1,0},{0,0},1}}, {}};}
Profile ellipse(){ProfileSegment s{EntityKind::Ellipse,{2,0},{2,0},{0,0},2};s.minor=1;return {{s},{}};}
Profile rounded(){const double a=1.2,b=0.8,r=0.2;return {{
    line({-a+r,-b},{a-r,-b}),arc({a-r,-b},{a,-b+r},{a-r,-b+r},r),
    line({a,-b+r},{a,b-r}),arc({a,b-r},{a-r,b},{a-r,b-r},r),
    line({a-r,b},{-a+r,b}),arc({-a+r,b},{-a,b-r},{-a+r,b-r},r),
    line({-a,b-r},{-a,-b+r}),arc({-a,-b+r},{-a+r,-b},{-a+r,-b+r},r)}, {}};}
Profile halfDisc(){return {{arc({0,-1},{0,1},{0,0},1),line({0,1},{0,-1})},{}};}
Profile roundedTriangle(){Profile p;auto polar=[](double r,double t){return QPointF(r*std::cos(t),r*std::sin(t));};
    for(int i=0;i<3;++i){const double t=i*2*M_PI/3,next=(i+1)*2*M_PI/3;const auto c=polar(1.6,t),nc=polar(1.6,next);
        p.outer<<arc(c+polar(0.2,t-M_PI/3),c+polar(0.2,t+M_PI/3),c,0.2)<<line(c+polar(0.2,t+M_PI/3),nc+polar(0.2,next-M_PI/3));}return p;}
Profile placed(Profile p){const double c=std::cos(0.3),s=std::sin(0.3);auto rotate=[&](QPointF q){return QPointF(c*q.x()-s*q.y(),s*q.x()+c*q.y());};
    for(auto &segment:p.outer){segment.a=rotate(segment.a)+QPointF(0.2,-0.3);segment.b=rotate(segment.b)+QPointF(0.2,-0.3);segment.centre=rotate(segment.centre)+QPointF(0.2,-0.3);segment.axis=rotate(segment.axis);}return p;}
double textValue(QString text,Vec3 x){
    text.replace(QRegularExpression("\\bx\\b"),"px");text.replace(QRegularExpression("\\by\\b"),"py");text.replace(QRegularExpression("\\bz\\b"),"pz");
    auto model=Authoring::ModelDocument::linearSoapFilm();
    for(const auto &entry:QVector<QPair<QString,double>>{{"px",x.x},{"py",x.y},{"pz",x.z}}){Authoring::Parameter p;p.authorId=Authoring::newAuthorId();p.name=entry.first;p.value=QString::number(entry.second,'g',17);model.parameters.append(p);}
    return model.advisoryValue(text).value_or(NAN);
}
}
UNIT_SUITE(prismwall){
    u.near(textValue("1<2?3:sqrt(-1)",{}),3,0,"advisory conditionals select lazily for sector text");
    u.near(textValue("2<1?sqrt(-1):4",{}),4,0,"lazy false branch avoids domain error");
    const double root=std::sqrt(0.5);const PlaneFrame frame{{0.3,-0.2,0.4},{root,0,root},{0,1,0},{-root,0,root}};
    QVector<PrismProfile> shapes;QStringList errors;
    const QVector<Profile> profiles={placed(circle()),placed(slot()),placed(ellipse()),placed(rounded())};
    const QVector<PrismProfile::Shape> kinds={PrismProfile::Shape::Circle,PrismProfile::Shape::Slot,PrismProfile::Shape::Ellipse,PrismProfile::Shape::RoundedRect};
    for(int shape=0;shape<profiles.size();++shape){
        const auto result=prismProfile(profiles[shape],frame,1,&errors);u.check(result&&errors.isEmpty(),QString("recognize shape%1: ").arg(shape)+errors.join(';'));if(!result)continue;
        const auto p=*result;shapes<<p;u.check(p.shape==kinds[shape],"recognized exact shape kind");
        double maxWall=0,maxNormal=0,maxUnit=0,maxText=0,maxNormalText=0,maxAxial=0;
        for(int i=0;i<200;++i)maxWall=std::max(maxWall,std::fabs(prismValue(p,prismPoint(p,double(i)/200,0.37))));
        const Vec3 centre=p.c+p.eu*p.m.x()+p.ev*p.m.y();u.check(prismValue(p,centre)>0,"positive inside at shape centre");
        const Vec3 wall=prismPoint(p,0.137,0);u.check(prismValue(p,wall+prismNormal(p,wall)*0.01)<0,"negative outside");
        u.check(maxWall<=1e-12,QString("200 perimeter points on wall: %1").arg(maxWall,0,'g',17));
        for(int i=0;i<50;++i){const Vec3 point=prismPoint(p,double(i)/50,0.23),normal=prismNormal(p,point);const double h=1e-7;
            const Vec3 gradient{prismValue(p,point-Vec3{h,0,0})-prismValue(p,point+Vec3{h,0,0}),prismValue(p,point-Vec3{0,h,0})-prismValue(p,point+Vec3{0,h,0}),prismValue(p,point-Vec3{0,0,h})-prismValue(p,point+Vec3{0,0,h})};
            maxNormal=std::max(maxNormal,norm(normal-unit(gradient)));maxUnit=std::max(maxUnit,std::fabs(norm(normal)-1));}
        u.check(maxNormal<=1e-6,QString("50 normals match negative gradient: %1").arg(maxNormal,0,'g',17));u.check(maxUnit<=1e-12,"wall normals are unit length");
        for(double scale:{1.0,1000.0}){const auto normalText=prismNormalText(p,scale);for(int i=0;i<20;++i){Vec3 point=prismPoint(p,(i+0.25)/20,0.37);point=point+prismNormal(p,point)*(i%2?0.01:-0.01);const Vec3 normal=prismNormal(p,point);
            maxText=std::max(maxText,std::fabs(textValue(prismFormula(p,scale),point*scale)/scale-prismValue(p,point)));
            const Vec3 textNormal{textValue(normalText[0],point*scale),textValue(normalText[1],point*scale),textValue(normalText[2],point*scale)};
            maxNormalText=std::max(maxNormalText,norm(textNormal-normal));maxAxial=std::max(maxAxial,std::fabs(textValue(prismAxialText(p,scale),point*scale)/scale-0.37));}}
        u.check(maxText<=1e-12,QString("text/value SI parity at scale1/1000: %1").arg(maxText,0,'g',17));u.check(maxNormalText<=1e-12,"text normals match numeric normals");u.check(maxAxial<=1e-12,"axial text uses frame and model scale");
        if(p.shape==PrismProfile::Shape::Slot||p.shape==PrismProfile::Shape::RoundedRect)for(int i=0;i<p.segments.size();++i){const auto q=profilePoint(p.segments[i],0.5);u.check(prismPatch(p,p.c+p.eu*q.x()+p.ev*q.y())==i,"fixed segment patch order");}
        if(p.shape==PrismProfile::Shape::Ellipse)for(int i=0;i<4;++i){const auto q=profilePoint(p.segments[0],i/4.0);u.check(prismPatch(p,p.c+p.eu*q.x()+p.ev*q.y())==i,"ellipse end/side patch order");}
    }
    u.check(shapes.size()==4,"all four supported profiles recognized");
    if(shapes.size()==4){u.near(prismArea(shapes[0]),M_PI,1e-12,"circle area");u.near(prismPerimeter(shapes[0]),2*M_PI,1e-12,"circle perimeter");
        u.near(prismArea(shapes[1]),M_PI*0.16+1.2*0.8,1e-12,"slot area (one central rectangle)");u.near(prismPerimeter(shapes[1]),2*M_PI*0.4+4*0.6,1e-12,"slot perimeter");
        u.near(prismArea(shapes[2]),2*M_PI,1e-12,"ellipse area");u.near(prismPerimeter(shapes[2]),9.688448220547675,1e-12,"ellipse perimeter");
        u.near(prismArea(shapes[3]),4*1.2*0.8-(4-M_PI)*0.04,1e-12,"rounded rectangle area");u.near(prismPerimeter(shapes[3]),4*(1.2+0.8-0.4)+2*M_PI*0.2,1e-12,"rounded rectangle perimeter");
        u.check(prismOppositePatches(shapes[1],0,2)&&!prismOppositePatches(shapes[1],0,1),"opposite flat slot patches");u.check(prismOppositePatches(shapes[2],1,3)&&!prismOppositePatches(shapes[2],0,2),"opposite ellipse sides exclude ends");}
    if(shapes.size()==4){const auto &p=shapes[2];const Vec3 d=prismPoint(p,0.125,0)-p.c;const double U=dot(p.eu,d)-p.m.x(),V=dot(p.ev,d)-p.m.y();
        const double angle=std::atan2((-p.delta.y()*U+p.delta.x()*V)/p.B,(p.delta.x()*U+p.delta.y()*V)/p.A);
        double measured=0;QPointF previous=profilePoint(p.segments[0],0);
        for(int i=1;i<=2000;++i){const auto next=profilePoint(p.segments[0],angle*i/(2*M_PI*2000));measured+=std::hypot((next-previous).x(),(next-previous).y());previous=next;}
        u.near(measured,prismPerimeter(p)/8,prismPerimeter(p)*1e-7,"ellipse point fraction measures arclength rather than angle");
    }
    const PlaneFrame identity{{0,0,0},{1,0,0},{0,1,0},{0,0,1}};
    for(const auto &entry:QVector<QPair<Profile,double>>{{circle(),1e-9},{ellipse(),1e9}}){const auto scaled=prismProfile(entry.first,identity,entry.second,&errors);
        u.check(bool(scaled),"recognize rescaled SI profile");if(!scaled)continue;const Vec3 x=prismPoint(*scaled,0,0);
        u.near(prismValue(*scaled,x)/scaled->inradius,0,1e-12,"unit conversion preserves wall location relatively");
        u.near(norm(prismNormal(*scaled,x)),1,1e-12,"unit conversion preserves unit normals");
        const double scale=1/entry.second;const Vec3 sample=prismPoint(*scaled,0.173,0),normal=prismNormal(*scaled,sample);const auto text=prismNormalText(*scaled,scale);
        u.near(textValue(prismFormula(*scaled,scale),sample*scale)/(scale*scaled->inradius),prismValue(*scaled,sample)/scaled->inradius,1e-12,"rescaled SI/model level-set parity");
        u.near(norm(Vec3{textValue(text[0],sample*scale),textValue(text[1],sample*scale),textValue(text[2],sample*scale)}-normal),0,1e-12,"rescaled SI/model normal parity");
    }
    Profile triangle{{line({0,0},{1,0}),line({1,0},{0,1}),line({0,1},{0,0})},{}};
    const auto tri=prismProfile(triangle,frame,1,&errors);u.check(tri&&tri->shape==PrismProfile::Shape::Sectors&&tri->sharpCorners.size()==3,"triangle has three accepted sharp corners");
    for(const auto &source:QVector<Profile>{placed(halfDisc()),placed(roundedTriangle())}){
        const auto result=prismProfile(source,frame,1,&errors);u.check(result&&result->shape==PrismProfile::Shape::Sectors,errors.join(';')+" recognize general profile");if(!result)continue;const auto &p=*result;
        u.check(p.sectorAngles.size()==p.segments.size()+1&&p.patchNames.size()==p.segments.size(),"sector starts, closing angle and patch metadata");
        const Vec3 centre=p.c+p.eu*p.m.x()+p.ev*p.m.y();u.check(prismValue(p,centre)>0,"sector interior at area centroid");
        double wallError=0,unitError=0,textError=0,normalError=0;bool finite=true;
        for(int i=0;i<200;++i){const auto x=prismPoint(p,i/200.0,0.27);wallError=std::max(wallError,std::fabs(prismValue(p,x)));unitError=std::max(unitError,std::fabs(norm(prismNormal(p,x))-1));}
        for(double scale:{1.0,1000.0}){const auto normalText=prismNormalText(p,scale);for(int i=0;i<20;++i){const auto wall=prismPoint(p,(i+0.31)/20,0.27),x=wall+prismNormal(p,wall)*(i%2?0.001:-0.001);
            const double value=textValue(prismFormula(p,scale),x*scale)/scale;const Vec3 n{textValue(normalText[0],x*scale),textValue(normalText[1],x*scale),textValue(normalText[2],x*scale)};
            finite=finite&&std::isfinite(value)&&std::isfinite(norm(n));textError=std::max(textError,std::fabs(value-prismValue(p,x)));normalError=std::max(normalError,norm(n-prismNormal(p,x)));}}
        u.check(wallError<=1e-12,QString("200 sector wall residuals %1").arg(wallError,0,'g',17));u.check(unitError<=1e-12,"sector wall unit normals");
        u.check(finite&&textError<=1e-12,QString("20 sector text/value SI parity scale1/1000 %1").arg(textError,0,'g',17));u.check(finite&&normalError<=1e-12,"sector text/numeric normal parity");
        for(int i=0;i<p.segments.size();++i){const auto q=profilePoint(p.segments[i],0.5);u.check(prismPatch(p,p.c+p.eu*q.x()+p.ev*q.y())==i&&p.patchNames[i]==QString("segment %1").arg(i+1),"sector patch identity");}
        if(p.segments.size()==6){u.check(p.sharpCorners.isEmpty(),"tangent rounded triangle has no sharp corners");double continuity=0;
            for(int i=0;i<6;++i){const auto q0=profilePoint(p.segments[i],1-1e-12),q1=profilePoint(p.segments[(i+1)%6],1e-12);continuity=std::max(continuity,norm(prismNormal(p,p.c+p.eu*q0.x()+p.ev*q0.y())-prismNormal(p,p.c+p.eu*q1.x()+p.ev*q1.y())));}
            u.check(continuity<1e-9,QString("tangent normals continuous %1").arg(continuity,0,'g',17));
        }else{u.check(p.sharpCorners.size()==2,"D shape has two sharp joins");u.near(prismArea(p),M_PI/2,1e-12,"D shape analytic area");u.near(prismPerimeter(p),M_PI+2,1e-12,"D shape perimeter");}
    }
    const auto roundedTri=prismProfile(roundedTriangle(),identity,1,&errors);u.check(bool(roundedTri),"unplaced fillet oracle profile");
    if(roundedTri){u.check(prismValue(*roundedTri,{0,0,0})>0&&prismValue(*roundedTri,{1.4,0,0})>0,"D-236 centroid and former inner root remain inside");u.near(prismValue(*roundedTri,{1.8,0,0}),0,1e-12,"D-236 visible cap root");}
    Profile square{{line({-1,-1},{1,-1}),line({1,-1},{1,1}),line({1,1},{-1,1}),line({-1,1},{-1,-1})},{}};
    const auto sq=prismProfile(square,identity,1,&errors);u.check(sq&&sq->sharpCorners.size()==4,"square accepts four sharp corners");if(sq)u.near(sq->inradius,1,1e-12,"minimum segment distance inradius");
    Profile cShape;const QVector<QPointF> cPoints={{-2,-2},{2,-2},{2,-1},{-1,-1},{-1,1},{2,1},{2,2},{-2,2}};for(int i=0;i<cPoints.size();++i)cShape.outer<<line(cPoints[i],cPoints[(i+1)%cPoints.size()]);
    u.check(!prismProfile(cShape,identity,1,&errors)&&errors.contains("profile_not_star: profile is not star-shaped about its centre; simplify the profile"),"C shape refused with stable code and message");
    Profile spline;ProfileSegment s=line({0,0},{1,0});s.kind=EntityKind::Spline;spline.outer<<s;
    u.check(!prismProfile(spline,identity,1,&errors)&&errors.contains("spline profiles are not supported for Tube walls yet; replace the spline with arcs"),"specific spline refusal");
    auto mixed=triangle;mixed.outer<<ellipse().outer[0];u.check(!prismProfile(mixed,identity,1,&errors)&&errors.contains("elliptical arcs are not supported yet"),"mixed ellipse segments refused");
    auto hole=circle();hole.holes.append(circle().outer);u.check(!prismProfile(hole,frame,1,&errors)&&errors.contains("a Tube wall profile cannot have holes"),"holes refused");
    auto invalid=frame;invalid.eu.x=NAN;u.check(!prismProfile(circle(),invalid,1,&errors),"nonfinite frame refused");
}
