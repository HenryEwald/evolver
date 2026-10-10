$root='planning/fluid/validation/R7-fixes/task63b'
$oldPath=$env:PATH
try {
    $base=(Get-Content planning/fluid/validation/R7-final-validation/final/base-path.txt) -join ';'
    $env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
    & cmake --build build-21-gui --parallel 2 *> "$root/gui-final-build.txt"
    $guiCode=$LASTEXITCODE
    "exit=$guiCode" | Set-Content "$root/gui-final-build-exit.txt"
    if($guiCode){exit $guiCode}
    $env:PATH='C:/Users/Henry/TDM-GCC-64/bin;'+$base
    & cmake --build build-native --parallel 2 *> "$root/native-final-build.txt"
    $nativeCode=$LASTEXITCODE
    "exit=$nativeCode" | Set-Content "$root/native-final-build-exit.txt"
    exit $nativeCode
} finally {
    $env:PATH=$oldPath
}
