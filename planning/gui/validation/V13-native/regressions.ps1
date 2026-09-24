# V13 regressions: every earlier native GUI route on the V13 build and the V13
# engine (src/bridge.c and src/iterate.c changed), each into
# planning/gui/validation/V13-<route>, then the workflow route (no model, it
# asserts the startup prompt) and the shell route.
# Usage (PowerShell, repository root): planning/gui/validation/V13-native/regressions.ps1 [build directory]
param([string]$Build='build-v13-gui')
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$gui="$Build/gui/bin/evolver-gui.exe"
$routes='bridge','state','geometry','viewport','actions','selection','evolution','mesh','model','analysis','display',
        'source','files','checkpoints','authoring','expressions','constraints','quantities','models','periodic',
        'simplex','programs','control','procedures','roundtrip'
foreach($route in $routes) {
    $dir="planning/gui/validation/V13-$route"
    $p=Start-Process -Wait -PassThru -FilePath $gui -ArgumentList '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.',"--verify-$route",$dir
    $summary=(Get-Content "$dir/checks.txt" -ErrorAction SilentlyContinue | Select-String -Pattern '^(checks|RESULT)') -join ' '
    $fails=(Get-Content "$dir/checks.txt" -ErrorAction SilentlyContinue | Select-String -Pattern '^FAIL').Count
    "$route exit $($p.ExitCode) fails $fails $summary"
}
$dir='planning/gui/validation/V13-workflow'
$p=Start-Process -Wait -PassThru -FilePath $gui -ArgumentList '--engine',"$PWD\bin\evolver-engine.exe",'--directory','.','--verify-workflow',$dir
"workflow exit $($p.ExitCode)"
# The shell route takes only its directory.
$p=Start-Process -Wait -PassThru -FilePath $gui -ArgumentList '--verify','planning/gui/validation/V13-shell'
"shell exit $($p.ExitCode)"
