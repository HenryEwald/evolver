permv ::= 7
define scalar real
scalar := 9
define message string
message := "hello"
procedure showvalues() { local first, second, note; first := scalar; second := first + permv; note := "local"; printf "21x values %g %g %s %s\n", first, second, message, note }
showvalues()
load "fe/cube.fe"
printf "21x survived %g\n", permv
