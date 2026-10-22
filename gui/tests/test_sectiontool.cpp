#include "unit.h"
#include "sectiontool.h"
UNIT_SUITE(sectionTool)
{
    QJsonArray clip{QJsonArray{"1","0","0","0.2"}, QJsonArray{"0","0","0","0"}};
    u.check(Section::choosePlane(clip)==2,"first all-zero plane is chosen");
    u.check(Section::choosePlane({})==1,"no published planes -> plane 1");
    QJsonArray full; for(int i=0;i<10;++i) full.append(QJsonArray{1,0,0,0});
    u.check(Section::choosePlane(full)==0,"all ten occupied refused");
    full[3]=QJsonArray{0,0,0,0};
    u.check(Section::choosePlane(full)==4,"numeric coefficients accepted");
    u.check(Section::choosePlane(QJsonArray{QJsonArray{"bad","0","0","0"}})==2,"malformed row is never overwritten");
    const double low[]={0,0,0},high[]={2,4,6};
    const auto p=Section::axisPlane(2,low,high);
    u.near(p.normal[2],1,0,"Z plane normal"); u.near(p.offset,3,0,"Z plane through centre");
    u.check(Section::commitCommands(2,p)=="clip_coeff[2][1] := 0; clip_coeff[2][2] := 0; clip_coeff[2][3] := 1; clip_coeff[2][4] := 3; clip_view on","exact commit commands");
    u.check(Section::offCommand()=="clip_view off","off command");
    const double below[]={1,1,1},above[]={1,1,5},boundary[]={0,0,3};
    u.check(Section::kept(p,below)&&!Section::kept(p,above)&&Section::kept(p,boundary),"kept side includes boundary");
    const auto f=Section::flipped(p);
    u.check(!Section::kept(f,below)&&Section::kept(f,above),"flip swaps sides");
    const double dir[]={0,1,0},centre[]={1,2,3};
    const auto aligned=Section::alignedToView(dir,centre);
    u.near(aligned.offset,2,0,"aligned plane through centre");
    u.near(aligned.normal[1],1,0,"aligned normal toward viewer");
    u.check(Section::commitCommands(0,p).isEmpty(),"invalid plane cannot commit");
    // Engine-seeded plane 1 and other planes keep clipping unless reported.
    u.check(Section::isEngineDefault(QJsonArray{"1","0","0","0"}) && !Section::isEngineDefault(QJsonArray{1,0,0,0.5}),"seeded default plane recognised");
    QJsonArray planes{QJsonArray{1,0,0,0},QJsonArray{0,0,1,3},QJsonArray{0,0,0,0},QJsonArray{0,1,0,0}};
    const auto foreign=Section::foreignPlanes(planes,2);
    u.check(foreign.size()==2 && foreign[0]==1 && foreign[1]==4,"foreign planes exclude own and zero rows");
    u.check(Section::clearCommands({1,4}).startsWith("clip_coeff[1][1] := 0; ") && Section::clearCommands({1,4}).contains("clip_coeff[4][4] := 0"),"clear commands zero every coefficient");
    // Rotation and exact position.
    const double pivot[]={1,2,3};
    const auto rotated=Section::rotatedAbout(Section::axisPlane(0,low,high),2,90,pivot);
    u.near(rotated.normal[0],0,1e-12,"X normal rotated 90 about Z loses X");u.near(rotated.normal[1],1,1e-12,"X normal rotated 90 about Z becomes Y");
    u.near(rotated.offset,2,1e-12,"rotation keeps the pivot on the plane");
    double az=0,el=0;Section::anglesOf(Section::withAngles(p,30,45,pivot),&az,&el);
    u.near(az,30,1e-9,"azimuth round trip");u.near(el,45,1e-9,"elevation round trip");
    SectionPlane scaled;scaled.normal[0]=2;scaled.offset=6;
    const auto unit=Section::unitized(scaled);
    u.near(unit.normal[0],1,1e-12,"unitized normal");u.near(unit.offset,3,1e-12,"unitized offset");
    u.near(Section::withDistance(scaled,-1.5).offset,-1.5,0,"exact distance");
    double lo=0,hi=0;Section::offsetRange(Section::axisPlane(2,low,high),low,high,&lo,&hi);
    u.near(lo,0,1e-12,"offset range low");u.near(hi,6,1e-12,"offset range high");
}
