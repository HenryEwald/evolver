load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
'i'
'i'
'E'
C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/initial-forces.txt
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/initial-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/initial-normal.txt"
g 5
'i'
'i'
'E'
C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/evolved-forces.txt
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/evolved-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/evolved-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/mound-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/mound-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/twointor.fe"
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/torus-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/torus-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/simplex3.fe"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/energy-force/simplex-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
check
q
q
