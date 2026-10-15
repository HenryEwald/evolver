printf "T53_INITIAL %.17g %.17g\n",total_energy,body[1].volume
printf "T53_RESIDUAL0 %.17g\n",max(vertex where on_constraint 3,abs((sqrt(((x-(0)))^2+((y-(0)))^2+((z-(0)))^2-((0*(x-(0))+0*(y-(0))+1*(z-(0))))^2))-(0.68278406325529561)))
fluid_report()
