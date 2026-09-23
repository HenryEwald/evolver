#!/bin/sh
# V11 measured engine rules for procedures, functions, locals, arrays and
# return (D-074).  Each probe runs in a fresh CLI on fe/cube.fe with -p1; the
# probe's program output and error codes are written to engine-rules.txt.
# Usage (Git Bash, repository root): sh planning/gui/validation/V11-native/engine-rules.sh [evolver binary]
E=${1:-bin/evolver.exe}
V=planning/gui/validation/V11-native
T=$(mktemp -d)
OUT=$V/engine-rules.txt
: > "$OUT"
probe() {  # name, then the probe text on stdin
  cat > "$T/$1.cmd"
  {
    echo "===== $1"
    sed 's/^/  | /' "$T/$1.cmd"
    echo "  --- output"
    (cd "$T" && printf 'read "%s.cmd"\nq\nq\n' "$1" | EVOLVERPATH="$OLDPWD/fe" "$OLDPWD/$E" -p1 "$OLDPWD/fe/cube.fe" 2>&1) |
      tr -d '\r' | grep -v -e '^Enter command:' -e '^more>' -e '^[[:space:]]*$' -e '^Enter new datafile' |
      tail -n +3 | sed 's/^/  /'
  } >> "$OUT"
}

probe basic-layout <<'EOF'
procedure pp ( real aa, integer bb ) {  // @author x
  printf "pp %g %g\n", aa, bb;  // @author y
}  // @author x

function real ff ( real xx ) {
  local tt;
  tt := xx * 2;
  return tt + 1;
}

