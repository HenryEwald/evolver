$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$evidence='planning/fluid/validation/R7-fixes/task63c/source-fix'
$manifest="$evidence/staged-blob-sha-audit.json"
$rows=@()
$entries=@(& git -c core.quotepath=false ls-files --stage -- gui/verify_displayentry.cpp $evidence)
foreach($entry in $entries){
    if($entry -notmatch '^100[0-9]{3} ([0-9a-f]{40}) 0\t(.+)$'){ throw 'Unexpected staged entry' }
    $object=$Matches[1]
    $file=$Matches[2]
    if($file -eq $manifest){ continue }
    $startInfo=New-Object Diagnostics.ProcessStartInfo
    $startInfo.FileName='git.exe'
    $startInfo.Arguments="cat-file blob $object"
    $startInfo.UseShellExecute=$false
    $startInfo.CreateNoWindow=$true
    $startInfo.RedirectStandardOutput=$true
    $process=New-Object Diagnostics.Process
    $process.StartInfo=$startInfo
    $process.Start() | Out-Null
    $stream=New-Object IO.MemoryStream
    $process.StandardOutput.BaseStream.CopyTo($stream)
    $process.WaitForExit()
    if($process.ExitCode -ne 0){ throw "git cat-file failed: $file" }
    $sha=[Security.Cryptography.SHA256]::Create()
    $stagedHash=[BitConverter]::ToString($sha.ComputeHash($stream.ToArray())).Replace('-','')
    $workingHash=(Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash
    $rows+=[pscustomobject]@{ File=$file; Blob=$object; StagedSHA256=$stagedHash; WorkingSHA256=$workingHash; Equal=($stagedHash -eq $workingHash) }
    $sha.Dispose()
    $stream.Dispose()
    $process.Dispose()
    if($stagedHash -ne $workingHash){ throw "Staged bytes differ: $file" }
}
[pscustomobject]@{ AuditedFiles=$rows.Count; EveryStagedBlobEqual=(@($rows | Where-Object { -not $_.Equal }).Count -eq 0); ExcludedSelf=$manifest; Files=$rows } | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 $manifest
