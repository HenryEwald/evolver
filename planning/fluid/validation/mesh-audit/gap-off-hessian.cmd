t0 := 0;
pst := { printf "PST V %d F %d energy %.12f T %.2f\n", vertex_count, facet_count, total_energy, clock-t0; foreach body bb do printf "BODY %d vol %.12f pressure %.12f\n", bb.id, bb.volume, bb.pressure; }
t0 := clock;
fluid_solve; pst; fluid_report();
k 0; g 2; pst;
hessian_seek; pst; hessian_seek; pst; hessian; pst; hessian; pst;
fluid_report();
k 1; g 20; pst;
fluid_report();
q
q
