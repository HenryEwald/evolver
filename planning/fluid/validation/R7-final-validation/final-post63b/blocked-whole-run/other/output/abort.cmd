print "21z before abort"
procedure stop_21z() {
    print "21z in procedure";
    abort;
    print "21z not printed";
}
stop_21z()
print "21z not reached"
late_21z := 1
