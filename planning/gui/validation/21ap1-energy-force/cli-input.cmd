load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
'i'
'i'
'E'
C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/initial-forces.txt
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/initial-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/initial-normal.txt"
g 5
'i'
'i'
'E'
C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/evolved-forces.txt
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/evolved-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/evolved-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/mound.fe"
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/mound-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/mound-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/twointor.fe"
print vertex[1].mean_curvature >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/torus-curvature.txt"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/torus-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/simplex3.fe"
print vertex[1].vertexnormal >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r21ap1-final4/energy-force/simplex-normal.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
check
q
q
