t0 := 0;
pst := { printf "LEVEL V %d F %d energy %.12f press %.10f wetU %.10f wetL %.10f T %.2f\n", vertex_count, facet_count, total_energy, body[1].pressure, wetted_area_Water_Upper_sphere_0.value, wetted_area_Water_Lower_sphere_0.value, clock-t0; }
t0 := clock;
pst;
g 10; r; g 10; u; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
r; g 5; u; V; hessian; hessian; pst;
q
q
