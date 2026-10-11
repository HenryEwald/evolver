autodisplay off
g 5
r
g 5
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/refined-cli.txt"
saddle
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/saddle-cli.txt"
saddle 0.5
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/saddle-limit-cli.txt"
lanczos 0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/lanczos-cli.txt"
lanczos(0.05,5)
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/lanczos-count-cli.txt"
hessian_menu
1
2
3
4
0.5
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-newton-cli.txt"
hessian_menu
1
E
S
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-lowest-cli.txt"
hessian_menu
1
L
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-lanczos-cli.txt"
hessian_menu
1
R
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-selective-cli.txt"
hessian_menu
1
Z
0
5
X
1
4
0.1
7
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-ritz-cli.txt"
hessian_menu
1
P
0.1
q
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-probe-cli.txt"
hessian_menu
1
V
0.1
50
S
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-inverse-cli.txt"
hessian_menu
1
B
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-chebyshev-solution-cli.txt"
hessian_menu
1
C
100
0
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/menu-chebyshev-eigen-cli.txt"
hessian_menu
1
D
C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/dump-cli
0
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/dump-cli.txt"
hessian_menu
M
0
hessian_menu
M
0
ysmp on
ysmp off
bunch_kaufman on
bunch_kaufman off
hessian_normal off
squared_gradient on
squared_gradient off
hessian_normal on
load "C:/Users/Henry/Documents/evolver/fe/cat.fe"
autodisplay off
r
r
g 1
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/catenoid-cli.txt"
sobolev
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/sobolev-cli.txt"
sobolev_seek
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/sobolev-seek-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cat.fe"
load "C:/Users/Henry/Documents/evolver/fe/metric.fe"
autodisplay off
metric_conversion on
metric_conversion off
g 5
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g\n", vv.id, vv.x, vv.y } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/second-order/metric-conversion-off-cli.txt"
bunch_kauffman on
load "C:/Users/Henry/Documents/evolver/fe/knotty.fe"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
showq
q
q
