// 21g handwritten reference
define aa real[2][2]
define bb real[2][2]
define cc real[2][2]
define vv real[3]
define ww real[3]
aa[1][1] := 2; aa[1][2] := 1; aa[2][1] := 1; aa[2][2] := 3
bb[1][1] := 1; bb[1][2] := 4; bb[2][2] := 1
vv[1] := 1; vv[2] := 2; vv[3] := 3; ww[1] := 4; ww[2] := 5; ww[3] := 6
matrix_multiply(aa, bb, cc)
printf "21g vals %g %g %g %g %g %g %g %g %g %g %g %g %g\n", matrix_determinant(aa), vv dot_product ww, 2 * (vv dot_product ww), sizeof(vv), sizeof(aa), sizeof("hello"), is_defined("aa"), is_defined("nosuch_21g"), valid_element(vertex[1]), valid_element(vertex[100]), valid_constraint(1), valid_boundary(1), cc[1][2]
inv := matrix_inverse(aa, cc)
printf "21g inv %g %g\n", inv, cc[1][1]
