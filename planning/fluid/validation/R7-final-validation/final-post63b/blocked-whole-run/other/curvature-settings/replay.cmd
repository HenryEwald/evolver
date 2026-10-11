load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-on.fe"
autodisplay off
optimize off
set scale 0.000001
boundary_curvature on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-off.fe"
autodisplay off
optimize off
set scale 0.000001
boundary_curvature on
boundary_curvature off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary_curvature-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-on.fe"
autodisplay off
optimize off
set scale 0.000001
normal_curvature on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-off.fe"
autodisplay off
optimize off
set scale 0.000001
normal_curvature on
normal_curvature off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/normal_curvature-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-on.fe"
autodisplay off
optimize off
set scale 0.000001
mean_curvature_integral on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-off.fe"
autodisplay off
optimize off
set scale 0.000001
mean_curvature_integral on
mean_curvature_integral off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/mean_curvature_integral-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-on.fe"
autodisplay off
optimize off
set scale 0.000001
sqgauss on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-off.fe"
autodisplay off
optimize off
set scale 0.000001
sqgauss on
sqgauss off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/sqgauss-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-on.fe"
autodisplay off
optimize off
set scale 0.000001
conf_edge on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-off.fe"
autodisplay off
optimize off
set scale 0.000001
conf_edge on
conf_edge off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/conf_edge-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-on.fe"
autodisplay off
optimize off
set scale 0.000001
kusner on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-off.fe"
autodisplay off
optimize off
set scale 0.000001
kusner on
kusner off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/kusner-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-on.fe"
autodisplay off
optimize off
set scale 0.000001
effective_area on
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-on-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-on-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-off.fe"
autodisplay off
optimize off
set scale 0.000001
effective_area on
effective_area off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-off-before-cli.txt"
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-off-g5-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary-mound.fe"
autodisplay off
optimize off
set scale 0.000001
boundary_curvature on
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary-mound-on-cli.txt"
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary-mound.fe"
autodisplay off
optimize off
set scale 0.000001
boundary_curvature off
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/boundary-mound-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-on.fe"
kusner on
conf_edge on
kusner off
effective_area on
effective_area off
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/side-effects-cli.txt"
showq
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/effective_area-on.fe"
convert_to_quantities
boundary_curvature on
g 5
{ printf "energy %.17g scale %.17g area_norm %d\n", total_energy, scale, area_normalization; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/curvature-settings/named-boundary-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/simplex3.fe"
q
q
