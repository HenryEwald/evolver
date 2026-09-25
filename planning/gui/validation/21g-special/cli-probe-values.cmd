define aa real[2][2]
define bb real[2][2]
define cc real[2][2]
define vv real[3]
define ww real[3]
aa[1][1] := 2; aa[1][2] := 1; aa[2][1] := 1; aa[2][2] := 3
bb[1][1] := 1; bb[1][2] := 4; bb[2][1] := 0; bb[2][2] := 1
vv[1] := 1; vv[2] := 2; vv[3] := 3
ww[1] := 4; ww[2] := 5; ww[3] := 6
print matrix_determinant(aa)
print MATRIX_DETERMINANT(aa)
print matrix_inverse(aa,cc)
print cc[1][1]
matrix_multiply(aa,bb,cc)
print cc[1][2]
print vv dot_product ww
print vv DOT_PRODUCT ww + 1
print 2 * vv dot_product ww
print sizeof(vv)
print sizeof(aa)
print sizeof("hello")
print sizeof(datafilename)
print is_defined("aa")
print is_defined("nosuch")
print IS_DEFINED("vv")
print valid_element(vertex[1])
print valid_element(vertex[100])
print valid_element(facet[3])
print valid_element(body[1])
print valid_element(edge[-1])
print valid_constraint(1)
print valid_constraint(0)
print valid_boundary(1)
print SIZEOF("ab")
print valid_element(facetedge[1])
