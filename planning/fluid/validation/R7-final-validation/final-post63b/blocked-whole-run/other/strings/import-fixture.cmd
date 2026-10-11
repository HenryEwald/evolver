a21 := "one" "two"
b21 := SPRINTF "%s:%05.1f", a21, 2.5
c21 := Date_And_Time
if sizeof(c21) == 24 and is_defined(sprintf "%s", "a21") then printf "21h import %s %s\n", b21, DATAFILENAME
print sprintf "21h import %d", sizeof("x"  "yz")
