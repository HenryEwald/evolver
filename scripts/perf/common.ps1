# Shared by bench.ps1 and determinism.ps1: model selection, command files, process start.
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path

function Get-PerfModel([string[]]$Models, [bool]$Quick) {
    $rows = @(Get-Content -LiteralPath (Join-Path $PSScriptRoot 'models.csv') |
        Where-Object {$_ -and $_ -notlike '#*'} | ConvertFrom-Csv)
    $names = @($Models | ForEach-Object {$_ -split ','} | ForEach-Object {$_.Trim()} | Where-Object {$_})
    foreach ($name in $names) {
        if ($rows.name -notcontains $name) {throw "No model '$name' in models.csv. Models: $($rows.name -join ', ')"}
    }
    if ($names) {$rows = @($rows | Where-Object {$names -contains $_.name})}
    if ($Quick) {$rows = @($rows | Where-Object {$_.quick -eq 'yes'})}
    if (!$rows) {throw 'No models selected.'}
    $rows
}

function Write-PerfCommand($Model, [string]$Path, [string[]]$Report = @()) {
    $lines = @(@($Model.setup, $Model.work) -split ';' | ForEach-Object {$_.Trim()} | Where-Object {$_})
    $lines += $Report + 'q' + 'q'
    [IO.File]::WriteAllText($Path, ($lines -join "`n") + "`n", [Text.Encoding]::ASCII)
}

# Starts a hidden run with its output captured, so nothing appears on the desktop.
function Start-PerfRun([string]$Exe, $Model, [int]$Threads, [string]$CommandFile) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $Exe
    $info.Arguments = "-x $($Model.options) -p$Threads -f `"$CommandFile`" `"$($Model.datafile)`""
    $info.WorkingDirectory = $root
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.EnvironmentVariables['EVOLVERPATH'] = "$root/fe;$root/doc"
    $process = [Diagnostics.Process]::Start($info)
    $null = $process.Handle
    $process.StandardInput.Close()
    [pscustomobject]@{
        Process = $process
        Output = $process.StandardOutput.ReadToEndAsync()
        Errors = $process.StandardError.ReadToEndAsync()
    }
}

function Get-PerfFailure($Run) {
    if ($Run.Process.ExitCode -eq 0) {return}
    $text = ($Run.Output.Result + "`n" + $Run.Errors.Result) -split "`r?`n" | Where-Object {$_} | Select-Object -Last 5
    "exit code $($Run.Process.ExitCode): $($text -join ' | ')"
}
