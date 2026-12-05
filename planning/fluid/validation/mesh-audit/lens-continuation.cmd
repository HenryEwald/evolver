procedure cen() {
  local osx, osy, osz, onn, ttx, tty, ttz, tnn;
  osx := 0; osy := 0; osz := 0; onn := 0;
  foreach facet ff where ff.frontbody == 2 or ff.backbody == 2 do foreach ff.vertex vv do { osx += vv.x; osy += vv.y; osz += vv.z; onn += 1 };
  ttx := 0; tty := 0; ttz := 0; tnn := 0;
  foreach edge ee where valence == 3 do foreach ee.vertex vv do { ttx += vv.x; tty += vv.y; ttz += vv.z; tnn += 1 };
  printf "CEN oil %.6g %.6g %.6g triple %.6g %.6g %.6g nt %d floor %.6g %.6g zmin_oil %.6g\n", osx/onn, osy/onn, osz/onn, ttx/tnn, tty/tnn, ttz/tnn, tnn/2, avg(vertex where on_constraint 1, x), avg(vertex where on_constraint 1, y), min(vertex vv where max(vv.facet ff, ff.frontbody==2 or ff.backbody==2) > 0, vv.z);
  printf "STAT T %.1f E %.12f V %d F %d p1 %.10g p2 %.10g v1 %.12g v2 %.12g\n", clock, total_energy, vertex_count, facet_count, body[1].pressure, body[2].pressure, body[1].volume, body[2].volume;
}
procedure ring() {
  printf "RING floor_r %.6f ring_r %.6f ring_z %.6f wet %.9f\n", avg(vertex vv where on_constraint 1, sqrt(vv.x^2+vv.y^2)), avg(vertex vv where max(vv.edge ee, ee.valence==3) > 0, sqrt(vv.x^2+vv.y^2)), avg(vertex vv where max(vv.edge ee, ee.valence==3) > 0, vv.z), wetted_area_Water_1_Tank_0.value;
}
fluid_solve; printf "STEPS %d\n", gui_converge_steps; cen(); ring();
eigenprobe 0;
for (kk := 1; kk <= 40; kk += 1) { hessian_seek; g 20; u; V; printf "CYCLE %d\n", kk; cen(); ring(); };
eigenprobe 0;
q
q
