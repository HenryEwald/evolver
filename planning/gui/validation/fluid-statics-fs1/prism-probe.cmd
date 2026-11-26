// Construction and short preparation probe for either reference seed.
printf "FS1 seed V %.17g target %.17g area %.17g energy %.17g\n",body[1].volume,body[1].target,total_area,total_energy
printf "FS1 seed VEF %d %d %d moments %.17g %.17g %.17g\n",vertex_count,edge_count,facet_count,m_x.value,m_y.value,m_z.value
prism_wall_tags := {
    printf "FS1 six planes carried by V/E/F %d %d %d\n",
      sum(vertex,on_constraint 1 and on_constraint 2 and on_constraint 3 and on_constraint 4 and on_constraint 5 and on_constraint 6),
      sum(edge,on_constraint 1 and on_constraint 2 and on_constraint 3 and on_constraint 4 and on_constraint 5 and on_constraint 6),
      sum(facet,on_constraint 1 and on_constraint 2 and on_constraint 3 and on_constraint 4 and on_constraint 5 and on_constraint 6);
}
prism_wall_tags
r
printf "FS1 refined V %.17g target %.17g area %.17g VEF %d %d %d\n",body[1].volume,body[1].target,total_area,vertex_count,edge_count,facet_count
prism_wall_tags
// Refine the constrained rims while preserving the polygonal seed geometry.
procedure prism_rim_mesh(real rim_size) {
    local rim_iterations;
    rim_iterations := 0;
    while rim_iterations < 8 and
        max(edge where on_constraint xwindow or on_constraint ywindow,length) > rim_size do {
        refine edge where (on_constraint xwindow or on_constraint ywindow) and length > rim_size;
        rim_iterations := rim_iterations + 1;
    };
    printf "FS1 rim h %.17g maximum edge %.17g tip clearance %.17g\n",rim_size,
        max(edge where on_constraint xwindow or on_constraint ywindow,length),
        min(vertex where on_constraint xwindow or on_constraint ywindow,sqrt(x^2+y^2)-1);
    printf "FS1 rim V %.17g VEF %d %d %d\n",body[1].volume,vertex_count,edge_count,facet_count;
}
prism_rim_mesh(0.05)
prism_rim_mesh(0.025)
body[1].target := full_target
g 10
printf "FS1 trial V %.17g target %.17g area %.17g energy %.17g\n",body[1].volume,body[1].target,total_area,total_energy
printf "FS1 trial gas moments %.17g %.17g %.17g\n",m_x.value,m_y.value,m_z.value
q
q
