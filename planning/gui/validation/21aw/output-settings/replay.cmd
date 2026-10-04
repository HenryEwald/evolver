load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quiet on
g 3
print total_energy
list vertex where id < 3
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quiet off
g 3
print total_energy
list vertex where id < 3
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quietgo on
g 3
print total_energy
list vertex where id < 3
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quietgo off
g 3
print total_energy
list vertex where id < 3
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
verbose on
g 3
r
g 2
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
verbose off
g 3
r
g 2
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quietload on
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
print total_energy
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
quietload off
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
print total_energy
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
show_all_quantities on
convert_to_quantities
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
show_all_quantities off
convert_to_quantities
Q
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
break_after_warning on
r
g 10
hessian_normal off
{ hessian; print 12345 }
hessian_normal on
print 54321
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
break_after_warning off
r
g 10
hessian_normal off
{ hessian; print 12345 }
hessian_normal on
print 54321
load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay off
r
g 10
hessian_normal off
hessian
hessian_normal on
print warning_messages
eproc := { printf "procedure energy %.17g\n", total_energy }
exec "eproc"
exec sprintf "printf \"built %%.17g\\n\", %s","total_energy*2"
subcommand
print 2+3
q
showq
q
q
