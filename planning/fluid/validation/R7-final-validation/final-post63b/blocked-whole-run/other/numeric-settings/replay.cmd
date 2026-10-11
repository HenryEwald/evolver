load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
estimate on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/estimate-on-cli.txt"
estimate off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/estimate-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
post_project on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/post_project-on-cli.txt"
post_project off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/post_project-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
normal_motion on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/normal_motion-on-cli.txt"
normal_motion off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/normal_motion-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/knotty.fe"
autodisplay off
old_area on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/old_area-on-cli.txt"
old_area off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/old_area-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
approx_curv on
approx_curv off
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/approx-curv-off-cli.txt"
g 5
r
g 5
r
g 5
extrapolate
e
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/extrapolate-cli.txt"
check_increase on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/check-increase-cli.txt"
check_increase off
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/sqcurve-cube.fe"
autodisplay off
effective_area on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/effective-area-cli.txt"
metric_conversion on
metric_conversion off
load "C:/Users/Henry/Documents/evolver/fe/simplex3.fe"
autodisplay off
utest
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z, vv.w } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/numeric-settings/utest-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
showq
q
q
