[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Profile,
    [Parameter(Mandatory)][string]$Tester,
    [string[]]$TesterArgs = @(),
    [ValidateRange(1,100)][int]$Runs = 3,
    [ValidateRange(5,43200)][int]$TimeoutSeconds = 180,
    [string[]]$GuiArgs = @(),
    [switch]$Unattended,
    [switch]$OffDesktop,
    [string]$Gui = (Join-Path $PSScriptRoot '../bin/evolver-gui.exe')
)
$ErrorActionPreference = 'Stop'
$profilePath = [IO.Path]::GetFullPath($Profile)
$guiPath = (Resolve-Path -LiteralPath $Gui).Path
$testerPath = (Get-Command -CommandType Application $Tester | Select-Object -First 1).Source
$buildHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $guiPath).Hash.ToLowerInvariant()
$crashRoot = Join-Path $profilePath 'crash'
$ledgerRoot = Join-Path $profilePath 'ledger'

function Quote-Arg([string]$value) {
    '"' + ($value -replace '(\\*)"','$1$1\"' -replace '(\\+)$','$1$1') + '"'
}

function Read-Reports {
    @(Get-ChildItem -LiteralPath $crashRoot -Directory -ErrorAction SilentlyContinue | Where-Object {
        (Test-Path -LiteralPath (Join-Path $_.FullName 'crash.json')) -or
        (Test-Path -LiteralPath (Join-Path $_.FullName 'hang.json'))
    })
}

function Record-Report([string]$kind, [string]$observation, $report, [int]$run) {
    $directory = if ($report) { $report.FullName } else { $profilePath }
    $callsPath = Join-Path $directory 'calls.json'
    $calls = if (Test-Path -LiteralPath $callsPath) {
        (Get-Content -LiteralPath $callsPath -Raw | ConvertFrom-Json | ConvertTo-Json -Compress -Depth 50)
    } else { 'No completed MCP calls available.' }
    New-Item -ItemType Directory -Force -Path $ledgerRoot | Out-Null
    $date = Get-Date -Format 'yyyy-MM-dd'
    $session = "testloop-$([Guid]::NewGuid().ToString('N'))"
    $entry = @"
# Fix ledger

## Entries

### FIX-001: evolver-gui: $kind during test run $run

- Date: $date
- Build: evolver-gui.exe
- Build hash: $buildHash
- Kind: $kind
- Tried: Evidence in $directory. Recent MCP calls: $calls
- Observed: $observation
- Expected: The GUI remains responsive and the MCP conversation completes.
- Session: $session
- Repro steps: ["Start Evolver in test mode.","Run the workflow recorded in the recent MCP calls."]
- Triage: unconfirmed
- Status: open
"@
    $path = Join-Path $ledgerRoot "$session.md"
    [IO.File]::WriteAllText($path, $entry, [Text.UTF8Encoding]::new($false))
    Write-Output "Recorded $kind in $path"
}

$testerExit = 0
for ($run = 1; $run -le $Runs; $run++) {
    $before = @(Read-Reports | ForEach-Object Name)
    $guiProcess = $testerProcess = $null
    $previousLocal = $env:LOCALAPPDATA
    $previousProfile = $env:EVOLVER_TEST_PROFILE
    $previousPid = $env:EVOLVER_GUI_PID
    try {
        $launch = @('--test-mode',$profilePath) + $GuiArgs
        if ($Unattended) { $launch += '--test-unattended' }
        if ($OffDesktop) { $launch = @('-qwindowgeometry','1280x800+-4000+-4000') + $launch }
        $guiProcess = Start-Process -FilePath $guiPath -ArgumentList (($launch | ForEach-Object { Quote-Arg $_ }) -join ' ') -PassThru
        $null = $guiProcess.Handle
        $discovery = Join-Path $profilePath "local/SurfaceEvolver/agents/$($guiProcess.Id).json"
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while (!(Test-Path -LiteralPath $discovery) -and !$guiProcess.HasExited -and $clock.Elapsed.TotalSeconds -lt 15) {
            Start-Sleep -Milliseconds 100
        }
        if ($guiProcess.HasExited) {
            if (!(Test-Path -LiteralPath (Join-Path $profilePath '.evolver-test-profile'))) {
                throw "GUI rejected the test profile before initialization (exit $($guiProcess.ExitCode))"
            }
            $testerExit = 1
        } elseif (!(Test-Path -LiteralPath $discovery)) {
            throw "No test automation discovery record at $discovery after 15 seconds"
        } else {
            $env:LOCALAPPDATA = Join-Path $profilePath 'local'
            $env:EVOLVER_TEST_PROFILE = $profilePath
            $env:EVOLVER_GUI_PID = $guiProcess.Id.ToString()
            $logId = "tester-$run-$([Guid]::NewGuid().ToString('N'))"
            $start = @{FilePath=$testerPath; PassThru=$true; WindowStyle='Hidden'
                RedirectStandardOutput=(Join-Path $profilePath "workspace/$logId.out")
                RedirectStandardError=(Join-Path $profilePath "workspace/$logId.err")}
            if ($TesterArgs.Count) { $start.ArgumentList = (($TesterArgs | ForEach-Object { Quote-Arg $_ }) -join ' ') }
            $testerProcess = Start-Process @start
            $null = $testerProcess.Handle
            $clock.Restart()
            while (!$guiProcess.HasExited -and !$testerProcess.HasExited -and $clock.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
                $reports = @(Read-Reports | Where-Object { $before -notcontains $_.Name })
                if ($reports.Count) { break }
                Start-Sleep -Milliseconds 100
            }
            if ($testerProcess.HasExited -and $testerProcess.ExitCode) { $testerExit = $testerProcess.ExitCode }
            if ($clock.Elapsed.TotalSeconds -ge $TimeoutSeconds) {
                Write-Warning "Tester exceeded $TimeoutSeconds seconds on run $run"
                $testerExit = 1
            }
            # Give the GUI time to finish an exception handler or a last reply.
            $null = $guiProcess.WaitForExit(1000)
        }
        $reports = @(Read-Reports | Where-Object { $before -notcontains $_.Name })
        foreach ($report in $reports) {
            $kind = if (Test-Path -LiteralPath (Join-Path $report.FullName 'crash.json')) { 'crash' } else { 'hang' }
            $metadata = Get-Content -LiteralPath (Join-Path $report.FullName "$kind.json") -Raw | ConvertFrom-Json
            $observed = if ($kind -eq 'crash') { "Exception $($metadata.exception_code)" } else { "Heartbeat stopped for $($metadata.unresponsive_ms) ms" }
            Record-Report $kind $observed $report $run
            $testerExit = 1
        }
        if (!$reports.Count -and $guiProcess.HasExited -and $guiProcess.ExitCode) {
            Record-Report 'crash' "GUI exited with code $($guiProcess.ExitCode)" $null $run
            $testerExit = 1
        }
        Write-Output "Finished test run $run/$Runs"
    } finally {
        $env:LOCALAPPDATA = $previousLocal
        $env:EVOLVER_TEST_PROFILE = $previousProfile
        $env:EVOLVER_GUI_PID = $previousPid
        if ($testerProcess -and !$testerProcess.HasExited) { $testerProcess.Kill(); $testerProcess.WaitForExit() }
        if ($guiProcess -and !$guiProcess.HasExited) {
            if (!$guiProcess.CloseMainWindow() -or !$guiProcess.WaitForExit(3000)) {
                $guiProcess.Kill()
                $guiProcess.WaitForExit()
            }
        }
    }
}
exit $testerExit
