printf "T53_INITIAL %.17g %.17g\n",total_energy,body[1].volume
printf "T53_RESIDUAL0 %.17g\n",max(vertex where on_boundary 1 or on_boundary 2,abs((sqrt(((x-(0)))^2+((y-(0)))^2+((z-(0)))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(((1+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(-0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*0.2)))/0.0027277670252366997))))
foreach edge ee where on_boundary 1 or on_boundary 2 do printf "T53_EDGE0 %d %d %.17g %.17g\n",(ee.vertex[1].on_boundary 1),(ee.vertex[2].on_boundary 1),ee.vertex[1].p2,ee.vertex[2].p2
refine edge where on_boundary 1 or on_boundary 2
printf "T53_REFINED %.17g %.17g\n",total_energy,body[1].volume
printf "T53_RESIDUAL1 %.17g\n",max(vertex where on_boundary 1 or on_boundary 2,abs((sqrt(((x-(0)))^2+((y-(0)))^2+((z-(0)))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(((1+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(-0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*0.2)))/0.0027277670252366997))))
refine edge where on_boundary 1 or on_boundary 2
printf "T53_RESIDUAL2 %.17g\n",max(vertex where on_boundary 1 or on_boundary 2,abs((sqrt(((x-(0)))^2+((y-(0)))^2+((z-(0)))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(((1+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*(-0.3+(0.0027277670252366997*(0*(x-(0))+0*(y-(0))+1*(z-(0))))*0.2)))/0.0027277670252366997))))
foreach edge ee where on_boundary 1 or on_boundary 2 do printf "T53_EDGE2 %d %d %.17g %.17g\n",(ee.vertex[1].on_boundary 1),(ee.vertex[2].on_boundary 1),ee.vertex[1].p2,ee.vertex[2].p2
fluid_report()
