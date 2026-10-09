$ErrorActionPreference = 'Stop'
$failures = 0
$passes = 0
function Assert-Check([bool]$Condition, [string]$Description) {
    if ($Condition) {
        $script:passes++
        Write-Host "PASS $Description"
    } else {
        $script:failures++
        Write-Host "FAIL $Description"
    }
}
function Read-Number([string]$Text, [string]$Label) {
    $match = [regex]::Match($Text, [regex]::Escape($Label) + '\s+([-+0-9.eE]+)')
    if (!$match.Success) {
        throw "Missing observation $Label"
    }
    return [double]::Parse($match.Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
}
function Read-Run([string]$Name) {
    $process = [IO.File]::ReadAllText("$PSScriptRoot/$Name.process.txt")
    Assert-Check ($process.Contains('completed=True') -and $process.Contains('exit=0')) "$Name completed exit zero"
    Assert-Check ([string]::IsNullOrWhiteSpace([IO.File]::ReadAllText("$PSScriptRoot/$Name.stderr.txt"))) "$Name no diagnostics"
    return [IO.File]::ReadAllText("$PSScriptRoot/$Name.stdout.txt")
}
$refFirst = Read-Run 'reference-recovered-first'
$refRepeat = Read-Run 'reference-recovered-repeat'
$genFirst = Read-Run 'generated-recovered-first'
$genRepeat = Read-Run 'generated-recovered-repeat'
$refEnergy = Read-Number $refFirst 'RECOVERED_ENERGY'
$genEnergy = Read-Number $genFirst 'RECOVERED_ENERGY'
$relativeError = [Math]::Abs($genEnergy - $refEnergy) / [Math]::Abs($refEnergy)
Assert-Check ($relativeError -le 0.005) "converged catenoid relative energy $relativeError <= unchanged 0.005"
foreach ($pair in @(@($refFirst, $refRepeat), @($genFirst, $genRepeat))) {
    $energy = Read-Number $pair[0] 'RECOVERED_ENERGY'
    $repeat = Read-Number $pair[1] 'RECOVERED_ENERGY'
    $replayError = [Math]::Abs($repeat - $energy) / [Math]::Abs($energy)
    Assert-Check ($replayError -le 1e-12) "successful fresh original+recovery CLI repeat relative energy $replayError <= 1e-12"
}
foreach ($run in @($refFirst, $refRepeat, $genFirst, $genRepeat)) {
    Assert-Check ((Read-Number $run 'RECOVERED_ENERGY_DELTA') -le 1e-10) 'recovered energy satisfies unchanged 1e-10 criterion'
    $steps = [regex]::Match($run, 'RECOVERED_ENERGY_DELTA\s+[-+0-9.eE]+\s+STEPS\s+(\d+)')
    Assert-Check ($steps.Success -and [int]$steps.Groups[1].Value -ge 20 -and [int]$steps.Groups[1].Value -lt 10000) 'recovery converged without exhausting its predeclared cap'
    Assert-Check ((Read-Number $run 'RECOVERED_RING_RESIDUAL') -le 1e-10) 'recovered contacts stay on rings'
    Assert-Check ($run -match 'RECOVERED_COUNTS\s+\d+\s+\d+\s+\d+\s+0') 'recovered model has no volume body'
}
foreach ($name in @('unsampled-fixed', 'unsampled-sliding')) {
    $run = Read-Run $name
    Assert-Check ((Read-Number $run 'UNBOUND_RIM') -eq 0 -and (Read-Number $run 'REFINED_UNBOUND_RIM') -eq 0) "$name retains every exterior membership through refinement"
    Assert-Check ((Read-Number $run 'JOINT_FIXED') -eq 1 -and (Read-Number $run 'REFINED_JOINT_FIXED') -eq 1) "$name unsampled joint is present and fixed"
    Assert-Check ((Read-Number $run 'JOINT_RESIDUAL') -le 1e-10 -and (Read-Number $run 'REFINED_JOINT_RESIDUAL') -le 1e-10) "$name joint geometry survives r2 and g10"
    Assert-Check ((Read-Number $run 'CONTACTS') -eq 37 -and (Read-Number $run 'REFINED_CONTACTS') -eq 148) "$name boundary contacts refine exactly fourfold"
    $initialFixed = Read-Number $run 'FIXED_RIM'
    $refinedFixed = Read-Number $run 'REFINED_FIXED_RIM'
    $correctFixed = if ($name -eq 'unsampled-fixed') { $initialFixed -eq 37 -and $refinedFixed -eq 148 } else { $initialFixed -eq 0 -and $refinedFixed -eq 0 }
    Assert-Check $correctFixed "$name preserves optional fixed on every rim edge"
    Assert-Check ([Math]::Abs((Read-Number $run 'REFINED_AREA') - 2) -le 1e-10) "$name retains planar area 2"
}
$ghost = Read-Run 'ghost-face'
Assert-Check ((Read-Number $ghost 'LOAD_AREA') -eq 2 -and $ghost -match 'LOAD_COUNTS\s+\d+\s+\d+\s+144\s+0') 'Ghost dependency resolves but contributes no facets or bodies'
$named = Read-Run 'named-solve'
Assert-Check ((Read-Number $named 'DECLARED_EPS') -eq 1e-10) 'native runtime parameter eps is declared at its validated value'
Assert-Check ($named.Contains('NAMED_ENERGY') -and $named.Contains('> eps+(0)')) 'native production fluid_solve runs with runtime tolerance and static dependency inlined'
$static = Read-Run 'static-tolerance'
Assert-Check (!$static.Contains('> eps') -and $static.Contains('> 1e-10')) 'native static tolerance loads as validated numeric expression'
foreach ($name in @('catenoid', 'unsampled-fixed', 'unsampled-sliding', 'ghost-face', 'named-tolerance', 'static-tolerance')) {
    $serialized = [IO.File]::ReadAllText("$PSScriptRoot/$name.evfd").Replace("`r`n", "`n")
    $sha = [Security.Cryptography.SHA256]::Create()
    $hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($serialized))).Replace('-', '').ToLowerInvariant()
    $sha.Dispose()
    $header = [IO.File]::ReadLines("$PSScriptRoot/$name.fe") | Select-Object -First 1
    Assert-Check ($header.EndsWith('sha256 ' + $hash)) "$name canonical design hash matches production provenance"
}
Write-Output "$passes passed, $failures failed"
if ($failures) {
    exit 1
}
exit 0
