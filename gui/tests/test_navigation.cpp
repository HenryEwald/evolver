#include "unit.h"
#include "navigation.h"
#include "viewcube.h"
static Camera start() { Camera c; c.setIdentity(4); c.spin(0.4); c.zoom(1.3); c.translate(1, 0.2); return c; }
UNIT_SUITE(navigationMath)
{
    Camera c = start();
    const double p[3] = {0.3, -0.1, 0.25}; double q[3]; c.viewPoint(p, q);
    Navigation::orbitAbout(c, q, 0.2, -0.15);
    double after[3]; c.viewPoint(p, after);
    for (int k = 0; k < 3; ++k) u.near(after[k], q[k], 1e-13, QString("pivot fixed in view space %1").arg(k));

    Camera z = start(); double r[3]; z.viewPoint(p, r);
    Navigation::zoomAbout(z, r, 1.44);
    double rz[3]; z.viewPoint(p, rz);
    for (int k = 0; k < 3; ++k) u.near(rz[k], r[k], 1e-13, QString("zoom point fixed %1").arg(k));
    u.near(z.decompose().scale, 1.3 * 1.44, 1e-13, "zoom multiplies scale");

    Camera s = start(); const double centre[3] = {0.5, 0.5, 0.5}, top[3] = {0, 0, 1};
    QString note; const CameraParts t = Navigation::standardTarget(s, centre, top, &note);
    u.near(t.scale, 1.3, 1e-13, "standard view keeps scale");
    u.near(t.rotation[2][0], -1, 1e-15, "standard view TOP rotation");
    Camera moved; moved.setIdentity(4); moved.compose(t);
    double c0[3], c1[3]; s.viewPoint(centre, c0); moved.viewPoint(centre, c1);
    for (int k = 0; k < 3; ++k) u.near(c1[k], c0[k], 1e-13, QString("centre stays put %1").arg(k));
    u.check(note.isEmpty(), "no note for a similarity");

    const CameraParts a = start().decompose();
    const CameraParts mid = Navigation::interpolate(a, t, 0.0), end = Navigation::interpolate(a, t, 1.0);
    u.near(mid.rotation[0][1], a.rotation[0][1], 1e-12, "interpolate(0) is the start");
    u.near(end.rotation[2][0], t.rotation[2][0], 1e-12, "interpolate(1) is the end");
    u.near(Navigation::easeOut(0.5), 0.875, 1e-15, "ease out at half time");

    using N = Navigation::Gesture; using P = ViewPresentation::NavPreset;
    u.check(Navigation::classifyDrag(P::Evolver, Qt::LeftButton, Qt::NoModifier) == N::Orbit, "Evolver left orbits");
    u.check(Navigation::classifyDrag(P::Evolver, Qt::LeftButton, Qt::ShiftModifier) == N::Pan, "Evolver shift-left pans");
    u.check(Navigation::classifyDrag(P::Evolver, Qt::MiddleButton, Qt::NoModifier) == N::Pan, "Evolver middle pans");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::MiddleButton, Qt::NoModifier) == N::Pan, "Fusion middle pans");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::MiddleButton, Qt::ShiftModifier) == N::Orbit, "Fusion shift-middle orbits");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::LeftButton, Qt::NoModifier) == N::None, "Fusion left drag does nothing");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::NoModifier) == N::Orbit, "ANSYS middle orbits");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::ControlModifier) == N::Pan, "ANSYS ctrl-middle pans");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::ShiftModifier) == N::Zoom, "ANSYS shift-middle zooms");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::RightButton, Qt::NoModifier) == N::BoxZoom, "ANSYS right drag box-zooms");
    for (auto preset : {P::Evolver, P::Fusion, P::Ansys}) {
        u.check(Navigation::classifyClick(preset, Qt::LeftButton) == N::Select, "left click selects");
        u.check(Navigation::classifyClick(preset, Qt::RightButton) == N::ContextMenu, "right click opens the context menu");
    }
}
