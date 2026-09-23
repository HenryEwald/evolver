#!/bin/sh
# V12 measured engine rules for program text import: statement boundaries,
# layout, comments, redefinitions and command definitions (D-075).  Each probe
# runs in a fresh CLI on fe/cube.fe with -p1; the probe text, its program
# output and error codes are written to engine-rules.txt.
# Usage (Git Bash, repository root): sh planning/gui/validation/V12-native/engine-rules.sh [evolver binary]
E=${1:-bin/evolver.exe}
V=planning/gui/validation/V12-native
T=$(mktemp -d)
OUT=$V/engine-rules.txt
: > "$OUT"
probe() {  # name, then the probe text on stdin
  cat > "$T/$1.cmd"
  {
    echo "===== $1"
    sed 's/^/  | /' "$T/$1.cmd"
    echo "  --- output"
    (cd "$T" && printf 'read "%s.cmd"\nq\nq\n' "$1" | EVOLVERPATH="$OLDPWD/fe" timeout 60 "$OLDPWD/$E" -p1 "$OLDPWD/fe/cube.fe" 2>&1) |
      tr -d '\r' | grep -v -e '^Enter command:' -e '^more>' -e '^[[:space:]]*$' -e '^Enter new datafile' |
      tail -n +3 | sed 's/^/  /'
  } >> "$OUT"
}

probe redefine-procedure-between <<'EOF'
procedure pp ( real aa ) {
  printf "first %g\n", aa;
}
pp(1)
procedure pp ( real aa ) {
  printf "second %g\n", aa;
}
pp(2)
EOF
probe redefine-procedure-arity <<'EOF'
procedure pp ( real aa ) {
  printf "first %g\n", aa;
}
procedure pp ( real aa, real bb ) {
  printf "second %g %g\n", aa, bb;
}
pp(2, 3)
pp(4)
EOF
probe redefine-function <<'EOF'
function real ff ( real xx ) {
  return xx + 1;
}
print ff(1)
function real ff ( real xx ) {
  return xx * 10;
}
print ff(1)
EOF
probe redefine-procedure-as-function <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
function real pp ( real xx ) {
  return xx;
}
print pp(3)
EOF
probe redefine-call-inside-earlier <<'EOF'
procedure inner ( ) {
  printf "inner one\n";
}
procedure outer ( ) {
  inner();
}
outer()
procedure inner ( ) {
  printf "inner two\n";
}
outer()
EOF
probe command-definition <<'EOF'
mycmd := { printf "mycmd ran %g\n", total_energy > 0 }
mycmd
mycmd; mycmd
mycmd := { printf "mycmd redefined\n" }
mycmd
EOF
probe command-definition-multiline <<'EOF'
mycmd := {
  printf "line one\n";
  printf "line two\n"
}
mycmd
EOF
probe command-in-procedure <<'EOF'
mycmd := { printf "from macro\n" }
procedure pp ( ) {
  mycmd;
}
pp()
EOF
probe command-as-variable <<'EOF'
mycmd := { printf "x\n" }
mycmd := 5
print mycmd
EOF
probe variable-then-command <<'EOF'
myv := 5
myv := { printf "x\n" }
myv
EOF
probe letter-redefinition <<'EOF'
gg := 0
y :::= { printf "letter y redefined\n" }
y
'y'
EOF
probe letter-redefinition-g <<'EOF'
g :::= { printf "g redefined\n" }
g
g 2
EOF
probe top-level-semicolons <<'EOF'
aa := 1; bb := 2; printf "semis %g %g\n", aa, bb
EOF
probe continuation-operator <<'EOF'
aa := 1 +
  2
printf "cont %g\n", aa
EOF
probe continuation-comma <<'EOF'
printf "comma %g %g\n",
  1, 2
