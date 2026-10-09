These are DEVELOPMENT captures from Linux Xvfb (display :99) with the llvmpipe
software renderer, not gate evidence. The pinned Windows real-window run of
--verify-fluid-walls is still to run.

dev-linux-xvfb/ (and dev-linux-xvfb.log) hold the unmodified committed
--verify-fluid-walls run: checks.txt 149 PASS, 0 FAIL, RESULT PASS.

The committed route writes no images, so the PNG files in this folder came
from a second run of the same route with a temporary capture patch to
gui/verify_fluidwalls.cpp (capture-patch.diff: whole-window Verify::captureWindow
plus the viewport framebuffer composited under the overlays, as the
design-commands route does; Properties dock raised and widened to 640 px so the
values are not clipped; the solved shots switch to Explore / Evolve because the
Design workspace shows the Design document, not the solved engine mesh). That run
also gave 149 PASS, 0 FAIL (capture-run-checks.txt). The patch was not committed;
no product code changed for the captures.

Files (X-composited.png is the whole window with overlays; X.png is
Verify::captureWindow):
 tank-boundary-properties-spline-wall   ASSIGN group (liquid, gas, wall, pinned,
                                        Constraint, Film, Boundary curve) and
                                        Properties of a Wall with the Wall
                                        representation choice (Boundary)
 tank-levelset-properties-spline-wall   the same Wall with Level-set
 catenoid-properties-film               a Film with its tension
 catenoid-properties-boundary-curve     a Boundary curve with Fixed
 constraint-drop-properties-plate       a Constraint: Wall representation,
                                        energy and content integrands, Applies to
 tank-boundary-solved, tank-levelset-solved, catenoid-solved,
 constraint-drop-solved                 the solved engine surfaces (the catenoid
                                        and the Constraint drop stopped at the
                                        2000-step cap)
Observation: at the default dock width the Constraint Properties value column is
clipped (see the narrow-dock behaviour); the captures use a widened dock.
