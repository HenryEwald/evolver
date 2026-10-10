param([string]$Scale,[string]$Suffix)
$ErrorActionPreference='Stop'
$final='planning/fluid/validation/R7-final-validation/final'
$repo=(Get-Location).Path
$out=Join-Path $repo "build-21-gui/r7-final-fluid-walls-scale$Suffix"
$evidence=Join-Path $repo "$final/fluid-walls-scale$Suffix"
if(Test-Path $out){ throw 'Scale route requires fresh output' }
if(Test-Path $evidence){ throw 'Scale evidence requires fresh output' }
New-Item -ItemType Directory $out | Out-Null
$base=(Get-Content "$final/base-path.txt") -join ';'
$oldPath=$env:PATH
$oldEvolver=$env:EVOLVERPATH
$oldScale=$env:QT_SCALE_FACTOR
try {
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    $env:EVOLVERPATH="$repo/fe;$repo/doc"
    $env:QT_SCALE_FACTOR=$Scale
    $gui=Join-Path $repo 'build-21-gui/gui/bin/evolver-gui.exe'
    $engine=Join-Path $repo 'build-native/bin/evolver-engine.exe'
    $p=Start-Process -FilePath $gui -PassThru -WindowStyle Normal -ArgumentList @('-qwindowgeometry','1600x960+-4000+-4000','--engine',$engine,'--model','fe/cube.fe','--directory','.','--verify-fluid-walls',$out) -RedirectStandardOutput "$out/stdout.txt" -RedirectStandardError "$out/stderr.txt"
    $handle=$p.Handle
    $p.WaitForExit()
    $code=$p.ExitCode
    "exit=$code" | Set-Content "$out/exit.txt"
    Copy-Item -LiteralPath $out -Destination $evidence -Recurse
    $lines=Get-Content "$out/checks.txt"
    $pass=@($lines | Where-Object { $_ -like 'PASS *' }).Count
    $fail=@($lines | Where-Object { $_ -like 'FAIL *' }).Count
    "fluid-walls scale=$Scale PASS=$pass FAIL=$fail exit=$code" | Add-Content "$final/fluid-walls-scales.txt"
    if($null -eq $code -or $code -ne 0 -or $pass -ne 159 -or $fail -ne 0){ exit 1 }
} finally {
    $env:PATH=$oldPath
    $env:EVOLVERPATH=$oldEvolver
    $env:QT_SCALE_FACTOR=$oldScale
}
exit 0
