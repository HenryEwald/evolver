# Send one small, self-contained task to a Purdue GenAI Studio model and save
# the reply. The API key is read from the PURDUE_GENAI_KEY environment
# variable only; it is never a parameter, never logged, never committed.
#
# Usage (repository root, PowerShell):
#   scripts/sdd/purdue-delegate.ps1 -Prompt .sdd/purdue/t12-prompt.md -Out .sdd/purdue/t12-reply.md
#   scripts/sdd/purdue-delegate.ps1 -Prompt p.md -Out r.md -Context src/foo.c:10-80,doc/x.md
#   scripts/sdd/purdue-delegate.ps1 -ListModels
# Exit codes: 0 reply saved, 2 prompt too large, 3 rate-limited or null reply,
# 4 HTTP/transport error, 5 empty reply.
param(
    [string]$Prompt = "",
    [string]$Out = "",
    [string[]]$Context = @(),        # file or file:first-last, appended to the prompt
    [string]$Model = "qwen3.8:27b",
    [string]$System = "You are a careful coding assistant. Follow the instructions exactly. Reply with only what is asked. If information is missing, reply NEEDS_CONTEXT: followed by what is missing. Never invent file contents.",
    [int]$MaxTokens = 4000,
    [int]$MaxPromptTokens = 24000,   # deployed context is 65,536; keep room for reasoning and reply
    [int]$TimeoutSec = 240,
    [switch]$ListModels
)
$ErrorActionPreference = "Stop"
# A process started before the key was stored does not inherit it, so fall back
# to the user-level variable, then to the git-excluded .sdd/purdue/key.txt.
$key = $env:PURDUE_GENAI_KEY
if (-not $key) { $key = [Environment]::GetEnvironmentVariable("PURDUE_GENAI_KEY", "User") }
if (-not $key) {
    $keyFile = Join-Path (git rev-parse --show-toplevel).Trim() ".sdd/purdue/key.txt"
    if (Test-Path -LiteralPath $keyFile) { $key = ([IO.File]::ReadAllText($keyFile)).Trim() }
}
if (-not $key) { Write-Error "no Purdue key: set PURDUE_GENAI_KEY (process or user) or write .sdd/purdue/key.txt"; exit 4 }
$base = "https://genai.rcac.purdue.edu/api"
$auth = @{ Authorization = "Bearer $key" }

if ($ListModels) {
    (Invoke-RestMethod -Uri "$base/models" -Headers $auth -TimeoutSec 30).data | ForEach-Object { $_.id }
    exit 0
}
if (-not $Prompt -or -not $Out) { Write-Error "-Prompt and -Out are required"; exit 4 }

$text = [IO.File]::ReadAllText($Prompt, [Text.Encoding]::UTF8)
foreach ($c in $Context) {
    $path = $c; $first = 1; $last = 0
    if ($c -match '^(.*):(\d+)-(\d+)$') { $path = $Matches[1]; $first = [int]$Matches[2]; $last = [int]$Matches[3] }
    $lines = [IO.File]::ReadAllLines($path, [Text.Encoding]::UTF8)
    if ($last -le 0 -or $last -gt $lines.Count) { $last = $lines.Count }
    $slice = $lines[($first - 1)..($last - 1)] -join "`n"
    $text += "`n`n--- FILE $path lines $first-$last ---`n$slice`n--- END FILE ---"
}
# Rough estimate: 3.5 characters per token for code.
$est = [int]($text.Length / 3.5)
if ($est -gt $MaxPromptTokens) {
    Write-Error "prompt about $est tokens exceeds -MaxPromptTokens $MaxPromptTokens; split the task"
    exit 2
}

# The API allows 20 requests per minute per user. Space calls by 3.5 s.
$stamp = Join-Path $env:TEMP "purdue-last-call.txt"
if (Test-Path $stamp) {
    $age = ((Get-Date) - (Get-Item $stamp).LastWriteTime).TotalSeconds
    if ($age -lt 3.5) { Start-Sleep -Milliseconds ([int]((3.5 - $age) * 1000)) }
}
New-Item -ItemType File -Force -Path $stamp | Out-Null
(Get-Item $stamp).LastWriteTime = Get-Date

$body = @{
    model = $Model; stream = $false; max_tokens = $MaxTokens; temperature = 0.2
    messages = @(@{ role = "system"; content = $System }, @{ role = "user"; content = $text })
} | ConvertTo-Json -Depth 6
try {
    $r = Invoke-RestMethod -Uri "$base/chat/completions" -Method Post -Headers $auth -ContentType "application/json; charset=utf-8" `
        -Body ([Text.Encoding]::UTF8.GetBytes($body)) -TimeoutSec $TimeoutSec
} catch { Write-Error "HTTP error: $($_.Exception.Message)"; exit 4 }
if ($null -eq $r -or $null -eq $r.choices) {
    Write-Error "null reply (rate limit likely); wait 60 s before retrying"; exit 3
}
$reply = $r.choices[0].message.content
if (-not $reply -or -not $reply.Trim()) { Write-Error "empty reply (reasoning may have used MaxTokens; raise it)"; exit 5 }
New-Item -ItemType Directory -Force -Path (Split-Path -Parent (Join-Path (Get-Location) $Out)) | Out-Null
[IO.File]::WriteAllText((Join-Path (Get-Location) $Out), $reply, (New-Object Text.UTF8Encoding($false)))
"ok model=$Model prompt_tokens=$($r.usage.prompt_tokens) completion_tokens=$($r.usage.completion_tokens) out=$Out"
