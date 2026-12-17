# Release receipt for one candidate (architecture review R2 step 3).
#
# Freezes what a regression run proves: source identity (commit, local diff
# and untracked-file hashes), executable and helper hashes, build paths and
# kits, graphics adapter and driver, display scale, the verification settings
# policy, fixtures, CAD mode, effective build flags, matrix version and route
# inventory total, the first-attempt summary and its retries, and named
# outstanding exceptions. Writes nothing but -Out.
#
# Review R1: each summary is joined to the run that produced it by the
# "RUN <id> <manifest>" line regressions.ps1 writes. The receipt flags a
# summary with no run line, a missing or altered manifest, a run whose GUI or
# engine hash is not this candidate's (foreign), a MIXED or PARTIAL run, a
# run ID or route given twice, and FAIL or FLAKY routes. Only a receipt with
# no such flag says "release evidence: complete".
#
# Usage (PowerShell, repository root):
#   planning/gui/validation/release-receipt.ps1 -Build build-r -Engine bin/evolver-engine.exe `
#       -Summary <first-attempt regressions summary> [-Exception 'FIX-024: ...',...] -Out receipt.txt
#
# The receipt is evidence for one candidate. Installer install, upgrade and
# uninstall are verified separately by packaging/windows/selftest.ps1 on a
# staged package; a scratch deployment into bin/ is not an install.
param([Parameter(Mandatory)][string]$Build,[string]$Engine='bin/evolver-engine.exe',
      [string[]]$Summary,[string[]]$Exception,[Parameter(Mandatory)][string]$Out)
# git prints CRLF warnings on stderr; they are not failures.
$ErrorActionPreference='Continue'
# powershell -File passes one string; a comma list names several summaries.
$Summary=@($Summary | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
$root=(Resolve-Path (Join-Path $here '../../..')).Path
Push-Location $root
try {
$r=[Collections.Generic.List[string]]::new()
function Add($k,$v){ $r.Add(('{0,-22} {1}' -f $k,$v)) }
function Sha($path){ (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLower() }
function TextSha([string]$text){
    $sha=[Security.Cryptography.SHA256]::Create()
    ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($text))) -replace '-','').ToLower()
}

$r.Add("Surface Evolver desktop release receipt")
Add 'created' (Get-Date).ToString('yyyy-MM-dd HH:mm:ss zzz')
Add 'host' "$env:COMPUTERNAME, $((Get-CimInstance Win32_OperatingSystem).Caption) build $([Environment]::OSVersion.Version.Build)"

# Source identity. The diff hash covers tracked edits; untracked files are
# hashed by path and content, so the same tree always gives the same values.
$head=(git rev-parse HEAD).Trim()
Add 'commit' "$head ($((git log -1 --format=%s).Trim()))"
$diff=(git -c core.safecrlf=false -c core.autocrlf=false diff --binary HEAD 2>$null) -join "`n"
$changed=@(git -c core.safecrlf=false diff --name-only HEAD 2>$null)
Add 'tracked diff' "$($changed.Count) files, sha256 $(TextSha $diff)"
# Windows PowerShell 5.1 decodes native output in the OEM code page, and git
# quotes non-ASCII paths; read the list as UTF-8 so a path such as save-λ.evw
# names a file that exists.
$consoleEncoding=[Console]::OutputEncoding
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
try { $untracked=@(git -c core.quotepath=false ls-files --others --exclude-standard | Sort-Object) }
finally { [Console]::OutputEncoding=$consoleEncoding }
$untrackedText=($untracked | ForEach-Object { "$_ $(Sha $_)" }) -join "`n"
Add 'untracked' "$($untracked.Count) files, sha256 $(TextSha $untrackedText)"

# Executables and helpers.
$exes=@("$Build/gui/bin/evolver-gui.exe","$Build/gui/bin/evolver-mcp.exe","$Build/gui/bin/evolver-gui-unit.exe",
        "$Build/gui/bin/evolver-cadimport.exe",$Engine)
