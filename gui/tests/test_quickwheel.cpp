#include "unit.h"
#include "quickwheelgeometry.h"

UNIT_SUITE(quickWheel)
{
    using namespace WheelGeometry;
    const QPointF rays[]={{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
    for(int side : {240,348,521,696}) {
        const QPointF centre(side/2.0,side/2.0);
        u.check(sector(centre,side)==hub,"centre opens full menu");
        u.check(sector({},side)==-1,"transparent corner dismisses");
        for(int i=0;i<8;++i)
            u.check(sector(centre+rays[i]*(side*0.30),side)==i,"clockwise sectors at each scale");
    }
    u.check(sector({174,108},348)==hub && sector({174,106},348)==0,"hub boundary");
    u.check(sector({215,74},348)==0 && sector({216,74},348)==1,"22.5 degree boundary");
}
