// R6 spike schedule: identical for both datafiles.
report := { printf "total_energy %.17g volume %.17g area %.17g vertices %d\n", total_energy, body[1].volume, total_area, vertex_count; }
printf "STEP start\n"; report;
r; g 10; printf "STEP r1+g10\n"; report;
r; g 10; printf "STEP r2+g10\n"; report;
u; g 5; printf "STEP u+g5\n"; report;
r; g 10; printf "STEP r3+g10\n"; report;
g 100; printf "STEP g100\n"; report;
g 100; printf "STEP g200\n"; report;
g 100; printf "STEP g300\n"; report;
printf "R6 final energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
printf "R6 volume residual %.17g\n", abs(body[1].volume-body[1].target);
printf "R6 wall residual %.17g\n", max(vertex where on_constraint 2, abs(x^2+z^2-1));
q
q
