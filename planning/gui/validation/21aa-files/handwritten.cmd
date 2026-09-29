// 21aa files, dynamic commands and action blocks: every file goes to C:/Users/Henry/AppData/Local/Temp/evolver-gui-qaNZFP
chdir "C:/Users/Henry/AppData/Local/Temp/evolver-gui-qaNZFP"
read "inner.cmd"
name_21aa := "inner.cmd"
read name_21aa
read sprintf "%s.cmd", "inner"
dump "fixture.dmp"
dump sprintf "fixture%d.dmp", 2
logfile "log.txt"
print "21aa logged"
logfile off
system "echo 21aa system> system.txt"
exec "print 2100"
exec sprintf "print %d", 2101
vv_21aa := `ww_21aa := 7; print "21aa backquote"`, ww_21aa*2
print vv_21aa
list topinfo >> "topinfo.txt"
list bottominfo >>> "bottominfo.txt"
dodump_21aa := { print "21aa piped"; list procedures }
dodump_21aa | "sort > pipe.txt"
{ print "21aa block" } >> "block.txt"
exec "print 2102" >> "exec.txt"
postscript "picture.eps"
ooglfile "picture"
binary_off_file "picture.boff"
P
6
menu.off
P
4
menu.tri
'P'
3
n
y
i
menups
subcommand
print "21aa sub"
q
addload "two.fe"
print vertex_count
chdir "C:/Users/Henry/Documents/Research/evolver"
print "21aa end"
