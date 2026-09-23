// V12 opaque fixture for fe/cube.fe: valid built-in syntax the blocks do not
// model yet.  Each such command must import as a block kept exactly as
// written, labelled with the coverage row and continuation card that own
// it, and run unchanged.  Nothing here writes files or starts processes.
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
