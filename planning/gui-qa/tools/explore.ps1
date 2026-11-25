# GUI quality campaign exploration harness driver (GOAL.md phase 2).
#
# Runs the --verify-qa-explore route once per QT_SCALE_FACTOR, in parallel,
# with off-desktop windows, and prints one summary line per scale plus the
# detector totals. Raw evidence (screenshots, findings.tsv) stays under -Out,
# which must be inside the build tree (untracked).
#
# Usage (PowerShell, repository root):
#   planning/gui-qa/tools/explore.ps1 [-Build build-qa-gui]
#       [-Engine build-qa-native/bin/evolver-engine.exe] [-Model fe/cube.fe]
#       [-Scales 1,1.25,1.5,2] [-Out build-qa-gui/explore]
#       [-Sizes 1024x640,...] [-Themes 0,1,2] [-Presentations studio,legacy]
#       [-Workspaces 0,1,2]
param([string]$Build='build-qa-gui',[string]$Engine='build-qa-native/bin/evolver-engine.exe',
      [string]$Model='fe/cube.fe',[string[]]$Scales=@('1','1.25','1.5','2'),[string]$Out,
      [string[]]$Sizes,[string[]]$Themes,[string[]]$Presentations,[string[]]$Workspaces,[int]$TimeoutSec=1800)
$ErrorActionPreference='Stop'
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
if(-not $Out){ $Out="$Build/explore" }
$gui="$Build/gui/bin/evolver-gui.exe"
if(-not (Test-Path $gui)){ throw "no GUI build at $gui" }
$engine=(Resolve-Path -LiteralPath $Engine).Path
foreach($pair in @(@('QA_EXPLORE_SIZES',$Sizes),@('QA_EXPLORE_THEMES',$Themes),
                   @('QA_EXPLORE_PRESENTATIONS',$Presentations),@('QA_EXPLORE_WORKSPACES',$Workspaces))){
    if($pair[1]){ Set-Item "env:$($pair[0])" ($pair[1] -join ',') } else { Remove-Item "env:$($pair[0])" -ErrorAction SilentlyContinue }
}
New-Item -ItemType Directory -Force $Out | Out-Null
$jobs=@()
foreach($scale in $Scales){
    $dir="$Out/scale-$scale"
    if(Test-Path $dir){ Remove-Item -Recurse -Force -LiteralPath $dir }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $env:QT_SCALE_FACTOR=$scale
    $argv=@('-qwindowgeometry','1600x960+-4000+-4000','--engine',$engine,'--model',$Model,'--directory','.',
            '--verify-qa-explore',$dir)
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $p=Start-Process -PassThru -FilePath $gui -ArgumentList $argv `
        -RedirectStandardOutput "$dir/stdout.txt" -RedirectStandardError "$dir/stderr.txt"
    $null=$p.Handle
    $jobs+=[pscustomobject]@{Scale=$scale;Dir=$dir;Process=$p;Clock=$clock}
}
Remove-Item env:QT_SCALE_FACTOR -ErrorAction SilentlyContinue
$bad=0
foreach($j in $jobs){
    if(-not $j.Process.WaitForExit($TimeoutSec*1000)){ $j.Process.Kill(); $status='HANG' }
    else { $status=if($j.Process.ExitCode -eq 0){'PASS'}else{'FAIL'} }
    if($status -ne 'PASS'){ $bad++ }
    $lines=if(Test-Path "$($j.Dir)/checks.txt"){ Get-Content "$($j.Dir)/checks.txt" }else{ @('no checks.txt') }
    $states=($lines | Where-Object { $_ -like 'states *' }) -join ''
    "scale $($j.Scale) $status $([int]$j.Clock.Elapsed.TotalSeconds)s $states"
    $lines | Where-Object { $_ -like 'detector *' -or $_ -like 'FAIL *' } | ForEach-Object { "    $_" }
}
if($bad){ exit 1 }
