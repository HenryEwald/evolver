param(
    [Parameter(Mandatory = $true)][string]$Model,
    [Parameter(Mandatory = $true)][string]$Commands,
    [Parameter(Mandatory = $true)][string]$Output,
    [int]$TimeoutSeconds = 180
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot/../../../..").Path
$cli = Join-Path $repo 'build-native/bin/evolver.exe'
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = $cli
$start.Arguments = '-x "' + (Resolve-Path -LiteralPath $Model).Path + '"'
$start.WorkingDirectory = $repo
$start.UseShellExecute = $false
$start.CreateNoWindow = $true
$start.RedirectStandardInput = $true
$start.RedirectStandardOutput = $true
$start.RedirectStandardError = $true
$start.EnvironmentVariables['EVOLVERPATH'] = "$repo/fe;$repo/doc"
$process = New-Object System.Diagnostics.Process
$process.StartInfo = $start
[void]$process.Start()
$stdout = $process.StandardOutput.ReadToEndAsync()
$stderr = $process.StandardError.ReadToEndAsync()
$process.StandardInput.Write([IO.File]::ReadAllText((Resolve-Path -LiteralPath $Commands).Path))
$process.StandardInput.Close()
$completed = $process.WaitForExit($TimeoutSeconds * 1000)
if (!$completed) {
    $process.Kill()
    $process.WaitForExit()
}
$encoding = New-Object System.Text.UTF8Encoding($false)
[IO.File]::WriteAllText("$Output.stdout.txt", $stdout.Result, $encoding)
[IO.File]::WriteAllText("$Output.stderr.txt", $stderr.Result, $encoding)
$exitCode = $process.ExitCode
$hash = (Get-FileHash -LiteralPath $cli -Algorithm SHA256).Hash
[IO.File]::WriteAllText("$Output.process.txt", "completed=$completed`nexit=$exitCode`ncli_sha256=$hash`n", $encoding)
Write-Output "completed=$completed exit=$exitCode cli_sha256=$hash"
if (!$completed -or $exitCode -ne 0) {
    exit 1
}
