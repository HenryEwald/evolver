t0 := 0;
pst := { printf "PST V %d F %d energy %.12f T %.2f\n", vertex_count, facet_count, total_energy, clock-t0; foreach body bb do printf "BODY %d vol %.12f pressure %.12f\n", bb.id, bb.volume, bb.pressure; }
t0 := clock;
fluid_solve; printf "STEPS %d\n", gui_converge_steps; pst; fluid_report();
hessian_seek; pst; hessian_seek; pst; hessian; pst; hessian; pst;
fluid_report();
q
q
