load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
optimise 0.25*2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-bound-cli.txt"
g 3
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-gradient-cli.txt"
move 0.001*2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-move-cli.txt"
move -0.001
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-negative-move-cli.txt"
autorecalc off
set vertex x x*1.01
recalc
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-recalc-cli.txt"
pause

{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-pause-cli.txt"
set scale 0.01
burchard 3
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-burchard-cli.txt"
optimize off
burchard 2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-fixed-burchard-cli.txt"
random_seed := 123
ritz(-1,2)
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-ritz-cli.txt"
notch 0.1
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/cube-notch-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
optimise 0.25*2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-bound-cli.txt"
g 3
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-gradient-cli.txt"
move 0.001*2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-move-cli.txt"
move -0.001
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-negative-move-cli.txt"
autorecalc off
set vertex x x*1.01
recalc
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-recalc-cli.txt"
pause

{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-pause-cli.txt"
set scale 0.01
burchard 3
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-burchard-cli.txt"
optimize off
burchard 2
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-fixed-burchard-cli.txt"
random_seed := 123
ritz(-1,2)
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-ritz-cli.txt"
notch 0.1
{ printf "energy %.17g scale %.17g bound %.17g\n", total_energy, scale, scale_limit; foreach vertex vv do printf "%d %d %.17g %.17g %.17g\n", vv.id, vv.fixed, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21aj2-regress-final/optimization/mound-notch-cli.txt"
check
q
q
