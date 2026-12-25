# Read-only inventory of GUI verification routes (architecture review R1).
#
# Reconciles, by route name:
#   declared   main.cpp literals and verificationroutes.inc entries
#   parsed     legacy comparison or shared table lookup
#   callback   legacy timer or table handler
#   source     the handler is defined in a .cpp listed in a gui CMakeLists.txt
#   runner     regressions.ps1 serial names and special argument cases
#   matrix     regression-routes.txt (shell = plain --verify)
#   exceptions route-exceptions.txt: names deliberately outside the matrix,
#              with the gate that runs them and the reason
#
# Every declared name must be in exactly one of matrix and exceptions. The
# script prints one canonical total and exits 1 on any error. It writes
# nothing. Run from the repository root:
#   powershell -NoProfile -File planning/gui/validation/route-inventory.ps1 [-Quiet]
# -MainSource, -MatrixFile and -ExceptionFile replace the inputs; tests/route-inventory-fixtures.ps1
# uses them with deliberately broken copies.
param([switch]$Quiet,[string]$MainSource,[string]$MatrixFile,[string]$ExceptionFile)
$ErrorActionPreference='Stop'
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
$root=(Resolve-Path (Join-Path $here '../../..')).Path
if(-not $MainSource){ $MainSource=Join-Path $root 'gui/main.cpp' }
if(-not $MatrixFile){ $MatrixFile=Join-Path $here 'regression-routes.txt' }
if(-not $ExceptionFile){ $ExceptionFile=Join-Path $here 'route-exceptions.txt' }
$main=Get-Content -Raw $MainSource
$errors=[Collections.Generic.List[string]]::new()
function Fail($text){ $errors.Add($text) }

# Declared names. "--verify" alone is the shell route.
$declared=[ordered]@{}
foreach($m in [regex]::Matches($main,'"--verify(-[a-z0-9-]+)?"')){
    $name=if($m.Groups[1].Success){$m.Groups[1].Value.Substring(1)}else{'shell'}
    $declared[$name]=$true
}

# Parsed names and the variable each one sets. A statement compares one or
# more names (aliases) and then assigns a variable, either directly after the
# condition or as the first statement of a braced block.
$assign=@{}
$aliases=@{}
$parsePattern='(?:option|args\[i\]|QString::fromLocal8Bit\(argv\[i\]\))\s*==\s*"--verify(-[a-z0-9-]+)?"'
$mainLines=$main -split "`n"
for($i=0; $i -lt $mainLines.Count; $i++){
    $line=$mainLines[$i]
    $names=@([regex]::Matches($line,$parsePattern) | ForEach-Object {
        if($_.Groups[1].Success){$_.Groups[1].Value.Substring(1)}else{'shell'} })
    if(-not $names){ continue }
    $set=[regex]::Match($line,'(?:\)\s*\{?\s*|\{\s*)(verify\w+|verification)\s*=')
    # The early scan assigns on the line after its condition.
    if(-not $set.Success -and $line.TrimEnd().EndsWith('{') -and $i+1 -lt $mainLines.Count){
        $set=[regex]::Match($mainLines[$i+1],'^\s*(verify\w+)\s*=')
    }
    if($set.Success){
        foreach($n in $names){ $assign[$n]=$set.Groups[1].Value }
        if($names.Count -gt 1){ foreach($n in $names){ $aliases[$n]=$names } }
    }
}
# The private-settings list and the shell route compare names without
# setting a variable; they are parsed but dispatched elsewhere.
$assign['shell']='verifyShell'

$catalog=& "$here/verification-routes.ps1"
foreach($method in 'parse','schedule'){
    if($main -notmatch ("\broutes\."+$method+'\(')){ Fail "missing verification table call: $method" }
}
$handlers=@{}
foreach($name in $catalog.Keys){
    # Main may name a table route without registering it: it scans for the
    # routes that need a unit pixel ratio before the application starts.
    if($assign.ContainsKey($name)){ Fail "duplicate CLI registration: $name" }
    $declared[$name]=$true
    $handlers[$name]=$catalog[$name].Handler
}
foreach($name in $declared.Keys){
    if($catalog.ContainsKey($name)){ continue }
    if(-not $assign.ContainsKey($name)){ Fail "unparsed: --verify-$name is quoted in main.cpp but never sets a route variable"; continue }
    $var=$assign[$name]
    if($name -eq 'shell'){ $handlers[$name]='verifyShell'; continue }
    # Any test of the variable that leads, within its statement, to app.exit.
    $call=[regex]::Matches($main,'!\s*'+[regex]::Escape($var)+'\.isEmpty\(\)\)\s*QTimer::singleShot\([^\n]*\n?[^\n]*?app\.exit\(([\w:]+)\(') |
        Select-Object -First 1
    if(-not $call){
        # crash-capture and hang-capture are driven by a PowerShell harness
        # that the runner starts; the GUI only sets a property for it.
        $script=Join-Path $root "gui/tests/verify_$($name -replace '-','_').ps1"
        if(Test-Path $script){ $handlers[$name]=$null; continue }
        Fail "no callback: $var (--verify-$name) never starts a handler"; continue
    }
    $handlers[$name]=$call.Groups[1].Value -replace '^Assist::',''
}

# Handler sources must be compiled: the build does not glob.
$cmake=(Get-ChildItem -Recurse -Filter CMakeLists.txt (Join-Path $root 'gui') |
    Where-Object { $_.FullName -notmatch '\\third_party\\' } | ForEach-Object { Get-Content -Raw $_.FullName }) -join "`n"
