t0 := 0;
pst := { printf "LEVEL V %d F %d energy %.12f press %.10f T %.2f\n", vertex_count, facet_count, total_energy, body[1].pressure, clock-t0; }
t0 := clock;
g 10; refine edge where on_constraint 1 or on_constraint 3; r; g 10; u; hessian; hessian; pst;
refine edge where on_constraint 1 or on_constraint 3; r; g 5; u; V; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
q
q
