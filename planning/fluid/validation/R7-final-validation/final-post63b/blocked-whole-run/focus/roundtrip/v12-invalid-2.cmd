// V12 round-trip fixture for fe/cube.fe, written by hand independently of
// the GUI emitter.  Its comments, blank lines, spacing, several commands on
// one line, a command definition, redefinitions and a single-letter
// redefinition must survive text -> blocks -> text.

/* Settings for the run */
base := 2        // the starting value
total_v := 0

// A command, run with a repeat count.
bump := { total_v += base; printf "V12 bump %g\n", total_v }
bump 3

procedure show_it(real val)
{
   printf "V12 first %g\n", val;   // the first body
}
show_it(total_v)
// Redefinition: the later body replaces the earlier one.
procedure show_it(real val)
{
   printf "V12 second %g\n", val*2;
}
show_it(total_v)

function real twice(real xx) { return 2*xx; }
printf "V12 twice %g\n", twice(base)
function real twice(real xx) { return 3*xx; }   // redefined
printf "V12 thrice %g\n", twice(base)

y :::= { printf "V12 letter y\n" }
y
if total_v > 5 then printf "V12 big %g\n", total_v else printf "V12 small\n"
for ( ii := 1 ; ii <= 2 ; ii += 1 ) { bump; show_it(ii) }
foreach vertex vv where vv.id <= 2 do printf "V12 v %d %.6f\n", vv.id, vv.x
g 2
printf "V12 energy %.10f\n", total_energy
printf "V12 unfinished
