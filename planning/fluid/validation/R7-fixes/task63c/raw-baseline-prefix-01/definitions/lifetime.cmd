temporary_21y := { printf "21y temporary\n"; }
lasting_21y ::= { printf "21y lasting\n"; }
r :::= { printf "21y override\n"; }
temporary_21y
r
load "fe/cube.fe"
lasting_21y
r
