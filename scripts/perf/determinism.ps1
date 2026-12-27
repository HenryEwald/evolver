<#
.SYNOPSIS
Checks that the engine gives the same digits at every thread count.
.DESCRIPTION
Runs each model in models.csv at each thread count, prints energies, bodies and
coordinates at 17 digits, and compares them with the first thread count. Exit
code 1 if any model differs or fails. Runs share the processors: at most 8 at a
time, and no more threads than processors unless one run needs more by itself.
-Engine takes the CLI: evolver-engine starts only from the GUI (--bridge).
-Values tests only the passes that find energies, areas, volumes and quantities:
no g, one refinement if the setup has none, then recalc.
-ThreadLimit is EVOLVER_THREAD_LIMIT: surfaces with fewer elements use one thread.
It is 0 here, so that small models test the threads. -1 takes the engine's own limits.
-Work runs other commands after the setup of each model than those in models.csv.
.EXAMPLE
scripts/perf/determinism.ps1 -Quick -Threads 1,2,4
.EXAMPLE
scripts/perf/determinism.ps1 -Quick -Threads 1,2,8 -Work 'g 5; hessian; hessian'
#>
[CmdletBinding()]
param(
    [string]$Engine,
    [string[]]$Threads = @(1,2,3,4,6,8,12,16,32),
    [switch]$Quick,
    [switch]$Values,
    [string]$Work,
    [int]$ThreadLimit = 0,
    [string[]]$Models,
    [ValidateRange(1,100)][int]$Repeats = 1,
    [string]$Out,
    [ValidateRange(1,3600)][int]$TimeoutSeconds = 300
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
if (!$Engine) {$Engine = Join-Path $root 'build-native/bin/evolver.exe'}
if (!$Out) {$Out = Join-Path $root 'build-native/determinism'}
$exe = (Resolve-Path -LiteralPath $Engine).Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$counts = @($Threads | ForEach-Object {$_ -split ','} | ForEach-Object {[int]$_})
$rows = @(Get-PerfModel $Models $Quick)

# The report lines of planning/gui/validation/24-numerical.py.
$report = @(
    'printf "PERF_STATE %.17g %d %d %d %d %d\n", total_energy, vertex_count, edge_count, facet_count, body_count, check_count'
    'foreach body perf_body do printf "PERF_BODY %d %.17g %.17g %.17g\n", perf_body.id, perf_body.volume, perf_body.target, perf_body.pressure'
    'foreach vertex perf_vertex do { printf "PERF_VERTEX %d", perf_vertex.id; for ( perf_axis := 1; perf_axis <= space_dimension; perf_axis += 1 ) printf " %.17g", perf_vertex.x[perf_axis]; printf "\n"; }'
)

$oldLimit = $env:EVOLVER_THREAD_LIMIT
$env:EVOLVER_THREAD_LIMIT = "$ThreadLimit"  # child processes inherit it
$queue = New-Object Collections.Generic.List[object]
foreach ($row in $rows) {
    $commandFile = Join-Path $Out "$($row.name).cmd"
    if ($Work) {$row.work = $Work}
    if ($Values) {
        $steps = @($row.setup -split ';' | ForEach-Object {$_.Trim()} | Where-Object {$_ -and $_ -notmatch '^g\b'})
        if (!$steps) {$steps = @('r')}
        $row.setup = $steps -join '; '
        $row.work = 'recalc; printf "PERF_STATE 0 area %.17g\n", total_area'
    }
    Write-PerfCommand $row $commandFile $report
    foreach ($p in $counts) {
        foreach ($k in 1..$Repeats) {
            $queue.Add([pscustomobject]@{Row = $row; P = $p; K = $k; File = (Join-Path $Out "$($row.name)-p$p-r$k.txt")
                Command = $commandFile; Run = $null; Watch = $null; Failure = $null; Lines = @(); Hash = $null})
        }
    }
}
$jobs = $queue.ToArray()
$running = New-Object Collections.Generic.List[object]
try {
    while ($queue.Count -or $running.Count) {
        foreach ($job in $running.ToArray()) {
            $process = $job.Run.Process
            if (!$process.HasExited) {
                if ($job.Watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {continue}
                $process.Kill()
                $job.Failure = "no end after $TimeoutSeconds s"
            }
            $process.WaitForExit()
            $null = $running.Remove($job)
            if (!$job.Failure) {$job.Failure = Get-PerfFailure $job.Run}
            # The digit keeps out the echo of the report commands themselves.
            $job.Lines = @([regex]::Matches($job.Run.Output.Result, 'PERF_(?:STATE|BODY|VERTEX) [-\d][^\r\n]*') |
                ForEach-Object Value)
            if (!$job.Failure -and !($job.Lines -like 'PERF_VERTEX*')) {$job.Failure = 'no report lines'}
            [IO.File]::WriteAllText($job.File, ($job.Lines -join "`n") + "`n")
            $job.Hash = (Get-FileHash -LiteralPath $job.File -Algorithm SHA256).Hash
            $process.Dispose()
            $job.Run = $null
        }
        $load = ($running | Measure-Object P -Sum).Sum
        while ($running.Count -lt 8) {
            $next = $queue | Where-Object {!$running.Count -or $load + $_.P -le [Environment]::ProcessorCount} | Select-Object -First 1
            if (!$next) {break}
            $null = $queue.Remove($next)
            $next.Watch = [Diagnostics.Stopwatch]::StartNew()
            $next.Run = Start-PerfRun $exe $next.Row $next.P $next.Command
            $running.Add($next)
            $load += $next.P
        }
        Start-Sleep -Milliseconds 10
    }
} finally {
    $env:EVOLVER_THREAD_LIMIT = $oldLimit
    foreach ($job in $running) {if (!$job.Run.Process.HasExited) {$job.Run.Process.Kill()}}
}

$failed = $false
foreach ($row in $rows) {
    $mine = @($jobs | Where-Object {$_.Row -eq $row})
    $first = $mine[0]
    $problem = $null
    foreach ($job in $mine) {
        if ($job.Failure) {$problem = "p=$($job.P) $($job.Failure)"; break}
        if ($job.Hash -eq $first.Hash) {continue}
        $n = 0
        while ($n -lt $first.Lines.Count -and $n -lt $job.Lines.Count -and $first.Lines[$n] -ceq $job.Lines[$n]) {$n++}
        $text = foreach ($line in $first.Lines[$n], $job.Lines[$n]) {"$line".Substring(0, [Math]::Min(120, "$line".Length))}
        $label = if ($job.P -eq $first.P) {"p=$($job.P) run $($job.K)"} else {"p=$($job.P)"}
        $problem = "$label differs from p=$($first.P) at line $($n + 1): $($text -join ' / ')"
        break
    }
    if ($problem) {$failed = $true; "FAIL $($row.name): $problem"}
    else {"PASS $($row.name) $($first.Lines.Count) lines, identical for p=$($counts -join ',')"}
}
if ($failed) {exit 1}
exit 0
