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
$null=Call 'design_new' @{session=$s;template=$Case}
$g=Call 'design_generate' @{session=$s;path="$Project\stab.fe"}; 'GEN errors '+($g.errors|ConvertTo-Json -Compress)
$null=Call 'design_apply' @{session=$s}
$j=Call 'design_solve' @{session=$s;wait_s=20}
$jid=$j.id; while($true){$w=Call 'job_wait' @{id=$jid;timeout_s=20}; if($w.state -ne 'running' -and $w.state -ne 'queued'){ 'JOB '+$w.state; break } }
$probe='{ local fri; g 1; eigenprobe(-1e-6); ritz(-1e-3,6); for (fri := 1; fri <= 6; fri += 1) printf "fluid_ritz %d %.17g\n",fri,eigenvalues[fri]; printf "facets %d scale %g\n",facet_count,scale; }'
foreach($step in 0,1,2){
  if($step -gt 0){$c=Call 'engine_command' @{session=$s;command='r; g 100; hessian_normal; g 20';timeout_s=300}}
  $c=Call 'engine_command' @{session=$s;command=$probe;timeout_s=300}
  "STEP $step"; ($c.stdout_tail -split "`n" | Where-Object {$_ -match 'Eigencounts|fluid_ritz|facets'}) -join "`n"
}
$p.StandardInput.Close();$p.WaitForExit(60000)|Out-Null
"exit $($p.ExitCode)"
