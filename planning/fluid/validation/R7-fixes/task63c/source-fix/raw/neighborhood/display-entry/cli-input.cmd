autodisplay on
show facets where id <= 2
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-0.txt"
show_expr facets where id > 2
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-1.txt"
show edges where id <= 3
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-2.txt"
show_expr edges where 0
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-3.txt"
show edges
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-4.txt"
show_expr facets
{ foreach facet ff where ff.show do printf "FACET %d\n",ff.id; foreach edge ee where ee.show do printf "EDGE %d\n",ee.id; } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/display-entry/cli-shown-5.txt"
autodisplay off
show_expr facets where id == 1
show
q
q
q
