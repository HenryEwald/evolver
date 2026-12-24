# Checks that stage.ps1, selftest.ps1 and the GUI's package self-test never
# remove or overwrite files they did not create (FIX-299, FIX-300, FIX-305).
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\safety-check.ps1 [-Gui DIR]
#
# Everything happens in a new directory under build-package-check. The two
# scripts run whole, with stand-in tools, installer and GUI. The copy of
# selftest.ps1 gets another application id and Documents folder, so the real
# installation and the user's files are not involved. -Gui names a directory
# with a runnable evolver-gui.exe and engine (bin): the real GUI then runs its
# package self-test off the desktop. -Source checks other script versions.
# -Part runs one group; the groups are independent and may run side by side.
param([string]$Source=$PSScriptRoot,[string]$Gui,[ValidateSet('all','stage','selftest','gui')][string]$Part='all')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Source=(Resolve-Path -LiteralPath $Source).Path
if($Gui) { $Gui=(Resolve-Path -LiteralPath $Gui).Path }
$root=Join-Path $repo "build-package-check\$([guid]::NewGuid().ToString('N').Substring(0,12))"
New-Item -ItemType Directory -Path $root | Out-Null
$utf8=New-Object System.Text.UTF8Encoding($false)
# The name the GUI gives its snapshot.
$name='package self-test '+[char]0x00FC+[char]0x6D4B+'.dmp'
$count=0; $failed=0
function Check([bool]$ok,[string]$name) {
    $script:count++; if(-not $ok) { $script:failed++ }
    "$(if($ok){'PASS'}else{'FAIL'}) $name"
}
function New-Folder($path) { New-Item -ItemType Directory -Force -Path $path | Out-Null; $path }
function Write-Sentinel($path) {
    New-Folder (Split-Path $path) | Out-Null; [IO.File]::WriteAllText($path,'sentinel',$utf8)
}
function Test-Sentinel($path) { [IO.File]::Exists($path) -and [IO.File]::ReadAllText($path) -ceq 'sentinel' }
function Invoke-Script($file,[string]$arguments,$log) {
    $p=Start-Process powershell.exe -PassThru -WindowStyle Hidden `
        -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$file`" $arguments" `
        -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    $null=$p.Handle
    if(-not $p.WaitForExit(120000)) { $p.Kill(); throw "$file did not finish" }
    $p.ExitCode
}

# ---- stage.ps1 (FIX-305) ------------------------------------------------------
if($Part -in 'all','stage') {
# A small repository of its own. The stand-in windeployqt always fails, so each
# run ends just after the old staging directories were handled.
$copy=New-Folder (Join-Path $root 'repo')
Copy-Item -LiteralPath $Source -Destination (New-Folder (Join-Path $copy 'packaging')) -Recurse
$stageScript=Join-Path $copy "packaging\$(Split-Path $Source -Leaf)\stage.ps1"
[IO.File]::WriteAllText((Join-Path $copy 'VERSION'),'2.70a')
foreach($name in 'g\gui\bin\evolver-gui.exe','g\gui\bin\evolver-mcp.exe','e\bin\evolver-engine.exe','e\bin\evolver.exe','iscc.exe') {
    Write-Sentinel (Join-Path $copy $name)
}
Copy-Item "$env:WINDIR\System32\where.exe" (Join-Path (New-Folder (Join-Path $copy 'qt\bin')) 'windeployqt.exe')
function Invoke-Stage($out) {
    $log=Join-Path $root "stage-$([guid]::NewGuid().ToString('N')).log"
    $code=Invoke-Script $stageScript "-GuiBuild g -EngineBuild e -Out $out -Qt `"$copy\qt`" -MinGW `"$copy\mingw`" -Iscc `"$copy\iscc.exe`"" $log
    # PowerShell wraps the error text, so compare it without white space.
    $text=([IO.File]::ReadAllText($log)+[IO.File]::ReadAllText("$log.err")) -replace '\s',''
    [pscustomobject]@{ Staged=($text -match 'windeployqtfailed'); Refused=($text -match 'chooseanew-Out') }
}
$out=Join-Path $copy 'a'; $stage=Join-Path $out 'stage'
$r=Invoke-Stage 'a'
Check ($r.Staged -and (Test-Path "$stage\evolver-gui.exe")) 'stage: a new output directory is staged'
Write-Sentinel "$stage\old\leftover.txt"
$r=Invoke-Stage 'a'
Check ($r.Staged -and -not (Test-Path "$stage\old") -and (Test-Path "$stage\evolver-gui.exe")) 'stage: its own earlier staging directory is replaced'
Remove-Item -LiteralPath $stage -Recurse -Force
Write-Sentinel "$stage\user.txt"
$r=Invoke-Stage 'a'
Check ($r.Refused -and (Test-Sentinel "$stage\user.txt")) 'stage: a new directory at a recorded name is refused and kept'
$out=Join-Path $copy 'b'; $stage=Join-Path $out 'stage'
Write-Sentinel "$stage\user.txt"
[IO.File]::WriteAllText("$out\stage-owner.txt","$stage`r`n",$utf8)
$r=Invoke-Stage 'b'
Check ($r.Refused -and (Test-Sentinel "$stage\user.txt")) 'stage: a record that holds only the path is refused'
$out=Join-Path $copy 'c'; $stage=Join-Path $out 'stage'
$null=Invoke-Stage 'c'
Rename-Item -LiteralPath $stage 'moved'
Write-Sentinel "$copy\elsewhere\user.txt"
New-Item -ItemType Junction -Path $stage -Target "$copy\elsewhere" | Out-Null
$r=Invoke-Stage 'c'
Check ($r.Refused -and (Test-Sentinel "$copy\elsewhere\user.txt")) 'stage: a junction at a recorded name is refused and its target kept'
$out=Join-Path $copy 'd'
$null=Invoke-Stage 'd'
Write-Sentinel "$out\stage\own.txt"
Write-Sentinel "$out\stage-cad\user.txt"
[IO.File]::AppendAllText("$out\stage-owner.txt","$out\stage-cad`r`n",$utf8)
$r=Invoke-Stage 'd'
Check ($r.Refused -and (Test-Sentinel "$out\stage-cad\user.txt") -and (Test-Sentinel "$out\stage\own.txt")) 'stage: a foreign stage-cad is refused before anything is removed'
}

# ---- selftest.ps1 (FIX-300) ---------------------------------------------------
if($Part -in 'all','selftest') {
# The stand-in is both the installer (does nothing) and the GUI.
$fake=Join-Path $root 'fake.exe'
Add-Type -OutputAssembly $fake -OutputType ConsoleApplication -TypeDefinition @'
using System; using System.IO; using System.Text;
static class Fake { static int Main(string[] a) {
    int i=Array.IndexOf(a,"--verify-package"); if(i<0) return 0;
    string snapshot=Environment.GetEnvironmentVariable("FAKE_SNAPSHOT");
    if(String.IsNullOrEmpty(snapshot)) return 3;
    if(Environment.GetEnvironmentVariable("FAKE_CREATE")=="1") {
        Directory.CreateDirectory(Path.GetDirectoryName(snapshot)); File.WriteAllText(snapshot,"sentinel"); }
    Directory.CreateDirectory(a[i+1]);
    File.WriteAllText(Path.Combine(a[i+1],"checks.txt"),"snapshot "+snapshot+"\r\nRESULT PASS 0 checks\r\n",new UTF8Encoding(false));
    return 0; } }
'@
$documents=New-Folder (Join-Path $root 'documents')
$work=New-Folder (Join-Path $documents 'Surface Evolver')
$text=[IO.File]::ReadAllText((Join-Path $Source 'selftest.ps1'))
foreach($swap in @('{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}',"{$([guid]::NewGuid())}"),
                 @("[Environment]::GetFolderPath('MyDocuments')","'$documents'")) {
    if(([regex]::Matches($text,[regex]::Escape($swap[0]))).Count -ne 1) { throw "selftest.ps1: expected one $($swap[0])" }
    $text=$text.Replace($swap[0],$swap[1])
}
$selftest=Join-Path $root 'selftest-copy.ps1'
[IO.File]::WriteAllText($selftest,$text,$utf8)
$env:APPDATA=New-Folder (Join-Path $root 'appdata')
function Invoke-SelfTest($case,$snapshot,[bool]$create) {
    $install=New-Folder (Join-Path $root "install-$([guid]::NewGuid().ToString('N'))")
    Copy-Item -LiteralPath $fake -Destination (Join-Path $install 'evolver-gui.exe')
    $env:FAKE_SNAPSHOT=$snapshot; $env:FAKE_CREATE=[int]$create
    $out=Join-Path $root "selftest-$case"
    $null=Invoke-Script $selftest "-Installer `"$fake`" -InstallDir `"$install`" -Out `"$out`" -RemoveTestFiles" "$root\$case-$(Split-Path $install -Leaf).log"
    $lines=[IO.File]::ReadAllLines((Join-Path $out 'checks.txt'),$utf8)
    if(-not ($lines -match '^RESULT ')) { throw "selftest.ps1 stopped early ($case)" }
    [pscustomobject]@{ Lines=$lines; Claimed=[bool]($lines -match 'snapshot was removed afterwards')
        Named=[bool]($lines -match '^PASS the snapshot was saved in its own directory')
        Failed=[bool]($lines -match '^FAIL .*(can be removed|left alone)') }
}
$own=Join-Path $work "package-self-test-aaaaaa\$name"
$r=Invoke-SelfTest 'own' $own $true
Check ($r.Named -and $r.Claimed -and -not (Test-Path -LiteralPath (Split-Path $own)) -and (Test-Path $work)) "selftest: this run's snapshot and its directory are removed"

$old=Join-Path $work "package-self-test-bbbbbb\$name"
Write-Sentinel $old
Write-Sentinel "$root\selftest-reused\gui\checks.txt"
[IO.File]::WriteAllText("$root\selftest-reused\gui\checks.txt","snapshot $old`r`nRESULT PASS 0 checks`r`n",$utf8)
$r=Invoke-SelfTest 'reused' '' $false
Check ((Test-Sentinel $old) -and -not $r.Claimed -and -not $r.Named) "selftest: an earlier run's snapshot is kept when the GUI writes no log"
Check (-not ($r.Lines -match '^PASS gui.*RESULT PASS')) "selftest: an earlier run's log is not read as this run's result"

$r=Invoke-SelfTest 'existing' $old $false
Check ((Test-Sentinel $old) -and -not $r.Claimed -and $r.Failed) 'selftest: a directory from before the run is left alone and reported'

foreach($case in @('outside',"$root\elsewhere\package-self-test-cccccc\$name"),
                 @('dots',"$work\..\package-self-test-cccccc\$name"),
                 @('othername',"$work\package-self-test-dddddd\model.dmp"),
                 @('otherfolder',"$work\my models\$name")) {
    $r=Invoke-SelfTest $case[0] $case[1] $true
    Check ((Test-Sentinel $case[1]) -and -not $r.Claimed -and $r.Failed) "selftest: a snapshot path that is not private is left alone ($($case[0]))"
}

$held=Join-Path $work "package-self-test-eeeeee\$name"
# Another program holds the file open, so it cannot be removed.
$job=Start-Job -ArgumentList $held { param($f) for($i=0;$i -lt 1200;$i++) {
    if([IO.File]::Exists($f)) { try { $s=[IO.File]::Open($f,'Open','Read','Read'); Start-Sleep 60; $s.Close(); return } catch {} }
    Start-Sleep -Milliseconds 10 } }
$deadline=(Get-Date).AddSeconds(30); while($job.State -ne 'Running' -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 50 }
$r=Invoke-SelfTest 'held' $held $true
Check ((Test-Path -LiteralPath $held) -and -not $r.Claimed -and $r.Failed) 'selftest: a failed removal is reported, not claimed'
Stop-Job $job; Remove-Job $job -Force
}

# ---- the GUI's package self-test (FIX-299) ------------------------------------
if($Part -eq 'gui' -and -not $Gui) { throw '-Part gui needs -Gui DIR' }
if($Gui -and $Part -in 'all','gui') {
    $app=New-Folder (Join-Path $root 'app')
    Get-ChildItem -LiteralPath $Gui | Where-Object { $_.Name -ne 'evolver-gui-unit.exe' } | Copy-Item -Destination $app -Recurse
    foreach($dir in 'fe','doc') {
        Get-ChildItem -LiteralPath (Join-Path $repo $dir) -File | Copy-Item -Destination (New-Folder (Join-Path $app $dir))
    }
    Remove-Item Env:\EVOLVERPATH -ErrorAction SilentlyContinue
    $env:PATH="$env:WINDIR\System32;$env:WINDIR"
    function Invoke-Gui($case,$folder) {
        $p=Start-Process (Join-Path $app 'evolver-gui.exe') -PassThru -WorkingDirectory $folder `
            -ArgumentList '-qwindowgeometry','1400x900+-4000+-4000','--verify-package',"`"$root\gui-$case`""
        $null=$p.Handle
        if(-not $p.WaitForExit(120000)) { $p.Kill(); throw "GUI self-test ($case) did not finish" }
        [pscustomobject]@{ Exit=$p.ExitCode; Lines=[IO.File]::ReadAllLines("$root\gui-$case\checks.txt",$utf8) }
    }
    $folder=New-Folder (Join-Path $root 'work-normal')
    Write-Sentinel "$folder\$name"
    $r=Invoke-Gui 'normal' $folder
    Check ($r.Exit -eq 0 -and [bool]($r.Lines -like 'RESULT PASS*')) "gui: the package self-test passes ($($r.Lines -like 'RESULT *'))"
    Check ((Test-Sentinel "$folder\$name") -and @(Get-ChildItem "$folder\package-self-test-*\*.dmp").Count -eq 1) 'gui: the snapshot goes into one private directory'
    # Files can still be created here, but no directories.
    $folder=New-Folder (Join-Path $root 'work-denied')
    Write-Sentinel "$folder\$name"
    $user=[Security.Principal.WindowsIdentity]::GetCurrent().Name
    & icacls.exe $folder /deny "${user}:(AD)" | Out-Null
    if($LASTEXITCODE) { throw 'icacls failed' }
    try { $r=Invoke-Gui 'denied' $folder } finally { & icacls.exe $folder /remove:d $user | Out-Null }
    Check ($r.Exit -ne 0 -and [bool]($r.Lines -match '^PASS the working directory is writable') -and
           [bool]($r.Lines -match '^FAIL a private snapshot directory')) 'gui: a failed private directory is reported'
    Check (Test-Sentinel "$folder\$name") 'gui: without a private directory the existing file keeps its bytes'
    Check (-not ($r.Lines -match '^(snapshot |(PASS|FAIL) (Save snapshot|Open reloads))')) 'gui: without a private directory nothing is saved or reloaded'
}
"RESULT $(if($failed){'FAIL'}else{'PASS'}) $count checks, $failed failed ($root)"
exit [int]($failed -gt 0)
