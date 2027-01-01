<#
.SYNOPSIS
Decides whether an engine build keeps the physics of a base build.
.DESCRIPTION
quick  smoke check, threaded Hessian check, parity of the quick models.
phase  smoke and threaded Hessian checks, parity of all models, known answers, every
       engine check named in AGENTS.md, the protocol tests and the WSL PTHREADS build.
Independent parts run at the same time, within the processor count. Each part
writes a log to -Out. Prints one line per part; exit code 1 if any part fails.

Compare a roundoff change with the frozen baseline (the default), and an
identical change with a build of the previous commit (-Base).
-IgnoreMemory leaves the "Total data memory" lines out of the identical class, for a
change that uses more or less memory on purpose.
.EXAMPLE
scripts/perf/gate.ps1 -Level quick -Class identical
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('quick','phase')][string]$Level,
    [ValidateSet('identical','roundoff')][string]$Class = 'roundoff',
    [switch]$IgnoreMemory,
    [string]$Base,
    [string]$New,
    [string]$Out,
    [string]$Compiler = 'C:/TDM-GCC-64/bin',
    [ValidateRange(1,7200)][int]$TimeoutSeconds = 900
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
if (!$Base) {$Base = Join-Path $root 'build-baseline/evolver.exe'}
if (!$New) {$New = Join-Path $root 'build-native/bin/evolver.exe'}
if (!$Out) {$Out = Join-Path $root 'build-native/gate'}
$Base = (Resolve-Path -LiteralPath $Base).Path
$New = (Resolve-Path -LiteralPath $New).Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$perf = 'scripts/perf'
$env:PATH = "$Compiler;$env:PATH"
$env:PYTHONDONTWRITEBYTECODE = '1'

$parts = New-Object Collections.Generic.List[object]
# Load is the number of processors a part keeps busy.
function Add-Part([string]$Name, [string]$File, [string]$Arguments, [int]$Load = 1) {
    $parts.Add([pscustomobject]@{Name = $Name; File = $File; Arguments = $Arguments; Load = $Load
        Process = $null; Output = $null; Errors = $null; Watch = $null; Failure = $null; Text = ''})
}

