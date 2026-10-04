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
