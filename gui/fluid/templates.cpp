#include "templates.h"
#include "datafiledoc.h"
#include "designscene.h"
#include "geometry.h"
#include "vecmath.h"
#include <QFile>
#include <QJsonDocument>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
namespace Fluid {
QVector<TemplateInfo> templateLibrary()
{
    const QString base=":/fluid/templates/";
    return {
        {base+"01-sessile-drop.fe","Sessile drop on a plate","A water drop of volume drop_volume resting on a plate at contact angle theta, under gravity."},
        {base+"02-pendant-drop.fe","Pendant drop under a plate","A water drop hanging under a downward-facing plate at contact angle theta, under gravity."},
        {base+"03-inclined-drop.fe","Drop on an inclined plate","A drop on a plate tilted by tilt degrees. A support rim of radius rim_radius pins the contact line, because a uniform inclined plane gives no tangential support (D-163)."},
        {base+"04-sphere-drop.fe","Drop on a sphere","A drop on top of a sphere of radius sphere_radius at contact angle theta, without gravity."},
        {base+"05-plate-bridge.fe","Liquid bridge between parallel plates","A liquid bridge of radius bridge_radius between two plates a gap apart, at contact angle theta on both plates."},
        {base+"06-rod-bridge.fe","Liquid bridge between a rod end and a plate","A liquid bridge between the flat end of a rod of radius rod_radius and a plate a gap below it."},
        {base+"07-sphere-bridge.fe","Liquid bridge between two spheres","A revolved liquid bridge with neck radius neck between two spheres of radius sphere_radius a gap apart, without gravity."},
        {base+"08-solder-column.fe","Solder column between pinned rings","The fe/column.fe problem: molten solder pinned to two pads of radius pad_radius, the upper pad shifted by pad_shift."},
        {base+"09-tank-ring.fe","Liquid ring in a cylindrical tank","The fe/tankex.fe problem: a revolved ring of liquid in the floor corner of a tank whose axis is +Y, gravity -Z, contact angle 45 degrees, CONVEX gap energy on the tank."},
        {base+"10-two-layer.fe","Two-layer liquid in a box tank","An oil layer resting on a water layer on the floor of a box tank. The layers stay clear of the side walls, because contact lines that meet a wall corner are outside this version (design section 6)."},
        {base+"11-bubble-in-drop.fe","Gas bubble in a liquid drop","An air bubble of radius bubble_radius inside a free water drop of radius drop_radius, without gravity."},
        {base+"12-double-bubble.fe","Double bubble","Two gas bubbles of volumes large_volume and small_volume sharing a soap film, without gravity."},
        {base+"13-spline-tank.fe","Spline tank","A water fill in a tank whose wall is a revolved spline, on a floor, meeting the wall at 60 degrees. The wall uses the Level-set representation. Warning: spline walls are experimental. The Level-set spline wall failed its reference gate against the analytic cylinder and the Boundary form failed its gates, so the results of this template are not validated."},
        {base+"14-catenoid-film.fe","Catenoid film","A soap film between two fixed rings of radius ring_radius a distance 2*half_gap apart. The generated Solve ends on its energy-change test, which is not a proof of a minimum. Its energy is not checked against the analytic catenoid area."},
        {base+"15-zero-vane-tank.fe","Zero-thickness vane tank","A dimensionless domed tank with four zero-thickness vanes, an open window and a Gas annulus. W4 is the ring class start; try W2 at high fill. The sweep compares W1-W4 in disposable engines. Invalid or unresolved fills are not solved results."},
        {base+"16-flattened-tube.fe","Flattened tube","A dimensionless stadium-section (flattened) tube of aspect ratio AR at perimeter 2 pi, an infinite Tube wall at contact angle th, and six starting shapes: End-cap drop (active), Side drop, Flat drop, Plug, Sleeve and Bridge. A product example; the Problem 5 campaign uses the elliptic tube."},
        {base+"17-elliptic-tube.fe","Elliptic tube","The Problem 5 template: a dimensionless elliptic tube of aspect ratio AR at perimeter 2 pi with gap energy on, contact angle th, End drop (active), Side drop, Plug and Sleeve, and an existence regime map over 10 to 80 degrees with the split sleeve derived from the End drop."},
    };
}

std::optional<FluidDesign> loadTemplate(const QString &resource, QString *why)
{
    QFile file(resource);
    if(!file.open(QIODevice::ReadOnly)){if(why)*why="Cannot read template "+resource;return {};}
    const auto bytes=file.readAll();
    std::optional<FluidDesign> design;
    if(resource.endsWith(".fe",Qt::CaseInsensitive)) {
        const auto read=readDesignFile(bytes);
        design=read.design;
        if(!design&&why)*why="Template has no design block: "+read.problems.join("; ");
    } else {
        QJsonParseError error;const auto document=QJsonDocument::fromJson(bytes,&error);
        if(error.error!=QJsonParseError::NoError||!document.isObject()){if(why)*why="Template is not JSON: "+error.errorString();return {};}
        design=FluidDesign::fromJson(document.object(),why);
    }
    if(design)design->id=Authoring::newAuthorId();
    return design;
}

QImage designThumbnail(const FluidDesign &design, const Theme::Tokens &tokens, QSize size)
{
    QImage image(size,QImage::Format_ARGB32_Premultiplied);image.fill(tokens.viewportBottom);
    QStringList errors;const auto scene=tessellate(evaluate(design,&errors),tokens,{},{});
    if(scene.triangles.isEmpty())return image;
    // Fixed isometric camera: azimuth 35 degrees about Z, elevation 25 degrees.
    const double a=35*M_PI/180,e=25*M_PI/180;
    const Vec3 right{std::cos(a),std::sin(a),0},up{-std::sin(a)*std::sin(e),std::cos(a)*std::sin(e),std::cos(e)},toward{std::sin(a)*std::cos(e),-std::cos(a)*std::cos(e),std::sin(e)};
    struct Projected{QPolygonF polygon;double depth;QColor color;};QVector<Projected> faces;
    double low[2]={1e300,1e300},high[2]={-1e300,-1e300};
    for(const auto &t:scene.triangles) {
        Projected p;p.depth=0;
        for(int i=0;i<3;++i){const Vec3 v{t.p[i][0],t.p[i][1],t.p[i][2]};const QPointF q(dot(v,right),-dot(v,up));p.polygon<<q;p.depth+=dot(v,toward);
            low[0]=qMin(low[0],q.x());low[1]=qMin(low[1],q.y());high[0]=qMax(high[0],q.x());high[1]=qMax(high[1],q.y());}
        const Vec3 n{t.n[0],t.n[1],t.n[2]};const double light=0.55+0.75*std::fabs(dot(unit(n),unit(Vec3{0.3,-0.5,0.8})));
        p.color=QColor::fromRgbF(float(qMin(1.0,t.rgba[0]*light)),float(qMin(1.0,t.rgba[1]*light)),float(qMin(1.0,t.rgba[2]*light)),qMax(0.35f,t.rgba[3]));
        faces<<p;
    }
    std::sort(faces.begin(),faces.end(),[](const Projected &x,const Projected &y){return x.depth<y.depth;});
    const double span=qMax(high[0]-low[0],high[1]-low[1]);if(!(span>0))return image;
    const double scale=0.88*qMin(size.width(),size.height())/span;
    const QPointF offset(size.width()/2.0-scale*(low[0]+high[0])/2,size.height()/2.0-scale*(low[1]+high[1])/2);
    QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
    // A hairline of the fill colour closes the antialiasing seams between facets.
    for(const auto &f:faces){QPolygonF polygon;for(auto q:f.polygon)polygon<<q*scale+offset;painter.setPen(QPen(f.color,0.8));painter.setBrush(f.color);painter.drawPolygon(polygon);}
    return image;
}
}
