autodisplay off
big_endian on
binary_printf "%ld%lf",258,total_energy >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/big_endian-cli.bin"
little_endian on
binary_printf "%ld%lf",258,total_energy >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/little_endian-cli.bin"
little_endian off
debug on
print 1+2
debug off
itdebug on
g 1
itdebug off
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/after-itdebug-cli.txt"
memdebug on
g 1
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/memdebug-cli.txt"
memdebug off
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/sqcurve-cube.fe"
autodisplay off
assume_oriented on
g 5
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/assume-oriented-on-cli.txt"
assume_oriented off
g 5
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/assume-oriented-off-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
autorecalc off
autorecalc on
set facet tension 2
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/autorecalc-on-cli.txt"
autorecalc off
set facet tension 3
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/platform-toggles/autorecalc-off-cli.txt"
recalc
ysmp on
ribiere on
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
showq
q
q
