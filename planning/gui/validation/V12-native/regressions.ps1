# V12 regressions: every earlier native GUI route on the V12 build, each into
# planning/gui/validation/V12-<route>, then the shell route.
# Usage (PowerShell, repository root): planning/gui/validation/V12-native/regressions.ps1 [build directory]
param([string]$Build='build-v12-gui')
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$gui="$Build/gui/bin/evolver-gui.exe"
$routes='control','programs','procedures','actions','authoring','expressions','constraints','quantities','models',
        'periodic','simplex','viewport','selection'
foreach($route in $routes) {
    $dir="planning/gui/validation/V12-$route"
    $p=Start-Process -Wait -PassThru -FilePath $gui -ArgumentList '--engine',"$PWD\bin\evolver-engine.exe",
        '--model','fe/cube.fe','--directory','.',"--verify-$route",$dir
    $summary=(Get-Content "$dir/checks.txt" -ErrorAction SilentlyContinue | Select-String -Pattern '^(checks|RESULT)') -join ' '
    "$route exit $($p.ExitCode) $summary"
}
# The shell route takes only its directory.
$p=Start-Process -Wait -PassThru -FilePath $gui -ArgumentList '--verify','planning/gui/validation/V12-shell'
"shell exit $($p.ExitCode)"