EOF
probe header-next-line-toplevel <<'EOF'
procedure pp ( real aa )
{
  printf "brace next %g\n", aa;
}
pp(1)
EOF
probe while-body-next-line <<'EOF'
kk := 0
while kk < 2 do
  kk := kk + 1
printf "while next %g\n", kk
EOF
probe if-then-next-line <<'EOF'
kk := 1
if kk == 1 then
  printf "then next\n"
EOF
probe for-body-next-line-toplevel <<'EOF'
for ( kk := 0 ; kk < 2 ; kk += 1 )
  printf "for next %g\n", kk
EOF
probe block-comment-inside <<'EOF'
aa := /* inline */ 3
{ printf "a %g\n", aa; /* between */ printf "b\n" } // trailing
/* whole
   lines */
printf "after\n"
EOF
probe hash-comment <<'EOF'
# this is a hash line
printf "after hash\n"
EOF
probe case-keywords <<'EOF'
PRINTF "upper printf\n"
Print 3
IF 1 THEN printf "upper if\n"
EOF
probe case-variables <<'EOF'
Abc := 1
print abc
EOF
probe empty-statement-in-block <<'EOF'
{ ; printf "empty first\n"; ; }
EOF
probe block-last-without-semicolon <<'EOF'
{ printf "a\n"; printf "b\n" }
{
  printf "c\n"
  printf "d\n"
}
EOF
probe abort-command <<'EOF'
printf "before abort\n"
abort
printf "after abort\n"
EOF
probe line-splice <<'EOF'
aa := 1 + \
  2
printf "splice %g\n", aa
EOF
probe else-next-line-in-braces <<'EOF'
kk := 1
{ if kk == 2 then printf "yes\n"
  else printf "no\n" }
EOF
probe redefine-operator-multiletter <<'EOF'
mycmd :::= { printf "triple colon multi\n" }
mycmd
EOF
probe single-letter-colon-equals <<'EOF'
y := { printf "single := \n" }
y
EOF
probe undefined-bare-name <<'EOF'
nosuchcmd
printf "after\n"
EOF
probe command-before-definition-in-procedure <<'EOF'
procedure pp ( ) {
  latecmd;
}
latecmd := { printf "late\n" }
pp()
EOF
probe command-body-local <<'EOF'
mycmd := { local tt; tt := 4; printf "tt %g\n", tt }
mycmd
print tt
EOF
probe letter-then-action-word <<'EOF'
g :::= { printf "g redefined\n" }
go 1
'g' 1
printf "energy %.6f\n", total_energy
EOF
probe command-called-with-args <<'EOF'
mycmd := { printf "x\n" }
mycmd 3
printf "after\n"
EOF
probe bare-variable <<'EOF'
acc := 3
acc
printf "after\n"
EOF
probe bare-internal <<'EOF'
total_energy
printf "after\n"
EOF
probe datafile-command <<'EOF'
gogo 0
printf "after gogo\n"
EOF
probe case-command-name <<'EOF'
MyCmd := { printf "case\n" }
mycmd
EOF
probe string-open-at-end <<'EOF'
printf "V12 before\n"
printf "V12 unfinished
EOF
probe for-brace-next-line <<'EOF'
for ( kk := 0 ; kk < 2 ; kk += 1 )
{ printf "for brace next %g\n", kk }
EOF
probe if-without-then <<'EOF'
kk := 1
if kk == 1 printf "no then\n"
EOF
probe else-after-simple-command-next-line <<'EOF'
kk := 1
if kk == 2 then printf "yes\n"
else printf "no\n"
EOF
probe prototype-then-definition <<'EOF'
procedure proto_p(real aa);
procedure proto_p(real aa) { printf "proto %g\n", aa; }
proto_p(4)
EOF
probe prototype-without-semicolon <<'EOF'
procedure proto_p(real aa)
procedure proto_p(real aa) { printf "proto %g\n", aa; }
proto_p(4)
EOF
probe string-across-lines <<'EOF'
printf "V12 two
lines\n"
EOF
