# Checks that stage.ps1, selftest.ps1 and the GUI's package self-test never
# remove or overwrite files they did not create (FIX-299, FIX-300, FIX-305),
# that a failed import scan or a runtime in both components stops stage.ps1
# (FIX-306, FIX-307), and how selftest.ps1 ends when a part of it fails
# (FIX-301 to FIX-304).
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\safety-check.ps1 [-Gui DIR]
#
# Everything happens in a new directory under build-package-check. The two
# scripts run whole, with stand-in tools, installer and GUI. The copy of
# selftest.ps1 gets another Documents folder and a registry key of its own under
# HKCU:\Software, removed at the end, so the real installation and the user's
# files are not involved. -Gui names a directory
# with a runnable evolver-gui.exe and engine (bin): the real GUI then runs its
# package self-test off the desktop. -Source checks other script versions.
# -Part runs one group; the groups are independent and may run side by side.
param([string]$Source=$PSScriptRoot,[string]$Gui,[ValidateSet('all','stage','selftest','lifecycle','gui')][string]$Part='all')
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
foreach($name in 'g\gui\bin\evolver-gui.exe','g\gui\bin\evolver-mcp.exe','e\bin\evolver-engine.exe','e\bin\evolver.exe','iscc.exe','mingw\bin\objdump.exe') {
    Write-Sentinel (Join-Path $copy $name)
}
$cache=Join-Path $copy 'e\CMakeCache.txt'
[IO.File]::WriteAllText($cache,"CMAKE_C_COMPILER:UNINITIALIZED=C:/kit/gcc.exe`n",$utf8)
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

# FIX-443: a failed run gives the caller's PATH and folder back, and a build
# without a compiler on record is refused before anything is staged.
$caller=Join-Path $root 'caller.ps1'
[IO.File]::WriteAllText($caller,@'
param($stage,$copy,$out)
Set-Location $env:WINDIR; $path=$env:PATH
try { & $stage -GuiBuild g -EngineBuild e -Out $out -Qt "$copy\qt" -MinGW "$copy\mingw" -Iscc "$copy\iscc.exe" | Out-Null; 'ended' } catch { "stopped: $_" }
"folder kept: $((Get-Location).Path -eq $env:WINDIR)"; "path kept: $($env:PATH -ceq $path)"
'@,$utf8)
function Invoke-Caller($out) {
    $log=Join-Path $root "caller-$out.log"
    $null=Invoke-Script $caller "-stage `"$stageScript`" -copy `"$copy`" -out $out" $log
    [IO.File]::ReadAllText($log)
}
$text=Invoke-Caller 'called'
Check ($text -match 'stopped: windeployqt failed' -and $text -match 'folder kept: True' -and $text -match 'path kept: True') 'stage: the caller keeps its PATH and folder'
foreach($record in "CMAKE_C_COMPILER:FILEPATH=`n","OTHER:STRING=x`n") {
    [IO.File]::WriteAllText($cache,$record,$utf8)
    $text=Invoke-Caller 'nocompiler'
    Check ($text -match 'stopped: no CMAKE_C_COMPILER' -and -not (Test-Path "$copy\nocompiler")) 'stage: an engine build without a recorded compiler is refused before staging'
}
[IO.File]::WriteAllText($cache,"CMAKE_C_COMPILER:STRING=C:/kit/gcc.exe`n",$utf8)

# Whole runs up to the installer compiler, with one stand-in for windeployqt,
# objdump and ISCC. FAKE_IMPORTS lists "file=dll,dll;...".
$tool=Join-Path $root 'tool.exe'
Add-Type -OutputAssembly $tool -OutputType ConsoleApplication -TypeDefinition @'
using System; using System.IO;
static class Tool { static int Main(string[] a) {
    string self=Path.GetFileNameWithoutExtension(System.Reflection.Assembly.GetExecutingAssembly().Location).ToLower();
    if(self=="iscc") return 7;
    if(self=="evolver-gui") {   // D-314: --pack-update STAGE PACKAGE
        if(Environment.GetEnvironmentVariable("FAKE_PACK")=="fail") return 1;
        File.WriteAllText(a[2],"package"); return 0; }
    string file=a[a.Length-1], name=Path.GetFileName(file);
    if(self=="windeployqt") {
        foreach(string f in new[]{"tls\\qschannelbackend.dll","Qt6Svg.dll","iconengines\\qsvgicon.dll","imageformats\\qsvg.dll","shared.dll"}) {
            string p=Path.Combine(Path.GetDirectoryName(file),f);
            Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p,"sentinel"); }
        return 0; }
    if(name==Environment.GetEnvironmentVariable("FAKE_UNREADABLE")) { Console.Error.WriteLine("objdump: "+name+": file format not recognized"); return 1; }
    if(name==Environment.GetEnvironmentVariable("FAKE_EMPTY")) return 0;
    string dlls="kernel32.dll";
    foreach(string row in (Environment.GetEnvironmentVariable("FAKE_IMPORTS")??"").Split(';')) if(row.StartsWith(name+"=")) dlls=row.Substring(name.Length+1);
    foreach(string dll in dlls.Split(',')) Console.WriteLine("\tDLL Name: "+dll);
    return 0; } }
