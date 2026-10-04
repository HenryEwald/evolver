set body density 1
G 0.5*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-constant-cli.txt"
gravity off
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-off-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-on-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-evolved-cli.txt"
'G'
-0.25*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-negative-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-negative-evolved-cli.txt"
'G'
0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-zero-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-zero-on-cli.txt"
'G'

{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-blank-cli.txt"
gravity_constant := 0.75
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-assigned-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-assigned-evolved-cli.txt"
G 0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/cube-set-zero-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
set body density 1
G 0.5*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-constant-cli.txt"
gravity off
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-off-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-on-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-evolved-cli.txt"
'G'
-0.25*2
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-negative-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-negative-evolved-cli.txt"
'G'
0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-zero-cli.txt"
gravity on
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-zero-on-cli.txt"
'G'

{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-blank-cli.txt"
gravity_constant := 0.75
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-assigned-cli.txt"
g 3
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-assigned-evolved-cli.txt"
G 0
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/mound-set-zero-cli.txt"
G :::= { print 2101 }
'G'
0.125
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/redefined-prompt-cli.txt"
{ gravity_constant := 0.25; recalc }
{ printf "energy %.17g gravity %d constant %.17g\n", total_energy, gravity, gravity_constant; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj1-final/gravity/redefined-constant-cli.txt"
q
q
