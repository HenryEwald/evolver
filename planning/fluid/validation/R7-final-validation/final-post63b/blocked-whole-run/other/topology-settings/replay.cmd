load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
optimize off
set scale 0.0001
autopop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autopop-on-cli.txt"
autopop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autopop-off-cli.txt"
autopop_quartic on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autopop_quartic-on-cli.txt"
autopop_quartic off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autopop_quartic-off-cli.txt"
autochop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autochop-on-cli.txt"
autochop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-autochop-off-cli.txt"
autochop := 0.6/2
r
autochop := 0.3
autopop on
autopop_quartic off
autochop on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-automatic-evolution-cli.txt"
check
print check_count
set scale 1e-10
autopop_quartic on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/cube-quartic-evolution-cli.txt"
check
autopop_quartic off
autopop off
autochop off
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
autodisplay off
optimize off
set scale 0.0001
autopop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autopop-on-cli.txt"
autopop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autopop-off-cli.txt"
autopop_quartic on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autopop_quartic-on-cli.txt"
autopop_quartic off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autopop_quartic-off-cli.txt"
autochop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autochop-on-cli.txt"
autochop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-autochop-off-cli.txt"
autochop := 0.6/2
r
autochop := 0.3
autopop on
autopop_quartic off
autochop on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-automatic-evolution-cli.txt"
check
print check_count
set scale 1e-10
autopop_quartic on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-settings/mound-quartic-evolution-cli.txt"
check
autopop_quartic off
autopop off
autochop off
q
q
