g 50
r
g 50
r
g 100
r
g 200
V
g 200
hessian
hessian
printf "GATE VOLUME %.17g\n", body[1].volume
printf "GATE TOP %.17g\n", max(vertex, z)
printf "GATE RIMR %.17g\n", max(vertex where on_boundary 1, abs(sqrt(x^2+y^2)-0.73550683583906651))
printf "GATE RIMZ %.17g\n", max(vertex where on_boundary 1, abs(z-0.36775341791953325))
printf "GATE RIMN %d\n", sum(vertex where on_boundary 1, 1)
printf "GATE ENERGY %.17g\n", total_energy
q
q
