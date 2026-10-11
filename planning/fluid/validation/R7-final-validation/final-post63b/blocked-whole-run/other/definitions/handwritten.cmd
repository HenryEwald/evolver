procedure report_21y(integer nn);
function real adjust_21y(real xx);
procedure report_21y(integer nn) { printf "21y procedure %d\n", nn; }
function real adjust_21y(real xx) { return xx + 1; }
report_21y(2)
printf "21y function %.15g\n", adjust_21y(2)
ordinary_21y := { printf "21y ordinary\n"; }
lasting_21y ::= { printf "21y lasting\n"; }
ordinary_21y
lasting_21y
load "fe/cube.fe"
lasting_21y
