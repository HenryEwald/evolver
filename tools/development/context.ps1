# Shared read-only projection. Never rewrite legacy prose from a derived state.
$validation = 'planning/gui/validation'
$matrix = @(Get-Content "$validation/regression-routes.txt" | Where-Object {$_ -match '^[a-z]'} | ForEach-Object {$_.Trim()})
$map = Get-Content tools/regression/impact-map.json -Raw | ConvertFrom-Json
$owners = @{}
foreach ($group in (Get-Content tools/development/ownership.json -Raw | ConvertFrom-Json)) {
    foreach ($number in $group.ids.Split(' ')) {
        if ($owners.ContainsKey("FIX-$number")) {throw "Duplicate assignment FIX-$number"}
        $owners["FIX-$number"] = $group
    }
}
function Get-DevelopmentIssues {
    $seen = @{}
    $ledger = Get-Content planning/gui/fix-ledger.md -Raw -Encoding UTF8
    foreach ($entry in ($ledger -split '(?m)^### FIX-')) {
        if ($entry -notmatch '^(\d+): (.+)') {continue}
        $id = "FIX-$($Matches[1])"
        $title = $Matches[2].Trim()
        if ($seen[$id]) {throw "Duplicate $id"}
        $seen[$id] = $true
        $status = [regex]::Match($entry,'(?m)^- Status: (.+)').Groups[1].Value.Trim()
        $state = switch -Regex ($status) {
            '^fixed\b|^implemented\b' { 'Implemented'; break }
            '^partly' { 'Partial'; break }
            '^open\b' { if ($entry -match '(?m)^- Triage: reproduced') {'Reproduced'} else {'Reported'}; break }
            '^$' {'Missing'; break}
            default {($status -split ' \| ')[0]}
        }
        $class=[regex]::Match($entry,'(?m)^- Class: (.+)').Groups[1].Value.Trim()
        $origin=[regex]::Match($entry,'(?m)^- Origin: (.+)').Groups[1].Value.Trim()
        [pscustomobject]@{Id=$id; Title=$title; State=$state; Owner=$owners[$id].owner
            Routes=$owners[$id].routes; Status=$status; Class=$class; Origin=$origin}
    }
}
function Get-WorkChanges([string]$Base='HEAD') {
    $changes = git -c core.quotePath=false diff --no-renames --name-only $Base --
    if ($LASTEXITCODE) {throw "Invalid comparison base $Base"}
    $new = git -c core.quotePath=false ls-files --others --exclude-standard
    if ($LASTEXITCODE) {throw 'Cannot read untracked files'}
    @($changes)+@($new) | Where-Object {$_} | Sort-Object -Unique
}
