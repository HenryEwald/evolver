$root='planning/fluid/validation/R7-fixes/task63b'
& git diff --check -- gui/verify_fluidresults.cpp
$productCode=$LASTEXITCODE
& git diff --cached --check -- gui/verify_fluidresults.cpp .sdd/redesign/task-63b-report.md
$scopedCode=$LASTEXITCODE
$rawPaths=@(Get-ChildItem -LiteralPath $root -Directory -Filter 'raw-*' | ForEach-Object { "$root/$($_.Name)" })
$rawOutput=@(& git diff --cached --check -- $rawPaths 2>&1)
$rawCode=$LASTEXITCODE
$issues=@($rawOutput | Where-Object { [string]$_ -match '^.+:\d+: ' })
$byFile=@($issues | ForEach-Object {
    if([string]$_ -match '^(.*):\d+: (.*)$') {
        [pscustomobject]@{File=$matches[1];Issue=$matches[2]}
    }
} | Group-Object File | ForEach-Object {
    [pscustomobject]@{File=$_.Name;Count=$_.Count;Issues=@($_.Group.Issue | Sort-Object -Unique)}
})
[pscustomobject]@{ProductDiffCheckExit=$productCode;ScopedStagedDiffCheckExit=$scopedCode;RawEvidenceDiffCheckExit=$rawCode;RawEvidenceIssues=$issues.Count;Files=$byFile} | ConvertTo-Json -Depth 5 | Set-Content "$root/diff-checks.json"
"product exit=$productCode; scoped staged exit=$scopedCode; raw evidence exit=$rawCode; raw issues=$($issues.Count)" | Set-Content "$root/diff-checks-summary.txt"
