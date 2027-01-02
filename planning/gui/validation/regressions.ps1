# GUI regression runner shared by every phase-21 card (replaces the per-card
# copies of 21-native/regressions.ps1).
#
# Runs each route of regression-routes.txt against the built GUI and the current
# engine. Raw route evidence (screenshots, transcripts, checks.txt) goes to an
# UNTRACKED directory, by default <build>/regressions/<route>; only the compact
# one-line-per-route result is meant to be committed, via -Summary.
#
# Each route line reads: <route> <status> <passed>/<checks> <seconds>s [note]
#   PASS   exit 0, at least one PASS line, no FAIL line, and a terminal line
#          that matches the exit code (see below)
#   KNOWN  every FAIL line is in that route's known-failure file (see $known)
#   FLAKY  failed first and passed on a retry (-Retry); every attempt is kept
#   FAIL   anything else; its unexpected FAIL lines are printed under it
# The script exits 1 if any route is FAIL. FLAKY routes are listed in the
# TOTAL line and do not count as passed.
#
# Terminal line (review R1). The GUI appends "ROUTE-EXIT <code>" to the
# route's checks.txt when its event loop returns, before the window is torn
# down. A missing line means the process ended some other way (crash, kill,
# early return); a line that disagrees with the process exit code means it
# crashed during teardown after its last check. Harness routes run by
# PowerShell (crash-capture, hang-capture) end with "RESULT PASS|FAIL"
# instead. A "RESULT FAIL" or "ROUTE FAIL" line fails the route even when no
# FAIL line precedes it.
#
# Windows are placed off the desktop (-qwindowgeometry 1600x960+-4000+-4000),
# so they are exposed and painted but never cover the screen. -Minimized starts
# them minimized instead, except the routes in $painted: Windows paints and Qt
# animates nothing in a minimized window, so those always start off the desktop
# (FIX-097, FIX-100, FIX-176). Other routes that assert an exposed window fail
# that check when minimized.
#
# -Out must be inside the repository: the source and files routes write and
# read relative paths and fail from a directory outside it.
#
# -Parallel N runs up to N routes at once (measured on 20 cores: 95 routes in
# 205 s with 8 against 378 s with 4, same results; use 4 on a small PC). Routes in $serial always run alone after
# the others: bridge, selection and shell assert keyboard focus, which only the
# foreground window gets, and workflow asserts the startup prompt.
#
# Retries are off by default, so the first attempt is the result (review R1).
# -Retry N runs a FAIL route up to N more times, alone; one that then passes
# is FLAKY, with its first result on the line. Foreground contention (typing
# elsewhere during the run) is the usual cause. The first attempt stays where
# it ran; attempt n runs in <dir>-attempt-<n> beside it.
#
# Output ownership (review R0, FIX-096). The runner never deletes or moves
# anything. Each attempt gets a new directory that this invocation creates
# exclusively: <Out>/<route>, or <Out>/<route>-<n> with the first free n when
# an earlier run (or anything else) already holds that name. Out and its
# parents inside the repository must not be links or junctions. The resolved
# directory and the child's exact command line are written beside it as
# <dir>.argv.txt, so a route that asserts an empty directory still gets one.
# Arguments are quoted for the child, so Out may contain spaces.
#
# A route still running after -TimeoutMinutes (default 30) is killed with its
# engine processes and reported as FAIL "timeout", so one hung route cannot
# stall the batch. -TimeoutMinutes 0 waits without limit (channel-physics
# takes hours).
#
# Usage (PowerShell, repository root):
#   planning/gui/validation/regressions.ps1 [-Build build-21-gui] [-Parallel 8]
#       [-Engine build-native/bin/evolver-engine.exe]
#       [-Routes a,b] [-Out dir] [-Summary planning/gui/validation/21j-native/regressions.txt]
#       [-TimeoutMinutes 30] [-Retry 0]
# Run manifest (review R1). Each invocation gets a run ID and writes
# <Out>/run-<id>.manifest.txt before any route starts: HEAD, dirty state and
# diff hash, build cache flags, compiler, the Qt runtime the GUI loads, CAD
# mode, display scale, environment overrides, the resolved GUI, engine, MCP
# and unit executables with their hashes, harness and matrix hashes, and the
# requested routes in order. Each attempt appends one tab-separated line to
# <Out>/run-<id>.attempts.tsv (route, attempt, directory, start, end, exit,
# terminal line, counts, status, engine given to the child, and the GUI and
# engine hashes the child reports in resolved-tools.txt). At the end the
# executables are hashed again; any change marks the run MIXED in the
# manifest and the TOTAL line, and the batch exits 1. A run with filtered
# routes is marked PARTIAL. The report starts with "RUN <id> <manifest>" so
# release-receipt.ps1 can join a summary to what ran.
#
# -RouteList replaces regression-routes.txt; tests/regressions-fixtures.ps1
# uses it to run the status rules against a stand-in GUI.
param([string]$Build='build-21-gui',[switch]$Minimized,[string[]]$Routes,[string]$Out,
      [int]$Parallel=8,[string]$Summary,[int]$Retry=0,[string]$Engine='bin/evolver-engine.exe',
      [double]$TimeoutMinutes=30,[string]$RouteList,[scriptblock]$OnResult)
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
if(-not $RouteList){ $RouteList="$here/regression-routes.txt" }
$matrix=@(Get-Content $RouteList | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
if(-not $Routes){ $Routes=$matrix }
# A misspelt route would otherwise start the GUI with an unknown option and
# fail for the wrong reason. Routes outside the matrix must be listed in
# route-exceptions.txt (see route-inventory.ps1).
$exceptionNames=@(Get-Content "$here/route-exceptions.txt" | ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object { ($_ -split '\s+')[0] })
$Routes=@($Routes | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$unknown=@($Routes | Where-Object { $matrix -notcontains $_ -and $exceptionNames -notcontains $_ })
if($unknown){ throw "unknown route(s): $($unknown -join ', '); add them to regression-routes.txt or route-exceptions.txt" }
$duplicate=@($Routes | Group-Object | Where-Object { $_.Count -gt 1 } | ForEach-Object { $_.Name })
if($duplicate){ throw "route(s) requested twice: $($duplicate -join ', ')" }
# Phase 24 closes the archived CRLF expectations and separator defect.
# Keep historical evidence, but every new failure must now fail the batch.
$known=@{}
# Keep the VP1 orbit benchmark isolated, like phase 22's usability measurement.
$serial='console','bridge','workflow','shell','usability','presentation','navigation','design-workspace','visual-styles','fluid-core','fluid-physics','fluid-multiphase','sketch','fluid-results','fluid-templates','sketch-tools','design-commands','cad-import','cad-convert','cad-section','design-booleans','cad-body','design-modify','cad-reimport','design-interaction','fluid-walls','tank-reference','constraint-surfaces','live-geometry','design-layout','fluid-vanes','visual-fixes','qa-pairwise','control-ledger','workspace-navigation','workspace-visual','tutorial-exercise','tutorial-tube','tutorial-practice','tutorial-author','tutorial-coach','tutorial-p5','control-help','agent-overlay','agent-chat','editor-assist','agent-drive'
$catalog=& "$here/verification-routes.ps1"
foreach($route in $Routes){
    if($catalog.ContainsKey($route) -and !$catalog[$route].NoModel -and
       !(Test-Path -LiteralPath 'fe/cube.fe' -PathType Leaf)){
        throw "Missing fixture fe/cube.fe for $route"
    }
}
$serial += @($catalog.Keys | Where-Object { $catalog[$_].Serial })
$serial += 'evolve-start','evolve-drop','visual-overhaul'
# Review R1: channel authoring drives sketch tools with keyboard focus.
$serial += 'channel-authoring'
$style=if($Minimized){'Minimized'}else{'Normal'}
$place=@('-qwindowgeometry','1600x960+-4000+-4000')
$painted='motion','entrance','ide-math','design-layout','visual-styles'
$engine=(Resolve-Path -LiteralPath $Engine).Path
$workspacePath=[IO.Path]::GetFullPath("$PWD")
$outputPath=[IO.Path]::GetFullPath($Out)
if(-not $outputPath.StartsWith($workspacePath+[IO.Path]::DirectorySeparatorChar,
    [StringComparison]::OrdinalIgnoreCase)){ throw "Out must be inside the repository" }
$Out=$outputPath

# Review R0 (FIX-096): refuse an Out that is, or sits under, a link or
# junction inside the repository, and create every directory exclusively.
Add-Type -Namespace RegressionRunner -Name Native -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode, SetLastError=true)]
public static extern bool CreateDirectoryW(string path, System.IntPtr security);
'@
function Assert-NoLink($path){
    for($p=$path; $p -and $p.Length -gt $workspacePath.Length; $p=[IO.Path]::GetDirectoryName($p)){
        if((Test-Path -LiteralPath $p) -and ((Get-Item -LiteralPath $p -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){
            throw "Out must not be or lie under a link or junction: $p"
        }
    }
}
function New-OwnedDirectory($base){
    # The first name this invocation can create itself; an existing directory
    # (an earlier run's evidence or anything else) is never reused.
    for($n=1; $n -lt 10000; $n++){
        $candidate=if($n -eq 1){$base}else{"$base-$n"}
        if(-not $candidate.StartsWith($outputPath+[IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)){ throw "Route directory must be inside Out" }
        if([RegressionRunner.Native]::CreateDirectoryW($candidate,[IntPtr]::Zero)){ return $candidate }
        $code=[Runtime.InteropServices.Marshal]::GetLastWin32Error()
        if($code -ne 183){ throw "cannot create $candidate (Win32 error $code)" }
    }
    throw "no free directory name for $base"
}
function Format-Argument([string]$a){
    # CommandLineToArgvW rules: quote when needed, double the backslashes
    # before a quote, escape embedded quotes.
    if($a -and $a -notmatch '[\s"]'){ return $a }
    '"'+(($a -replace '(\\*)"','$1$1\"') -replace '(\\+)$','$1$1')+'"'
}
Assert-NoLink $outputPath

function Get-Sha($path){
    if(-not (Test-Path -LiteralPath $path -PathType Leaf)){ return 'absent' }
    (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLower()
}
function Get-TextSha([string]$text){
    $sha=[Security.Cryptography.SHA256]::Create()
    ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($text))) -replace '-','').ToLower()
}
# The executables a route can resolve: the GUI, the engine given to it, and
# the MCP, unit and CAD helpers beside the GUI.
$guiDir=Split-Path -Parent ([IO.Path]::GetFullPath($gui))
$tools=[ordered]@{ gui=[IO.Path]::GetFullPath($gui); engine=$engine
    mcp=Join-Path $guiDir 'evolver-mcp.exe'; unit=Join-Path $guiDir 'evolver-gui-unit.exe'
    cadimport=Join-Path $guiDir 'evolver-cadimport.exe' }
function Get-ToolHashes { $h=[ordered]@{}; foreach($k in $tools.Keys){ $h[$k]=Get-Sha $tools[$k] }; $h }
$toolsBefore=Get-ToolHashes
$runId=(Get-Date).ToString('yyyyMMdd-HHmmss')+'-'+([guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Force $Out | Out-Null
$manifestPath=Join-Path $Out "run-$runId.manifest.txt"
$attemptsPath=Join-Path $Out "run-$runId.attempts.tsv"
$partial=@($matrix | Where-Object { $Routes -notcontains $_ }).Count -gt 0
& {
    $ErrorActionPreference='Continue'
    $m=[Collections.Generic.List[string]]::new()
    function Put($k,$v){ $m.Add(('{0,-16} {1}' -f $k,$v)) }
    Put 'run' $runId
    Put 'started' (Get-Date).ToString('yyyy-MM-dd HH:mm:ss zzz')
    $head=(git rev-parse HEAD 2>$null | Out-String).Trim()
    $dirty=@(git -c core.safecrlf=false status --porcelain --untracked-files=no 2>$null)
    $diff=(git -c core.safecrlf=false -c core.autocrlf=false diff --binary HEAD 2>$null) -join "`n"
    Put 'head' $(if($head){$head}else{'unknown (not a git tree)'})
    Put 'dirty' "$($dirty.Count) tracked files changed, diff sha256 $(Get-TextSha $diff)"
    $cacheFile=Join-Path $Build 'CMakeCache.txt'
    $cache=if(Test-Path -LiteralPath $cacheFile){ Get-Content -LiteralPath $cacheFile }else{ @() }
    function CacheValue($n){ ($cache | Where-Object { $_ -match "^${n}:" } | Select-Object -First 1) -replace '^[^=]*=','' }
    Put 'build' "$([IO.Path]::GetFullPath($Build)) cache sha256 $(Get-Sha $cacheFile)"
    Put 'flags' ((@('CMAKE_BUILD_TYPE','CMAKE_CXX_FLAGS','CMAKE_CXX_FLAGS_RELEASE','EVOLVER_WITH_OCCT','EVOLVER_BUILD_MCP') |
        ForEach-Object { "$_=$(CacheValue $_)" }) -join '; ')
    Put 'compiler' "$(CacheValue CMAKE_CXX_COMPILER)"
    # The Qt runtime the child loads is the first Qt6Core.dll on its search
    # path: the GUI's own directory, then PATH.
    $core=@((@($guiDir)+($env:PATH -split ';')) | Where-Object { $_ } | ForEach-Object { Join-Path $_ 'Qt6Core.dll' } |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1)
    Put 'qt runtime' $(if($core){"$($core[0]) $((Get-Item -LiteralPath $core[0]).VersionInfo.ProductVersion) sha256 $(Get-Sha $core[0])"}else{'not found'})
    Put 'arch' "$env:PROCESSOR_ARCHITECTURE"
    Put 'cad' "EVOLVER_WITH_OCCT=$(CacheValue EVOLVER_WITH_OCCT), helper $(if(Test-Path -LiteralPath $tools.cadimport){'present'}else{'absent'})"
    $dpi=(Get-ItemProperty 'HKCU:\Control Panel\Desktop\WindowMetrics' -Name AppliedDPI -ErrorAction SilentlyContinue).AppliedDPI
    Put 'display' $(if($dpi){"$dpi dpi"}else{'unknown dpi'})
    Put 'settings' 'each route: fresh store under its own directory (gui/main.cpp)'
    $overrides=@(Get-ChildItem Env: | Where-Object { $_.Name -match '^(QT_|QA_PAIRWISE|EVOLVER)' -and $_.Name -ne 'EVOLVERPATH' } |
        Sort-Object Name | ForEach-Object { "$($_.Name)=$($_.Value)" })
    Put 'environment' $(if($overrides){$overrides -join '; '}else{'no QT_/QA_PAIRWISE/EVOLVER overrides'})
    foreach($k in $tools.Keys){ Put "tool $k" "$($toolsBefore[$k]) $($tools[$k])" }
    foreach($h in @($PSCommandPath,$RouteList,"$here/route-exceptions.txt","$here/verification-routes.ps1") | Where-Object { $_ }){
        Put 'harness' "$(Get-Sha $h) $h" }
    Put 'window' $(if($Minimized){"minimized, off-desktop for $($painted -join ',')"}else{'off-desktop 1600x960+-4000+-4000'})
    Put 'options' "parallel $Parallel, retry $Retry, timeout $TimeoutMinutes min"
    Put 'routes' "$($Routes.Count) of $($matrix.Count) in the matrix$(if($partial){', PARTIAL'}): $($Routes -join ',')"
    [IO.File]::WriteAllLines($manifestPath,[string[]]$m,[Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllLines($attemptsPath,[string[]]@("route`tattempt`tdir`tstart`tend`texit`tterminal`tpassed`tfailed`tstatus`tengine`tresolved"),[Text.UTF8Encoding]::new($false))
}

function Start-Route($route,[string]$base){
    if(-not $base){ $base=[IO.Path]::GetFullPath("$Out/$route") }
    # A route expects a fresh directory (checkpoints asserts an empty store/).
    $routePath=New-OwnedDirectory $base
    $dir=$routePath
    $argv=switch($route){
        'test-mode' { @('--engine',$engine,'--model','fe/cube.fe','--verify-test-mode',$dir) }
        'workflow' { @('--engine',$engine,'--directory','.','--verify-workflow',$dir) }
        'evolve-start' { @('--engine',$engine,'--directory','.','--verify-evolve-start',$dir) }
        'evolve-drop' { @('--engine',$engine,'--directory','.','--verify-evolve-drop',$dir) }
        { $catalog[$_].NoModel } { @('--engine',$engine,'--directory','.',"--verify-$route",$dir) }
        'control-ledger' { @('--engine',$engine,'--directory','.','--verify-control-ledger',$dir) }
        'ui-sweep' { @('--engine',$engine,'--directory','.','--verify-ui-sweep',$dir) }
        # The route checks that a missing engine leaves a usable window.
        'startup-failure' { @('--engine',(Join-Path $routePath 'no-such-engine.exe'),'--directory','.','--verify-startup-failure',$dir) }
        'shell'    { @('--verify',$dir) }
        default    { @('--engine',$engine,'--model','fe/cube.fe','--directory','.',"--verify-$route",$dir) }
    }
    $harness=$route -in 'crash-capture','hang-capture'
    if ($harness) {
        $capture=Join-Path $workspacePath "gui/tests/verify_$($route -replace '-','_').ps1"
        $program=(Get-Process -Id $PID).Path
        $childArgs=@('-NoProfile','-File',$capture,'-Directory',$routePath,'-Gui',[IO.Path]::GetFullPath($gui),'-Engine',[IO.Path]::GetFullPath($engine))
    } else {
        $program=[IO.Path]::GetFullPath($gui)
        $small=$Minimized -and $painted -notcontains $route
        $childArgs=$(if($small){@()}else{$place})+$argv
    }
    $commandLine=($childArgs | ForEach-Object { Format-Argument $_ }) -join ' '
    [IO.File]::WriteAllLines("$routePath.argv.txt",[string[]]@("route $route","directory $routePath",
        "program $program","arguments $commandLine"),[Text.UTF8Encoding]::new($false))
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $process=Start-Process -PassThru -WindowStyle $(if($harness){'Hidden'}elseif($painted -contains $route){'Normal'}else{$style}) -FilePath $program `
        -ArgumentList $commandLine -RedirectStandardOutput "$routePath/stdout.txt" -RedirectStandardError "$routePath/stderr.txt"
    # PowerShell 5.1 needs the handle retained for redirected-process ExitCode.
    $handle=$process.Handle
    # The engine the child was given: none for shell (its own default) and a
    # deliberately missing file for startup-failure.
    $given=if($argv -contains '--engine'){ $argv[[array]::IndexOf($argv,'--engine')+1] }else{ 'default (no --engine)' }
    [pscustomobject]@{ Route=$route; Dir=$dir; Clock=$clock; Process=$process; Started=(Get-Date); Engine=$given }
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
    $code=$job.Process.ExitCode
    $exit=if($null -eq $code){'null'}else{[string]$code}
    $harness=$job.Route -in 'crash-capture','hang-capture'
    $routeExit=@($lines | Where-Object { $_ -match '^ROUTE-EXIT -?\d+$' })
    $verdicts=@($lines | Where-Object { $_ -match '^(RESULT|ROUTE) (PASS|FAIL)\b' })
    $terminal=if($harness){ if($verdicts){ $verdicts[-1] } }elseif($routeExit){ $routeExit[-1] }
    # Review R1 step 2: what the child says it ran (gui/main.cpp writes
    # resolved-tools.txt at exit). A child that resolved another GUI, or
    # another engine than the one it was given, fails. startup-failure is
    # given a missing engine on purpose and shell picks its own default.
    $resolvedFile="$($job.Dir)/resolved-tools.txt"
    $resolved=@{}
    if(Test-Path -LiteralPath $resolvedFile){ foreach($l in Get-Content -LiteralPath $resolvedFile){ $k,$h,$p=$l -split ' ',3; if($k){ $resolved[$k]=[pscustomobject]@{Hash=$h;Path=$p} } } }
    $resolvedText=if($resolved.Count){ ($resolved.Keys | Sort-Object | ForEach-Object { "$_ $($resolved[$_].Hash.Substring(0,[Math]::Min(12,$resolved[$_].Hash.Length)))" }) -join ', ' }else{ 'not reported' }
    $foreign=@()
    if($resolved.gui -and $resolved.gui.Hash -ne $toolsBefore.gui){ $foreign+='gui' }
    if($resolved.engine -and $job.Route -notin 'startup-failure','shell' -and $resolved.engine.Hash -ne $toolsBefore.engine){ $foreign+='engine' }
    # The first applicable reason decides the status and the note.
    $why=if($timedOut){"timeout after $TimeoutMinutes min, killed"}
         elseif($foreign){"child resolved another $($foreign -join ' and ') than the run's"}
         elseif(-not (Test-Path $file)){'no checks.txt'}
         elseif(-not $lines){'empty checks.txt'}
         elseif($null -eq $code){'no exit code'}
         elseif($unexpected.Count){"exit $exit"}
         elseif($pass -eq 0 -and -not $fails.Count){'no PASS or FAIL lines'}
         elseif(-not $terminal){"no terminal line (exit $exit)"}
         elseif(-not $harness -and $routeExit.Count -gt 1){'more than one ROUTE-EXIT line'}
         elseif(-not $harness -and $terminal -ne "ROUTE-EXIT $code"){"crashed after checks: $terminal, process exit $exit"}
         elseif(@($verdicts | Where-Object { $_ -match ' FAIL\b' }).Count){"$($verdicts[-1]) without a FAIL line"}
         elseif($code -ne 0 -and -not $fails.Count){"exit $exit"}
         else{''}
    $status=if($why){'FAIL'}elseif($fails.Count){'KNOWN'}else{'PASS'}
    $note=if($why){$why}elseif($status -eq 'KNOWN'){"$($fails.Count) known"}else{''}
    $leaf=Split-Path -Leaf $job.Dir
    $where=if($leaf -ne $job.Route){" dir $leaf"}else{""}
    $text="$($job.Route) $status $pass/$($pass+$fails.Count) ${secs}s exit=$exit $note".TrimEnd()+$where
    $relative=$job.Dir.Substring($outputPath.Length+1)
    $attempt=if($relative -match '-attempt-(\d+)$'){[int]$Matches[1]}else{1}
    [IO.File]::AppendAllLines($attemptsPath,[string[]]@((@($job.Route,$attempt,$relative,$job.Started.ToString('s'),(Get-Date).ToString('s'),
        $exit,$(if($terminal){$terminal}else{'none'}),$pass,$fails.Count,$status,$job.Engine,$resolvedText) -join "`t")),[Text.UTF8Encoding]::new($false))
    # Optional observer for development runs. Report each attempt as it ends,
    # even if a later route never completes.
    if($OnResult){
        & $OnResult ([pscustomobject]@{
            Route=$job.Route; Attempt=$attempt; Directory=$relative; Status=$status; Passed=$pass; Failures=[string[]]$fails
            Seconds=$job.Clock.Elapsed.TotalSeconds; ExitCode=$code; Summary=$text
            Complete=(!$timedOut -and $null -ne $code -and ($pass+$fails.Count) -gt 0 -and
                $(if($harness){$terminal -match '^RESULT (PASS|FAIL)\b'}
                  else{$routeExit.Count -eq 1 -and $terminal -eq "ROUTE-EXIT $code"}))
        }) | Out-Null
    }
    [pscustomobject]@{ Status=$status; Dir=$job.Dir; Lines=@($text)+($unexpected | ForEach-Object { "    $_" }) }
}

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
$firstDir=@{}
foreach($route in $Routes){ $firstDir[$route]=$results[$route].Dir }
foreach($route in @($Routes | Where-Object { $results[$_].Status -eq 'FAIL' })){
    for($i=0; $i -lt $Retry -and $results[$route].Status -eq 'FAIL'; $i++){
        $first=$results[$route].Lines[0]
        # Every attempt keeps its own directory: the first where it ran,
        # attempt n in <first>-attempt-<n> (review R0, nothing is moved).
        $again=Get-Result (Start-Route $route "$($firstDir[$route])-attempt-$($i+2)")
        if($again.Status -ne 'FAIL'){
            # A pass after a failure is not a pass: report it as FLAKY.
            $again.Lines[0]=($again.Lines[0] -replace "^$([regex]::Escape($route)) $($again.Status) ","$route FLAKY ")+
                " (attempt $($i+2) $($again.Status.ToLower()); first: $first; first attempt kept in $(Split-Path -Leaf $firstDir[$route]))"
            $again.Status='FLAKY'
        }
        $results[$route]=$again
    }
}

$toolsAfter=Get-ToolHashes
$changedTools=@($tools.Keys | Where-Object { $toolsBefore[$_] -ne $toolsAfter[$_] })
$mixed=$changedTools.Count -gt 0
$tail=@("finished         $((Get-Date).ToString('yyyy-MM-dd HH:mm:ss zzz'))")
foreach($k in $changedTools){ $tail+="MIXED            tool $k changed during the run: $($toolsBefore[$k]) -> $($toolsAfter[$k])" }
$tail+="verdict          $(if($mixed){'MIXED: not a release run'}elseif($partial){'PARTIAL: diagnostic run'}else{'complete'})"
[IO.File]::AppendAllLines($manifestPath,[string[]]$tail,[Text.UTF8Encoding]::new($false))

$report=@("RUN $runId $(Split-Path -Leaf $manifestPath) sha256-at-end $(Get-Sha $manifestPath)")
foreach($route in $Routes){ $report+=$results[$route].Lines }
$bad=@($Routes | Where-Object { $results[$_].Status -eq 'FAIL' }).Count
$flaky=@($Routes | Where-Object { $results[$_].Status -eq 'FLAKY' })
$passed=@($Routes | Where-Object { $results[$_].Status -eq 'PASS' }).Count
$flakyText=if($flaky){" ($($flaky -join ','))"}else{''}
$report+="TOTAL $($Routes.Count) routes, $passed PASS, $bad FAIL, $($flaky.Count) FLAKY$flakyText, retry $Retry, $([int]$clock.Elapsed.TotalSeconds)s, parallel $Parallel$(if($mixed){', MIXED binaries'})$(if($partial){', PARTIAL'}), evidence $Out (not committed)"
$report
if($Summary){ $report | Set-Content -Encoding utf8 $Summary }
if($bad -or $mixed){ exit 1 }
