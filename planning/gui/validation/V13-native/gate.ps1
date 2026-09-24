# V13 native gate: the --verify-integration route, run N times in a row on the
# V13 build and engine. Each run rewrites planning/gui/validation/V13-native;
# one summary line per run goes to gate-runs.txt.
# EVOLVER_PRE_V13_ENGINE may name a copy of the engine built before V13
# (bin/evolver-engine.exe at commit 945a047) for the measured Stop comparison.
# Usage (PowerShell, repository root): planning/gui/validation/V13-native/gate.ps1 [runs] [build directory]
param([int]$Runs=5,[string]$Build='build-v13-gui')
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$dir='planning/gui/validation/V13-native'
$summary=@()
for($i=1;$i -le $Runs;$i++) {
    $p=Start-Process -Wait -PassThru -FilePath "$Build/gui/bin/evolver-gui.exe" -ArgumentList '--engine',
        "$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.','--verify-integration',$dir
    $lines=Get-Content "$dir/checks.txt"
    $pass=($lines | Select-String -Pattern '^PASS').Count
    $fail=($lines | Select-String -Pattern '^FAIL').Count
    $result=($lines | Select-String -Pattern '^RESULT').Line
    $summary+="run $i exit $($p.ExitCode) pass $pass fail $fail $result"
}
$summary | Set-Content "$dir/gate-runs.txt"
$summary
