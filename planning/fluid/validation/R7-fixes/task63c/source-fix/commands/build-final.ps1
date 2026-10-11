$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$systemPath=$env:PATH
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$systemPath
& 'C:\Qt\Tools\mingw1310_64\bin\g++.exe' --version *> "$evidence/final-toolchain.txt"
& 'C:\Qt\6.8.3\mingw_64\bin\qmake.exe' -query QT_VERSION >> "$evidence/final-toolchain.txt"
& cmake --build build-21-gui --parallel 2 *> "$evidence/final-build-gui.txt"
$guiBuildExit=$LASTEXITCODE
$guiBuildExit | Set-Content -Encoding ascii "$evidence/final-build-gui-exit.txt"
if($guiBuildExit -ne 0){ exit $guiBuildExit }
$env:PATH='C:\Users\Henry\TDM-GCC-64\bin;'+$systemPath
& 'C:\Users\Henry\TDM-GCC-64\bin\gcc.exe' --version >> "$evidence/final-toolchain.txt"
& cmake --build build-native --parallel 2 *> "$evidence/final-build-native.txt"
$nativeBuildExit=$LASTEXITCODE
$nativeBuildExit | Set-Content -Encoding ascii "$evidence/final-build-native-exit.txt"
if($nativeBuildExit -ne 0){ exit $nativeBuildExit }
$paths='build-21-gui/gui/bin/evolver-gui.exe','build-21-gui/gui/bin/evolver-gui-unit.exe','build-native/bin/evolver-engine.exe','build-native/bin/evolver.exe'
$hashes=@($paths | ForEach-Object { Get-FileHash -Algorithm SHA256 -LiteralPath $_ })
$hashes | ConvertTo-Json | Set-Content -Encoding utf8 "$evidence/binaries-final.json"
if($hashes[2].Hash -ne 'AA0608CCA3EAEB00AA0C0B75DD958C0D7842D22C7BDA2ADFBED4B5F855E91FC3'){ throw 'Engine binary changed' }
if($hashes[3].Hash -ne 'D1F94FFE25383B47891D5894B43EDB96521AE5DB01FD1656F654C4D4A91A44CA'){ throw 'CLI binary changed' }
