printf "R6 start energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
printf "R6 start floor residual %.17g\n", max(vertex,maximum(0,-z));
printf "R6 start contact lower residual %.17g\n", max(vertex where on_constraint 3,maximum(0,-z));
printf "R6 start contact upper residual %.17g\n", max(vertex where on_constraint 3,maximum(0,z-1.0998006692817466));
printf "R6-domain start zmin %.17g zmax %.17g count %d\n", min(vertex where on_constraint 3,z),max(vertex where on_constraint 3,z),sum(vertex where on_constraint 3,1);
printf "R6 solve energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
printf "R6 solve floor residual %.17g\n", max(vertex,maximum(0,-z));
printf "R6 solve contact lower residual %.17g\n", max(vertex where on_constraint 3,maximum(0,-z));
printf "R6 solve contact upper residual %.17g\n", max(vertex where on_constraint 3,maximum(0,z-1.0998006692817466));
printf "R6-domain solve zmin %.17g zmax %.17g count %d\n", min(vertex where on_constraint 3,z),max(vertex where on_constraint 3,z),sum(vertex where on_constraint 3,1);
printf "R6 settle energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
printf "R6 settle floor residual %.17g\n", max(vertex,maximum(0,-z));
printf "R6 settle contact lower residual %.17g\n", max(vertex where on_constraint 3,maximum(0,-z));
printf "R6 settle contact upper residual %.17g\n", max(vertex where on_constraint 3,maximum(0,z-1.0998006692817466));
printf "R6-domain settle zmin %.17g zmax %.17g count %d\n", min(vertex where on_constraint 3,z),max(vertex where on_constraint 3,z),sum(vertex where on_constraint 3,1);
printf "R6 final energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
printf "R6 final floor residual %.17g\n", max(vertex,maximum(0,-z));
printf "R6 final contact lower residual %.17g\n", max(vertex where on_constraint 3,maximum(0,-z));
printf "R6 final contact upper residual %.17g\n", max(vertex where on_constraint 3,maximum(0,z-1.0998006692817466));
printf "R6-domain final zmin %.17g zmax %.17g count %d\n", min(vertex where on_constraint 3,z),max(vertex where on_constraint 3,z),sum(vertex where on_constraint 3,1);
fluid_report();
printf "R6 constraint 1 residual %.17g\n", max(vertex where on_constraint 1,abs(((0*x+0*y+1*z)-(0))));
printf "R6 constraint 2 residual %.17g\n", max(vertex where on_constraint 2,maximum(0,-((0*x+0*y+1*z)-(0))));
printf "R6 constraint 3 residual %.17g\n", max(vertex where on_constraint 3,abs(((sqrt((((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2)<0)?0:((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(0.42983876157761586+((2*(((0*(x-(0))+0*(y-(0))+1*(z-(0)))<0)?0:((1.0998006692817464<(0*(x-(0))+0*(y-(0))+1*(z-(0))))?1.0998006692817464:(0*(x-(0))+0*(y-(0))+1*(z-(0)))))-1.0998006692817464)/(1.0998006692817464))*(0.071487043503313585+((2*(((0*(x-(0))+0*(y-(0))+1*(z-(0)))<0)?0:((1.0998006692817464<(0*(x-(0))+0*(y-(0))+1*(z-(0))))?1.0998006692817464:(0*(x-(0))+0*(y-(0))+1*(z-(0)))))-1.0998006692817464)/(1.0998006692817464))*(0.008248505019613309))))-(0))));
printf "R6 constraint 4 residual %.17g\n", max(vertex where on_constraint 4,maximum(0,((sqrt((((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2)<0)?0:((x-(0))^2+(y-(0))^2+(z-(0))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(0.42983876157761586+((2*(((0*(x-(0))+0*(y-(0))+1*(z-(0)))<0)?0:((1.0998006692817464<(0*(x-(0))+0*(y-(0))+1*(z-(0))))?1.0998006692817464:(0*(x-(0))+0*(y-(0))+1*(z-(0)))))-1.0998006692817464)/(1.0998006692817464))*(0.071487043503313585+((2*(((0*(x-(0))+0*(y-(0))+1*(z-(0)))<0)?0:((1.0998006692817464<(0*(x-(0))+0*(y-(0))+1*(z-(0))))?1.0998006692817464:(0*(x-(0))+0*(y-(0))+1*(z-(0)))))-1.0998006692817464)/(1.0998006692817464))*(0.008248505019613309))))-(0))));
q
q
