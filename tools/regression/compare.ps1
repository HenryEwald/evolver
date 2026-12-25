function Get-TextDigest($Text) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Text))) -replace '-','' }
    finally { $sha.Dispose() }
}
function Get-FileDigest($File) {
    if (Test-Path -LiteralPath $File -PathType Leaf) { (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash }
    else {'missing'}
}
function Get-TreeBlobs([string[]]$Paths) {
    # Use the same Git blob identity before and after staging an edit.
    $index=git -c core.quotePath=false ls-files -s -- $Paths
    if ($LASTEXITCODE) {throw 'Cannot fingerprint index'}
    $dirty=git -c core.quotePath=false ls-files -mo --exclude-standard -- $Paths
    if ($LASTEXITCODE) {throw 'Cannot fingerprint working tree'}
    $blobs=@{}
    foreach ($line in $index) {
        if ($line -notmatch '^\d+ ([0-9a-f]+) 0\t(.+)$') {throw "Unmerged input $line"}
        $blobs[$Matches[2]]=$Matches[1]
    }
    foreach ($file in $dirty) {
        if (Test-Path -LiteralPath $file -PathType Leaf) {
            $blobs[$file]=git hash-object -- $file
            if ($LASTEXITCODE) {throw "Cannot hash $file"}
        } else {$blobs.Remove($file)}
    }
    $blobs
}
function Get-TreeDigest([string[]]$Paths) {
    $blobs=Get-TreeBlobs $Paths
    $lines=foreach ($file in ($blobs.Keys | Sort-Object)) {"$file $($blobs[$file])"}
    Get-TextDigest ($lines -join '|')
}
function Test-MixedRun([string]$Raw) {
    # The runner's own verdict. A run without one did not finish.
    $verdicts=@(Get-ChildItem -LiteralPath $Raw -Filter 'run-*.manifest.txt' -ErrorAction SilentlyContinue |
        Get-Content -Encoding UTF8 | Where-Object {$_ -match '^verdict\s'})
    $verdicts.Count -ne 1 -or $verdicts[0] -notmatch '^verdict\s+(complete|PARTIAL)\b'
}
function Get-EvidenceFile([string]$Raw,$Row) {
    # Every record names the directory that its own attempt wrote.
    $expected=if ($Row.Attempt -gt 1) {"$($Row.Route)-attempt-$($Row.Attempt)"} else {$Row.Route}
    if ($Row.Attempt -lt 1 -or $Row.Directory -cne $expected) {throw "No evidence directory for $($Row.Route)"}
    "$Raw/$($Row.Directory)/checks.txt"
}
function Get-RunIdentity {
    $gui="$Build/gui/bin"
    $binaries=[ordered]@{}
    foreach ($file in @("$gui/evolver-gui.exe",$Engine,"$gui/evolver-mcp.exe","$gui/evolver-cadimport.exe",
        "$gui/evolver-gui-unit.exe","$gui/evolver-engine.exe",'bin/evolver.exe','bin/evolver-engine.exe','bin/evolver-cadimport.exe')) {
        $binaries[$file]=Get-FileDigest $file
    }
    $context=[ordered]@{
        Format=3; Machine=$env:COMPUTERNAME; OS=[Environment]::OSVersion.VersionString
        Build=(Resolve-Path -LiteralPath $Build).Path
        Cache=Get-FileDigest "$Build/CMakeCache.txt"
        Qt=Get-FileDigest 'C:/Qt/6.8.3/mingw_64/bin/Qt6Core.dll'
        Environment=Get-TextDigest ((Get-ChildItem Env: | Where-Object Name -match '^(QT_|EVOLVER|QA_|QSG_|LANG|LC_)' |
            Sort-Object Name | ForEach-Object {"$($_.Name)=$($_.Value)"}) -join '|')
        Parallel=$Parallel; Timeout=$TimeoutMinutes; Retry=$Retry
        Fixtures=Get-TreeDigest @('fe','doc','gui/fluid/templates','gui/tests','gui/verify*','gui/*/verify*','gui/verificationroutes.inc',
            'planning/gui/fixtures','planning/gui-qa/pairwise.tsv','planning/gui/validation/*.ps1',
            'planning/gui/validation/regression-routes.txt','planning/gui/validation/route-exceptions.txt',
            'tools/regression/check.ps1','tools/regression/compare.ps1','tools/regression/references.ps1')
        Engine=$binaries[$Engine]; Cli=$binaries['bin/evolver.exe']
        DefaultEngine=$binaries['bin/evolver-engine.exe']; AdjacentEngine=$binaries["$gui/evolver-engine.exe"]
        DefaultCad=$binaries['bin/evolver-cadimport.exe']
        Mcp=$binaries["$gui/evolver-mcp.exe"]; Cad=$binaries["$gui/evolver-cadimport.exe"]
    }
    $head=git rev-parse HEAD
    if ($LASTEXITCODE) {throw 'No Git HEAD'}
    $source=Get-TreeDigest @('gui','src','CMakeLists.txt','cmake','research')
    # Kept apart from the context: a baseline is compared route by route.
    $references=Get-ReferenceDigests $requested (Get-TreeBlobs @((Get-RouteReferences).Keys))
    [pscustomobject]@{Head=$head; Source=$source; References=$references; Context=$context; Binaries=$binaries
        CompareKey=Get-TextDigest ($context | ConvertTo-Json -Compress)
        ResumeKey=Get-TextDigest (@($head,$source,$context,$binaries,$requested,$references) | ConvertTo-Json -Depth 5 -Compress)}
}
function Get-CheckDelta($Current,$Previous) {
    $remaining=[Collections.Generic.List[string]]::new()
    $added=[Collections.Generic.List[string]]::new()
    foreach ($line in $Previous.Failures) {$remaining.Add($line)}
    foreach ($line in $Current.Failures) {
        if (!$remaining.Remove($line)) {$added.Add($line)}
    }
    [pscustomobject]@{Added=$added.ToArray();Absent=$remaining.ToArray()}
}
function Compare-RouteResult($Current,$Previous) {
    if ($Current.Status -eq 'FLAKY') {return 'FLAKY'}
    if (!$Current.Complete) {return 'INCOMPLETE'}
    if ($Previous -and (!$Previous.Complete -or $Previous.Status -eq 'FLAKY')) {return 'UNCLASSIFIED'}
    if ($Previous -and ($Current.Passed+$Current.Failures.Count -lt $Previous.Passed+$Previous.Failures.Count)) {
        return 'COVERAGE-LOSS'
    }
    if ($Current.Status -eq 'PASS') {
        if ($Previous.Status -eq 'FAIL') {return 'FIXED-CANDIDATE'}
        return 'PASS'
    }
    if (!$Previous) {return 'UNCLASSIFIED'}
    if ($Previous.Status -eq 'PASS') {return 'NEW-FAILURE'}
    if (!$Current.Failures.Count -or !$Previous.Failures.Count -or $Previous.ExitCode -ne $Current.ExitCode) {
        return 'UNCLASSIFIED'
    }
    # Exact multiset comparison. Never mask a different failure in a red route.
    $delta=Get-CheckDelta $Current $Previous
    if ($delta.Added.Count) {return 'WORSENED'}
    if ($delta.Absent.Count) {return 'IMPROVED-STILL-FAILING'}
    'KNOWN-FAILURE'
}
