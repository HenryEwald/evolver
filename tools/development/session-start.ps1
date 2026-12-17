param([string]$Issue,[string]$Subsystem,[string]$Base='HEAD')
$ErrorActionPreference='Stop'
. "$PSScriptRoot/context.ps1"
. "$PSScriptRoot/../regression/select.ps1"
"Workspace $PWD"
git log -1 --format='%h %ad %s' --date=short
git status --short --branch | Select-Object -First 18
"GUI build $env:EVOLVER_GUI_BUILD (use -Build for an explicit tree)"
$issues=@(Get-DevelopmentIssues)
if ($Issue -and $issues.Id -notcontains $Issue) {throw "Unknown $Issue"}
$Profile='Auto'
$Files=@(Get-WorkChanges $Base)
$selection=@()
if ($Files -or $Subsystem -or $owners[$Issue]) {
    $selection=@(Get-RoutePlan)
    "Suggested GUI routes: $($selection.Route -join ', ')"
}
$issues | Where-Object {
    if ($Issue) {$_.Id -eq $Issue}
    elseif ($_.State -notin 'Closed','Invalid','Duplicate','Implemented') {
        !$selection -or !$_.Owner -or @($_.Routes -split ' ' | Where-Object {$selection.Route -contains $_}).Count
    }
} | Format-Table Id,Owner,State,Title -Wrap
'Read planning/gui/STATUS.md for active cards. Check prior work before editing.'
$handoff=Get-ChildItem build-regression/handoffs -Filter *.md -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($handoff) {
    "Last local handoff ($($handoff.Name), verify branch and HEAD)"
    Get-Content -LiteralPath $handoff.FullName -First 15
}
