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
}
