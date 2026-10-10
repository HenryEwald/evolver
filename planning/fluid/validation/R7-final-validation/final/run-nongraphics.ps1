$ErrorActionPreference='Continue'
$final='planning/fluid/validation/R7-final-validation/final'
$base=(Get-Content "$final/base-path.txt") -join ';'
$env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$base
ctest --test-dir build-21-gui -R gui-unit -V --output-on-failure *> "$final/gui-unit.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/gui-unit-exit.txt"
if($code -ne 0){ exit $code }
ctest --test-dir build-protocol --output-on-failure *> "$final/protocol-ctest.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/protocol-ctest-exit.txt"
if($code -ne 0){ exit $code }
py -3 gui/protocol/test_protocol.py build-protocol/bin/protocol-mock-engine.exe -v *> "$final/protocol-mock.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/protocol-mock-exit.txt"
if($code -ne 0){ exit $code }
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe *> "$final/protocol-real.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/protocol-real-exit.txt"
if($code -ne 0){ exit $code }
py -3 "$final/numerical/run-24-numerical.py" *> "$final/numerical-run.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/numerical-exit.txt"
if($code -ne 0){ exit $code }
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake *> "$final/native-smoke.txt"
$code=$LASTEXITCODE
"exit=$code" | Set-Content "$final/native-smoke-exit.txt"
exit $code

