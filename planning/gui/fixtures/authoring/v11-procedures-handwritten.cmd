// V11 fixture, written by hand independently of the GUI emitter.
// The same program as the visual V11 gate builds on fe/cube.fe, with other
// layout: braces on their own lines, several commands per line, one-line
// loop bodies without braces and other spacing.
// Run in a real engine with: read "planning/gui/fixtures/authoring/v11-procedures-handwritten.cmd"

acc := 100
define vals real [4]

procedure fill_vals(real base, integer nvals)
{
   local kk;
   for (kk := 1; kk <= nvals; kk += 1)
      vals[kk] := base*kk + acc/100;
   printf "V11 fill %g %g %g\n", base, nvals, kk;
}

function real sum_vals(integer upto)
{
   local acc; local jj; local pair;
   define pair real[2];
   acc := 0;
   for (jj := 1; jj <= upto; jj += 1) acc += vals[jj];
   pair[1] := acc; pair[2] := acc*upto;
   printf "V11 sum_vals %g -> %g %g\n", upto, pair[1], pair[2];
   return pair[1] + pair[2]/10;
}

fill_vals(1.5, 4)
print vals
printf "V11 result %.17g %g\n", sum_vals(3), acc
grand := 2*sum_vals(2) + sum_vals(4)
printf "V11 total %.17g\n", grand
foreach vertex vt where vt.id <= 3 do printf "V11 v %d %.10f\n", vt.id, sum_vals(vt.id)
fill_vals(total_energy, 2)
print vals
printf "V11 final %.17g %g %.17g\n", vals[1]+vals[2]+vals[3]+vals[4], acc, total_energy
