t0 := 0;
pst := { printf "PST V %d F %d energy %.12f T %.2f\n", vertex_count, facet_count, total_energy, clock-t0; foreach body bb do printf "BODY %d vol %.12f pressure %.12f\n", bb.id, bb.volume, bb.pressure; }
unset facet quantity gravity_Water; unset edge quantity gravity_wall_Water_Plate_1; unset facet quantity tension_update_Water; set body[1] density 1; gravity_constant := 1;
t0 := clock;
g 20; u; V; g 10; hessian_seek; hessian_seek; hessian; pst;
refine edge where on_constraint 1; r; g 5; u; hessian_seek; hessian; hessian; pst;
r; g 5; hessian_seek; hessian; hessian; pst;
q
q
