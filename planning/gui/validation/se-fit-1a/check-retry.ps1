# Read-only post-shutdown audit of one EVOLVER_VERIFY_LIMIT_RETRY=1 route.
param([Parameter(Mandatory)][string]$Route)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$files = @(Get-ChildItem -LiteralPath $Route -Filter limit-search.json -File -Recurse)
if ($files.Count -ne 1) { throw 'Expected one private limit-search.json' }
$file = $files[0]
$runs = $file.Directory.Parent.FullName
$result = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
if ($result.search_id -cne $file.Directory.Name -or $result.state -ne 'cancelled' -or
    $result.attempts.Count -ne 6 -or $result.probes.Count -ne 6) {
    throw 'Expected one stopped six-attempt search'
}
$errorsFound = @()
$seen = @{}
$charged = 0.0
$parent = Get-Content -LiteralPath (Join-Path $file.Directory.FullName status.json) -Raw | ConvertFrom-Json
$total = [double]$parent.elapsed_s
if ($parent.status -ne 'cancelled' -or $total -ne 0) {
    $errorsFound += "Parent $($parent.status) $total s, expected cancelled with zero additional charge"
}
foreach ($key in 'p00.a1','p01.a1','p02.a1','p03.a1','p03.a2','p04.a1') {
    $rows = @($result.probes | Where-Object attempt_id -CEQ $key)
    $attempts = @($result.attempts | Where-Object attempt_id -CEQ $key)
    if ($rows.Count -ne 1 -or $attempts.Count -ne 1) { throw "Missing or duplicate $key" }
    $row = $rows[0]
    $attempt = $attempts[0]
    $id = $row.run_id
    if ($id -notmatch '^[0-9]{8}-[0-9]{6}-[0-9]+$' -or $seen.ContainsKey($id)) { throw "Invalid run $id" }
    $seen[$id] = $true
    $folder = Join-Path $runs $id
    $status = Get-Content -LiteralPath (Join-Path $folder status.json) -Raw | ConvertFrom-Json
    $expected = switch ($key) {
        'p03.a1' { 'failed' }
        'p04.a1' { 'cancelled' }
        default { 'completed' }
    }
    if ($attempt.status -ne $expected -or $status.id -cne $id -or
        $attempt.charged_s -ne $row.seconds -or $row.seconds -lt 0) { throw "Inconsistent attempt $key" }
    if ($expected -eq 'completed') {
        $log = 'transcript.txt'
        $digest = $row.transcript_sha256
    } else {
        $log = 'attempt-log.txt'
        $digest = $row.attempt_log_sha256
    }
    if ((Get-FileHash -LiteralPath (Join-Path $folder $log)).Hash -ne $digest) { throw "Changed log $key" }
    $charged += $attempt.charged_s
    $total += $status.elapsed_s
    $terminal = if ($expected -eq 'completed') { 'ok' } else { $expected }
    if ($status.status -cne $terminal -or $status.elapsed_s -ne $attempt.charged_s) {
        $errorsFound += "$key $($status.status) $($status.elapsed_s) s against $($attempt.charged_s) s"
    }
    Write-Output "$key $id $expected log verified"
}
Write-Output "Attempt seconds $charged, status seconds $total"
if ($errorsFound.Count) { throw ($errorsFound -join [Environment]::NewLine) }