pp(1.5, 2)
pp(2.7, 3.9)
print ff(3)
print tt
EOF
probe brace-next-line <<'EOF'
procedure pq(real aa)
{ print aa; }
pq(2)
EOF
probe procedure-arity <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
pp(1, 2)
EOF
probe procedure-no-args <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
pp()
EOF
probe function-arity <<'EOF'
function real ff ( real xx ) {
  return xx + 1;
}
print ff(1,2)
EOF
probe unknown-procedure <<'EOF'
qq(1)
EOF
probe unknown-function <<'EOF'
print gg(1)
EOF
probe procedure-in-expression <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
print pp(1)
EOF
probe procedure-in-printf-arguments <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
printf "%g\n", pp(1)
EOF
probe function-as-command <<'EOF'
function real ff ( real xx ) {
  return xx + 1;
}
ff(1)
EOF
probe procedure-without-list <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
pp
EOF
probe return-value-in-procedure <<'EOF'
procedure pp ( real aa ) {
  return aa + 1;
}
pp(1)
print 55
EOF
probe function-return-without-value <<'EOF'
function real ff ( real xx ) {
  return;
}
print ff(2)
EOF
probe function-without-return <<'EOF'
function real ff ( real xx ) {
  vq := xx;
}
print ff(2)
print vq
EOF
probe integer-types-do-not-truncate <<'EOF'
procedure pp ( integer bb ) {
  print bb;
}
function integer fi ( real xx ) {
  return xx;
}
pp(3.9)
print fi(2.7)
EOF
probe return-at-top-level <<'EOF'
{ print 1; return; print 2 }
print 68
EOF
probe local-at-top-level <<'EOF'
local aa
aa := 3
print aa
EOF
probe local-out-of-inner-block <<'EOF'
procedure pp ( ) {
  local aa;
  aa := 3;
  {
    local bb;
    bb := aa + 1;
    printf "in %g %g\n", aa, bb;
  };
  print bb;
}
pp()
EOF
probe parameter-shadows-global <<'EOF'
vv := 10
procedure pp ( real vv ) {
  vv := vv + 5;
  printf "param %g\n", vv;
}
pp(1)
print vv
EOF
probe local-scope-starts-at-declaration <<'EOF'
ww := 10
procedure pp ( ) {
  ww := 3;
  local ww;
  ww := 7;
  printf "local %g\n", ww;
}
pp()
print ww
EOF
probe assignment-in-body-creates-global <<'EOF'
procedure pp ( ) {
  gnew := 42;
}
print 1
pp()
print gnew
EOF
probe recursion <<'EOF'
function integer fact ( integer nn ) {
  if nn <= 1 then { return 1 };
  return nn * fact(nn - 1);
}
print fact(6)
EOF
probe argument-evaluation-order <<'EOF'
function real ff ( real xx ) {
  printf "ff %g\n", xx;
  return xx;
}
print ff(1) + ff(2) * ff(3)
EOF
probe duplicate-parameter <<'EOF'
procedure pp ( real aa, real aa ) {
  print aa;
}
EOF
probe local-shadows-parameter <<'EOF'
procedure pp ( real aa ) {
  local aa;
  aa := 5;
  print aa;
}
pp(1)
EOF
probe duplicate-local <<'EOF'
procedure pp ( ) {
  local bb;
  local bb;
}
EOF
probe procedure-named-like-variable <<'EOF'
vv := 1
procedure vv ( ) {
  print 3;
}
EOF
probe function-named-like-math-function <<'EOF'
function real sqrt ( real aa ) {
  return aa;
}
EOF
probe attribute-keyword-parameter <<'EOF'
procedure pp ( real length ) {
  print length;
}
EOF
probe keyword-parameter <<'EOF'
procedure pp ( real base, integer count ) {
  print base;
}
EOF
probe redefinition <<'EOF'
procedure pp ( real aa ) {
  print aa;
}
procedure pp ( real aa ) {
  print aa + 100;
}
pp(1)
EOF
probe macro-called-with-parentheses <<'EOF'
mymac := { print 5 }
mymac()
EOF
probe array-basics <<'EOF'
define arr real[3]
arr[1] := 5
arr[2] += 2
arr[3] := arr[1] * arr[2]
print arr
print arr[3]
EOF
probe array-bound <<'EOF'
define arr real[3]
print arr[4]
EOF
probe array-rvalue-index-count <<'EOF'
define arr real[3]
print arr[1][1]
EOF
probe array-lvalue-index-count <<'EOF'
define vals real[4]
procedure pp ( integer kk ) {
  vals[kk][1] := 2;
}
EOF
probe array-index-zero <<'EOF'
define arr real[3]
print arr[0]
EOF
probe array-integer-truncates <<'EOF'
define mm integer[2][3]
mm[2][3] := 7.9
mm[1][2] := -1.5
print mm
EOF
probe whole-array-assignment <<'EOF'
define arr real[3]
arr := 4
define brr real[3]
brr := arr
brr := 2 * arr
print brr
EOF
probe array-to-scalar <<'EOF'
define arr real[2]
vx := arr
EOF
probe scalar-to-array <<'EOF'
aa2 := 3
define aa2 real[2]
EOF
probe undefined-array <<'EOF'
zz[1] := 3
EOF
probe resize-keeps-values <<'EOF'
define arr real[3]
arr := 1
define arr real[5]
print arr
EOF
probe local-array-constant-size <<'EOF'
procedure pp ( integer nn ) {
  local la;
  define la real[3];
  la[2] := nn * 10;
  printf "la %g\n", la[2];
}
pp(2)
pp(4)
print 12
EOF
probe local-array-parameter-size <<'EOF'
procedure pp ( integer nn ) {
  local la;
  define la real[nn];
  la[1] := nn * 10;
  printf "la %g\n", la[1];
}
pp(2)
print 11
EOF
probe local-array-variable-size <<'EOF'
gsize := 3
procedure pp ( ) {
  local la;
  define la real[gsize];
  la[1] := 5;
  printf "la %g\n", la[1];
}
pp()
print 11
EOF
probe global-array-defined-in-procedure <<'EOF'
procedure pp ( integer nn ) {
  define ga real[nn];
  ga[1] := nn;
}
pp(2)
pp(3)
print ga
EOF
probe runtime-error-in-procedure <<'EOF'
define arr real[2]
procedure put ( integer ii ) {
  print 1;
  arr[ii] := 1;
}

put(3)
print 9
EOF
rm -rf "$T"
echo "wrote $OUT ($(grep -c '^=====' "$OUT") probes)"
