# GUI regression runner shared by every phase-21 card (replaces the per-card
# copies of 21-native/regressions.ps1).
#
# Runs each route of regression-routes.txt against the built GUI and the current
# engine. Raw route evidence (screenshots, transcripts, checks.txt) goes to an
# UNTRACKED directory, by default <build>/regressions/<route>; only the compact
# one-line-per-route result is meant to be committed, via -Summary.
#
# Each route line reads: <route> <status> <passed>/<checks> <seconds>s [note]
#   PASS   exit 0 and no FAIL line
#   KNOWN  every FAIL line is in that route's known-failure file (see $known)
#   FAIL   anything else; its unexpected FAIL lines are printed under it
# The script exits 1 if any route is FAIL.
#
# Windows are placed off the desktop (-qwindowgeometry 1600x960+-4000+-4000),
# so they are exposed and painted but never cover the screen. -Minimized starts
# them minimized instead; routes that assert an exposed window or keyboard
# focus then fail those checks.
#
# -Out must be inside the repository: the source and files routes write and
# read relative paths and fail from a directory outside it.
#
# -Parallel N runs up to N routes at once (measured with 4: 38 routes in about
# 90 s against about 300 s serial). Routes in $serial always run alone after
# the others: bridge, selection and shell assert keyboard focus, which only the
# foreground window gets, and workflow asserts the startup prompt.
#
# A FAIL route is run once more, alone, and its line says "passed on retry" if
# it then passes. That happens when another window holds the foreground (for
# example while you type elsewhere during the run). -Retry 0 disables it.
#
# A route still running after -TimeoutMinutes (default 30) is killed with its
# engine processes and reported as FAIL "timeout", so one hung route cannot
# stall the batch. -TimeoutMinutes 0 waits without limit (channel-physics
# takes hours).
#
# Usage (PowerShell, repository root):
#   planning/gui/validation/regressions.ps1 [-Build build-21-gui] [-Parallel 4]
#       [-Engine build-native/bin/evolver-engine.exe]
#       [-Routes a,b] [-Out dir] [-Summary planning/gui/validation/21j-native/regressions.txt]
#       [-TimeoutMinutes 30]
param([string]$Build='build-21-gui',[switch]$Minimized,[string[]]$Routes,[string]$Out,
      [int]$Parallel=4,[string]$Summary,[int]$Retry=1,[string]$Engine='bin/evolver-engine.exe',
      [int]$TimeoutMinutes=30)
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
# Qt spells a Windows drive letter in upper case (QFileInfo::absoluteFilePath),
# and routes compare their own paths with the GUI's. A shell started in
# "c:\..." (VS Code does this) made those comparisons fail, so the run uses
# the upper-case spelling for PowerShell and .NET alike.
$cwd=(Get-Location).Path
if($cwd -cmatch '^[a-z]:'){ $cwd=$cwd.Substring(0,1).ToUpper()+$cwd.Substring(1); Set-Location -LiteralPath $cwd }
[Environment]::CurrentDirectory=(Get-Location).Path
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$gui="$Build/gui/bin/evolver-gui.exe"
if(-not (Test-Path $gui)){ throw "no GUI build at $gui" }
if(-not $Out){ $Out="$Build/regressions" }
if(-not $Routes){
    $Routes=Get-Content "$here/regression-routes.txt" | Where-Object { $_ -and -not $_.StartsWith('#') }
}
# Phase 24 closes the archived CRLF expectations and separator defect.
# Keep historical evidence, but every new failure must now fail the batch.
$known=@{}
# Keep the VP1 orbit benchmark isolated, like phase 22's usability measurement.
$serial='console','bridge','workflow','shell','usability','presentation','navigation','design-workspace','visual-styles','fluid-core','fluid-physics','fluid-multiphase','sketch','model-tree','fluid-results','fluid-templates','sketch-tools','design-commands','cad-import','cad-convert','cad-section','design-booleans','cad-body','design-modify','cad-reimport','design-interaction','fluid-walls','tank-reference','constraint-surfaces','live-geometry','design-layout','fluid-vanes','visual-fixes','qa-pairwise','control-ledger','workspace-navigation','workspace-visual','tutorial-exercise','tutorial-tube','tutorial-practice','tutorial-author','tutorial-coach','tutorial-p5','control-help','agent-overlay','agent-chat','editor-assist','agent-drive'
$serial += 'selection'
$serial += 'evolve-start','about','viewport-image','evolve-history','evolve-drop','visual-overhaul'
$style=if($Minimized){'Minimized'}else{'Normal'}
$place=if($Minimized){@()}else{@('-qwindowgeometry','1600x960+-4000+-4000')}
$engine=(Resolve-Path -LiteralPath $Engine).Path
$workspacePath=[IO.Path]::GetFullPath("$PWD")
$outputPath=[IO.Path]::GetFullPath($Out)
if(-not $outputPath.StartsWith($workspacePath+[IO.Path]::DirectorySeparatorChar,
    [StringComparison]::OrdinalIgnoreCase)){ throw "Out must be inside the repository" }
