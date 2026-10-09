printf "R6 start energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
fluid_solve;
printf "R6 solve energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
g 500;
printf "R6 settle energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
g 500;
printf "R6 final energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
fluid_report();
printf "R6 constraint 1 residual %.17g\n", max(vertex where on_constraint 1,abs(((0*x+0*y+1*z)-(0))));
printf "R6 constraint 2 residual %.17g\n", max(vertex where on_constraint 2,maximum(0,-((0*x+0*y+1*z)-(0))));
printf "R6 constraint 4 residual %.17g\n", max(vertex where on_constraint 4,maximum(0,((sqrt((((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2)<0)?0:((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(0.68278406325529561))-(0))));
printf "R6 boundary wall residual %.17g\n", max(vertex where on_boundary 1 or on_boundary 2,abs(((sqrt((((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2)<0)?0:((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(0.68278406325529561))-(0))));
q
q
