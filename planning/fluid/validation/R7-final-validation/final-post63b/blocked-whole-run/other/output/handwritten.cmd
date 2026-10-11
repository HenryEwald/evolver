// 21z output and flow fixture: every file goes to C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU
procedure report_21z(real vv) {
    printf "21z report %g\n", vv;
    errprintf "21z warning %g\n", vv * 2;
}
report_21z(3)
print "21z plain"
printf "21z total %d\n", 7
errprintf "21z error line\n"
errprintf"21z no space\n"
print eprint 5
ee_21z := eprint 6
printf "21z sum %g\n", sum(body, eprint 1)
print "21z appended" >> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/append.txt"
print "21z appended again" >> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/append.txt"
printf "21z first %d\n", 1 >>> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/over.txt"
printf "21z second %d\n", 2 >>> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/over.txt"
name_21z := "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/named.txt"
printf "21z named\n" >> name_21z
print "21z by sprintf" >> sprintf "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/n%d.txt", 21
binary_printf "%d%ld%lf%s", 65, 66, 1.5, "ok" >>> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/binary.bin"
print "21z piped" | "sort > C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/pipe.txt"
errprintf "21z stderr only\n" >> "C:/Users/Henry/AppData/Local/Temp/evolver-gui-SCYrVU/errfile.txt"
if ee_21z > 100 then { errprintf "21z never\n"; abort }
print "21z end"
