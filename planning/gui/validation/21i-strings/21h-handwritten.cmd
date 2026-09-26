// 21h handwritten reference
s21 := "hello, \"you\""
f21 := "<%g>"
m21 := SPRINTF "%s-%d-%5.2f|%g",s21,42,3.14159,1e-3
j21 := "a" "b"   "cd"
gs21 := sprintf f21, 2.5
d21 := DataFileName
n21 := sprintf "%d|%d", sizeof(DATE_AND_TIME), is_defined(sprintf "s%d", 21)
w21 := warning_messages
printf "21h %s|%s|%s|%s|%s|%d|%d\n", s21, m21, j21, gs21, n21, sizeof(m21), sizeof(d21) > 0
print sprintf "21h print %s %d", j21, sizeof(w21) >= 0
