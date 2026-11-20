#include "seamprogram.h"
#include "vecmath.h"
#include "vaneprofiles.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString at(QString expression, const QString &element)
{
    static const QRegularExpression coordinate("\\b([xyz])\\b");
    return expression.replace(coordinate, element + ".\\1");
}
QString pushLabel(Vec3 d)
{
    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QStringList names{"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        if (norm(d - axes[i]) < 1e-12)
            return "+" + names[i];
        if (norm(d + axes[i]) < 1e-12)
            return "-" + names[i];
    }
    return "push";
}
}
int seamMeshTarget(const SeamProgramInputs &in)
{
    int target = in.initialFacets;
    for (int i = 0; i < in.refinements; ++i)
        target *= 4;
    return target;
}
QString seamProgramText(const SeamProgramInputs &in)
{
    const auto &c = in.constraints;
    const auto &w = in.set.window;
    QString text;
    text += "// Zero-thickness vane study (D-206, D-207). Generated from the design.\n";
    text += "fluid_seed_name := \"" + in.seedName + "\";\n";
    text += "fluid_seed_chi := " + QString::number(in.seedEuler) + ";\n";
    text += "fluid_mesh_target := " + QString::number(seamMeshTarget(in)) + ";\n";
    for (const char *name : {"fluid_mesh_passes", "fluid_topo_chi", "fluid_topo_failed", "fluid_relax_iterations",
             "fluid_relax_converged", "fluid_relax_change", "fluid_audit_failures", "fluid_prepared"})
        text += QString(name) + " := 0;\n";
    text += "target_tolerance := 1e-7;\n";
    text += "volgrads_every on;\n";
    text += "set facet backcolor red;\n";
    if (!in.patches.isEmpty()) {
        text += "define gui_constraint_view real[10];\n";
        text += "define gui_constraint_numbers integer[16];\n";
        // D-222: at least the original 16 rows, so smaller displays keep their text.
        const int rows = std::max(16, int(in.patches.size()));
        text += "define gui_constraint_patches real[" + QString::number(rows) + "][7];\n";
        text += "gui_constraint_view[2] := 32;\n";
        text += "gui_constraint_view[9] := " + in.tankConstraint + "+1;\n";
        QStringList shown{in.tankConstraint};
        for (const auto &name : in.displayConstraints) {
            if (!shown.contains(name))
                shown.append(name);
        }
        for (int i = 0; i < shown.size(); ++i)
            text += "gui_constraint_numbers[" + QString::number(i + 1) + "] := " + shown[i] + "+1;\n";
        for (int i = 0; i < in.patches.size(); ++i) {
            const QString row = "gui_constraint_patches[" + QString::number(i + 1) + "]";
            text += row + "[1] := " + in.patches[i].constraint + "+1;\n";
            for (int j = 0; j < 6; ++j)
                text += row + "[" + QString::number(j + 2) + "] := " + shortest(in.patches[i].box[j]) + ";\n";
        }
    }
    text += "function real fluid_tankf(real xx, real yy, real zz)\n{\n  return "
        + QString(in.tankExpression).replace(QRegularExpression("\\b([xyz])\\b"), "\\1\\1") + ";\n}\n";
    text += "procedure fluid_topocheck()\n{\n"
            "  fluid_topo_chi := sum(vertex where not fixed,valence > 0)-sum(edge,not fixed)+facet_count;\n"
            "  if fluid_topo_chi != fluid_seed_chi then fluid_topo_failed := 1;\n}\n";
    text += "procedure fluid_meshmaint()\n{\n"
            "  local hh, uu, vv, ww, common;\n"
            "  hh := sqrt(4*total_area/(sqrt(3)*fluid_mesh_target));\n"
            "  foreach edge ee where not fixed and length < 0.35*hh do\n"
            "  { uu := ee.vertex[1].id; vv := ee.vertex[2].id; common := 0;\n"
            "    foreach vertex[uu].edge ue do\n"
            "    { ww := (ue.vertex[1].id == uu) ? ue.vertex[2].id : ue.vertex[1].id;\n"
            "      if ww != vv then common += sum(vertex[vv].edge ve,sum(ve.vertex,id == ww));\n"
            "    };\n"
            "    if common == 2 and ee.valence == 2 then delete edge[ee.id];\n"
            "  };\n"
            "  u; u; u;\n"
            "  if facet_count < 40000 then\n"
            "  { refine edge where not fixed and length > 1.8*hh; };\n"
            "  u; u; u; V;\n"
            "  fluid_mesh_passes += 1;\n"
            "  fluid_topocheck();\n}\n";
    text += "procedure fluid_relax(integer maxit)\n{\n"
            "  local it, olde, lastmaint;\n"
            "  it := 0; lastmaint := -1000; fluid_relax_converged := 0;\n"
            "  do\n"
            "  { if it-lastmaint >= 100 and (min(facet,area) <= 1e-12 or\n"
            "       max(edge where not fixed,length) > 10*min(edge where not fixed,length) or\n"
            "       max(facet,area) > 100*min(facet,area)) then\n"
            "    { fluid_meshmaint(); lastmaint := it;\n"
            "      if fluid_topo_failed then break;\n"
            "    };\n"
            "    olde := total_energy;\n"
            "    g 10; it += 10;\n"
            "    if breakflag != 0 then break;\n"
            "    if it imod 20 == 0 then { u; };\n"
            "    fluid_relax_change := abs(total_energy-olde)/(1+abs(total_energy));\n"
            "    if fluid_relax_change < 1e-7 and it-lastmaint >= 30 and min(facet,area) > 1e-12 and\n"
            "       max(edge where not fixed,length) <= 10*min(edge where not fixed,length) and\n"
            "       max(facet,area) <= 100*min(facet,area) then\n"
            "    { fluid_relax_converged := 1; break; };\n"
            "  } while it < maxit;\n"
            "  fluid_relax_iterations := it;\n}\n";
    text += "procedure fluid_polish(integer maxit)\n{\n"
            "  if not fluid_relax_converged then\n"
            "  { normal_motion on; fluid_relax(maxit); normal_motion off; };\n}\n";
    text += "procedure fluid_rampbond(real bnew)\n{\n"
            "  local kk, bstart;\n"
            "  bstart := fluid_bond;\n"
            "  if bstart == bnew then return;\n"
            "  for (kk := 1; kk <= 10; kk += 1)\n"
            "  { fluid_bond := bstart+(bnew-bstart)*kk/10; recalc; g 20; u; V; };\n}\n";
    text += "procedure fluid_setfill(real fnew)\n{\n"
            "  local kk, v0, v1;\n"
            "  v0 := body[1].target; v1 := (1-fnew)*fluid_tank_volume;\n"
            "  for (kk := 1; kk <= 10; kk += 1)\n"
            "  { body[1].target := v0+(v1-v0)*kk/10; g 10; u; V; };\n"
            "  fluid_fill := fnew; V; V; V; u; u; u;\n}\n";
    text += "procedure fluid_pushrelax(real dx, real dy, real dz, real mag, integer steps, integer maxit)\n{\n"
            "  local bsave, axs, ays, azs, dn, gx, gy, gz, gg;\n"
            "  bsave := fluid_bond; axs := fluid_ax; ays := fluid_ay; azs := fluid_az;\n"
            "  dn := sqrt(dx^2+dy^2+dz^2);\n"
            "  gx := bsave*axs+mag*dx/dn; gy := bsave*ays+mag*dy/dn; gz := bsave*azs+mag*dz/dn;\n"
            "  fluid_bond := sqrt(gx^2+gy^2+gz^2); fluid_ax := gx/fluid_bond; fluid_ay := gy/fluid_bond; fluid_az := gz/fluid_bond;\n"
            "  recalc; for (gg := 1; gg <= steps; gg += 1) { g 1; };\n"
            "  fluid_bond := bsave; fluid_ax := axs; fluid_ay := ays; fluid_az := azs; recalc;\n"
            "  fluid_relax(maxit);\n}\n";
    // The audit: every carried constraint, quality, wall contacts and crossing widths.
    QString check;
    QStringList space;
    if(!in.set.profiles.isEmpty())for(int k=0;k<in.set.count;++k) {
        text+="function real fluid_window_"+QString::number(k+1)+"(real xx, real yy, real zz)\n{\n return "+vaneOpeningText(in.set,k).replace(QRegularExpression("\\b([xyz])\\b"),"\\1\\1")+";\n}\n";
        text+=vaneSegmentCutText(in.set,k);
        text+=vaneInteriorAuditText(in.set,c.radial[k],k);
    }
    for (const auto &k : c.list) {
        const int profile=c.radial.indexOf(k.name);
        const QString value = !in.set.profiles.isEmpty()&&profile>=0
            ? "fluid_window_"+QString::number(profile+1)+"(vv.x,vv.y,vv.z)":at(k.expression, "vv");
        if (k.nonnegative)
            check += "    if vv.on_constraint " + k.name + " and " + value + " < -1e-8 then bad := 1;\n";
        else
            check += "    if vv.on_constraint " + k.name + " and abs(" + value + ") > 1e-8 then bad := 1;\n";
        if (k.name.startsWith("zv_lock_") || k.name.startsWith("zv_plane_"))
            space.append("vv.on_constraint " + k.name);
    }
    QStringList planes = c.planes;
    planes.removeDuplicates();
    QStringList offPlanes;
    for (const auto &p : planes)
        offPlanes.append("not on_constraint " + p);
    const QString axial = linearText(in.set.axis, -dot(in.set.axis, in.set.point));
    QStringList wall;
    for (int k = 0; k < in.set.count; ++k) {
        const Vec3 n = vaneNormal(in.set, k);
        const Vec3 d = vaneDirection(in.set, k);
        const QString s = at(linearText(d, -dot(d, in.set.point)), "vv");
        // A frame vane's opening stops at s1 short of the tank wall.
        const QString opening=s + " >= " + shortest(w.s0) + (w.s1 < w.wall ? " and " + s + " <= " + shortest(w.s1) : QString());
        QString general;
        if(!in.set.profiles.isEmpty())general="fluid_window_"+QString::number(k+1)+"(vv.x,vv.y,vv.z) >= -1e-8 and "+s+" >= 0";
        wall.append("(abs(" + at(linearText(n, -dot(n, in.set.point)), "vv") + ") <= 1e-8 and "
            +(general.isEmpty()?opening:general)+")");
    }
    text += "procedure fluid_sectorcheck()\n{\n"
            "  local bad, has_space, ww;\n"
            "  fluid_audit_bad := 0; fluid_audit_missing := 0;\n"
            "  foreach vertex vv where not fixed do\n"
            "  { bad := fluid_tankf(vv.x,vv.y,vv.z) < -1e-8;\n"
        + check +
            "    fluid_audit_bad += bad;\n"
            "    has_space := " + space.join(" or ") + ";\n"
            "    if not has_space then fluid_audit_missing += 1;\n"
            "  };\n";
    if(!in.set.profiles.isEmpty())for(int k=0;k<in.set.count;++k) {
        const auto ray=vaneDirection(in.set,k);
        const QString s=linearText(ray,-dot(ray,in.set.point)),t=linearText(in.set.axis,-dot(in.set.axis,in.set.point));
        text+=" foreach vertex vv where on_constraint "+c.radial[k]+" do { if sum(vv.edge where on_constraint "+c.radial[k]+",1) != 2 then fluid_audit_bad += 1; };\n";
        text+=" foreach edge ee where on_constraint "+c.radial[k]+" do { fluid_audit_bad += fluid_window_cut_"+QString::number(k+1)+"("
            +at(s,"ee.vertex[1]")+","+at(t,"ee.vertex[1]")+","+at(s,"ee.vertex[2]")+","+at(t,"ee.vertex[2]")+"); };\n";
        // Whole material components can be surrounded without edge crossings.
        for(const auto &piece:in.set.profiles[k]) {
            QPointF p;for(const auto &v:piece)p+=v;p/=piece.size();
            text+=" fluid_audit_bad += fluid_window_contains_"+QString::number(k+1)+"("+shortest(p.x())+","+shortest(p.y())+");\n";
        }
    }
    text+="  fluid_audit_degenerate := sum(facet,area <= 1e-12);\n"
            "  fluid_audit_edge_ratio := (min(edge where not fixed,length) > 0) ?\n"
            "    max(edge where not fixed,length)/min(edge where not fixed,length) : 1e300;\n"
            "  fluid_audit_area_ratio := (min(facet,area) > 0) ?\n"
            "    max(facet,area)/min(facet,area) : 1e300;\n"
            "  fluid_audit_wall := 0;\n"
            "  foreach vertex vv where not fixed and " + offPlanes.join(" and ") + " and "
        + axial + " >= " + shortest(w.t0) + " and " + axial + " <= " + shortest(w.t1) + " do\n"
            "  { if " + wall.join(" or ") + " then fluid_audit_wall += 1; };\n"
            "  fluid_audit_windows := 0; fluid_audit_width := 1e300; fluid_audit_collapsed := 0;\n";
    for (int k = 0; k < in.set.count; ++k) {
        const QString name = c.radial[k];
        const Vec3 d = vaneDirection(in.set, k);
        const QString s = linearText(d, -dot(d, in.set.point));
        const QString where = "vertex where on_constraint " + name;
        text += "  if sum(" + where + ",1) > 0 then\n"
                "  { ww := minimum(max(" + where + "," + s + ")-min(" + where + "," + s + "),\n"
                "                  max(" + where + "," + axial + ")-min(" + where + "," + axial + "));\n"
                "    fluid_audit_windows += 1; fluid_audit_width := minimum(fluid_audit_width,ww);\n"
                "    if ww < " + shortest(0.01 * w.wall) + " then fluid_audit_collapsed += 1; };\n";
    }
    text += "  fluid_topocheck();\n"
            "  fluid_audit_failures := (fluid_audit_bad > 0)+(fluid_audit_missing > 0)+(fluid_audit_degenerate > 0)+\n"
            "    (fluid_audit_edge_ratio > 10)+(fluid_audit_area_ratio > 100)+\n"
            "    (abs(body[1].volume-body[1].target)/body[1].target > 1e-7)+(fluid_relax_converged == 0)+\n"
            "    (fluid_topo_failed != 0)+(fluid_audit_wall > 0)+(fluid_audit_collapsed > 0)+\n"
            "    (facet_count < 0.75*fluid_mesh_target);\n}\n";
    text += "procedure fluid_audit_print()\n{\n"
            "  printf \"FLUID_SEAM_AUDIT,%s,%d,%d,%d,%.12g,%.12g,%.12g,%d,%d,%.12g,%d,%d,%d,%d,%.6g,%d,%d,%.12g\\n\",\n"
            "    fluid_seed_name,fluid_audit_bad,fluid_audit_missing,fluid_audit_degenerate,\n"
            "    fluid_audit_edge_ratio,fluid_audit_area_ratio,abs(body[1].volume-body[1].target)/body[1].target,\n"
            "    fluid_relax_iterations,fluid_relax_converged,fluid_relax_change,fluid_topo_chi,fluid_topo_failed,\n"
            "    fluid_audit_wall,fluid_audit_windows,fluid_audit_width,fluid_audit_collapsed,facet_count,total_area;\n}\n";
    text += "procedure fluid_gomesh()\n{\n  conj_grad on;\n  g 20;\n";
    for (int i = 0; i < in.refinements; ++i)
        text += QString("  r; g ") + (i + 1 == in.refinements ? "30" : "20") + "; u; V; V; V;\n";
    text += "  fluid_relax(600);\n}\n";
    text += "procedure fluid_prepare(real fstart)\n{\n"
            "  fluid_gomesh();\n"
            "  fluid_setfill(fstart);\n"
            "  fluid_rampbond(" + shortest(in.bond) + ");\n"
            "  fluid_prepared := 1;\n}\n";
    text += "fluid_solve := {\n"
            "  fluid_prepare(" + shortest(in.startFill) + ");\n"
            "  fluid_relax(" + QString::number(in.maxIterations) + ");\n"
            "  fluid_polish(" + QString::number(in.polishIterations) + ");\n"
            "  fluid_sectorcheck();\n"
            "  fluid_audit_print();\n}\n";
    const QString gx = in.moments.value(0);
    const QString gy = in.moments.value(1);
    const QString gz = in.moments.value(2);
    auto row = [&](const QString &label) {
        return "    vgas := body[1].volume; vliquid := fluid_tank_volume-vgas;\n"
               "    xgas := " + gx + ".value/vgas; ygas := " + gy + ".value/vgas; zgas := " + gz + ".value/vgas;\n"
               "    xliquid := (" + shortest(in.tankMoment.x) + "-" + gx + ".value)/vliquid;\n"
               "    yliquid := (" + shortest(in.tankMoment.y) + "-" + gy + ".value)/vliquid;\n"
               "    zliquid := (" + shortest(in.tankMoment.z) + "-" + gz + ".value)/vliquid;\n"
               "    printf \"FLUID_SWEEP,%.10g,%.10g,%s,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%d,%d\\n\",\n"
               "      sweepvalue,fluid_bond,\"" + label + "\",vgas,xgas,ygas,zgas,xliquid,yliquid,zliquid,total_energy,\n"
               "      fluid_audit_failures,fluid_relax_iterations;\n"
               "    fluid_audit_print();\n";
    };
    const double intervals = std::round(std::fabs(in.to - in.from) / in.step);
    const QString last = QString::number(int(intervals));
    const double signedStep = in.to < in.from ? -in.step : in.step;
    text += "procedure fluid_sweep()\n{\n"
            "  local index, sweepvalue, vgas, vliquid, xgas, ygas, zgas, xliquid, yliquid, zliquid;\n"
            "  fluid_prepare(" + shortest(in.from) + ");\n";
    if (in.to > in.from)
        text += "  fluid_relax(3000); fluid_polish(3000);\n";
    text += "  for (index := 0; index <= " + last + "; index += 1)\n  {\n"
            "    if breakflag != 0 then return;\n"
            "    sweepvalue := (index == " + last + " ? " + shortest(in.to) + " : " + shortest(in.from) + "+(" + shortest(signedStep) + ")*index);\n"
            "    if index > 0 then fluid_setfill(sweepvalue);\n"
            "    fluid_relax(" + QString::number(in.maxIterations) + "); fluid_polish(" + QString::number(in.polishIterations) + ");\n"
            "    fluid_sectorcheck();\n"
        + row(in.seedName);
    for (const auto &push : in.pushes) {
        text += "    if breakflag != 0 then return;\n"
                "    fluid_pushrelax(" + shortest(push.x) + "," + shortest(push.y) + "," + shortest(push.z) + "," + shortest(in.pushBond)
            + "," + QString::number(in.pushSteps) + "," + QString::number(in.polishIterations) + "); fluid_polish(" + QString::number(in.polishIterations) + ");\n"
                "    fluid_sectorcheck();\n"
            + row(in.seedName + " " + pushLabel(push));
    }
    text += "  };\n}\n";
    return text;
}
std::optional<SeamAudit> parseSeamAudit(const QString &line)
{
    const auto f = line.trimmed().split(',');
    if (f.size() != 19 || f[0] != "FLUID_SEAM_AUDIT")
        return std::nullopt;
    bool ok = true;
    auto real = [&](int i) {
        bool good = false;
        const double v = f[i].toDouble(&good);
        ok = ok && good && std::isfinite(v);
        return v;
    };
    auto integer = [&](int i) {
        bool good = false;
        const int v = f[i].toInt(&good);
        ok = ok && good && (i == 11 || v >= 0) && (i != 9 || v <= 1);
        return v;
    };
    SeamAudit a;
    a.seed = f[1].trimmed();
    a.bad = integer(2);
    a.missing = integer(3);
    a.degenerate = integer(4);
    a.edgeRatio = real(5);
    a.areaRatio = real(6);
    a.volumeError = real(7);
    a.iterations = integer(8);
    a.converged = integer(9);
    a.change = real(10);
    a.euler = integer(11);
    a.topologyFailed = integer(12);
    a.wall = integer(13);
    a.windows = integer(14);
    a.width = real(15);
    a.collapsed = integer(16);
    a.facets = integer(17);
    a.area = real(18);
    bool safeSeed = !a.seed.isEmpty() && a.seed.size() <= 256;
    for (const auto c : a.seed)
        safeSeed = safeSeed && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-' || c == '.');
    if (!ok || !safeSeed || a.edgeRatio < 0 || a.areaRatio < 0 || a.volumeError < 0 ||
        a.change < 0 || a.width < 0 || a.area < 0)
        return std::nullopt;
    return a;
}
QString seamRowState(const SeamAudit &a, int meshTarget, double bond, Vec3 acceleration, Vec3 tankCentroid,
                     Vec3 gasCentroid, Vec3 liquidCentroid, double gasVolume)
{
    if (a.topologyFailed)
        return "topology";
    if (a.bad || a.missing)
        return "constraint";
    if (a.collapsed)
        return "collapsed crossing";
    if (a.wall)
        return "wall contact";
    if (!a.converged)
        return "not converged";
    if (a.degenerate || !(a.edgeRatio <= 10) || !(a.areaRatio <= 100) || a.facets < 0.75 * meshTarget)
        return "mesh";
    if (!(a.volumeError <= 1e-7))
        return "volume";
    const double sphere = std::cbrt(36 * std::acos(-1.0) * gasVolume * gasVolume);
    if (a.area < 0.998 * sphere)
        return "area";
    if (bond > 0 && norm(acceleration) > 0) {
        if (!(dot(gasCentroid - tankCentroid, acceleration) > 0) || !(dot(liquidCentroid - tankCentroid, acceleration) < 0))
            return "buoyancy";
    }
    return "valid";
}
}
