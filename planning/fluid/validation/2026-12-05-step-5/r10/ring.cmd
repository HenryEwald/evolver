print min(vertex where abs(z) < 0.01, sqrt(x^2+y^2));
print max(vertex where abs(z) < 0.01, sqrt(x^2+y^2));
print sum(vertex where abs(z) < 0.01 and sqrt(x^2+y^2) < 0.25, 1);
print sum(vertex where abs(z) < 0.01, 1);
print min(vertex, z);
print max(vertex, z);
print min(vertex, sqrt(x^2+y^2));
print avg(vertex where abs(z) < 0.01 and sqrt(x^2+y^2) < 0.25, z);
print sum(vertex vv where abs(vv.z) < 0.01 and sqrt(vv.x^2+vv.y^2) < 0.25, vv.valence);
print sum(vertex where abs(z) > 0.01 and sqrt(x^2+y^2) < 0.25, 1);
q
q
