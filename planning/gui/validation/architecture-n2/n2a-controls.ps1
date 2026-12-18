param([string]$Root,[string]$Project,[string]$Case)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $Project | Out-Null
$psi=New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName="$Root\bin\evolver-mcp.exe"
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
$null=Call 'design_new' @{session=$s;template='09-tank-ring'}
$fillZ='0';$fillH='tank_radius';$rot=@{axis=@{x='0';y='0';z='1'};degrees='0'};$tankZ='0'
if($Case -eq 'dry'){$fillZ='0.5*tank_radius';$fillH='0.5*tank_radius'}
if($Case -eq 'inverted'){$rot=@{axis=@{x='1';y='0';z='0'};degrees='180'}}
if($Case -eq 'raised'){$tankZ='tank_radius';$fillZ='tank_radius'}
$ops=@(@{op='delete_feature';name='Ring liquid'})
$tank=@{op='update_feature';name='Tank';origin=@{x='0';y='0';z=$tankZ}}
$fill=@{op='add_feature';kind='Cylinder';name='Fill';role='Liquid';fluid='Water';dims=@{radius='tank_radius';height=$fillH};origin=@{x='0';y='0';z=$fillZ}}
if($rot){$tank.rotation=$rot;$fill.rotation=$rot}
$ops+=@{op='set_gravity';enabled=$false};$ops+=$tank;$ops+=$fill;$ops+=@{op='set_contact_angle';fluid='Water';wall='Tank';degrees='theta'}
$e=Call 'design_edit' @{session=$s;ops=$ops;what='control'}
$g=Call 'design_generate' @{session=$s;path="$Project\ctl.fe"}; 'GEN errors '+($g.errors|ConvertTo-Json -Compress)+' warnings '+($g.warnings|ConvertTo-Json -Compress)
$null=Call 'design_apply' @{session=$s}
$t=0;do{Start-Sleep -Milliseconds 500;$r=Call "results_get" @{session=$s;precision="full"};$t++}while($r.walls.rows.Count -eq 0 -and $t -lt 60); 'RES '+($r.walls.rows|ConvertTo-Json -Depth 6 -Compress)+' WARN '+($r.warnings|ConvertTo-Json -Compress)
$p.StandardInput.Close();$p.WaitForExit(60000)|Out-Null
"exit $($p.ExitCode)"
