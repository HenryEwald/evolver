$ErrorActionPreference='Stop'
$final='planning/fluid/validation/R7-final-validation/final'
$base=(Get-Content "$final/base-path.txt") -join ';'
$env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
$repo=(Get-Location).Path
$out=[IO.Path]::GetFullPath((Join-Path $repo 'build-package-r7-final'))
$stage=[IO.Path]::GetFullPath((Join-Path $out 'stage'))
if($out -ne (Join-Path $repo 'build-package-r7-final') -or -not $stage.StartsWith($out+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){
    throw 'Unsafe stage target'
}
"Verified stage target $stage within explicitly named $out" | Set-Content "$final/stage-target.txt"
& packaging/windows/stage.ps1 -Out build-package-r7-final *> "$final/stage-run.txt"
if(-not $?){ exit 1 }
Copy-Item -LiteralPath "$out/build.txt" -Destination "$final/package-build.txt"
Copy-Item -LiteralPath "$stage/MANIFEST.sha256" -Destination "$final/MANIFEST.sha256"
$bad=0
$listed=0
foreach($line in Get-Content "$stage/MANIFEST.sha256"){
    $hash,$rel=$line -split '  ',2
    $listed++
    $file=Join-Path $stage $rel
    if(-not (Test-Path -LiteralPath $file) -or (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLower() -ne $hash){
        $bad++
    }
}
$before=Get-Content "$final/binaries-before.json" -Raw | ConvertFrom-Json
foreach($pair in @(@('evolver-gui.exe',0),@('evolver-engine.exe',2),@('evolver.exe',3))){
    $hash=(Get-FileHash -LiteralPath (Join-Path $stage $pair[0]) -Algorithm SHA256).Hash
    if($hash -ne $before[$pair[1]].Hash){
        $bad++
    }
    "$($pair[0]) staged=$hash validated=$($before[$pair[1]].Hash)" | Add-Content "$final/package-integrity.txt"
}
"Manifest $listed entries; differences=$bad" | Add-Content "$final/package-integrity.txt"
if($bad -ne 0){ exit 1 }
$packageOut=Join-Path $repo "$final/staged-package"
if(Test-Path $packageOut){ throw 'Package gate requires fresh output' }
New-Item -ItemType Directory $packageOut | Out-Null
$oldPath=$env:PATH
$oldEvolver=$env:EVOLVERPATH
$oldScale=$env:QT_SCALE_FACTOR
try {
    Remove-Item Env:\EVOLVERPATH -ErrorAction SilentlyContinue
    $env:PATH="$env:WINDIR\System32;$env:WINDIR;$env:WINDIR\System32\Wbem;$env:WINDIR\System32\WindowsPowerShell\v1.0"
    $env:QT_SCALE_FACTOR='1'
    $p=Start-Process -FilePath (Join-Path $stage 'evolver-gui.exe') -WorkingDirectory $stage -PassThru -WindowStyle Normal -ArgumentList @('-qwindowgeometry','1400x900+-4000+-4000','--verify-package',$packageOut) -RedirectStandardOutput "$packageOut/stdout.txt" -RedirectStandardError "$packageOut/stderr.txt"
    $handle=$p.Handle
    $p.WaitForExit()
    $code=$p.ExitCode
    "exit=$code" | Set-Content "$packageOut/exit.txt"
    $lines=Get-Content "$packageOut/checks.txt"
    $pass=@($lines | Where-Object { $_ -like 'PASS *' }).Count
    $fail=@($lines | Where-Object { $_ -like 'FAIL *' }).Count
    "staged-package PASS=$pass FAIL=$fail exit=$code; developer-machine pre-check" | Set-Content "$final/staged-package-summary.txt"
    if($null -eq $code -or $code -ne 0 -or $pass -ne 22 -or $fail -ne 0){ exit 1 }
} finally {
    $env:PATH=$oldPath
    $env:EVOLVERPATH=$oldEvolver
    $env:QT_SCALE_FACTOR=$oldScale
}
exit 0
