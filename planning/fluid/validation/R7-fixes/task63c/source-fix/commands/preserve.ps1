param([switch]$AuditOnly)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$copyAudit=@()
if(-not $AuditOnly){
foreach($phase in @('red','serial','neighborhood','owners')){
    $sourceRoot=(Resolve-Path -LiteralPath "build-21-gui/r7-task63c-source-fix-$phase").Path
    foreach($file in @(Get-ChildItem -LiteralPath $sourceRoot -Recurse -File)){
        $relative=$file.FullName.Substring($sourceRoot.Length+1)
        $destination=Join-Path "$evidence/raw/$phase" $relative
        if(Test-Path -LiteralPath $destination){ throw "Existing destination: $destination" }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $destination
        $sourceHash=(Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName).Hash
        $copyHash=(Get-FileHash -Algorithm SHA256 -LiteralPath $destination).Hash
        $copyAudit+=[pscustomobject]@{ Source=$file.FullName; Copy=$destination; Length=$file.Length; SourceSHA256=$sourceHash; CopySHA256=$copyHash; Equal=($sourceHash -eq $copyHash) }
        if($sourceHash -ne $copyHash){ throw "Copy mismatch: $destination" }
    }
}
$copyAudit | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$evidence/source-copy-sha-audit.json"
Copy-Item -LiteralPath 'planning/fluid/validation/R7-fixes/task63c/qt-library-hashes.json' -Destination "$evidence/pinned-qt-existing-evidence.json"
} else {
    $copyAudit=@(Get-Content -LiteralPath "$evidence/source-copy-sha-audit.json" -Raw | ConvertFrom-Json)
}
$baseline=@(Get-Content -LiteralPath 'build-21-gui/r7-final-other-post63b/display-entry/checks.txt' | Where-Object { $_ -match '^(PASS|FAIL) ' })
if($baseline.Count -ne 89){ throw 'Baseline must contain original89 checks' }
$assertions=@()
foreach($path in @('raw/red/display-entry/checks.txt','raw/serial/display-entry/checks.txt','raw/neighborhood/display-entry/checks.txt')){
    $lines=@(Get-Content -LiteralPath "$evidence/$path" | Where-Object { $_ -match '^(PASS|FAIL) ' })
    $equal=($lines.Count -eq 91)
    for($index=0;$index -lt 89;$index++){
        $equal=$equal -and ($lines[$index] -ceq $baseline[$index])
    }
    $assertions+=[pscustomobject]@{ File=$path; OriginalCount=89; TotalCount=$lines.Count; OriginalChecksIdentical=$equal; ActiveLifecycle=$lines[89].ToString(); SecondLifecycle=$lines[90].ToString() }
    if(-not $equal){ throw "Original assertions changed: $path" }
}
$assertions | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$evidence/original-assertions-audit.json"
$decoder=New-Object Text.UTF8Encoding($false,$true)
$whitespace=@()
foreach($file in @(Get-ChildItem -LiteralPath "$evidence/raw" -Recurse -File)){
    $bytes=[IO.File]::ReadAllBytes($file.FullName)
    if($bytes -contains 0){ continue }
    try { $text=$decoder.GetString($bytes) } catch { continue }
    $numbers=@()
    $lineNumber=0
    foreach($line in ($text -split "`r?`n")){
        $lineNumber++
        if($line -match '[ \t]+$'){ $numbers+=$lineNumber }
    }
    if($numbers.Count){ $whitespace+=[pscustomobject]@{ File=$file.FullName; TrailingWhitespaceLines=$numbers } }
}
[pscustomobject]@{ RawCopies=$copyAudit.Count; EveryCopyEqual=(@($copyAudit | Where-Object { -not $_.Equal }).Count -eq 0); FilesWithRawTrailingWhitespace=$whitespace.Count; Files=$whitespace } | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 "$evidence/raw-whitespace-audit.json"
