$ErrorActionPreference = 'Stop'
$taskDirectory = 'planning/fluid/validation/R7-fixes/task63c'
$originalPath = $env:PATH
$originalScale = $env:QT_SCALE_FACTOR
$originalEvolverPath = $env:EVOLVERPATH
try {
    $basePath = ($env:PATH -split ';' | Where-Object { $_ -and $_ -notmatch '(?i)TDM-GCC|C:\\Qt\\|mingw|gcc' }) -join ';'
    $env:PATH = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + $basePath
    $env:QT_SCALE_FACTOR = '1'
    $complement = @(Get-Content planning/fluid/validation/R7-final-validation/final-post63b/other-routes.txt)
    $lastIndex = [array]::IndexOf($complement, 'display-backend')
    if ($lastIndex -lt 0) {
        throw 'Original complement lacks display-backend'
    }
    $prefixRoutes = $complement[0..$lastIndex]
    $prefixRoutes | Set-Content "$taskDirectory/baseline-prefix-01-routes.txt"
    @{ count = $prefixRoutes.Count; parallel = 4; retry = 0; originalPrefixEnd = 'display-backend'; runnerSerialException = 'shell'; requestedScale = 1; expectedDpr = 1.5 } | ConvertTo-Json | Set-Content "$taskDirectory/baseline-prefix-01-context.json"
    $prefixCommand = '& planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 4 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes (Get-Content planning/fluid/validation/R7-fixes/task63c/baseline-prefix-01-routes.txt) -Out build-21-gui/r7-task63c-baseline-prefix-01 -Summary planning/fluid/validation/R7-fixes/task63c/baseline-prefix-01-summary.txt'
    $prefixCommand | Set-Content "$taskDirectory/baseline-prefix-01-command.txt"
    & powershell -NoProfile -ExecutionPolicy Bypass -Command $prefixCommand *> "$taskDirectory/baseline-prefix-01-run.txt"
    "exit=$LASTEXITCODE" | Set-Content "$taskDirectory/baseline-prefix-01-exit.txt"
    Get-Content "$taskDirectory/baseline-prefix-01-summary.txt"
} finally {
    $env:PATH = $originalPath
    $env:QT_SCALE_FACTOR = $originalScale
    $env:EVOLVERPATH = $originalEvolverPath
}
