define m1 real[2][2]; define m2 real[2][2]; define m3 real[2][2]
Matrix_Multiply(m1, m2, m3)
if IS_DEFINED("m1") and valid_element(Vertex[1]) then print sizeof(m3)
d21 := matrix_determinant(m3) + matrix_inverse(m1, m2)
