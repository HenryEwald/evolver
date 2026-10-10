$root='planning/fluid/validation/R7-fixes/task63b'
$oldPath=$env:PATH
$oldScale=$env:QT_SCALE_FACTOR
$oldEvolverPath=$env:EVOLVERPATH
try {
    $base=(Get-Content planning/fluid/validation/R7-final-validation/final/base-path.txt) -join ';'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    $env:QT_SCALE_FACTOR='1'
    & ctest --test-dir build-21-gui -R gui-unit -V --output-on-failure *> "$root/gui-unit.txt"
    $unitCode=$LASTEXITCODE
    "exit=$unitCode" | Set-Content "$root/gui-unit-exit.txt"
    $env:PATH='C:/Users/Henry/TDM-GCC-64/bin;'+$base
    $cli=(Resolve-Path build-native/bin/evolver.exe).Path.Replace('\','/')
    & cmake "-DEVOLVER_EXECUTABLE=$cli" -P scripts/smoke.cmake *> "$root/cli-smoke.txt"
    $smokeCode=$LASTEXITCODE
    "exit=$smokeCode" | Set-Content "$root/cli-smoke-exit.txt"
    if($unitCode){exit $unitCode}
    exit $smokeCode
} finally {
    $env:PATH=$oldPath
    $env:QT_SCALE_FACTOR=$oldScale
    $env:EVOLVERPATH=$oldEvolverPath
}
