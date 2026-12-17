param([Parameter(Mandatory)][string]$Work,[Parameter(Mandatory)][string]$Next,
    [Parameter(Mandatory)][string]$Checks,[string[]]$Issue,[string]$Run)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/context.ps1"
$issues=@(Get-DevelopmentIssues)
$notes=@(
    "# $(git branch --show-current) $(git rev-parse --short HEAD) $([DateTime]::UtcNow.ToString('u'))"
    "Work  $Work"
    "Checks and blockers  $Checks"
    "Next  $Next"
    foreach ($id in ($Issue -split ',' | Where-Object {$_})) {
        $entry=$issues | Where-Object Id -eq $id
        if (!$entry) {throw "Unknown issue $id"}
        "$id $($entry.State) $($entry.Owner) $($entry.Title)"
    }
    if ($Run) {
        if ($Run -notmatch '^[a-f0-9]{32}$') {throw 'Invalid run ID'}
        $report=Get-Content -LiteralPath "build-regression/$Run/report.json" -Raw | ConvertFrom-Json
        $manifest=Get-Content -LiteralPath "build-regression/$Run/manifest.json" -Raw | ConvertFrom-Json
        if ($report.Id -ne $Run -or $manifest.Id -ne $Run) {throw 'Run ID mismatch'}
        "GUI evidence $Run at $($manifest.Identity.Head) stable inputs $($report.Stable)"
        foreach ($result in $report.Results) {"- $($result.Route) $($result.Change) $($result.Summary)"}
    }
    'Working tree at close (may include unrelated files)'
    git status --short
)
$folder='build-regression/handoffs'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$file="$folder/$([guid]::NewGuid().ToString('N')).md"
$notes | Set-Content -LiteralPath $file -Encoding UTF8
"Local handoff $file"
& "$PSScriptRoot/consistency.ps1"
