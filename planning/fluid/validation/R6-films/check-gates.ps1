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
        throw "Missing numeric observation $Label"
    }
    return [double]::Parse($match.Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
}
function Read-Run([string]$Name) {
    $process = [IO.File]::ReadAllText("$PSScriptRoot/$Name.process.txt")
    Assert-Check ($process.Contains('completed=True') -and $process.Contains('exit=0')) "$Name completed with exit zero"
    $stderr = [IO.File]::ReadAllText("$PSScriptRoot/$Name.stderr.txt")
    Assert-Check ([string]::IsNullOrWhiteSpace($stderr)) "$Name has no stderr diagnostics"
    return [IO.File]::ReadAllText("$PSScriptRoot/$Name.stdout.txt")
}
$reference = Read-Run 'reference-complete-first'
$generated = Read-Run 'generated-full-first'
$repeat = Read-Run 'generated-full-repeat'
$referenceEnergy = Read-Number $reference 'SETTLED_ENERGY'
$generatedEnergy = Read-Number $generated 'SETTLED_ENERGY'
$repeatEnergy = Read-Number $repeat 'SETTLED_ENERGY'
$relativeError = [Math]::Abs($generatedEnergy - $referenceEnergy) / [Math]::Abs($referenceEnergy)
$repeatError = [Math]::Abs($repeatEnergy - $generatedEnergy) / [Math]::Abs($generatedEnergy)
Assert-Check ($relativeError -le 0.005) "catenoid relative energy $relativeError <= 0.005"
Assert-Check ($repeatError -le 1e-12) "successful fresh full CLI repeat relative energy $repeatError <= 1e-12"
foreach ($run in @($reference, $generated, $repeat)) {
    $delta = Read-Number $run 'SETTLED_ENERGY_DELTA'
    Assert-Check ($delta -le 1e-10) "settled energy delta $delta <= unchanged 1e-10 criterion"
    $residual = Read-Number $run 'SETTLED_RING_RESIDUAL'
    Assert-Check ($residual -le 1e-10) "settled ring residual $residual <= 1e-10 m"
    Assert-Check ($run -match 'SETTLED_COUNTS\s+\d+\s+\d+\s+\d+\s+0') 'film has zero volume bodies'
}
foreach ($name in @('refine-fixed', 'refine-sliding')) {
    $run = Read-Run $name
    $previousEdges = 0
    $previousLength = 0
    foreach ($level in 0..2) {
        $length = Read-Number $run "R${level}_LENGTH"
        $residual = Read-Number $run "R${level}_RESIDUAL"
        $counts = [regex]::Match($run, "R${level}_COUNTS\s+(\d+)\s+(\d+)")
        if (!$counts.Success) {
            throw 'Missing ring refinement counts'
        }
        $edges = [int]$counts.Groups[1].Value
        $vertices = [int]$counts.Groups[2].Value
        Assert-Check ($residual -le 1e-10 -and $edges -eq $vertices) "$name R$level ring membership/geometry"
        if ($level -gt 0) {
            $ratio = $length / $previousLength
            Assert-Check ($edges -eq 2 * $previousEdges -and $ratio -ge 0.49 -and $ratio -le 0.51) "$name R$level seam-safe refinement, ratio=$ratio"
        }
        $previousEdges = $edges
        $previousLength = $length
    }
}
$line = Read-Run 'probe-line'
foreach ($label in @('CHAIN_RESIDUAL', 'CHAIN_REFINED_RESIDUAL', 'CHAIN_CORNER0',
    'CHAIN_CORNER1', 'CHAIN_CORNER2', 'CHAIN_CORNER3', 'CHAIN_SETTLED_B1',
    'CHAIN_SETTLED_B2', 'CHAIN_SETTLED_B3', 'CHAIN_SETTLED_B4')) {
    Assert-Check ((Read-Number $line $label) -le 1e-10) "$label geometry remains on its finite frame"
}
Assert-Check ([Math]::Abs((Read-Number $line 'CHAIN_SETTLED_AREA') - 2) -le 1e-10) 'line film retains known planar area 2'
$sliding = Read-Run 'sliding-evolve'
Assert-Check ((Read-Number $sliding 'SLIDING_SOLVED_RESIDUAL') -le 1e-10) 'refined sliding contact stays on rings during evolution'
foreach ($name in @('catenoid', 'catenoid-sliding', 'line-chain', 'sketch-circle')) {
    # Qt serializes these authored JSON fixtures with LF; Git's existing
    # Windows newline conversion does not change their canonical design hash.
    $serialized = [IO.File]::ReadAllText("$PSScriptRoot/$name.evfd").Replace("`r`n", "`n")
    $sha = [Security.Cryptography.SHA256]::Create()
    $hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($serialized))).Replace('-', '').ToLowerInvariant()
    $sha.Dispose()
    $header = [IO.File]::ReadLines("$PSScriptRoot/$name.fe") | Select-Object -First 1
    Assert-Check ($header.EndsWith('sha256 ' + $hash)) "$name datafile provenance matches serialized design"
}
Write-Output "$passes passed, $failures failed"
if ($failures) {
    exit 1
}
