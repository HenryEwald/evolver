g 10; r; g 10; quadratic; g 10;
procedure ck() { local sm; sm := 0; foreach vertex vv do sm += vv.x*1.1 + vv.y*1.3 + vv.z*1.7 + vv.x^2; printf "CK E %.15g sum %.15g V %d\n", total_energy, sm, vertex_count; }
ck(); lagrange 2; ck(); quadratic; ck(); lagrange 2; ck(); g 5; ck(); quadratic; ck();
q
q
