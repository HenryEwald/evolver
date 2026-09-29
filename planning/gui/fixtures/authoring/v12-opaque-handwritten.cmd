// V12 fixture for fe/cube.fe: exec and errprintf remain kept text. 21y
// types the prototype; 21x typed the permanent assignment, scalar define and local list.
// Nothing here writes files or starts processes.
keep_me ::= 7
define scalar_v real
scalar_v := 4
exec "printf \"V12 exec %g\\n\", keep_me"
procedure proto_p(real aa);
procedure proto_p(real aa) { printf "V12 proto %g\n", aa; }
proto_p(scalar_v)
errprintf "V12 errprintf %g\n", scalar_v
local aa, bb
printf "V12 opaque done %g %g\n", keep_me, scalar_v
