param([string]$Attempt = '02', [string]$GdbScript = 'detector.gdb')
$ErrorActionPreference = 'Stop'
$taskDirectory = 'planning/fluid/validation/R7-fixes/task63c'
$outputDirectory = "build-21-gui/r7-task63c-gdb-serial-$Attempt"
$originalPath = $env:PATH
$originalScale = $env:QT_SCALE_FACTOR
$originalEvolverPath = $env:EVOLVERPATH
try {
    $basePath = ($env:PATH -split ';' | Where-Object { $_ -and $_ -notmatch '(?i)TDM-GCC|C:\\Qt\\|mingw|gcc' }) -join ';'
    $env:PATH = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + $basePath
    $env:QT_SCALE_FACTOR = '1'
    $env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
    New-Item -ItemType Directory -Path $outputDirectory | Out-Null
    $arguments = @('-nx','-batch','-x',"$taskDirectory/$GdbScript",'--args','build-21-gui/gui/bin/evolver-gui.exe','-qwindowgeometry','1600x960+-4000+-4000','--engine',"$PWD/build-native/bin/evolver-engine.exe",'--model','fe/cube.fe','--directory','.', '--verify-display-entry',$outputDirectory)
    $arguments -join ' ' | Set-Content "$taskDirectory/gdb-serial-$Attempt-command.txt"
    $debugger = Start-Process -FilePath 'C:/Qt/Tools/mingw1310_64/bin/gdb.exe' -ArgumentList $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$taskDirectory/gdb-serial-$Attempt-stdout.txt" -RedirectStandardError "$taskDirectory/gdb-serial-$Attempt-stderr.txt"
    $debuggerHandle = $debugger.Handle
    $inferior = $null
    while (-not $debugger.HasExited) {
        if (-not $inferior) {
            $candidate = Get-CimInstance Win32_Process -Filter "Name='evolver-gui.exe'" | Where-Object { $_.CommandLine -like "*$outputDirectory*" }
            if ($candidate) {
                $inferior = Get-Process -Id $candidate.ProcessId
                $inferiorHandle = $inferior.Handle
                "pid=$($inferior.Id) retainedHandle=$inferiorHandle" | Set-Content "$taskDirectory/gdb-serial-$Attempt-inferior.txt"
            }
        }
        Start-Sleep -Milliseconds 100
    }
    $debugger.WaitForExit()
    "debuggerExit=$($debugger.ExitCode) retainedHandle=$debuggerHandle" | Set-Content "$taskDirectory/gdb-serial-$Attempt-exit.txt"
    if ($inferior) {
        $inferior.WaitForExit()
        "inferiorExit=$($inferior.ExitCode)" | Add-Content "$taskDirectory/gdb-serial-$Attempt-inferior.txt"
    }
} finally {
    $env:PATH = $originalPath
    $env:QT_SCALE_FACTOR = $originalScale
    $env:EVOLVERPATH = $originalEvolverPath
}
