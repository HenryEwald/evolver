$ErrorActionPreference = 'Stop'
$taskDirectory = 'planning/fluid/validation/R7-fixes/task63c'
$originalPath = $env:PATH
$originalScale = $env:QT_SCALE_FACTOR
$originalEvolverPath = $env:EVOLVERPATH
try {
    $basePath = ($env:PATH -split ';' | Where-Object { $_ -and $_ -notmatch '(?i)TDM-GCC|C:\\Qt\\|mingw|gcc' }) -join ';'
    $env:PATH = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + $basePath
    $env:QT_SCALE_FACTOR = '1'
    $env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
    git rev-parse HEAD | Set-Content "$taskDirectory/head-before.txt"
    git status --short | Set-Content "$taskDirectory/status-before.txt"
    Get-FileHash build-21-gui/gui/bin/evolver-gui.exe,build-21-gui/gui/bin/evolver-gui-unit.exe,build-native/bin/evolver-engine.exe,build-native/bin/evolver.exe | ConvertTo-Json | Set-Content "$taskDirectory/binaries-before.json"
    & C:/Qt/Tools/mingw1310_64/bin/g++.exe --version | Set-Content "$taskDirectory/gui-compiler.txt"
    & C:/Qt/6.8.3/mingw_64/bin/qmake.exe -query QT_VERSION | Set-Content "$taskDirectory/qt-version.txt"
    & C:/Users/Henry/TDM-GCC-64/bin/gcc.exe --version | Set-Content "$taskDirectory/native-compiler.txt"
    Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion | Format-List | Out-String | Set-Content "$taskDirectory/gpu.txt"
    $serialCommand = '& planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 1 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes display-entry -Out build-21-gui/r7-task63c-baseline-serial-01 -Summary planning/fluid/validation/R7-fixes/task63c/baseline-serial-01-summary.txt'
    $serialCommand | Set-Content "$taskDirectory/baseline-serial-01-command.txt"
    & powershell -NoProfile -ExecutionPolicy Bypass -Command $serialCommand *> "$taskDirectory/baseline-serial-01-run.txt"
    "exit=$LASTEXITCODE" | Set-Content "$taskDirectory/baseline-serial-01-exit.txt"
    Get-Content "$taskDirectory/baseline-serial-01-summary.txt"
    $loadCommand = '& planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 4 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes runtime-commands,geometry-calls,transform-definitions,external-io,display-entry,display-text,display-backend,camera-commands -Out build-21-gui/r7-task63c-baseline-load-01 -Summary planning/fluid/validation/R7-fixes/task63c/baseline-load-01-summary.txt'
    $loadCommand | Set-Content "$taskDirectory/baseline-load-01-command.txt"
    & powershell -NoProfile -ExecutionPolicy Bypass -Command $loadCommand *> "$taskDirectory/baseline-load-01-run.txt"
    "exit=$LASTEXITCODE" | Set-Content "$taskDirectory/baseline-load-01-exit.txt"
    Get-Content "$taskDirectory/baseline-load-01-summary.txt"
} finally {
    $env:PATH = $originalPath
    $env:QT_SCALE_FACTOR = $originalScale
    $env:EVOLVERPATH = $originalEvolverPath
}
