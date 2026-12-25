# Reference data that verification routes read, taken from the verifiers' own
# string literals. fe/, doc/ and src/ are left out: the run identity covers
# them whole and impact-map.json owns their selection. A path that a verifier
# assembles from parts is not found here.
$script:routeReferences=$null
function Get-RouteReferences {
    # Path (a file, or a directory without its trailing slash) to the routes
    # that read it. '*' stands for a shared verifier without its own route.
    if ($script:routeReferences) {return $script:routeReferences}
    $byHandler=@{}
    foreach ($route in $matrix) {$byHandler['verify'+($route -replace '-','')]=@($route)}
    $catalog=& "$validation/verification-routes.ps1"
    foreach ($route in $catalog.Keys) {
        if ($matrix -ccontains $route) {$byHandler[$catalog[$route].Handler]=@($byHandler[$catalog[$route].Handler])+$route | Where-Object {$_} | Sort-Object -Unique}
    }
    $found=@{}
    foreach ($file in (Get-ChildItem gui -Recurse -File -Filter 'verify*' | Where-Object {$_.Extension -in '.cpp','.h','.ps1' -and $_.FullName -notmatch '\\third_party\\'})) {
        $text=[IO.File]::ReadAllText($file.FullName)
        $paths=@([regex]::Matches($text,'["'']((?:planning|reference|research|packaging)/[^"''\s:*?<>|\\]+)["'']') |
            ForEach-Object {$_.Groups[1].Value.TrimEnd('/')} | Sort-Object -Unique)
        if (!$paths) {continue}
        $handlers=@([regex]::Matches($text,'(?m)^int\s+(?:Assist::)?(verify\w+)\s*\(') | ForEach-Object {$_.Groups[1].Value})
        $handlers+=$file.BaseName -replace '_',''
        $readers=@($handlers | ForEach-Object {$byHandler[$_]} | Where-Object {$_} | Sort-Object -Unique)
        if (!$readers) {$readers=@('*')}
        foreach ($path in $paths) {$found[$path]=@(@($found[$path])+$readers | Where-Object {$_} | Sort-Object -Unique)}
    }
    $script:routeReferences=$found
    $found
}
function Get-ReferenceReaders([string]$File) {
    $references=Get-RouteReferences
    @($references.Keys | Where-Object {$File -eq $_ -or $File.StartsWith("$_/",[StringComparison]::OrdinalIgnoreCase)} |
        ForEach-Object {$references[$_]} | Sort-Object -Unique)
}
function Get-ReferenceDigests([string[]]$Names,[hashtable]$Blobs) {
    # One digest for each named route that reads reference data.
    $lines=@{}
    foreach ($file in ($Blobs.Keys | Sort-Object)) {
        foreach ($reader in (Get-ReferenceReaders $file)) {$lines[$reader]=@($lines[$reader])+"$file $($Blobs[$file])"}
    }
    $digests=[ordered]@{}
    foreach ($name in (@($Names)+'*' | Sort-Object -Unique)) {
        if ($lines[$name]) {$digests[$name]=Get-TextDigest ($lines[$name] -join '|')}
    }
    $digests
}
