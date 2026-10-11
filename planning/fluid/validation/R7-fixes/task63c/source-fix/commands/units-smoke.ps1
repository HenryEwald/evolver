$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$systemPath=$env:PATH
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$systemPath
& ctest --test-dir build-21-gui -R gui-unit -V --output-on-failure *> "$evidence/gui-units.txt"
$unitExit=$LASTEXITCODE
$unitExit | Set-Content -Encoding ascii "$evidence/gui-units-exit.txt"
if($unitExit -ne 0){ exit $unitExit }
$env:PATH='C:\Users\Henry\TDM-GCC-64\bin;'+$systemPath
& cmake '-DEVOLVER_EXECUTABLE=C:/Users/Henry/Documents/evolver/build-native/bin/evolver.exe' -P scripts/smoke.cmake *> "$evidence/native-smoke.txt"
$smokeExit=$LASTEXITCODE
$smokeExit | Set-Content -Encoding ascii "$evidence/native-smoke-exit.txt"
exit $smokeExit
