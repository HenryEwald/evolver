load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay on
r
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-linear-cli.txt"
quadratic
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-quadratic-cli.txt"
g 5
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-quadratic-evolved-cli.txt"
check
linear
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-linear-from-quadratic-cli.txt"
lagrange 2
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-lagrange-2-cli.txt"
g 5
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-lagrange-2-evolved-cli.txt"
check
'M'
3
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-M-3-cli.txt"
g 5
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-M-3-evolved-cli.txt"
check
'M'
2
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-M-2-cli.txt"
'M'
1
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-M-1-cli.txt"
lagrange 4
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-order-lagrange-4-cli.txt"
lagrange 1
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-lagrange-1-cli.txt"
quadratic
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-order-quadratic-cli.txt"
linear
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/cube-order-linear-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
autodisplay on
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/mound-linear-cli.txt"
quadratic
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/mound-quadratic-cli.txt"
g 5
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/mound-quadratic-evolved-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
autodisplay on
lagrange 2
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/mound-lagrange-2-cli.txt"
g 5
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/mound-lagrange-2-evolved-cli.txt"
check
load "C:/Users/Henry/Documents/evolver/fe/simplex3.fe"
autodisplay on
lagrange 2
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/simplex-lagrange-2-cli.txt"
g 3
{ printf "energy %.17g\n", total_energy; list vertices; list edges; list facets; list bodies } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/model-order/simplex-lagrange-2-evolved-cli.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
q
q
