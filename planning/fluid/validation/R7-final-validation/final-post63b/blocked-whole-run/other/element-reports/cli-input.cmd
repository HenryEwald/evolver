load "C:/Users/Henry/Documents/evolver/fe/cube.fe"
autodisplay on
list attributes
list attributes
list attributes >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/attributes-built-in-cli.txt"
list procedures
list procedures
list procedures >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/procedures-initial-cli.txt"
define vertex attribute report_scalar real
define edge attribute report_vector real[2]
set vertices report_scalar id/10
procedure report_proc(real arg) { print arg }
report_command := { print 7 }
list attributes
list attributes
list attributes >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/attributes-user-cli.txt"
list procedures
list procedures
list procedures >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/procedures-user-cli.txt"
list vertices
list vertices
list vertices >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-4-cli.txt"
list edges
list edges
list edges >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-5-cli.txt"
list facets
list facets
list facets >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-6-cli.txt"
list bodies
list bodies
list bodies >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-7-cli.txt"
list vertices where id <= 2
list vertices where id <= 2
list vertices where id <= 2 >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-8-cli.txt"
list edges where id < 0
list edges where id < 0
list edges where id < 0 >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-9-cli.txt"
list facet[1]
list facet[1]
list facet[1] >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-10-cli.txt"
list facet[1].edges
list facet[1].edges
list facet[1].edges >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-11-cli.txt"
list vertex[1]
list vertex[1]
list vertex[1] >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-selected-cli.txt"
g 5
list vertices where report_scalar > 0.5
list vertices where report_scalar > 0.5
list vertices where report_scalar > 0.5 >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/elements-evolved-cli.txt"
list attributes
list attributes
list attributes >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/attributes-evolved-cli.txt"
list procedures
list procedures
list procedures >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/element-reports/procedures-evolved-cli.txt"
check
showq
autodisplay off
show
q
q
q