$parity = "-3 $perf/parity.py --base `"$Base`" --new `"$New`" --class $Class"
if ($IgnoreMemory) {$parity += ' --ignore-memory'}
if ($Level -eq 'quick') {
    Add-Part 'parity' 'py' "$parity --quick" 8
} else {
    # The longest parts go first.
    Add-Part 'parity' 'py' $parity 8
    Add-Part 'known-answers' 'py' "-3 $perf/known-answers.py `"$New`"" 8
    Add-Part 'wsl-pthreads' 'wsl.exe' "--cd `"$root`" -e bash $perf/wsl-check.sh" 4

    $build = Split-Path (Split-Path $New)
    $objects = Join-Path $build 'src/CMakeFiles/evolver.dir'
    $engine = Join-Path (Split-Path $New) 'evolver-engine.exe'
    foreach ($needed in $objects, $engine) {
        if (!(Test-Path -LiteralPath $needed)) {throw "The phase level needs $needed next to -New."}
    }
    $withObjects = 'dump','power','inverse','constant','attribute','elliptic','formula','gap'
    $plain = 'settings','expression','iterate','orientation','simplex','content','curvature','spring',
        'arc','element','corner','edge-delete','long-line','meshcache','solve',
        'crash','input','integrand','method','metric','pop','symmetry','wulff'
    $known = @($withObjects + $plain | ForEach-Object {"$_-check.py"}) + 'thread-error-check.py','hess-reuse-check.py','hessian-check.py'
    # A check added to AGENTS.md must be added here too. hessian-check.py needs the engine before the change; run it by hand.
    $named = [regex]::Matches((Get-Content -Raw -LiteralPath (Join-Path $root 'AGENTS.md')),
        '(?<=scripts/)[\w-]+-check\.py') | ForEach-Object Value | Sort-Object -Unique
    $missing = @($named | Where-Object {$known -notcontains $_})
    if ($missing) {throw "AGENTS.md names checks that gate.ps1 does not run: $($missing -join ', ')"}
    foreach ($name in $withObjects) {
        Add-Part "$name-check" 'py' "-3 -X utf8 scripts/$name-check.py `"$New`" --objects `"$objects`" --cc `"$Compiler/gcc.exe`""
    }
    foreach ($name in $plain) {Add-Part "$name-check" 'py' "-3 -X utf8 scripts/$name-check.py `"$New`""}
    Add-Part 'hess-reuse-check' 'py' "-3 -X utf8 scripts/hess-reuse-check.py `"$New`"" 8
    Add-Part 'thread-error-check' 'py' "-3 -X utf8 scripts/thread-error-check.py `"$New`"" 4

    Add-Part 'protocol-real-engine' 'py' "-3 -X utf8 gui/protocol/test_real_engine.py `"$engine`""
    $protocol = Join-Path $root 'build-native/protocol'
    Add-Part 'protocol-tests' 'cmd.exe' ("/d /s /c `"cmake -S gui/protocol -B `"$protocol`" -G `"MinGW Makefiles`" -DCMAKE_BUILD_TYPE=Release" +
        " && cmake --build `"$protocol`" && ctest --test-dir `"$protocol`" --output-on-failure`"")
}
Add-Part 'threaded-hessian' 'cmake' "`"-DEVOLVER_EXECUTABLE=$New`" -P scripts/threaded-hessian.cmake" 4
Add-Part 'smoke' 'cmake' "`"-DEVOLVER_EXECUTABLE=$New`" -P scripts/smoke.cmake"

function Start-Part($Part) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $Part.File
    $info.Arguments = $Part.Arguments
    $info.WorkingDirectory = $root
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $Part.Watch = [Diagnostics.Stopwatch]::StartNew()
    $Part.Process = [Diagnostics.Process]::Start($info)
    $null = $Part.Process.Handle
    $Part.Process.StandardInput.Close()
    $Part.Output = $Part.Process.StandardOutput.ReadToEndAsync()
    $Part.Errors = $Part.Process.StandardError.ReadToEndAsync()
}

$total = [Diagnostics.Stopwatch]::StartNew()
$waiting = New-Object Collections.Generic.List[object]
$waiting.AddRange($parts)
$running = New-Object Collections.Generic.List[object]
$failed = 0
try {
    while ($waiting.Count -or $running.Count) {
        foreach ($part in $running.ToArray()) {
            if (!$part.Process.HasExited) {
                if ($part.Watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {continue}
                # The part's own children must end too.
                $null = & taskkill.exe /T /F /PID $part.Process.Id
                $part.Failure = "no end after $TimeoutSeconds s"
            }
            $part.Process.WaitForExit()
            $null = $running.Remove($part)
            $part.Text = $part.Output.Result + $part.Errors.Result
            $log = Join-Path $Out "$($part.Name).log"
            [IO.File]::WriteAllText($log, $part.Text)
            if (!$part.Failure -and $part.Process.ExitCode) {$part.Failure = "exit code $($part.Process.ExitCode)"}
            $time = $part.Watch.Elapsed.TotalSeconds.ToString('0.0', [Globalization.CultureInfo]::InvariantCulture)
            if (!$part.Failure) {"PASS $($part.Name) ($time s)"; continue}
            $failed++
            "FAIL $($part.Name) ($time s): $($part.Failure), see $log"
            $lines = @($part.Text -split "`r?`n" | Where-Object {$_.Trim()})
            $bad = @($lines | Where-Object {$_ -clike 'FAIL*'})
            if (!$bad) {$bad = @($lines | Select-Object -Last 5)}
            $bad | Select-Object -First 10 | ForEach-Object {'  ' + $_.Substring(0, [Math]::Min(300, $_.Length))}
        }
        $load = ($running | Measure-Object Load -Sum).Sum
        foreach ($part in $waiting.ToArray()) {
            if ($running.Count -and $load + $part.Load -gt [Environment]::ProcessorCount) {continue}
            $null = $waiting.Remove($part)
            Start-Part $part
            $running.Add($part)
            $load += $part.Load
        }
        Start-Sleep -Milliseconds 50
    }
} finally {
    foreach ($part in $running) {
        if (!$part.Process.HasExited) {$null = & taskkill.exe /T /F /PID $part.Process.Id}
    }
}
"$($parts.Count - $failed) of $($parts.Count) parts pass ($Level, $Class) in $([int]$total.Elapsed.TotalSeconds) s"
if ($failed) {exit 1}
exit 0
