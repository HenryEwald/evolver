$ErrorActionPreference = 'Stop'
$taskDirectory = [IO.Path]::GetFullPath('planning/fluid/validation/R7-fixes/task63c')
$outputNames = @('baseline-serial-01', 'baseline-load-01', 'baseline-prefix-01', 'gdb-serial-01', 'gdb-serial-02', 'gdb-serial-03', 'gdb-serial-heap-checkpoint-01', 'gdb-serial-heap-checkpoint-02')
$audit = @()
foreach ($name in $outputNames) {
    $sourceDirectory = [IO.Path]::GetFullPath("build-21-gui/r7-task63c-$name")
    $destinationDirectory = Join-Path $taskDirectory "raw-$name"
    if (Test-Path -LiteralPath $destinationDirectory) {
        throw "Existing preserved attempt: $destinationDirectory"
    }
    foreach ($sourceFile in Get-ChildItem -LiteralPath $sourceDirectory -Recurse -File) {
        $relativePath = $sourceFile.FullName.Substring($sourceDirectory.Length + 1)
        $destinationFile = Join-Path $destinationDirectory $relativePath
        $destinationParent = Split-Path -Parent $destinationFile
        New-Item -ItemType Directory -Force -Path $destinationParent | Out-Null
        $sourceHash = (Get-FileHash -LiteralPath $sourceFile.FullName).Hash
        Copy-Item -LiteralPath $sourceFile.FullName -Destination $destinationFile
        $destinationHash = (Get-FileHash -LiteralPath $destinationFile).Hash
        if ($sourceHash -ne $destinationHash) {
            throw "Raw-copy mismatch: $destinationFile"
        }
        $audit += [pscustomobject]@{ source = $sourceFile.FullName; copy = $destinationFile; sourceSha256 = $sourceHash; copySha256 = $destinationHash; bytes = $sourceFile.Length; equal = $true }
    }
}
$audit | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 (Join-Path $taskDirectory 'raw-source-copy-integrity.json')
"files=$($audit.Count) mismatches=0" | Set-Content (Join-Path $taskDirectory 'raw-source-copy-summary.txt')
Get-FileHash build-21-gui/gui/bin/evolver-gui.exe,build-21-gui/gui/bin/evolver-gui-unit.exe,build-native/bin/evolver-engine.exe,build-native/bin/evolver.exe | ConvertTo-Json | Set-Content (Join-Path $taskDirectory 'binaries-after-diagnosis.json')
git status --short | Set-Content (Join-Path $taskDirectory 'status-after-diagnosis.txt')
git diff --check -- gui | Set-Content (Join-Path $taskDirectory 'product-diff-check.txt')
"exit=$LASTEXITCODE" | Set-Content (Join-Path $taskDirectory 'product-diff-check-exit.txt')