'@
Copy-Item $tool "$copy\qt\bin\windeployqt.exe" -Force
Copy-Item $tool "$copy\iscc.exe" -Force
Copy-Item $tool "$copy\g\gui\bin\evolver-gui.exe" -Force
Copy-Item $tool "$copy\mingw\bin\objdump.exe" -Force
foreach($file in 'gui\user-guide.html','gui\user-guide-images\a.png','fe\cube.fe','doc\index.htm','doc\agent\a.md',
        'mingw\licenses\gcc\COPYING3.LIB','mingw\licenses\gcc\COPYING3','mingw\licenses\gcc\COPYING.RUNTIME',
        'mingw\licenses\mingw-w64\COPYING.MinGW-w64-runtime.txt','mingw\licenses\winpthreads\COPYING',
        'gui\third_party\qscintilla\LICENSE','gui\protocol\vendor\LICENSE','gui\resources\icons\lucide\LICENSE','gui\fluid\vendor\LICENSE-earcut',
        'occt\LICENSE_LGPL_21.txt','occt\OCCT_LGPL_EXCEPTION.txt','occt\win64\gcc\bin\TKernel.dll','occt\win64\gcc\bin\TKMath.dll') {
    Write-Sentinel (Join-Path $copy $file)
}
$shared="$copy\occt\win64\gcc\bin\shared.dll"
function Invoke-WholeStage($out,$imports,$unreadable,$empty) {
    $env:FAKE_IMPORTS=$imports; $env:FAKE_UNREADABLE=$unreadable; $env:FAKE_EMPTY=$empty
    $log=Join-Path $root "stage-$out.log"
    $null=Invoke-Script $stageScript "-GuiBuild g -EngineBuild e -Out $out -Qt `"$copy\qt`" -MinGW `"$copy\mingw`" -Iscc `"$copy\iscc.exe`" -Occt `"$copy\occt`"" $log
    $text=([IO.File]::ReadAllText($log)+[IO.File]::ReadAllText("$log.err")) -replace '\s',''
    [pscustomobject]@{ Packaged=($text -match 'ISCCfailed\(7\)'); Text=$text }
}
$r=Invoke-WholeStage 'plain' 'evolver.exe=kernel32.dll,shared.dll'
Check ($r.Packaged -and (Test-Path "$copy\plain\SurfaceEvolver-2.70a-win64-update.evup")) 'stage: readable imports reach the installer compiler, with an update package'
$env:FAKE_PACK='fail'
$r=Invoke-WholeStage 'nopack' 'evolver.exe=kernel32.dll,shared.dll'
Remove-Item Env:FAKE_PACK
Check (-not $r.Packaged -and $r.Text -match 'packingtheupdatefailed') 'stage: a failed update package stops it'
$r=Invoke-WholeStage 'missing' 'evolver.exe=nowhere.dll'
Check (-not $r.Packaged -and $r.Text -match 'nowhere\.dll') 'stage: a DLL that is not staged stops it'
$r=Invoke-WholeStage 'scan' '' 'evolver-mcp.exe'
Check (-not $r.Packaged -and $r.Text -match 'evolver-mcp\.exe' -and $r.Text -match 'fileformatnotrecognized') 'stage: a failed import scan stops it and names the binary and the diagnostic'
$r=Invoke-WholeStage 'none' '' '' 'evolver.exe'
Check (-not $r.Packaged) 'stage: a scan without any DLL name stops it'
Write-Sentinel "$copy\g\gui\bin\evolver-cadimport.exe"
$cadImports='evolver-cadimport.exe=TKernel.dll,shared.dll;TKernel.dll=TKMath.dll,TKernel.dll,shared.dll'
$r=Invoke-WholeStage 'cad' $cadImports
Check ($r.Packaged -and (Test-Path "$copy\cad\stage-cad\TKMath.dll") -and -not (Test-Path "$copy\cad\stage-cad\shared.dll")) 'stage: the CAD component holds the OCCT DLLs and leaves the main ones alone'
$r=Invoke-WholeStage 'cadscan' $cadImports 'TKMath.dll'
Check (-not $r.Packaged -and $r.Text -match 'TKMath\.dll') 'stage: a failed scan of an OCCT DLL stops it'
Write-Sentinel $shared
$r=Invoke-WholeStage 'cadsame' $cadImports
Check ($r.Packaged -and -not (Test-Path "$copy\cadsame\stage-cad\shared.dll")) 'stage: a runtime with equal bytes in both places is staged once'
[IO.File]::WriteAllText($shared,'another version')
$r=Invoke-WholeStage 'caddiffers' $cadImports
Check (-not $r.Packaged -and $r.Text -match 'shared\.dll') 'stage: a different copy of a runtime in the main manifest is refused'
}

# ---- selftest.ps1: snapshots (selftest, FIX-300), whole runs (lifecycle, FIX-301 to FIX-304)
if($Part -in 'all','selftest','lifecycle') {
# One stand-in is the installer, the GUI and the uninstaller. It logs each start
# in FAKE_LOG and keeps its registry entries under FAKE_KEY. FAKE_MODE selects
# what goes wrong.
$fake=Join-Path $root 'fake.exe'
Add-Type -OutputAssembly $fake -OutputType ConsoleApplication -TypeDefinition @'
using System; using System.IO; using System.Text; using Microsoft.Win32;
static class Fake {
    static string Env(string n) { return Environment.GetEnvironmentVariable(n)??""; }
    static void Set(string key,string name,string value) { using(var k=Registry.CurrentUser.CreateSubKey(Env("FAKE_KEY")+"\\"+key)) k.SetValue(name,value); }
    static int Main(string[] a) {
        string self=System.Reflection.Assembly.GetExecutingAssembly().Location, dir=Path.GetDirectoryName(self), mode=Env("FAKE_MODE");
        string menu=Env("APPDATA")+"\\Microsoft\\Windows\\Start Menu\\Programs\\Surface Evolver";
        int i=Array.IndexOf(a,"--verify-package");
        if(i>=0) { File.AppendAllText(Env("FAKE_LOG"),"gui\r\n"); return Gui(a[i+1],mode); }
        if(Path.GetFileName(self)=="unins000.exe") {
            File.AppendAllText(Env("FAKE_LOG"),"uninstall "+dir+"\r\n");
            File.Move(self,Env("FAKE_LOG")+"."+Guid.NewGuid().ToString("N"));   // a running program cannot be deleted
            Directory.Delete(dir,true); Directory.Delete(menu,true);
            Registry.CurrentUser.DeleteSubKeyTree(Env("FAKE_KEY"),false); return 0; }
        foreach(string s in a) if(s.StartsWith("/DIR=")) dir=s.Substring(5).Trim('"');
        File.AppendAllText(Env("FAKE_LOG"),"install "+dir+"\r\n");
        if(mode=="fail") return 5;
        Directory.CreateDirectory(dir);
        string gui=Path.Combine(dir,"evolver-gui.exe");
        if(mode=="badgui") File.WriteAllText(gui,"not a program"); else File.Copy(self,gui,true);
        File.Copy(self,Path.Combine(dir,"unins000.exe"),true);
        File.WriteAllText(Path.Combine(dir,"evolver-cli.cmd"),"@echo Enter command: 1.5\r\n@echo refine\r\n");
        if(mode=="partial") return 5;
        var list=new StringBuilder();
        using(var sha=System.Security.Cryptography.SHA256.Create()) for(int n=0;n<101;n++) {
            byte[] b=Encoding.ASCII.GetBytes("file "+n); File.WriteAllBytes(Path.Combine(dir,n+".txt"),b);
            list.Append(BitConverter.ToString(sha.ComputeHash(b)).Replace("-","").ToLower()+"  "+n+".txt\r\n"); }
        File.WriteAllText(Path.Combine(dir,"MANIFEST.sha256"),list.ToString());
        Directory.CreateDirectory(menu); File.WriteAllText(menu+"\\Surface Evolver.lnk","");
        string at=mode=="elsewhere"?"C:\\elsewhere":dir, id="u\\"+Env("FAKE_ID")+"_is1";
        Set(id,"InstallLocation",at+"\\"); Set(id,"UninstallString","\""+at+"\\unins000.exe\"");
        Set("c\\Applications\\evolver-gui.exe","FriendlyAppName","Surface Evolver");
        foreach(string e in new[]{".fe Datafile",".dmp Snapshot"}) { string[] p=e.Split(' ');
            Set("c\\"+p[0]+"\\OpenWithProgids","SurfaceEvolver."+p[1],"");
            Set("c\\SurfaceEvolver."+p[1]+"\\shell\\open\\command","","\""+gui+"\" \"%1\""); }
        return mode=="late"?5:0; }
    static int Gui(string folder,string mode) {
        string snapshot=Env("FAKE_SNAPSHOT");
        if(snapshot=="") return 3;
        if(Env("FAKE_CREATE")=="1") {
            Directory.CreateDirectory(Path.GetDirectoryName(snapshot)); File.WriteAllText(snapshot,"sentinel"); }
        Directory.CreateDirectory(folder);
        File.WriteAllText(Path.Combine(folder,"checks.txt"),"CAD import component: not installed\r\nenergy after g 5 "+
            (mode=="badenergy"?"abc":"1.5")+"\r\nsnapshot "+snapshot+"\r\nRESULT PASS 0 checks\r\n",new UTF8Encoding(false));
        return 0; } }
'@
$documents=New-Folder (Join-Path $root 'documents')
$work=New-Folder (Join-Path $documents 'Surface Evolver')
$text=[IO.File]::ReadAllText((Join-Path $Source 'selftest.ps1'))
$id="{$([guid]::NewGuid())}"
$env:FAKE_ID=$id; $env:FAKE_KEY="Software\SurfaceEvolverSafetyCheck-$(Split-Path $root -Leaf)"
$env:FAKE_LOG=Join-Path $root 'started.txt'
foreach($swap in @('{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}',$id),
                 @('HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\',"HKCU:\$env:FAKE_KEY\u\"),
                 @("'HKCU:\Software\Classes'","'HKCU:\$env:FAKE_KEY\c'"),
                 # As on a clean machine, to see when the script claims the gate.
                 @('$clean=($tools','$clean=$true #($tools'),
                 @("[Environment]::GetFolderPath('MyDocuments')","'$documents'")) {
    if(([regex]::Matches($text,[regex]::Escape($swap[0]))).Count -ne 1) { throw "selftest.ps1: expected one $($swap[0])" }
    $text=$text.Replace($swap[0],$swap[1])
}
$selftest=Join-Path $root 'selftest-copy.ps1'
[IO.File]::WriteAllText($selftest,$text,$utf8)
# A caller with search paths of its own, which records them afterwards.
$caller=Join-Path $root 'caller.ps1'
[IO.File]::WriteAllText($caller,@'
param($Script,$Installer,$InstallDir,$CliInstallDir,$Out,$After)
$env:EVOLVERPATH='C:\caller models'; $env:PATH="$env:PATH;C:\caller tools"; $before=$env:PATH
$more=@{}; if($CliInstallDir -and (Get-Command $Script).Parameters['CliInstallDir']) { $more.CliInstallDir=$CliInstallDir }
try { & $Script -Installer $Installer -InstallDir $InstallDir -Out $Out -RemoveTestFiles @more; $code=$LASTEXITCODE }
finally { [IO.File]::WriteAllText($After,"$($env:PATH -ceq $before -and $env:EVOLVERPATH -ceq 'C:\caller models')") }
exit $code
'@,$utf8)
$env:APPDATA=New-Folder (Join-Path $root 'appdata')
function Invoke-SelfTest($case,$snapshot,[bool]$create,$mode='',$install,$cliInstall) {
    if(-not $install) { $install=Join-Path $root "install-$([guid]::NewGuid().ToString('N'))" }
    $env:FAKE_SNAPSHOT=$snapshot; $env:FAKE_CREATE=[int]$create; $env:FAKE_MODE=$mode
    [IO.File]::WriteAllText($env:FAKE_LOG,'')
    $out=Join-Path $root "selftest-$case"; $after=Join-Path $root "after-$case.txt"
    $exit=Invoke-Script $caller "`"$selftest`" `"$fake`" `"$install`" `"$cliInstall`" `"$out`" `"$after`"" "$root\$case.log"
    $lines=@(if(Test-Path "$out\checks.txt") { [IO.File]::ReadAllLines("$out\checks.txt",$utf8) })
    $r=[pscustomobject]@{ Exit=$exit; Lines=$lines; Install=$install; Claimed=[bool]($lines -match 'snapshot was removed afterwards')
        Named=[bool]($lines -match '^PASS the snapshot was saved in its own directory')
        Failed=[bool]($lines -match '^FAIL .*(can be removed|left alone)')
        Result=[string]($lines -match '^RESULT ' | Select-Object -Last 1)
        Started=[IO.File]::ReadAllText($env:FAKE_LOG)
        PathsKept=([IO.File]::ReadAllText($after) -eq 'True')
        Registered=(Test-Path "HKCU:\$env:FAKE_KEY\u") }
    # Whatever is left would disturb the next case.
    Remove-Item "HKCU:\$env:FAKE_KEY" -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item "$env:APPDATA\Microsoft" -Recurse -Force -ErrorAction SilentlyContinue
    $r
}
try {
if($Part -ne 'lifecycle') {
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

if($Part -ne 'selftest') {
$n=0
function New-Snapshot { $script:n++; Join-Path $work "package-self-test-ffff$('{0:00}' -f $script:n)\$name" }
$r=Invoke-SelfTest 'whole' (New-Snapshot) $true
Check ($r.Exit -eq 0 -and $r.Result -like 'RESULT PASS*' -and $r.Lines[0] -ceq 'CLEAN-MACHINE GATE' -and -not (Test-Path $r.Install)) "selftest: a whole run passes ($($r.Result))"
Check $r.PathsKept "selftest: the caller's PATH and EVOLVERPATH are as before"

# FIX-301: nothing installed may start after a failed installation.
$used=Join-Path $root 'install-used'
Write-Sentinel "$used\user.txt"; Copy-Item $fake "$used\evolver-gui.exe"; Copy-Item $fake "$used\unins000.exe"
$r=Invoke-SelfTest 'used' (New-Snapshot) $true 'fail' $used
Check ((Test-Sentinel "$used\user.txt") -and $r.Started -eq '' -and $r.Result -like 'RESULT FAIL*') 'selftest: a directory that already exists is refused before the installer starts'
foreach($mode in @('fail','an installer that fails'),@('partial','an installer that fails and leaves files'),@('elsewhere','an installation registered elsewhere')) {
    $r=Invoke-SelfTest $mode[0] (New-Snapshot) $true $mode[0]
    Check ($r.Started -match '^install ' -and $r.Started -notmatch 'gui|uninstall ' -and $r.Exit -eq 1 -and $r.Result -like 'RESULT FAIL*') "selftest: after $($mode[1]) nothing installed is started"
}
$r=Invoke-SelfTest 'late' (New-Snapshot) $true 'late'
Check ($r.Started -notmatch 'gui' -and -not $r.Registered -and -not (Test-Path $r.Install) -and $r.Result -like 'RESULT FAIL*') "selftest: a failed installation that this run registered is removed, and its GUI not started"

# FIX-302: an error in the middle.
$r=Invoke-SelfTest 'badgui' (New-Snapshot) $true 'badgui'
Check ($r.Exit -eq 1 -and $r.Result -like 'RESULT FAIL*' -and [bool]($r.Lines -match '^FAIL the test ran to its end')) 'selftest: a GUI that cannot start leaves a final result with the reason'
Check (-not $r.Registered -and -not (Test-Path $r.Install)) "selftest: this run's installation is removed after the error"
Check $r.PathsKept "selftest: the caller's paths are as before after the error"
$r=Invoke-SelfTest 'badenergy' (New-Snapshot) $true 'badenergy'
Check ($r.Result -like 'RESULT FAIL*' -and -not (Test-Path $r.Install) -and [bool]($r.Lines -match '^FAIL the command line finds cube.fe')) 'selftest: a malformed energy is a failed check, and the run goes on'

# FIX-303: a directory the ANSI code page cannot represent.
$mixed="install "+[char]0x00DC+[char]0x6D4B+[char]0x0928
$r=Invoke-SelfTest 'mixed' (New-Snapshot) $true '' (Join-Path $root $mixed) (Join-Path $root 'install-cli')
Check ($r.Result -like 'RESULT PASS*' -and $r.Started -match 'install .*install-cli' -and [bool]($r.Lines -match '^PASS evolver-cli cube.fe exits 0') -and
       -not (Test-Path "$root\install-cli") -and -not $r.Registered) "selftest: the command line is checked from a second installation ($($r.Result))"
$r=Invoke-SelfTest 'nocli' (New-Snapshot) $true '' (Join-Path $root $mixed) (Join-Path $root "$mixed cli")
Check ($r.Exit -eq 1 -and $r.Result -like 'RESULT PARTIAL*' -and $r.Lines[0] -notlike 'CLEAN-MACHINE GATE*' -and -not ($r.Lines -match '^FAIL ')) "selftest: a run without the command line is partial, not the gate ($($r.Result))"
}
} finally { Remove-Item "HKCU:\$env:FAKE_KEY" -Recurse -Force -ErrorAction SilentlyContinue }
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
