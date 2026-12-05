#include "report.h"
#include <QRegularExpression>
#include <QSet>
#include <QHash>
#include <cstring>
#include <cmath>
namespace Fluid {
QString reportProcedureText(const GeneratedStudy &s) {
    const bool junctions=s.bodyNames.size()>1;
    QString text="procedure fluid_report () {\n local contacttotal, weighted, amin, amax, ang, nn, sinsum, hmax, hmin, ht, cosine"+QString(junctions?", jn, jsum, jmin, jmax":"")+";\n";
    for(const auto &w:s.reportWalls) {
        const auto k=w.label,b=w.body;
        QString selector = "on_constraint " + k;
        if (!w.boundaries.isEmpty()) {
            QStringList choices;
            for (const auto &boundary : w.boundaries)
                choices.append("on_boundary " + boundary);
            selector = choices.join(" or ");
        }
        auto normal=w.normal;
        if(!w.planar)for(auto &component:normal)for(const auto &axis:QStringList{"x","y","z"})
            component.replace(QRegularExpression("\\b"+axis+"\\b"),"((ee.vertex[1]."+axis+"+ee.vertex[2]."+axis+")/2)");
        text+=" contacttotal := 0; weighted := 0; sinsum := 0; amin := 180; amax := 0;\n";
        text+=" foreach edge ee where "+selector+" do {\n  foreach ee.facet ff where ff.frontbody == "+b+" or ff.backbody == "+b+" do {\n";
        // CLI verified: edge adjacency gives oriented facets; frontbody is
        // relative to that orientation. Clamp roundoff before acos.
        text+="   nn := sqrt(ff.x^2 + ff.y^2 + ff.z^2);\n   if nn > 0 then {\n";
        text+="    cosine := (ff.frontbody == "+b+" ? 1 : -1)*(ff.x*("+normal.value(0)+") + ff.y*("+normal.value(1)+") + ff.z*("+normal.value(2)+"))/nn;\n";
        text+="    if cosine > 1 then cosine := 1; if cosine < -1 then cosine := -1;\n    ang := acos(cosine)*180/pi;\n    weighted += ang*ee.length; contacttotal += ee.length; sinsum += sin(ang*pi/180)*ee.length;\n    if ang < amin then amin := ang; if ang > amax then amax := ang;\n   };\n  };\n };\n";
        text+=" if contacttotal > 0 then printf \"fluid_report wall "+k+" body "+b+" mean %.17g min %.17g max %.17g length %.17g sinlength %.17g\\n\", weighted/contacttotal, amin, amax, contacttotal, sinsum;\n";
        text+=" foreach vertex vv where "+selector+" do printf \"fluid_report vertex "+k+" body "+b+" %.17g %.17g %.17g\\n\",vv.x,vv.y,vv.z;\n";
        if (!w.guard.isEmpty())
            text+=" printf \"fluid_report guard "+k+" count %d\\n\",count(vertex where hit_constraint "+w.guard+",1);\n";
        // info_only values stay stale during ordinary iteration. Reading the
        // quantity explicitly asks the engine to evaluate it at this revision.
        for(const auto &quantity:QStringList{w.area,w.length,w.heightMoment})if(!quantity.isEmpty())text+=" printf \"fluid_report quantity "+quantity+" %.17g\\n\","+quantity+".value;\n";
    }
    for(auto i=s.bodyNames.cbegin();i!=s.bodyNames.cend();++i) {
        text+=" hmax := -1e300; hmin := 1e300;\n foreach body["+i.key()+"].facet ff do foreach ff.vertex vv do {\n  ht := -(gx*vv.x + gy*vv.y + gz*vv.z); if ht > hmax then hmax := ht; if ht < hmin then hmin := ht;\n };\n printf \"fluid_report body "+i.key()+" height %.17g\\n\",hmax-hmin;\n";
        // .value refreshes a quantity but not body content. This explicit
        // volume read refreshes content at the same revision as the moments.
        bool needsVolume=s.bodyMomentQuantities.contains(i.key());
        for(const auto &members:s.containerBodies)needsVolume=needsVolume || members.contains(i.key());
        if(needsVolume)text+=" printf \"fluid_report body "+i.key()+" volume %.17g\\n\",body["+i.key()+"].volume;\n";
        if(s.reportFreeArea)text+=" printf \"fluid_free_area %d %.17g\\n\","+i.key()+",sum(body["+i.key()+"].facets,area);\n";
    }
    QSet<QString> moments;
    for(const auto &names:s.bodyMomentQuantities)
        for(const auto &quantity:names)if(!moments.contains(quantity)) {
            moments.insert(quantity);
            text+=" printf \"fluid_report quantity "+quantity+" %.17g\\n\","+quantity+".value;\n";
        }
    if (!s.obstacles.isEmpty())
        text += " fluid_obstacle_check();\n";
    // Plan 2026-12-05 additions come last, after every earlier report line.
    // Plan 2026-12-05 step 2: where three interfaces meet (valence-3 edges),
    // the junction height along -g is the multiphase position observable.
    if(junctions)
        text+=" jn := 0; jsum := 0; jmin := 1e300; jmax := -1e300;\n foreach edge ee where valence == 3 do foreach ee.vertex vv do {\n  ht := -(gx*vv.x + gy*vv.y + gz*vv.z); jn += 1; jsum += ht; if ht < jmin then jmin := ht; if ht > jmax then jmax := ht;\n };\n"
              " if jn > 0 then printf \"fluid_report junction count %d mean %.17g min %.17g max %.17g\\n\", jn, jsum/jn, jmin, jmax;\n";
    // Plan 2026-12-05 step 1: marks a file whose corner seams are in the
    // quantities' volconst; older files lack the line (Results compatibility).
    int corners=0;for(const auto &w:s.reportWalls)corners+=!w.wetting.isEmpty()&&w.cornerArea!=0;
    if(corners>0)text+=" printf \"fluid_report corners "+QString::number(corners)+"\\n\";\n";
    return text+"}\n";
}
QString contactFoldCommand(const GeneratedStudy &s) {
    // Sent after fluid_report() by existence_find, so generated datafiles stay
    // unchanged. Same edge selection and wall normal as the report's contact pass.
    QString text="{ local foldtotal, foldweighted, foldmean, foldlen, foldang, foldnn, foldcos, foldfacets;\n";
    for(const auto &w:s.reportWalls) {
        const auto k=w.label,b=w.body;
        QString selector = "on_constraint " + k;
        if (!w.boundaries.isEmpty()) {
            QStringList choices;
            for (const auto &boundary : w.boundaries)
                choices.append("on_boundary " + boundary);
            selector = choices.join(" or ");
        }
        auto normal=w.normal;
        if(!w.planar)for(auto &component:normal)for(const auto &axis:QStringList{"x","y","z"})
            component.replace(QRegularExpression("\\b"+axis+"\\b"),"((ee.vertex[1]."+axis+"+ee.vertex[2]."+axis+")/2)");
        const QString angle="  foldnn := sqrt(ff.x^2 + ff.y^2 + ff.z^2);\n  if foldnn > 0 then {\n   foldcos := (ff.frontbody == "+b+" ? 1 : -1)*(ff.x*("+normal.value(0)+") + ff.y*("+normal.value(1)+") + ff.z*("+normal.value(2)+"))/foldnn;\n   if foldcos > 1 then foldcos := 1; if foldcos < -1 then foldcos := -1;\n   foldang := acos(foldcos)*180/pi;\n";
        const QString loop=" foreach edge ee where "+selector+" do foreach ee.facet ff where ff.frontbody == "+b+" or ff.backbody == "+b+" do {\n";
        text+=" foldtotal := 0; foldweighted := 0; foldlen := 0;\n";
        text+=loop+angle+"   foldweighted += foldang*ee.length; foldtotal += ee.length;\n  };\n };\n";
        text+=" if foldtotal > 0 then {\n  foldmean := foldweighted/foldtotal;\n";
        text+=loop+angle+"   if abs(foldang - foldmean) > "+QString::number(ContactFoldDegrees)+" then foldlen += ee.length;\n  };\n };\n";
        // Sleeve card (2026-11-15): a free facet with all three vertices on the wall lies in
        // the wetted region with full tension and the contact line zigzags around it.
        // Folded states had 48-347 such facets, clean ones none.
        text+="  foldfacets := count(facet ff where (ff.frontbody == "+b+" or ff.backbody == "+b+") and sum(ff.vertex, ("+selector+")) == 3, 1);\n";
        text+="  printf \"fluid_report fold wall "+k+" body "+b+" length %.17g facets %d\\n\", foldlen, foldfacets;\n };\n";
    }
    return text+"}";
}
bool contactFolded(const ReportResult &r)
{
    for(const auto &w:r.walls) if(std::isfinite(w.foldLength) && w.length>0 && w.foldLength>ContactFoldFraction*w.length) return true;
    for(const auto &w:r.walls) if(w.wallFacets>0) return true;
    return false;
}
ReportResult parseReport(const QString &text) {
    ReportResult out;QSet<QString> seen;QMap<QString,double> folds;QMap<QString,int> facetCounts;
    for(const auto &line:text.split('\n')) {
        if(!line.startsWith("fluid_report ")&&!line.startsWith("fluid_free_area "))continue;
        const auto t=line.trimmed().split(QRegularExpression("\\s+"));bool ok=true;
        auto value=[&](int i){bool valid=false;double v=t.value(i).toDouble(&valid);ok&=valid&&std::isfinite(v);return v;};
        auto id=[&](int i){bool valid=false;int n=t.value(i).toInt(&valid);ok&=valid&&n>0;return t.value(i);};
        if(t.size()==3&&t[0]=="fluid_free_area") {
            const auto body=id(1);const double area=value(2);ok&=area>=0&&!out.freeAreas.contains(body);
            if(ok)out.freeAreas[body]=area;
        } else if(t.size()==15&&t[1]=="wall"&&t[3]=="body"&&t[5]=="mean"&&t[7]=="min"&&t[9]=="max"&&t[11]=="length"&&t[13]=="sinlength") {
            WallReport w;w.wall=id(2);w.body=id(4);w.angleMean=value(6);w.angleMin=value(8);w.angleMax=value(10);w.length=value(12);w.sinWeightedLength=value(14);
            ok&=w.angleMin>=0&&w.angleMax<=180&&w.angleMin<=w.angleMean&&w.angleMean<=w.angleMax&&w.length>0&&w.sinWeightedLength>=0&&w.sinWeightedLength<=w.length*(1+1e-12);
            const auto key="wall/"+w.wall+"/"+w.body;ok&=!seen.contains(key);seen.insert(key);if(ok)out.walls.append(w);
        } else if((t.size()==8||(t.size()==10&&t[8]=="facets"))&&t[1]=="fold"&&t[2]=="wall"&&t[4]=="body"&&t[6]=="length") {
            const auto key="wall/"+id(3)+"/"+id(5);const double length=value(7);ok&=length>=0&&!folds.contains(key);if(ok)folds[key]=length;
            if(t.size()==10){bool integer=false;const int n=t[9].toInt(&integer);ok&=integer&&n>=0;if(ok)facetCounts[key]=n;}
        } else if(t.size()==5&&t[1]=="body"&&t[3]=="height") {
            BodyReport b;b.body=id(2);b.heightUp=value(4);ok&=b.heightUp>=0;const auto key="body/"+b.body;ok&=!seen.contains(key);seen.insert(key);if(ok)out.bodies.append(b);
        } else if(t.size()==5&&t[1]=="body"&&t[3]=="volume") {
            const auto body=id(2);const double volume=value(4);ok&=volume>=0;
            const auto key="volume/"+body;ok&=!seen.contains(key);seen.insert(key);
            if(ok)out.bodyVolumes[body]=volume;
        } else if(t.size()==8&&t[1]=="vertex"&&t[3]=="body") {
            ContactVertex v;v.wall=id(2);v.body=id(4);v.point={value(5),value(6),value(7)};if(ok)out.vertices.append(v);
        } else if(t.size()==5&&t[1]=="guard"&&t[3]=="count") {
            const auto k=id(2);double count=value(4);ok&=count>=0&&count==std::floor(count);if(ok)out.guards[k]=int(count);
        } else if (t.size() == 5 && t[1] == "obstacle_crossings" && t[3] == "deepest") {
            bool countOk = false;
            const int count = t[2].toInt(&countOk);
            const double deepest = value(4);
            ok &= countOk && count >= 0 && deepest >= 0 && !seen.contains("obstacle_crossings");
            seen.insert("obstacle_crossings");
            if (ok) {
                out.obstacleCrossings = count;
                out.obstacleDeepest = deepest;
            }
        } else if(t.size()==10&&t[1]=="junction"&&t[2]=="count"&&t[4]=="mean"&&t[6]=="min"&&t[8]=="max") {
            bool integer=false;const int n=t[3].toInt(&integer);const double mean=value(5),low=value(7),high=value(9);
            ok&=integer&&n>0&&low<=mean&&mean<=high&&out.junctionCount<0;
            if(ok){out.junctionCount=n;out.junctionMean=mean;out.junctionMin=low;out.junctionMax=high;}
        } else if(t.size()==3&&t[1]=="corners") {
            bool integer=false;const int n=t[2].toInt(&integer);ok&=integer&&n>0&&out.corners<0;if(ok)out.corners=n;
        } else if(t.size()==4&&t[1]=="quantity"&&QRegularExpression("^[A-Za-z_][A-Za-z_0-9]*$").match(t[2]).hasMatch()) {
            const auto v=value(3);if(ok)out.quantities[t[2]]=v;
        } else ok=false;
        if(!ok)out.errors.append("Malformed report: "+line.trimmed());
    }
    for(auto &w:out.walls) { const auto key="wall/"+w.wall+"/"+w.body; if(folds.contains(key)) w.foldLength=folds.take(key); w.wallFacets=facetCounts.value(key,-1); }
    for(auto it=folds.cbegin();it!=folds.cend();++it) out.errors.append("Report fold line without its wall line: "+it.key());
    return out;
}
namespace {
QString wallSelector(const GeneratedStudy::Wall &w)
{
    if(w.boundaries.isEmpty())return "on_constraint "+w.label;
    QStringList choices;for(const auto &boundary:w.boundaries)choices.append("on_boundary "+boundary);
    return choices.join(" or ");
}
// The report's wall normal with x, y, z replaced by the given point.
QStringList normalAt(const GeneratedStudy::Wall &w,const QString &point)
{
    auto normal=w.normal;
    if(!w.planar)for(auto &component:normal)for(const auto &axis:QStringList{"x","y","z"})
        component.replace(QRegularExpression("\\b"+axis+"\\b"),point.arg(axis));
    return normal;
}
}
QString contactAngleCommand(const GeneratedStudy &s,bool quadratic)
{
    QString text="{ foreach vertex fluid_av do printf \"fluid_angle v %d %.17g %.17g %.17g\\n\", fluid_av.id, fluid_av.x, fluid_av.y, fluid_av.z; ";
    text+=QString("foreach edge fluid_ae do printf \"fluid_angle e %d %d %d %d\\n\", fluid_ae.id, fluid_ae.vertex[1].id, fluid_ae.vertex[2].id, ")+(quadratic?"fluid_ae.midv; ":"0; ");
    QSet<QString> bodies;for(const auto &w:s.reportWalls)bodies.insert(w.body);
    QStringList ordered(bodies.cbegin(),bodies.cend());std::sort(ordered.begin(),ordered.end());
    for(const auto &b:ordered)
        text+="foreach facet fluid_af where fluid_af.frontbody == "+b+" or fluid_af.backbody == "+b+" do printf \"fluid_angle f "+b+" %d %d %d\\n\", fluid_af.edge[1].oid, fluid_af.edge[2].oid, fluid_af.edge[3].oid; ";
    for(const auto &w:s.reportWalls) {
        const auto selector=wallSelector(w);
        const auto edge=normalAt(w,"((fluid_ae.vertex[1].%1+fluid_ae.vertex[2].%1)/2)"),vertex=normalAt(w,"fluid_av.%1");
        text+="foreach edge fluid_ae where "+selector+" do printf \"fluid_angle w "+w.label+" "+w.body+" %d %.17g %.17g %.17g\\n\", fluid_ae.id, "+edge.value(0)+", "+edge.value(1)+", "+edge.value(2)+"; ";
        text+="foreach vertex fluid_av where "+selector+" do printf \"fluid_angle n "+w.label+" "+w.body+" %d %.17g %.17g %.17g\\n\", fluid_av.id, "+vertex.value(0)+", "+vertex.value(1)+", "+vertex.value(2)+"; ";
    }
    return text+"printf \"fluid_angle end\\n\"; }";
}
QVector<ContactAngleResult> parseContactAngles(const QString &text,const GeneratedStudy &s,QString *why)
{
    const auto fail=[why](const QString &w){if(why)*why=w;return QVector<ContactAngleResult>{};};
    QHash<qint64,AnglePoint> vertices;QHash<qint64,std::array<qint64,3>> edges;QMap<QString,QVector<std::array<qint64,3>>> facets;
    struct WallData { QVector<std::pair<qint64,AnglePoint>> edges, vertices; };
    QMap<QPair<QString,QString>,WallData> walls;bool ended=false,quadratic=false;
    for(const auto &raw:text.split('\n')) {
        const auto line=raw.trimmed();if(!line.startsWith("fluid_angle "))continue;
        if(ended)return fail("Contact-angle listing has lines after its end");
        const auto t=line.split(' ',Qt::SkipEmptyParts);bool ok=true;
        auto integer=[&](int i){bool good=false;const auto v=t.value(i).toLongLong(&good);ok=ok&&good;return v;};
        auto real=[&](int i){bool good=false;const auto v=t.value(i).toDouble(&good);ok=ok&&good&&std::isfinite(v);return v;};
        if(t.size()==2&&t[1]=="end")ended=true;
        else if(t.size()==6&&t[1]=="v")vertices.insert(integer(2),{real(3),real(4),real(5)});
        else if(t.size()==6&&t[1]=="e"){const auto id=integer(2);edges.insert(id,{integer(3),integer(4),integer(5)});quadratic=quadratic||t[5]!="0";}
        else if(t.size()==6&&t[1]=="f")facets[t[2]].append({integer(3),integer(4),integer(5)});
        else if(t.size()==8&&(t[1]=="w"||t[1]=="n")){
            const auto id=integer(4);const AnglePoint n{real(5),real(6),real(7)};
            auto &d=walls[{t[2],t[3]}];(t[1]=="w"?d.edges:d.vertices).append({id,n});
        } else ok=false;
        if(!ok)return fail("Malformed contact-angle listing: "+line);
    }
    if(!ended)return fail("Contact-angle listing is incomplete");
    auto key=[](const AnglePoint &p){QByteArray k(3*sizeof(double),Qt::Uninitialized);std::memcpy(k.data(),&p.x,8);std::memcpy(k.data()+8,&p.y,8);std::memcpy(k.data()+16,&p.z,8);return k;};
    QVector<ContactAngleResult> out;
    for(const auto &w:s.reportWalls) {
        ContactAngleResult r;r.wall=w.label;r.body=w.body;
        const auto data=walls.value({w.label,w.body});const auto loops=facets.value(w.body);
        if(loops.isEmpty()||data.edges.isEmpty()){out.append(r);continue;}
        AngleMesh mesh;QHash<qint64,int> vIndex,eIndex;bool missing=false;
        auto vertex=[&](qint64 id){auto it=vIndex.find(id);if(it!=vIndex.end())return it.value();
            const auto p=vertices.constFind(id);if(p==vertices.cend()){missing=true;return -1;}
            const int i=int(mesh.vertices.size());mesh.vertices.append(p.value());mesh.vertexOnWall.append(false);vIndex.insert(id,i);return i;};
        auto edge=[&](qint64 id){auto it=eIndex.find(id);if(it!=eIndex.end())return it.value();
            const auto e=edges.constFind(id);if(e==edges.cend()){missing=true;return -1;}
            const int i=int(mesh.edges.size());mesh.edges.append({vertex(e.value()[0]),vertex(e.value()[1])});mesh.edgeOnWall.append(false);
            if(quadratic)mesh.midpoints.append(e.value()[2]>0?vertex(e.value()[2]):-1);
            eIndex.insert(id,i);return i;};
        for(const auto &loop:loops){std::array<int,3> f{};
            for(int k=0;k<3;++k){const int i=edge(std::llabs(loop[k]));f[k]=loop[k]>0?i+1:-(i+1);}
            mesh.facets.append(f);}
        if(missing)return fail("Contact-angle listing refers to a missing vertex or edge");
        QHash<QByteArray,AnglePoint> normals;
        for(const auto &[id,n]:data.edges){const auto it=eIndex.constFind(id);if(it==eIndex.cend())continue;mesh.edgeOnWall[it.value()]=true;
            const auto &e=mesh.edges[it.value()];const auto &a=mesh.vertices[e[0]],&b=mesh.vertices[e[1]];
            normals.insert(key({0.5*(a.x+b.x),0.5*(a.y+b.y),0.5*(a.z+b.z)}),n);}
        for(const auto &[id,n]:data.vertices){const auto it=vIndex.constFind(id);if(it==vIndex.cend())continue;mesh.vertexOnWall[it.value()]=true;normals.insert(key(mesh.vertices[it.value()]),n);}
        // The audit's interior point: the centroid of the listed body's vertices.
        AnglePoint interior;for(const auto &p:mesh.vertices){interior.x+=p.x;interior.y+=p.y;interior.z+=p.z;}
        const double count=double(mesh.vertices.size());interior={interior.x/count,interior.y/count,interior.z/count};
        int misses=0;
        r.estimates=estimateContactAngles(mesh,[&](const AnglePoint &p){const auto it=normals.constFind(key(p));
            if(it==normals.cend()){++misses;return AnglePoint{NAN,NAN,NAN};}
            const auto n=it.value();const double l=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);return AnglePoint{n.x/l,n.y/l,n.z/l};},interior);
        r.missingNormals=misses;out.append(r);
    }
    return out;
}
}
