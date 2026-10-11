set body density 1
G 0.5*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-constant-cli.txt"
gravity off
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-off-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-on-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-evolved-cli.txt"
'G'
-0.25*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-negative-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-negative-evolved-cli.txt"
'G'
0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-zero-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-zero-on-cli.txt"
'G'

{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-blank-cli.txt"
gravity_constant := 0.75
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-assigned-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-assigned-evolved-cli.txt"
G 0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/cube-set-zero-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
set body density 1
G 0.5*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-constant-cli.txt"
gravity off
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-off-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-on-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-evolved-cli.txt"
'G'
-0.25*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-negative-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-negative-evolved-cli.txt"
'G'
0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-zero-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-zero-on-cli.txt"
'G'

{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-blank-cli.txt"
gravity_constant := 0.75
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-assigned-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-assigned-evolved-cli.txt"
G 0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/mound-set-zero-cli.txt"
G :::= { print 2101 }
'G'
0.125
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/redefined-prompt-cli.txt"
{ gravity_constant := 0.25; recalc }
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/gravity/redefined-constant-cli.txt"
q
q
