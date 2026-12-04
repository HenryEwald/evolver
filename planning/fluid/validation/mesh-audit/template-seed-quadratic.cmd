t0 := 0;
pst := { printf "PST V %d F %d energy %.12f T %.2f\n", vertex_count, facet_count, total_energy, clock-t0; foreach body bb do printf "BODY %d vol %.12f pressure %.12f\n", bb.id, bb.volume, bb.pressure; }
t0 := clock;
M 2; g 5; hessian_seek; hessian; hessian; hessian; pst;
q
q