foreach($e in $exes){
    if(Test-Path -LiteralPath $e){ Add (Split-Path -Leaf $e) "$(Sha $e) $((Get-Item -LiteralPath $e).LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')) $e" }
    else { Add (Split-Path -Leaf $e) "absent ($e)" }
}
foreach($b in 'evolver-gui.exe','evolver-mcp.exe','evolver-engine.exe'){
    $shipped="bin/$b"; $built=if($b -eq 'evolver-engine.exe'){$Engine}else{"$Build/gui/bin/$b"}
    if((Test-Path $shipped) -and (Test-Path $built)){
        Add "bin/$b" $(if((Sha $shipped) -eq (Sha $built)){'matches the candidate'}else{'DIFFERS from the candidate'})
    }
}

# Kits and flags from the build cache.
$cache=if(Test-Path "$Build/CMakeCache.txt"){ Get-Content "$Build/CMakeCache.txt" }else{ @() }
function CacheValue($name){ ($cache | Where-Object { $_ -match "^${name}:" } | Select-Object -First 1) -replace '^[^=]*=','' }
Add 'build tree' (Resolve-Path $Build).Path
Add 'generator' "$(CacheValue CMAKE_GENERATOR), $(CacheValue CMAKE_BUILD_TYPE)"
$compiler=CacheValue CMAKE_CXX_COMPILER
Add 'compiler' $(if($compiler){"$compiler ($((& $compiler --version | Select-Object -First 1)))"}else{'unknown (no build cache)'})
Add 'Qt' "$(CacheValue CMAKE_PREFIX_PATH) ($((Get-Item 'C:\Qt\6.8.3\mingw_64\bin\Qt6Core.dll').VersionInfo.ProductVersion))"
$occt=CacheValue EVOLVER_WITH_OCCT
Add 'CAD mode' "EVOLVER_WITH_OCCT=$occt, helper $(if(Test-Path "$Build/gui/bin/evolver-cadimport.exe"){'present'}else{'absent'})"
$flags=@('EVOLVER_BUILD_CLI','EVOLVER_BUILD_GUI','EVOLVER_BUILD_MCP','EVOLVER_WITH_OCCT','CMAKE_CXX_FLAGS','CMAKE_CXX_FLAGS_RELEASE') |
    ForEach-Object { "$_=$(CacheValue $_)" }
Add 'flags' ($flags -join '; ')

# Graphics and display.
foreach($v in Get-CimInstance Win32_VideoController){
    Add 'graphics' "$($v.Name), driver $($v.DriverVersion) ($($v.DriverDate.ToString('yyyy-MM-dd'))), $($v.CurrentHorizontalResolution)x$($v.CurrentVerticalResolution)"
}
$dpi=(Get-ItemProperty 'HKCU:\Control Panel\Desktop\WindowMetrics' -Name AppliedDPI -ErrorAction SilentlyContinue).AppliedDPI
Add 'display scale' $(if($dpi){"$dpi dpi ($([math]::Round($dpi/96,2))x)"}else{'unknown'})