if($cmake -notmatch '\bverificationroutes\.cpp\b'){ Fail 'not compiled: verificationroutes.cpp' }
$sources=Get-ChildItem -Recurse -Include *.cpp (Join-Path $root 'gui') |
    Where-Object { $_.FullName -notmatch '\\(third_party|tests)\\' -and $_.Name -ne 'main.cpp' }
$definedIn=@{}
foreach($f in $sources){
    $text=Get-Content -Raw $f.FullName
    foreach($m in [regex]::Matches($text,'(?m)^int\s+(?:Assist::)?(verify\w+)\s*\(')){ $definedIn[$m.Groups[1].Value]=$f }
    foreach($m in [regex]::Matches($text,'(?m)^namespace\s+Assist\s*\{[\s\S]*?^int\s+(verify\w+)\s*\(')){ $definedIn[$m.Groups[1].Value]=$f }
}
foreach($name in $handlers.Keys){
    $h=$handlers[$name]
    if(-not $h){ continue }
    if(-not $definedIn.ContainsKey($h)){ Fail "no definition: $h for --verify-$name"; continue }
    $rel=$definedIn[$h].FullName.Substring((Join-Path $root 'gui').Length+1) -replace '\\','/'
    $base=Split-Path -Leaf $rel
    if($cmake -notmatch [regex]::Escape($rel) -and $cmake -notmatch ('(?<![\w/])'+[regex]::Escape($base))){
        Fail "not compiled: $rel (handler $h for --verify-$name) is not listed in a CMakeLists.txt"
    }
}

# Matrix.
$matrixLines=@(Get-Content $MatrixFile | ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') })
$matrix=[ordered]@{}
foreach($r in $matrixLines){
    if($matrix.Contains($r)){ Fail "duplicate matrix entry: $r" } else { $matrix[$r]=$true }
    if(-not $declared.Contains($r)){ Fail "unknown matrix route: $r has no --verify-$r in main.cpp" }
}

# Exceptions: <name> <kind> <gate> -- <reason>
$exceptions=[ordered]@{}

foreach($line in Get-Content $exceptionFile){
    $t=$line.Trim(); if(-not $t -or $t.StartsWith('#')){ continue }
    $m=[regex]::Match($t,'^(\S+)\s+(alias-of:\S+|child-of:\S+|harness:\S+|failure-harness:\S+)\s+--\s+(.+)$')
    if(-not $m.Success){ Fail "malformed exception: $t"; continue }
    $name=$m.Groups[1].Value; $kind=$m.Groups[2].Value
    if($exceptions.Contains($name)){ Fail "duplicate exception: $name" }
    $exceptions[$name]=$kind
    if(-not $declared.Contains($name)){ Fail "unknown exception route: $name" }
    if($matrix.Contains($name)){ Fail "both matrix and exception: $name" }
    $target=$kind.Substring($kind.IndexOf(':')+1)
    if($kind -like 'alias-of:*'){
        if(-not $matrix.Contains($target)){ Fail "alias $name points at $target, which is not a matrix route" }
        elseif(-not ($aliases[$name] -contains $target)){ Fail "alias $name and $target do not share one parse statement" }
    } elseif($kind -like 'child-of:*'){
        foreach($parent in $target -split ','){
            if(-not $matrix.Contains($parent)){ Fail "child $name names parent $parent, which is not a matrix route" }
        }
    } else {
        if(-not (Test-Path (Join-Path $root $target))){ Fail "exception $name names missing harness $target" }
    }
}
foreach($name in $declared.Keys){
    if(-not $matrix.Contains($name) -and -not $exceptions.Contains($name)){
        Fail "unaccounted: --verify-$name is neither in regression-routes.txt nor route-exceptions.txt"
    }
}

# Runner: serial names and special argument cases must be real routes.
$runner=Get-Content -Raw (Join-Path $here 'regressions.ps1')
$serialNames=[regex]::Matches(($runner -split "`n" | Where-Object { $_ -match '^\s*\$serial\s*\+?=' }) -join "`n","'([a-z0-9-]+)'") |
    ForEach-Object { $_.Groups[1].Value }
$serialNames=@($serialNames)+@($catalog.Keys | Where-Object { $catalog[$_].Serial })
$serialSeen=@{}
foreach($s in $serialNames){
    if(-not $declared.Contains($s)){ Fail "runner serial names unknown route $s" }
    if($serialSeen[$s]){ Fail "runner serial lists $s twice" }
    $serialSeen[$s]=$true
}
$cases=[regex]::Matches($runner,"(?m)^\s*'([a-z0-9-]+)'\s*\{") | ForEach-Object { $_.Groups[1].Value }
foreach($c in $cases){ if(-not $declared.Contains($c)){ Fail "runner argument case names unknown route $c" } }

$aliasCount=@($exceptions.Values | Where-Object { $_ -like 'alias-of:*' }).Count
$childCount=@($exceptions.Values | Where-Object { $_ -like 'child-of:*' }).Count
$harnessCount=$exceptions.Count-$aliasCount-$childCount
if(-not $Quiet){
    foreach($name in $exceptions.Keys){ "EXCEPTION $name $($exceptions[$name])" }
    "SERIAL $(@($serialNames | Where-Object { $matrix.Contains($_) }).Count) of $($matrix.Count) matrix routes; serial-only outside matrix: $(@($serialNames | Where-Object { -not $matrix.Contains($_) }) -join ',')"
}
foreach($e in $errors){ "ERROR $e" }
"ROUTES $($declared.Count) declared = $($matrix.Count) matrix + $aliasCount alias + $childCount child + $harnessCount separate harness; $($errors.Count) errors"
if($errors.Count){ exit 1 }
