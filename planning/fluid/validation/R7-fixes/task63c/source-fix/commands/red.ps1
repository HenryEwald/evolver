$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:QT_SCALE_FACTOR='1'
& 'C:\Qt\Tools\mingw1310_64\bin\g++.exe' --version *> "$evidence/red-toolchain.txt"
& 'C:\Qt\6.8.3\mingw_64\bin\qmake.exe' -query QT_VERSION >> "$evidence/red-toolchain.txt"
& cmake --build build-21-gui --parallel 2 *> "$evidence/red-build-gui.txt"
$buildExit=$LASTEXITCODE
$buildExit | Set-Content -Encoding ascii "$evidence/red-build-gui-exit.txt"
if($buildExit -ne 0){ exit $buildExit }
Get-FileHash -Algorithm SHA256 -LiteralPath 'build-21-gui/gui/bin/evolver-gui.exe' | ConvertTo-Json | Set-Content -Encoding utf8 "$evidence/red-gui-hash.json"
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes display-entry -Out build-21-gui/r7-task63c-source-fix-red -Parallel 1 -Retry 0 -Summary "$evidence/red-summary.txt" *> "$evidence/red-run.txt"
$routeExit=$LASTEXITCODE
$routeExit | Set-Content -Encoding ascii "$evidence/red-exit.txt"
exit $routeExit
