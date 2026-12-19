# N2c / D-270: generate, apply and read reported Bo after design_edit ops from a JSON file.
param([string]$Root,[string]$Mcp,[string]$Project,[string]$Template="01-sessile-drop",[string]$OpsJson="")
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $Project | Out-Null
$psi=New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName=$Mcp
$psi.Arguments="--mode headless --engine `"$Root\bin\evolver-engine.exe`" --project `"$Project`" --toolsets core,design,advanced,jobs"
$psi.WorkingDirectory=$Project
$psi.UseShellExecute=$false;$psi.RedirectStandardInput=$true;$psi.RedirectStandardOutput=$true;$psi.RedirectStandardError=$true
$psi.EnvironmentVariables['TEMP']=$Project;$psi.EnvironmentVariables['TMP']=$Project
$psi.EnvironmentVariables['EVOLVERPATH']="$Root\fe;$Root\doc"
$p=[System.Diagnostics.Process]::Start($psi)
$id=0
function Send($method,$params){$script:id++;$m=@{jsonrpc='2.0';id=$script:id;method=$method;params=$params}|ConvertTo-Json -Depth 20 -Compress;$p.StandardInput.WriteLine($m);$p.StandardInput.Flush()
  while($true){$line=$p.StandardOutput.ReadLine();if($null -eq $line){throw "eof"};$r=$line|ConvertFrom-Json;if($r.id -eq $script:id){return $r}}}
function Call($name,$args2){$r=Send 'tools/call' @{name=$name;arguments=$args2};if($r.result.isError){throw "$name error: $($r.result.content[0].text)"};return $r.result.structuredContent}
$null=Send 'initialize' @{protocolVersion='2025-06-18';capabilities=@{};clientInfo=@{name='audit';version='1'}}
$p.StandardInput.WriteLine('{"jsonrpc":"2.0","method":"notifications/initialized"}');$p.StandardInput.Flush()
$s=(Call 'session_open' @{}).session
$null=Call 'design_new' @{session=$s;template=$Template}
if($OpsJson -ne ""){$ops=@((Get-Content -Raw $OpsJson | ConvertFrom-Json) | ForEach-Object { $_ }); if($ops.Count -gt 0){$null=Call "design_edit" @{session=$s;ops=$ops;what="n2c"}}}
$g=Call 'design_generate' @{session=$s;path="$Project\gen.fe"}; 'GEN bond '+($g.bond|ConvertTo-Json -Compress)+' requested '+($g.bond_requested|ConvertTo-Json -Compress)+' detail '+($g.bond_detail|ConvertTo-Json -Compress -Depth 5)
$null=Call 'design_apply' @{session=$s}
$r=Call 'results_get' @{session=$s;precision="full"}; 'RES bond '+($r.bond|ConvertTo-Json -Compress)+' energy '+$r.energy+' detail '+($r.bond_detail|ConvertTo-Json -Compress -Depth 5)
$p.StandardInput.Close();$p.WaitForExit(60000)|Out-Null
"exit $($p.ExitCode)"
