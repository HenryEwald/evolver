param([int]$Parallel=1,[string]$Tag='serial')
$root='planning/fluid/validation/R7-fixes/task63b'
$oldPath=$env:PATH
$oldScale=$env:QT_SCALE_FACTOR
$oldEvolverPath=$env:EVOLVERPATH
try {
    $base=(Get-Content planning/fluid/validation/R7-final-validation/final/base-path.txt) -join ';'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    $env:QT_SCALE_FACTOR='1'
    $routes=@('runtime-commands','external-io','display-entry','fluid-results')
    & planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel $Parallel -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes $routes -Out "build-21-gui/r7-task63b-$Tag" -Summary "$root/$Tag-summary.txt" *> "$root/$Tag-run.txt"
    $code=$LASTEXITCODE
    "exit=$code" | Set-Content "$root/$Tag-exit.txt"
    exit $code
} finally {
    $env:PATH=$oldPath
    $env:QT_SCALE_FACTOR=$oldScale
    $env:EVOLVERPATH=$oldEvolverPath
}
