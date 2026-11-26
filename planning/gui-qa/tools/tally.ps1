# Tally a regressions.ps1 output directory against the accepted baseline.
# Prints one line per route that FAILs, marked KNOWN (in refail-s3.txt with the
# same or fewer FAIL lines) or NEW. Usage:
#   planning/gui-qa/tools/tally.ps1 -Out build-qa-snap/par13a [-Baseline ...]
param(
    [Parameter(Mandatory)][string[]]$Out,
    [string]$Baseline = "$PSScriptRoot/../evidence/baseline/refail-s3.txt",
    [string[]]$Known = @('constraint-surfaces','fluid-physics','fluid-templates','visual-styles','fluid-vanes')
)
$base = @{}
$cur = $null
foreach ($line in Get-Content $Baseline) {
    if ($line -match '^(\S+) FAIL') { $cur = $Matches[1]; $base[$cur] = 0 }
    elseif ($cur -and $line -match '^\s+FAIL') { $base[$cur]++ }
}
$pass = 0; $nknown = 0; $new = 0
foreach ($o in $Out) {
    foreach ($d in Get-ChildItem $o -Directory | Where-Object { $_.Name -notmatch '-attempt-\d+$' }) {
        $f = Join-Path $d.FullName 'checks.txt'
        if (-not (Test-Path $f)) { "NEW  $($d.Name) no checks.txt"; $new++; continue }
        $lines = Get-Content $f
        $p = @($lines | Where-Object { $_ -match '^PASS' }).Count
        $x = @($lines | Where-Object { $_ -match '^FAIL ' -and $_ -notmatch '^FAILURES ABOVE' }).Count
        if ($x -eq 0) { $pass++; continue }
        $tag = 'NEW'
        if ($base.ContainsKey($d.Name) -and $x -le $base[$d.Name]) { $tag = 'KNOWN' }
        elseif ($Known -contains $d.Name) { $tag = 'KNOWN-SERIAL' }
        if ($tag -eq 'NEW') { $new++ } else { $nknown++ }
        "$tag $($d.Name) $p/$($p+$x) (baseline fails: $($base[$d.Name]))"
    }
}
"routes pass=$pass known=$nknown new=$new"
