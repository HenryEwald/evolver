load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
optimize off
set scale 0.0001
immediate_autopop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-immediate_autopop-on-cli.txt"
immediate_autopop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-immediate_autopop-off-cli.txt"
star_finagling on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-star_finagling-on-cli.txt"
star_finagling off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-star_finagling-off-cli.txt"
force_deletion on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-force_deletion-on-cli.txt"
force_deletion off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-force_deletion-off-cli.txt"
pop_disjoin on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_disjoin-on-cli.txt"
pop_disjoin off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_disjoin-off-cli.txt"
pop_enjoin on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_enjoin-on-cli.txt"
pop_enjoin off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_enjoin-off-cli.txt"
pop_to_edge on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_to_edge-on-cli.txt"
pop_to_edge off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_to_edge-off-cli.txt"
pop_to_face on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_to_face-on-cli.txt"
pop_to_face off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-pop_to_face-off-cli.txt"
kraynikpopvertex on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-kraynikpopvertex-on-cli.txt"
kraynikpopvertex off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-kraynikpopvertex-off-cli.txt"
kraynikpopedge on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-kraynikpopedge-on-cli.txt"
kraynikpopedge off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-kraynikpopedge-off-cli.txt"
pop_disjoin on
pop_enjoin on
pop_disjoin on
pop_disjoin off
pop_to_edge on
pop_to_face on
pop_to_edge on
pop_to_edge off
immediate_autopop on
star_finagling on
kraynikpopvertex on
autochop := 0.6/2
r
autochop := 0.3
autopop on
autopop_quartic off
autochop on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-automatic-evolution-cli.txt"
check
print check_count
set scale 1e-10
autopop_quartic on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/cube-quartic-evolution-cli.txt"
check
autopop_quartic off
autopop off
autochop off
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
autodisplay off
optimize off
set scale 0.0001
immediate_autopop on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-immediate_autopop-on-cli.txt"
immediate_autopop off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-immediate_autopop-off-cli.txt"
star_finagling on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-star_finagling-on-cli.txt"
star_finagling off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-star_finagling-off-cli.txt"
force_deletion on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-force_deletion-on-cli.txt"
force_deletion off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-force_deletion-off-cli.txt"
pop_disjoin on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_disjoin-on-cli.txt"
pop_disjoin off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_disjoin-off-cli.txt"
pop_enjoin on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_enjoin-on-cli.txt"
pop_enjoin off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_enjoin-off-cli.txt"
pop_to_edge on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_to_edge-on-cli.txt"
pop_to_edge off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_to_edge-off-cli.txt"
pop_to_face on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_to_face-on-cli.txt"
pop_to_face off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-pop_to_face-off-cli.txt"
kraynikpopvertex on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-kraynikpopvertex-on-cli.txt"
kraynikpopvertex off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-kraynikpopvertex-off-cli.txt"
kraynikpopedge on
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-kraynikpopedge-on-cli.txt"
kraynikpopedge off
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-kraynikpopedge-off-cli.txt"
pop_disjoin on
pop_enjoin on
pop_disjoin on
pop_disjoin off
pop_to_edge on
pop_to_face on
pop_to_edge on
pop_to_edge off
immediate_autopop on
star_finagling on
kraynikpopvertex on
autochop := 0.6/2
r
autochop := 0.3
autopop on
autopop_quartic off
autochop on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-automatic-evolution-cli.txt"
check
print check_count
set scale 1e-10
autopop_quartic on
g 2
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/mound-quartic-evolution-cli.txt"
check
autopop_quartic off
autopop off
autochop off
load "C:/Users/Henry/Documents/evolver/fe/octa.fe"
autodisplay off
optimize off
set scale 0.001
immediate_autopop on
star_finagling on
force_deletion off
pop_disjoin on
pop_enjoin off
pop_to_edge on
pop_to_face off
kraynikpopvertex on
kraynikpopedge off
o
g 5
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/octa-0-pop-evolution-cli.txt"
check
print check_count
load "C:/Users/Henry/Documents/evolver/fe/octa.fe"
autodisplay off
optimize off
set scale 0.001
immediate_autopop on
star_finagling on
force_deletion off
pop_disjoin off
pop_enjoin on
pop_to_edge off
pop_to_face on
kraynikpopvertex on
kraynikpopedge off
o
g 5
{ printf "energy %.17g scale %.17g bound %.17g length %.17g\n", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/topology-toggles/octa-1-pop-evolution-cli.txt"
check
print check_count
q
q
