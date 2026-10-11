#include "unit.h"
#include "camera.h"

UNIT_SUITE(cameraBasics)
{
    Camera c; c.setIdentity(4);
    c.spin(M_PI / 2);
    u.near(c.at(0, 0), 0, 1e-15, "spin cos");
    u.near(c.at(1, 0), 1, 1e-15, "spin sin in row 1");
    Camera z; z.setIdentity(4); z.zoom(2);
    u.near(z.at(0, 0), 2, 0, "zoom scales x");
    u.near(z.at(3, 3), 1, 0, "zoom keeps the homogeneous entry");
    Camera t; t.setIdentity(4); t.translate(1, 0.5);
    u.near(t.at(1, 3), 0.5, 0, "translation in the last column");
    u.check(c.commands().startsWith("view_matrix[1][1] := "), "commands spelling");
}

#include <QVector4D>
static Camera sample()
{
    Camera c; c.setIdentity(4);
    c.spin(0.3); c.tip(-0.2); c.zoom(1.7); c.translate(1, 0.25); c.translate(2, -0.4);
    return c;
}

UNIT_SUITE(cameraParts)
{
    const Camera c = sample();
    const CameraParts p = c.decompose();
    u.check(p.similarity, "spin/tip/zoom/translate is a similarity");
    u.near(p.scale, 1.7, 1e-14, "scale is the zoom");
    Camera back; back.setIdentity(4); back.compose(p);
    double worst = 0;
    for (int i = 0; i < 16; ++i) worst = qMax(worst, std::fabs(back.view[i] - c.view[i]));
    u.near(worst, 0, 1e-14, "compose(decompose()) reproduces the matrix");

    Camera sheared; sheared.setIdentity(4); sheared.view[0 * 4 + 1] = 0.5;   // typed shear
    const CameraParts s = sheared.decompose();
    u.check(!s.similarity, "decompose sheared: not a similarity");
    u.check(std::isfinite(s.scale) && s.scale > 0, "decompose sheared: finite positive scale");

    Camera a = sample(); const double q[3] = {0.1, -0.2, 0.3};
    const QVector<double> before = a.view;
    a.apply(Camera::translationMatrix(4, q));
    u.near(a.at(1, 3), before[1 * 4 + 3] + q[1], 1e-15, "apply(translation) adds to the last column");

    // viewPointAtPixel inverts projection() at view depth 0.
    Camera i; i.setIdentity(4);
    const int w = 800, h = 600; const double px = 600, py = 150;
    double v[3]; i.viewPointAtPixel(px, py, w, h, v);
    const QVector4D ndc = i.projection(double(h) / w) * QVector4D(float(v[0]), float(v[1]), float(v[2]), 1.f);
    u.near((ndc.x() / ndc.w() + 1) * 0.5 * w, px, 1e-3, "pixel x round trip");
    u.near((1 - ndc.y() / ndc.w()) * 0.5 * h, py, 1e-3, "pixel y round trip");
    u.near(v[0], 0, 0, "unprojected at view depth 0");

    // Perspective frames the same window as the orthographic projection at depth 0.
    const QMatrix4x4 ortho = i.projection(0.75), persp = i.perspectiveProjection(0.75);
    for (const auto &point : {QVector4D(0, 1.0f, 0.5f, 1), QVector4D(0, -0.7f, -1.0f, 1)}) {
        const QVector4D a1 = ortho * point, b1 = persp * point;
        u.near(b1.x() / b1.w(), a1.x() / a1.w(), 1e-5, "perspective x matches ortho at depth 0");
        u.near(b1.y() / b1.w(), a1.y() / a1.w(), 1e-5, "perspective y matches ortho at depth 0");
    }
}
UNIT_SUITE(cameraDegenerate)
{
    Camera c; c.setIdentity(4);
    u.check(!c.degenerate(), "identity is not degenerate");
    for (int i = 0; i < 3; ++i) c.view[i * 4 + i] = -1e-30;
    u.check(c.degenerate(), "empty-model view (scale -1e-30) is degenerate");
    c.zoom(1e-3);
    Camera small; small.setIdentity(4); small.zoom(1e-6);
    u.check(!small.degenerate(), "a small but real scale is not degenerate");
    u.check(!Camera().degenerate(), "an empty camera is not degenerate");
}
