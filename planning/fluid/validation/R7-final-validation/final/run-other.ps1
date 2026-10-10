$final='planning/fluid/validation/R7-final-validation/final'
$oldScale=$env:QT_SCALE_FACTOR
$oldPath=$env:PATH
try {
    $env:QT_SCALE_FACTOR='1'
    $base=(Get-Content "$final/base-path.txt") -join ';'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    $routes=@(Get-Content "$final/other-routes.txt")
    & planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 4 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes $routes -Out build-21-gui/r7-final-other-post63a -Summary "$final/other-summary.txt" *> "$final/other-run.txt"
    $code=$LASTEXITCODE
    "exit=$code" | Set-Content "$final/other-exit.txt"
    exit $code
} finally {
    $env:QT_SCALE_FACTOR=$oldScale
    $env:PATH=$oldPath
}

