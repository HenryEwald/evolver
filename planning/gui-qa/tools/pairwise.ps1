# GUI quality campaign pairwise scenario driver (GOAL.md phase 3).
#
# Runs the --verify-qa-pairwise route once per QT_SCALE_FACTOR, one process at
# a time (the route drives the keyboard, so it needs the foreground), with an
# off-desktop window. Each process runs the cases of planning/gui-qa/pairwise.tsv
# whose scale matches. Prints one summary line per scale and the failing cases.
# Raw evidence (results.tsv, failure screenshots) stays under -Out (untracked).
#
# Usage (PowerShell, repository root):
#   planning/gui-qa/tools/pairwise.ps1 [-Build build-qa-gui]
#       [-Engine build-qa-native/bin/evolver-engine.exe] [-Scales 1,1.25,1.5,2]
#       [-Families file,view] [-Cases PW-file-001,...] [-Limit n]
#       [-Out build-qa-gui/pairwise]
param([string]$Build='build-qa-gui',[string]$Engine='build-qa-native/bin/evolver-engine.exe',
      [string[]]$Scales=@('1','1.25','1.5','2'),[string[]]$Families,[string[]]$Cases,[int]$Limit=0,
      [string]$Out,[int]$TimeoutSec=3600)
$ErrorActionPreference='Stop'
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
if(-not $Out){ $Out="$Build/pairwise" }
$gui="$Build/gui/bin/evolver-gui.exe"
if(-not (Test-Path $gui)){ throw "no GUI build at $gui" }
$engine=(Resolve-Path -LiteralPath $Engine).Path
if($Families){ $env:QA_PAIRWISE_FAMILIES=$Families -join ',' } else { Remove-Item env:QA_PAIRWISE_FAMILIES -ErrorAction SilentlyContinue }
if($Cases){ $env:QA_PAIRWISE_CASES=$Cases -join ',' } else { Remove-Item env:QA_PAIRWISE_CASES -ErrorAction SilentlyContinue }
if($Limit -gt 0){ $env:QA_PAIRWISE_LIMIT="$Limit" } else { Remove-Item env:QA_PAIRWISE_LIMIT -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force $Out | Out-Null
$bad=0
foreach($scale in $Scales){
    $dir="$Out/scale-$scale"
    if(Test-Path $dir){ Remove-Item -Recurse -Force -LiteralPath $dir }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $env:QT_SCALE_FACTOR=$scale
    $argv=@('-qwindowgeometry','1600x960+-4000+-4000','--engine',$engine,'--model','fe/cube.fe','--directory','.',
            '--verify-qa-pairwise',$dir)
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $p=Start-Process -PassThru -FilePath $gui -ArgumentList $argv `
        -RedirectStandardOutput "$dir/stdout.txt" -RedirectStandardError "$dir/stderr.txt"
    $null=$p.Handle
    if(-not $p.WaitForExit($TimeoutSec*1000)){ $p.Kill(); $status='HANG' }
    else { $status=if($p.ExitCode -eq 0){'PASS'}else{"FAIL($($p.ExitCode))"} }
    if($status -ne 'PASS'){ $bad++ }
    $lines=if(Test-Path "$dir/checks.txt"){ Get-Content "$dir/checks.txt" }else{ @('no checks.txt') }
    "scale $scale $status $([int]$clock.Elapsed.TotalSeconds)s $(($lines | Where-Object { $_ -like 'cases run*' }) -join '')"
    $lines | Where-Object { $_ -like 'FAIL *' } | ForEach-Object { "    $_" }
    if(Test-Path "$dir/results.tsv"){
        Import-Csv "$dir/results.tsv" -Delimiter "`t" | Where-Object { $_.result -eq 'FAIL' } |
            ForEach-Object { "    $($_.case) $($_.input) $($_.control): $($_.detail)" }
    }
}
Remove-Item env:QT_SCALE_FACTOR -ErrorAction SilentlyContinue
if($bad){ exit 1 }
