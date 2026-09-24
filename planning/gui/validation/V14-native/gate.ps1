# V14 native gate: the --verify-acceptance route, run N times in a row on the
# V14 build and the current engine. Each run rewrites
# planning/gui/validation/V14-native; one summary line per run goes to
# gate-runs.txt. The window starts minimized (-WindowStyle Minimized) so the
# runs do not take the screen; this route needs no exposed window.
# Usage (PowerShell, repository root): planning/gui/validation/V14-native/gate.ps1 [runs] [build directory]
param([int]$Runs=5,[string]$Build='build-v14-gui')
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$dir='planning/gui/validation/V14-native'
$summary=@()
for($i=1;$i -le $Runs;$i++) {
    $p=Start-Process -Wait -PassThru -WindowStyle Minimized -FilePath "$Build/gui/bin/evolver-gui.exe" -ArgumentList '--engine',
        "$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.','--verify-acceptance',$dir
    $lines=Get-Content "$dir/checks.txt"
    $pass=($lines | Select-String -Pattern '^PASS').Count
    $fail=($lines | Select-String -Pattern '^FAIL').Count
    $result=($lines | Select-String -Pattern '^RESULT').Line
    $summary+="run $i exit $($p.ExitCode) pass $pass fail $fail $result"
}
$summary | Set-Content "$dir/gate-runs.txt"
$summary
