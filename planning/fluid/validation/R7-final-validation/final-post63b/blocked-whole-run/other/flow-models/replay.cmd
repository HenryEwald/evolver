load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
r
g 10
dirichlet_mode on
hessian_seek
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/dirichlet_mode-on-cli.txt"
dirichlet_mode off
hessian_seek
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/dirichlet_mode-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
deturck on
0.5
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/deturck-on-cli.txt"
deturck off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/deturck-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
zener_coeff := 0.1
zener_drag on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/zener_drag-on-cli.txt"
zener_drag off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/zener_drag-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
pinning on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/pinning-on-cli.txt"
pinning off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/pinning-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/sqcurve-cube.fe"
autodisplay off
self_sim_coeff := 0.1
self_similar on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/self_similar-on-cli.txt"
self_similar off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/self_similar-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
ambient_pressure on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/ambient_pressure-on-cli.txt"
ambient_pressure off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/ambient_pressure-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
autodisplay off
volgrads_every on
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/volgrads_every-on-cli.txt"
volgrads_every off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/volgrads_every-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
homothety on
1.5
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/homothety-on-cli.txt"
homothety off
g 10
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/flow-models/homothety-off-cli.txt"
homothety on

homothety off
load "C:/Users/Henry/Documents/evolver/fe/cat.fe"
load "C:/Users/Henry/Documents/evolver/fe/knotty.fe"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
quadratic
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
showq
q
q