# Verification policy and fixtures.
Add 'settings seed' 'each route: fresh INI store in <route>/settings and checkpoint store in <route>/checkpoint-store (gui/main.cpp); test-mode routes use their profile'
$fixtures=@(Get-ChildItem fe -File | Sort-Object Name)
Add 'fixtures' "fe/ $($fixtures.Count) files, sha256 $(TextSha (($fixtures | ForEach-Object { "$($_.Name) $(Sha $_.FullName)" }) -join "`n"))"

# Matrix version and inventory.
$matrixFiles='planning/gui/validation/regression-routes.txt','planning/gui/validation/route-exceptions.txt','planning/gui/validation/regressions.ps1',
    'gui/verificationroutes.inc','planning/gui/validation/verification-routes.ps1'
Add 'matrix' "sha256 $(TextSha (($matrixFiles | ForEach-Object { Sha $_ }) -join ' '))"
$inventory=& powershell -NoProfile -File "$here/route-inventory.ps1" -Quiet 2>&1 | Select-Object -Last 1
Add 'inventory' $inventory

# First results and retries, as recorded by regressions.ps1 -Summary, each
# joined to its run manifest (review R1).
$candidate=@{ gui=$(if(Test-Path "$Build/gui/bin/evolver-gui.exe"){Sha "$Build/gui/bin/evolver-gui.exe"}else{'absent'})
              engine=$(if(Test-Path -LiteralPath $Engine){Sha $Engine}else{'absent'}) }
$flags=[Collections.Generic.List[string]]::new()
$seenRuns=@{}; $seenRoutes=@{}
foreach($s in $Summary){
    if(-not (Test-Path -LiteralPath $s)){ Add 'summary' "$s MISSING"; $flags.Add("missing summary $s"); continue }
    $lines=@(Get-Content -LiteralPath $s)
    $total=$lines | Where-Object { $_ -like 'TOTAL *' } | Select-Object -Last 1
    Add 'summary' "$s sha256 $(Sha $s)"
    Add '  total' $total
    $run=$lines | Where-Object { $_ -match '^RUN \S+ \S+ sha256-at-end [0-9a-f]{64}$' } | Select-Object -First 1
    if(-not $run){ Add '  run' 'no RUN line: not joined to what ran'; $flags.Add("$s has no run record") }
    else {
        $null,$id,$leaf,$null,$manifestSha=$run -split ' '
        if($seenRuns.ContainsKey($id)){ $flags.Add("run $id given twice ($($seenRuns[$id]), $s)") } else { $seenRuns[$id]=$s }
        $evidence=if($total -match ', evidence (.+) \(not committed\)$'){ $Matches[1] }
        $manifest=if($evidence){ Join-Path $evidence $leaf }
        if(-not $manifest -or -not (Test-Path -LiteralPath $manifest)){ Add '  run' "$id manifest missing ($manifest)"; $flags.Add("run $id manifest missing") }
        elseif((Sha $manifest) -ne $manifestSha){ Add '  run' "$id manifest changed since the run"; $flags.Add("run $id manifest altered") }
        else {
            $m=@(Get-Content -LiteralPath $manifest)
            function Field($name){ ($m | Where-Object { $_ -match "^$name +" } | Select-Object -First 1) -replace "^$name +",'' }
            $verdict=Field 'verdict'
            Add '  run' "$id head $(Field 'head'), $(Field 'dirty'), verdict $verdict"
            if($verdict -ne 'complete'){ $flags.Add("run $id is $verdict") }
            foreach($t in 'gui','engine'){
                $hash=((Field "tool $t") -split ' ')[0]
                if($hash -ne $candidate[$t]){ Add '  foreign' "$t $hash is not the candidate's $($candidate[$t])"; $flags.Add("run $id used a foreign $t") }
            }
        }
    }
    foreach($l in $lines | Where-Object { $_ -match '^\S+ (PASS|FAIL|FLAKY|KNOWN) \d+/\d+ ' }){
        $route=($l -split ' ')[0]
        if($seenRoutes.ContainsKey($route)){ $flags.Add("route $route reported twice ($($seenRoutes[$route]), $s)") } else { $seenRoutes[$route]=$s }
    }
    foreach($l in $lines | Where-Object { $_ -match '^\S+ (FAIL|FLAKY|KNOWN) ' }){
        Add '  not passed' $l
        if($l -match '^\S+ (FAIL|FLAKY) '){ $flags.Add("route $(($l -split ' ')[0]) $($Matches[1])") }
    }
}
if(-not $Summary){ Add 'summary' 'none given: no regression result is claimed'; $flags.Add('no summary') }
foreach($f in $flags){ Add 'flag' $f }
Add 'release evidence' $(if($flags.Count){"incomplete ($($flags.Count) flags)"}else{'complete'})
foreach($e in $Exception){ Add 'exception' $e }
if(-not $Exception){ Add 'exception' 'none named' }
Add 'install lifecycle' 'not covered by this receipt; see packaging/windows/selftest.ps1 evidence for the staged package'
$r | Set-Content -Encoding utf8 $Out
$r
} finally { Pop-Location }
exit 0
