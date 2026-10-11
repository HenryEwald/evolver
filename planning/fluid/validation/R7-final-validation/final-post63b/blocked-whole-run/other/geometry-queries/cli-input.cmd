load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
print vertex[1].mid_edge >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-mid_edge.txt"
print vertex[1].mid_facet >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-mid_facet.txt"
print vertex[1].tetra_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-tetra_point.txt"
print vertex[1].triple_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-triple_point.txt"
print vertex[1].axial_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-axial_point.txt"
print vertex[1].sqcurve >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-sqcurve.txt"
print edge[1].dihedral >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/film-dihedral.txt"
load "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/flagged.fe"
print vertex[9].axial_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/set-axial_point.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
quadratic
print edge[1].midv >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/quadratic-midv.txt"
print vertex[15].mid_edge >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/quadratic-mid-edge.txt"
lagrange 3
print vertex[51].mid_facet >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/lagrange-mid-facet.txt"
load "C:/Users/Henry/Documents/evolver/fe/knotty.fe"
print vertex[1].mid_edge >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-mid_edge.txt"
print vertex[1].mid_facet >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-mid_facet.txt"
print vertex[1].tetra_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-tetra_point.txt"
print vertex[1].triple_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-triple_point.txt"
print vertex[1].axial_point >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-axial_point.txt"
print vertex[1].sqcurve >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-sqcurve.txt"
print vertex[1].dihedral >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-dihedral.txt"
g 5
print vertex[1].dihedral >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/evolved-string-dihedral.txt"
quadratic
print edge[1].midv >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-quadratic-midv.txt"
print vertex[41].mid_edge >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/string-quadratic-mid-edge.txt"
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
g 5
print edge[1].dihedral >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/evolved-film-dihedral.txt"
print vertex[1].sqcurve >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/evolved-film-sqcurve.txt"
define quantity geometry_curvature info_only method sq_mean_curvature global
print vertex[1].sqcurve >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/geometry-queries/quantity-film-sqcurve.txt"
check
q
q