$Out=$outputPath

function Start-Route($route){
    $dir="$Out/$route"
    # A route expects a fresh directory (checkpoints asserts an empty store/).
    $routePath=[IO.Path]::GetFullPath($dir)
    if(-not $routePath.StartsWith($outputPath+[IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase)){ throw "Route directory must be inside Out" }
    if(Test-Path $routePath){ Remove-Item -Recurse -Force -LiteralPath $routePath }
    New-Item -ItemType Directory -Force -Path $routePath | Out-Null
    $argv=switch($route){
        'test-mode' { @('--engine',$engine,'--model','fe/cube.fe','--verify-test-mode',$dir) }
        'workflow' { @('--engine',$engine,'--directory','.','--verify-workflow',$dir) }
        'evolve-start' { @('--engine',$engine,'--directory','.','--verify-evolve-start',$dir) }
        'evolve-drop' { @('--engine',$engine,'--directory','.','--verify-evolve-drop',$dir) }
        'design-start' { @('--engine',$engine,'--directory','.','--verify-design-start',$dir) }
        'control-ledger' { @('--engine',$engine,'--directory','.','--verify-control-ledger',$dir) }
        'ui-sweep' { @('--engine',$engine,'--directory','.','--verify-ui-sweep',$dir) }
        'shell'    { @('--verify',$dir) }
        default    { @('--engine',$engine,'--model','fe/cube.fe','--directory','.',"--verify-$route",$dir) }
    }
    $clock=[Diagnostics.Stopwatch]::StartNew()
    if ($route -eq 'crash-capture') {
        $capture=Join-Path $workspacePath 'gui/tests/verify_crash_capture.ps1'
        $hostArgs=@('-NoProfile','-File',('"{0}"' -f $capture),'-Directory',('"{0}"' -f $routePath),
                    '-Gui',('"{0}"' -f [IO.Path]::GetFullPath($gui)))
        $process=Start-Process -PassThru -WindowStyle Hidden -FilePath (Get-Process -Id $PID).Path -ArgumentList $hostArgs `
            -RedirectStandardOutput "$routePath/stdout.txt" -RedirectStandardError "$routePath/stderr.txt"
    } else {
        $process=Start-Process -PassThru -WindowStyle $style -FilePath $gui -ArgumentList ($place+$argv) `
            -RedirectStandardOutput "$routePath/stdout.txt" -RedirectStandardError "$routePath/stderr.txt"
    }
    # PowerShell 5.1 needs the handle retained for redirected-process ExitCode.
    $handle=$process.Handle
    [pscustomobject]@{ Route=$route; Dir=$dir; Clock=$clock; Process=$process }
}

function Test-Overdue($job){
    $TimeoutMinutes -gt 0 -and $job.Clock.Elapsed.TotalMinutes -ge $TimeoutMinutes
}

function Get-Result($job){
    $timedOut=$false
    if($TimeoutMinutes -gt 0){
        $left=[Math]::Max(0,[int]([TimeSpan]::FromMinutes($TimeoutMinutes)-$job.Clock.Elapsed).TotalMilliseconds)
        if(-not $job.Process.WaitForExit($left)){
            # The GUI's engine is its child process: kill the whole tree.
            & taskkill.exe /PID $job.Process.Id /T /F 2>$null | Out-Null
            $timedOut=$true
        }
    }
    $job.Process.WaitForExit()
    $secs=[int]$job.Clock.Elapsed.TotalSeconds
    $file="$($job.Dir)/checks.txt"
    $lines=if(Test-Path $file){ Get-Content $file }else{ @() }
    $pass=@($lines | Where-Object { $_ -like 'PASS *' }).Count
    $fails=@($lines | Where-Object { $_ -like 'FAIL *' })
    $expected=if($known[$job.Route]){ @(Get-Content $known[$job.Route] | Where-Object { $_ -like 'FAIL *' }) }else{ @() }
    $unexpected=@($fails | Where-Object { $expected -notcontains $_ })
    $status=if($timedOut -or -not $lines){'FAIL'}elseif($unexpected.Count){'FAIL'}
            elseif($fails.Count){'KNOWN'}elseif($job.Process.ExitCode -ne 0){'FAIL'}else{'PASS'}
    $note=if($timedOut){"timeout after $TimeoutMinutes min, killed"}
          elseif(-not $lines){'no checks.txt'}elseif($status -eq 'KNOWN'){"$($fails.Count) known"}
          elseif($status -eq 'FAIL'){"exit $($job.Process.ExitCode)"}else{''}
    $exit=if($null -eq $job.Process.ExitCode){'null'}else{[string]$job.Process.ExitCode}
    $text="$($job.Route) $status $pass/$($pass+$fails.Count) ${secs}s exit=$exit $note".TrimEnd()
    [pscustomobject]@{ Status=$status; Lines=@($text)+($unexpected | ForEach-Object { "    $_" }) }
}

New-Item -ItemType Directory -Force $Out | Out-Null
$clock=[Diagnostics.Stopwatch]::StartNew()
$results=@{}
$queue=[Collections.Generic.Queue[string]]::new()
$Routes | Where-Object { $serial -notcontains $_ } | ForEach-Object { $queue.Enqueue($_) }
$running=@()
while($queue.Count -or $running.Count){
    while($queue.Count -and $running.Count -lt [Math]::Max(1,$Parallel)){ $running+=Start-Route $queue.Dequeue() }
    $done=@($running | Where-Object { $_.Process.HasExited -or (Test-Overdue $_) })
    if(-not $done){ Start-Sleep -Milliseconds 200; continue }
    foreach($job in $done){ $results[$job.Route]=Get-Result $job }
    $running=@($running | Where-Object { $done -notcontains $_ })
}
foreach($route in $Routes | Where-Object { $serial -contains $_ }){ $results[$route]=Get-Result (Start-Route $route) }
foreach($route in @($Routes | Where-Object { $results[$_].Status -eq 'FAIL' })){
    for($i=0; $i -lt $Retry -and $results[$route].Status -eq 'FAIL'; $i++){
        $first=$results[$route].Lines[0]
        # Start-Route requires an empty directory. Preserve the failed attempt
        # before its retry, including crashes after the final PASS assertion.
        $attemptPath=[IO.Path]::GetFullPath("$Out/$route-attempt-$($i+1)")
        $failedPath=[IO.Path]::GetFullPath("$Out/$route")
        foreach($path in $attemptPath,$failedPath){
            if(-not $path.StartsWith($outputPath+[IO.Path]::DirectorySeparatorChar,
                [StringComparison]::OrdinalIgnoreCase)){ throw "Retry path must be inside Out" }
        }
        if(Test-Path -LiteralPath $failedPath){ Move-Item -LiteralPath $failedPath -Destination $attemptPath }
        $again=Get-Result (Start-Route $route)
        if($again.Status -ne 'FAIL'){ $again.Lines[0]+=" (passed on retry; first run: $first)" }
        $results[$route]=$again
    }
}

$report=@()
foreach($route in $Routes){ $report+=$results[$route].Lines }
$bad=@($Routes | Where-Object { $results[$_].Status -eq 'FAIL' }).Count
$report+="TOTAL $($Routes.Count) routes, $bad FAIL, $([int]$clock.Elapsed.TotalSeconds)s, parallel $Parallel, evidence $Out (not committed)"
$report
if($Summary){ $report | Set-Content -Encoding utf8 $Summary }
if($bad){ exit 1 }
