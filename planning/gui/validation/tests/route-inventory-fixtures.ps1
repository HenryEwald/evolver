# Fixtures for route-inventory.ps1 (architecture review R1). Runs the real
# checker on the current tree, then on broken copies of gui/main.cpp and the
# route lists, and checks that each defect is reported. Writes only to -Work.
#
# Usage (PowerShell, repository root):
#   powershell -NoProfile -File planning/gui/validation/tests/route-inventory-fixtures.ps1 [-Work build-runner-fixtures/inventory]
param([string]$Work='build-runner-fixtures/inventory')
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
$checker=Join-Path $here '../route-inventory.ps1'
$root=(Resolve-Path (Join-Path $here '../../../..')).Path
New-Item -ItemType Directory -Force $Work | Out-Null
$Work=(Resolve-Path $Work).Path
$main=Get-Content -Raw "$root/gui/main.cpp"
$matrix=Get-Content "$root/planning/gui/validation/regression-routes.txt"
$exceptions=Get-Content "$root/planning/gui/validation/route-exceptions.txt"
$script:failed=0
function Check($ok,$what){ if($ok){"PASS $what"}else{"FAIL $what"; $script:failed++} }
function Inventory($name,[string]$mainText=$main,[string[]]$matrixLines=$matrix,[string[]]$exceptionLines=$exceptions){
    $m="$Work/$name-main.cpp"; $r="$Work/$name-routes.txt"; $e="$Work/$name-exceptions.txt"
    [IO.File]::WriteAllText($m,$mainText); $matrixLines | Set-Content -Encoding ascii $r; $exceptionLines | Set-Content -Encoding ascii $e
    $text=& powershell -NoProfile -File $checker -Quiet -MainSource $m -MatrixFile $r -ExceptionFile $e 2>&1 | Out-String
    [pscustomobject]@{ Text=$text; Exit=$LASTEXITCODE }
}

$clean=Inventory 'clean'
Check ($clean.Exit -eq 0 -and $clean.Text -match '; 0 errors') "the current tree has 0 errors ($(($clean.Text -split "`r?`n" | Select-Object -Last 2) -join ' '))"

# A route whose variable is never tested: its handler never starts.
$noCallback=Inventory 'no-callback' ($main -replace 'if\(!verifyGravityDir\.isEmpty\(\)\)','if(false)')
Check ($noCallback.Exit -eq 1 -and $noCallback.Text -match 'no callback: verifyGravityDir \(--verify-gravity\)') 'a missing handler is reported'

# A quoted name that never sets a route variable.
$unparsed=Inventory 'unparsed' ($main -replace '(int main\(int argc, char \*\*argv\)\r?\n\{)','$1 const char *unused="--verify-ghost";')
Check ($unparsed.Exit -eq 1 -and $unparsed.Text -match 'unparsed: --verify-ghost') 'a quoted name with no parse statement is reported'

# A handler defined nowhere.
$noDefinition=Inventory 'no-definition' ($main -replace 'app\.exit\(verifyGravity\(','app.exit(verifyGravityGone(')
Check ($noDefinition.Exit -eq 1 -and $noDefinition.Text -match 'no definition: verifyGravityGone') 'a handler with no definition is reported'

$detached=Inventory 'detached' ($main.Replace('routes.schedule(', 'removed('))
Check ($detached.Exit -eq 1 -and $detached.Text -match 'missing verification table call: schedule') 'disconnected table dispatch is reported'

$twice=Inventory 'twice' ($main -replace '(int main\(int argc, char \*\*argv\)\r?\n\{)',('$1'+"`n"+'if(option=="--verify-mesh") verifyMeshDir=value;'))
Check ($twice.Exit -eq 1 -and $twice.Text -match 'duplicate CLI registration: mesh') 'a table route that main.cpp also parses is reported'

$pilot=Inventory 'pilot' $main @($matrix | Where-Object { $_.Trim() -ne 'mesh' })
Check ($pilot.Exit -eq 1 -and $pilot.Text -match 'unaccounted: --verify-mesh') 'a table route outside the matrix is reported'

$table=Join-Path $here '../verification-routes.ps1'
$routes=& $table
Check ($routes.mesh.Handler -eq 'verifyMesh' -and !$routes.mesh.Serial -and !$routes.mesh.NoModel) 'mesh uses the default cube'
Check ($routes.selection.Serial -and !$routes.selection.NoModel) 'selection runs alone with the cube'
Check ($routes.'design-start'.NoModel -and !$routes.'design-start'.Serial) 'design-start runs without a model'
$rejected=$false
try { $null=& $table -Table "$Work/missing.inc" } catch { $rejected=$true }
Check $rejected 'a missing table is refused'

$duplicate=Inventory 'duplicate' $main (@($matrix)+'gravity')
Check ($duplicate.Exit -eq 1 -and $duplicate.Text -match 'duplicate matrix entry: gravity') 'a duplicate matrix route is reported'

$unknown=Inventory 'unknown' $main (@($matrix)+'no-such-route')
Check ($unknown.Exit -eq 1 -and $unknown.Text -match 'unknown matrix route: no-such-route') 'an unknown matrix route is reported'

$missing=Inventory 'missing' $main @($matrix | Where-Object { $_.Trim() -ne 'gravity' })
Check ($missing.Exit -eq 1 -and $missing.Text -match 'unaccounted: --verify-gravity') 'a route in neither list is reported'

$both=Inventory 'both' $main (@($matrix)+'layout')
Check ($both.Exit -eq 1 -and $both.Text -match 'both matrix and exception: layout') 'a route in both lists is reported'

$badAlias=Inventory 'bad-alias' $main $matrix (@($exceptions | Where-Object { $_ -notmatch '^mcp-attach ' })+'mcp-attach alias-of:gravity -- wrong target')
Check ($badAlias.Exit -eq 1 -and $badAlias.Text -match 'alias mcp-attach and gravity do not share one parse statement') 'an alias of a different handler is reported'

$badHarness=Inventory 'bad-harness' $main $matrix (@($exceptions | Where-Object { $_ -notmatch '^package ' })+'package harness:packaging/windows/missing.ps1 -- gone')
Check ($badHarness.Exit -eq 1 -and $badHarness.Text -match 'missing harness packaging/windows/missing.ps1') 'a missing harness script is reported'

"RESULT $(if($script:failed){'FAIL'}else{'PASS'})"
if($script:failed){ exit 1 }
