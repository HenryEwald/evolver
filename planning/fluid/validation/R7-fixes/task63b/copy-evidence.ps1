param([string]$Tag)
$destinationRoot=(Resolve-Path planning/fluid/validation/R7-fixes/task63b).Path
$sourceRoot=(Resolve-Path "build-21-gui/r7-task63b-$Tag").Path
$destination=Join-Path $destinationRoot "raw-$Tag"
if(Test-Path -LiteralPath $destination){throw 'Copied evidence must be fresh'}
New-Item -ItemType Directory -Path $destination | Out-Null
$manifest=@()
foreach($file in Get-ChildItem -LiteralPath $sourceRoot -File -Recurse) {
    $relative=$file.FullName.Substring($sourceRoot.Length+1)
    $target=Join-Path $destination $relative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $target
    $sourceHash=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    $targetHash=(Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    if($sourceHash -ne $targetHash){throw "Hash mismatch: $relative"}
    $manifest+=[pscustomobject]@{RelativePath=$relative;SourceSHA256=$sourceHash;CopySHA256=$targetHash;Bytes=$file.Length;Verified=$true}
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content "$destinationRoot/copy-$Tag-integrity.json"
"$($manifest.Count) files copied with matching SHA256" | Set-Content "$destinationRoot/copy-$Tag-summary.txt"
