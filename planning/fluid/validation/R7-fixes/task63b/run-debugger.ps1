param([string]$Route,[string]$Tag='')
$root='planning/fluid/validation/R7-fixes/task63b'
$oldPath=$env:PATH
$oldScale=$env:QT_SCALE_FACTOR
$oldEvolverPath=$env:EVOLVERPATH
try {
    $base=(Get-Content planning/fluid/validation/R7-final-validation/final/base-path.txt) -join ';'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    $env:QT_SCALE_FACTOR='1'
    $env:EVOLVERPATH="$PWD/fe;$PWD/doc"
    $engine=(Resolve-Path build-native/bin/evolver-engine.exe).Path
    $out="build-21-gui/r7-task63b-gdb-$Route$Tag"
    if(Test-Path -LiteralPath $out){throw 'Debugger evidence output must be fresh'}
    New-Item -ItemType Directory -Path $out | Out-Null
    $argv=@('-batch','-x',"$root/crash.gdb",'--args','build-21-gui/gui/bin/evolver-gui.exe','-qwindowgeometry','1600x960+-4000+-4000','--engine',$engine,'--model','fe/cube.fe','--directory','.',"--verify-$Route",$out)
    $process=Start-Process -PassThru -WindowStyle Hidden -FilePath C:/Qt/Tools/mingw1310_64/bin/gdb.exe -ArgumentList $argv -RedirectStandardOutput "$root/gdb-$Route$Tag-stdout.txt" -RedirectStandardError "$root/gdb-$Route$Tag-stderr.txt"
    $handle=$process.Handle
    $process.WaitForExit()
    "debugger exit=$($process.ExitCode)" | Set-Content "$root/gdb-$Route$Tag-exit.txt"
    exit $process.ExitCode
} finally {
    $env:PATH=$oldPath
    $env:QT_SCALE_FACTOR=$oldScale
    $env:EVOLVERPATH=$oldEvolverPath
}
