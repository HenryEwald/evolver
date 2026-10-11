$ErrorActionPreference = 'Stop'
$taskDirectory = 'planning/fluid/validation/R7-fixes/task63c'
$outputDirectory = 'build-21-gui/r7-task63c-free-write-01'
$originalPath = $env:PATH
$originalScale = $env:QT_SCALE_FACTOR
$originalEvolverPath = $env:EVOLVERPATH
try {
    $basePath = ($env:PATH -split ';' | Where-Object { $_ -and $_ -notmatch '(?i)TDM-GCC|C:\\Qt\\|mingw|gcc' }) -join ';'
    $env:PATH = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + $basePath
    $env:QT_SCALE_FACTOR = '1'
    $env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
    New-Item -ItemType Directory -Path $outputDirectory | Out-Null
    $arguments = @('-nx','-batch','-x',"$taskDirectory/free-write.gdb",'--args','build-21-gui/gui/bin/evolver-gui.exe','-qwindowgeometry','1600x960+-4000+-4000','--engine',"$PWD/build-native/bin/evolver-engine.exe",'--model','fe/cube.fe','--directory','.', '--verify-display-entry',$outputDirectory)
    $arguments -join ' ' | Set-Content "$taskDirectory/free-write-01-command.txt"
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $debugger = Start-Process -FilePath 'C:/Qt/Tools/mingw1310_64/bin/gdb.exe' -ArgumentList $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$taskDirectory/free-write-01-stdout.txt" -RedirectStandardError "$taskDirectory/free-write-01-stderr.txt"
    $debuggerHandle = $debugger.Handle
    $inferior = $null
    $forcedTermination = $false
    while (-not $debugger.HasExited) {
        if (-not $inferior) {
            $candidate = Get-CimInstance Win32_Process -Filter "Name='evolver-gui.exe'" | Where-Object { $_.CommandLine -like "*$outputDirectory*" }
            if ($candidate) {
                $inferior = Get-Process -Id $candidate.ProcessId
                $inferiorHandle = $inferior.Handle
                "pid=$($inferior.Id) retainedHandle=$inferiorHandle" | Set-Content "$taskDirectory/free-write-01-inferior.txt"
            }
        }
        if ($clock.Elapsed.TotalSeconds -ge 180) {
            $forcedTermination = $true
            if ($inferior -and -not $inferior.HasExited) {
                $inferior.Kill()
                $inferior.WaitForExit()
            }
            if (-not $debugger.WaitForExit(5000)) {
                $debugger.Kill()
            }
            break
        }
        Start-Sleep -Milliseconds 100
    }
    $debugger.WaitForExit()
    "debuggerExit=$($debugger.ExitCode) retainedHandle=$debuggerHandle forcedTermination=$forcedTermination elapsedSeconds=$($clock.Elapsed.TotalSeconds)" | Set-Content "$taskDirectory/free-write-01-exit.txt"
    if ($inferior) {
        $inferior.WaitForExit()
        "inferiorExit=$($inferior.ExitCode) forcedTermination=$forcedTermination" | Add-Content "$taskDirectory/free-write-01-inferior.txt"
    }
} finally {
    $env:PATH = $originalPath
    $env:QT_SCALE_FACTOR = $originalScale
    $env:EVOLVERPATH = $originalEvolverPath
}
