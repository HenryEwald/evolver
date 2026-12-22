# Start (or inspect) the SE-FIT-EXPORT relay.
#
#   tools/session-loop/run-se-fit-export.ps1            run until done, blocked or stopped
#   tools/session-loop/run-se-fit-export.ps1 -Window    same, in its own console window
#   tools/session-loop/run-se-fit-export.ps1 -Once      one session only
#   tools/session-loop/run-se-fit-export.ps1 -Status    loop state and latest limits
#   tools/session-loop/run-se-fit-export.ps1 -Probe     refresh limits with a tiny Haiku call
#   tools/session-loop/run-se-fit-export.ps1 -DryRun    print the session command and prompt
#   tools/session-loop/run-se-fit-export.ps1 -Stop      ask the loop to wind down and end
#   tools/session-loop/run-se-fit-export.ps1 -Resume    remove a previous stop request
param([switch]$Window, [switch]$Once, [switch]$Status, [switch]$Probe,
      [switch]$DryRun, [switch]$Stop, [switch]$Resume)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$campaign = Join-Path $here 'campaigns/se-fit-export'
$stopFile = Join-Path $here 'state/se-fit-export/STOP'
if ($Stop) {
    New-Item -ItemType Directory -Force (Split-Path $stopFile) | Out-Null
    Set-Content -LiteralPath $stopFile -Value 'stop requested' -Encoding ascii
    Write-Host 'stop requested: the running session winds down and no new session starts'
    return
}
if ($Resume) { Remove-Item -LiteralPath $stopFile -ErrorAction SilentlyContinue; Write-Host 'stop request cleared'; return }
$loopArgs = @((Join-Path $here 'loop.py'), '--campaign', $campaign)
if ($Once) { $loopArgs += '--once' }
if ($Status) { $loopArgs += '--status' }
if ($Probe) { $loopArgs += '--probe' }
if ($DryRun) { $loopArgs += '--dry-run' }
if ($Window) {
    $quoted = ($loopArgs | ForEach-Object { '"' + $_ + '"' }) -join ' '
    Start-Process -FilePath 'py' -ArgumentList "-3 $quoted" -WorkingDirectory (Split-Path (Split-Path $here))
    Write-Host 'loop started in a new console window; log: tools/session-loop/state/se-fit-export/driver.log'
    return
}
& py -3 @loopArgs
exit $LASTEXITCODE
