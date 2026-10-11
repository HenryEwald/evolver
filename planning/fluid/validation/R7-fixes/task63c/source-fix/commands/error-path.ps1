$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:QT_SCALE_FACTOR='1'
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$outputFile='build-21-gui/r7-task63c-source-fix-error-output.txt'
if(Test-Path -LiteralPath $outputFile){ throw 'Error-path output must be fresh' }
'Existing regular file: expected checks.open failure' | Set-Content -Encoding ascii $outputFile
$before=(Get-FileHash -Algorithm SHA256 -LiteralPath $outputFile).Hash
$engine=(Resolve-Path -LiteralPath 'build-native/bin/evolver-engine.exe').Path
$argv=@('-qwindowgeometry','1600x960+-4000+-4000','--engine',$engine,'--model','fe/cube.fe','--directory','.','--verify-display-entry',$outputFile)
$clock=[Diagnostics.Stopwatch]::StartNew()
$process=Start-Process -PassThru -WindowStyle Normal -FilePath 'build-21-gui/gui/bin/evolver-gui.exe' -ArgumentList $argv -RedirectStandardOutput "$evidence/error-path-stdout.txt" -RedirectStandardError "$evidence/error-path-stderr.txt"
$handle=$process.Handle
$completed=$process.WaitForExit(60000)
$after=(Get-FileHash -Algorithm SHA256 -LiteralPath $outputFile).Hash
[pscustomobject]@{ ExpectedExit=2; ActualExit=$process.ExitCode; Completed=$completed; Seconds=$clock.Elapsed.TotalSeconds; OutputIsRegularFile=(Get-Item -LiteralPath $outputFile) -is [IO.FileInfo]; BeforeSHA256=$before; AfterSHA256=$after; OutputUnchanged=($before -eq $after); ChecksFileExists=(Test-Path -LiteralPath "$outputFile/checks.txt"); EnginePath=$engine; Arguments=$argv } | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$evidence/error-path-result.json"
if(-not $completed -or $process.ExitCode -ne 2 -or $before -ne $after){ exit 1 }
exit 0
