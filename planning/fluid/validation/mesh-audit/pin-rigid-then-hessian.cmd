t0 := 0;
pst := { printf "PST V %d F %d energy %.12f T %.2f\n", vertex_count, facet_count, total_energy, clock-t0; foreach body bb do printf "BODY %d vol %.12f pressure %.12f\n", bb.id, bb.volume, bb.pressure; }
pin := { local xm; xm := max(vertex,x); foreach vertex vv where x == xm do fix vv; xm := min(vertex,x); foreach vertex vv where x == xm do { set vv constraint 101; set vv constraint 102 }; xm := max(vertex,z); foreach vertex vv where z == xm do set vv constraint 101; printf "PINNED fixed %d c101 %d c102 %d\n", sum(vertex where fixed,1), sum(vertex where on_constraint 101,1), sum(vertex where on_constraint 102,1); }
t0 := clock;
fluid_solve; pin; pst; hessian_seek; pst; hessian; pst; hessian; pst; hessian; pst;
q
q
