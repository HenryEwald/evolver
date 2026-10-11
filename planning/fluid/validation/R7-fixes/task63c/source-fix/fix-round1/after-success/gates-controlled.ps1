param([ValidateSet('serial','neighborhood','owners')][string]$Phase)
$global:LASTEXITCODE=75
$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix/fix-round1/after-success'
$env:QT_SCALE_FACTOR='1'
$routes=switch($Phase){
    'serial' { @('display-entry') }
    'neighborhood' { @('runtime-commands','geometry-calls','transform-definitions','external-io','display-entry','display-text','display-backend','camera-commands') }
    'owners' { @('session','session-files') }
}
$parallel=if($Phase -eq 'neighborhood'){4}else{1}
$global:LASTEXITCODE=0
& 'C:\Users\Henry\Documents\evolver\planning\fluid\validation\R7-fixes\task63c\source-fix\fix-round1\controls\runner-success.ps1' -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes $routes -Out "build-21-gui/r7-task63c-source-fix-$Phase" -Parallel $parallel -Retry 0 -Summary "$evidence/$Phase-summary.txt" *> "$evidence/$Phase-run.txt"
exit $LASTEXITCODE
