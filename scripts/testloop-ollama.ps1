[CmdletBinding()]
param(
    [string]$Card = '01-cube-evolve',
    [string]$Model = 'ollama/devstral-64k',
    [ValidateRange(1,100)][int]$Runs = 1,
    [ValidateRange(60,7200)][int]$TimeoutSeconds = 1800
)
# Runs the desktop bug tester with a local Ollama model through opencode.
# GUI starts off-desktop with unattended input; see doc/agent/testing.md.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$cardFile = Get-ChildItem (Join-Path $root 'planning/gui/test-cards') -Filter "$Card*.md" | Select-Object -First 1
if (!$cardFile) { throw "No test card matching '$Card'" }
$profilePath = Join-Path $root "build-gui-main/test-$($cardFile.BaseName)-$([Guid]::NewGuid().ToString('N'))"
$message = "Follow planning/agent/evolver-bug-tester-prompt.md exactly. Test card: planning/gui/test-cards/$($cardFile.Name). Read both files first, then call the evolver-gui MCP tools yourself: ui_snapshot, ui_describe, ui_act with input real, ui_capture, issue_record. The guide evolver://guide/testing is the file doc/agent/testing.md. Call tool_describe with {""load"":true,""tools"":[""ui_snapshot"",""ui_describe"",""ui_act"",""ui_capture"",""issue_record"",""session_summary""]} once, then call ui_snapshot; no session_open is needed. Do not stop or ask questions until you have called session_summary."
& (Join-Path $PSScriptRoot 'testloop.ps1') -Profile $profilePath -Tester opencode `
    -TesterArgs @('run', '-m', $Model, $message) `
    -Runs $Runs -TimeoutSeconds $TimeoutSeconds -Unattended -OffDesktop
Write-Output "Profile: $profilePath"
