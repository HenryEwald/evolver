$ErrorActionPreference='Stop'
. "$PSScriptRoot/context.ps1"
& "$PSScriptRoot/layout.ps1"
$issues=@(Get-DevelopmentIssues)
foreach ($item in $issues) {
    if ($item.State -notin 'Reported','Reproduced','In progress','Implemented','Verified','Closed','Reopened','Blocked','Partial','Duplicate','Invalid') {
        throw "Missing or invalid status $($item.Id) $($item.State)"
    }
    if ($item.Origin -and $item.Origin -notin 'existing','feature','correction','recurrence','changed-requirement','unknown') {
        throw "Unknown origin $($item.Id)"
    }
    if ($item.Class -and $item.Class -notin 'application','numerical','data-integrity','performance','harness','stale-expectation','environment','intermittent','documentation','risk') {
        throw "Unknown class $($item.Id)"
    }
    if (!$item.Owner -and $item.State -notin 'Closed','Implemented','Duplicate','Invalid') {
        Write-Warning "Unassigned $($item.Id). Triage in the next handoff."
    }
}
foreach ($key in $owners.Keys) {
    if ($issues.Id -notcontains $key) {throw "Unknown issue $key"}
}
foreach ($group in @($owners.Values)+@($map.psobject.Properties.Value)) {
    foreach ($route in ("$($group.routes) $($group.extra)" -split ' ')) {
        if ($route -and $matrix -cnotcontains $route) {throw "Unknown route $route"}
    }
}
git diff --check HEAD --
if ($LASTEXITCODE) {throw 'Working tree whitespace check failed'}
& "$validation/route-inventory.ps1" -Quiet
if ($LASTEXITCODE) {throw 'GUI inventory failed'}
"Checked $($issues.Count) ledger entries and route mappings"
