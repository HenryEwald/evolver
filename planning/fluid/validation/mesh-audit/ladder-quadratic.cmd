t0 := 0;
wet := 0;
pst := { wet := abs(sum(edge ee where on_constraint 1, 0.5*(ee.vertex[1].x*ee.vertex[2].y - ee.vertex[2].x*ee.vertex[1].y))); printf "LEVEL V %d F %d energy %.12f wet %.10f height %.10f vol %.12f T %.2f\n", vertex_count, facet_count, total_energy, wet, max(vertex,z), body[1].volume, clock-t0; }
t0 := clock;
g 5; r; g 10; u; hessian; hessian; pst; M 2; hessian; hessian; pst;
r; g 5; hessian; hessian; hessian; pst;
r; g 5; hessian; hessian; hessian; pst;
r; g 5; hessian; hessian; hessian; pst;
r; g 5; hessian; hessian; hessian; pst;
q
q
