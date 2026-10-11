// 21ac3: definitions without braces on fe/phelanc.fe (autodisplay keeps show from prompting)
autodisplay
view_dodecs := show facet ff where max(ff.body,id==1 or id==2)
view_all := show facet
gen_bunch := transform_expr "abc"
gen_lots := transform_expr "abcdef"
hide_copies := transforms off
show_copies := transforms on
printf "21ac3 start %d %d\n", transforms, transform_count
gen_bunch
printf "21ac3 bunch %d %d\n", transforms, transform_count
gen_lots
printf "21ac3 lots %d %d\n", transforms, transform_count
hide_copies
printf "21ac3 hidden %d %d\n", transforms, transform_count
show_copies
printf "21ac3 shown %d %d\n", transforms, transform_count
view_dodecs
dump "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/transform-definitions/state-dodecs.dmp"
view_all
dump "C:/Users/Henry/Documents/evolver/build-21-gui/r7-task63c-source-fix-neighborhood/transform-definitions/state-all.dmp"
printf "21ac3 done\n"
