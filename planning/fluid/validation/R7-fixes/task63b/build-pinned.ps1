$root='planning/fluid/validation/R7-fixes/task63b'
$oldPath=$env:PATH
$oldScale=$env:QT_SCALE_FACTOR
try {
    $base=(Get-Content planning/fluid/validation/R7-final-validation/final/base-path.txt) -join ';'
    $env:QT_SCALE_FACTOR='1'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    & C:/Qt/Tools/mingw1310_64/bin/g++.exe --version *> "$root/gui-compiler.txt"
    & cmake --build build-21-gui --clean-first --parallel 2 *> "$root/gui-clean-build.txt"
    $guiCode=$LASTEXITCODE
    "exit=$guiCode" | Set-Content "$root/gui-clean-build-exit.txt"
    if($guiCode){exit $guiCode}
    $env:PATH='C:/Users/Henry/TDM-GCC-64/bin;'+$base
    & C:/Users/Henry/TDM-GCC-64/bin/gcc.exe --version *> "$root/native-compiler.txt"
    & cmake --build build-native --parallel 2 *> "$root/native-build.txt"
    $nativeCode=$LASTEXITCODE
    "exit=$nativeCode" | Set-Content "$root/native-build-exit.txt"
    exit $nativeCode
} finally {
    $env:PATH=$oldPath
    $env:QT_SCALE_FACTOR=$oldScale
}
