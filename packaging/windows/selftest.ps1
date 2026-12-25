# Phase 23: install, run, save/reload and uninstall the Windows package.
#
# Copy the installer and this script to the test machine and run, in Windows
# PowerShell (no administrator rights needed):
#   powershell -ExecutionPolicy Bypass -File selftest.ps1 -Installer .\SurfaceEvolver-2.70a-win64-setup.exe
# The script records the machine, installs per user into a directory whose
# name has spaces and non-ASCII characters, checks the installed files
# against MANIFEST.sha256, runs the installed GUI's package self-test
# (evolver-gui.exe --verify-package) and the command-line program with no
# EVOLVERPATH and only Windows directories on PATH, uninstalls, and checks
# that the program is gone and the user's files are kept. Results go to
# <Out>\checks.txt; send that whole directory back.
#
# The command-line program cannot run from a path outside the ANSI code page.
# If the first directory is such a path, the package is installed a second time
# into -CliInstallDir for the command-line checks (FIX-303). The last line reads
# RESULT PASS only if they ran, and RESULT PARTIAL if nothing failed without them.
# Both directories must not exist yet. Nothing installed is started, and no
# uninstaller is run, unless this run registered it there (FIX-301). A run that
# stops early still removes its own installation, writes checks.txt and gives
# the caller's PATH and EVOLVERPATH back (FIX-302, FIX-304).
#
# The result is labeled CLEAN-MACHINE GATE only when no compiler, CMake, Qt,
# WSL distribution or EVOLVERPATH is present and every part ran; otherwise it
# is a DEVELOPER-MACHINE PRE-CHECK or CLEAN MACHINE, INCOMPLETE and does not
# count as the phase-23 gate.
param(
    [Parameter(Mandatory=$true)][string]$Installer,
    [string]$InstallDir,
    [string]$CliInstallDir,
    [string]$Out=(Join-Path (Get-Location) 'evolver-package-selftest'),
    [switch]$OffDesktop,
    [switch]$RemoveTestFiles,
    # Review R0: the CAD import component to select. cad and nocad name it
    # explicitly and require the matching result; default takes the
    # installer's own choice and verifies whatever it installed.
    [ValidateSet('default','cad','nocad')][string]$Cad='default'
)
$ErrorActionPreference='Stop'
$utf8=New-Object System.Text.UTF8Encoding($false)
$results=New-Object System.Collections.Generic.List[string]
$script:passed=$true
$clean=$false; $finished=$false; $cliChecked=$false; $stopped='interrupted'
$script:installed=$null   # the directory of an installation this run made
$gui=$null
function Check([bool]$ok,[string]$name) {
    $results.Add(($(if($ok){'PASS '}else{'FAIL '})+$name)); if(-not $ok) { $script:passed=$false }
}
function Note([string]$text) { $results.Add("NOTE $text") }
function Save() {
    $label=if(-not $clean){'DEVELOPER-MACHINE PRE-CHECK (not the phase-23 gate)'}
           elseif($finished -and $cliChecked){'CLEAN-MACHINE GATE'}
           else{'CLEAN MACHINE, INCOMPLETE (not the phase-23 gate)'}
    [IO.File]::WriteAllLines((Join-Path $Out 'checks.txt'),[string[]](@($label)+$results),$utf8)
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out=(Resolve-Path -LiteralPath $Out).Path
$callerPath=$env:PATH; $callerEvolverPath=$env:EVOLVERPATH

# The rest runs inside try; its finally block ends every run.
try {
Save   # replaces the result of an earlier run with the same -Out
$appId='{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}'
$uninstallKey="HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\${appId}_is1"
$startMenu=Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\Surface Evolver'
$priorMenuFiles=@{}
if(Test-Path -LiteralPath $startMenu) {
    Get-ChildItem -LiteralPath $startMenu -File -Recurse | ForEach-Object {
        $priorMenuFiles[$_.FullName]=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
    }
}
# Non-ASCII text is built from code points so this file stays ASCII.
$nonAscii=[string][char]0x00DC+' '+[char]0x6D4B+[char]0x8BD5
if(-not $InstallDir) { $InstallDir=Join-Path $env:LOCALAPPDATA "Programs\Surface Evolver $nonAscii (self-test)" }
function Get-FullPath([string]$path) {
    [IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($path)).TrimEnd('\')
}
$ansi=[Text.Encoding]::Default
function Test-Ansi([string]$path) { $ansi.GetString($ansi.GetBytes($path)) -ceq $path }
$InstallDir=Get-FullPath $InstallDir
# evolver.exe is the legacy CLI: it reads EVOLVERPATH and file names in the
# ANSI code page, so an install path outside that code page cannot work.
$cliNeedsOwn=-not (Test-Ansi $InstallDir)
if($cliNeedsOwn -and -not $CliInstallDir) {
    # The profile path can itself be outside the code page.
    $CliInstallDir=@("$env:LOCALAPPDATA\Programs","$env:ProgramData") | Where-Object { Test-Ansi $_ } |
        Select-Object -First 1 | ForEach-Object { Join-Path $_ 'Surface Evolver CLI (self-test)' }
}
if($CliInstallDir) { $CliInstallDir=Get-FullPath $CliInstallDir }
$Installer=(Resolve-Path -LiteralPath $Installer).Path
$documents=[Environment]::GetFolderPath('MyDocuments')
$userWork=Join-Path $documents 'Surface Evolver'
$userWorkExisted=Test-Path -LiteralPath $userWork
$snapshotName='package self-test '+[char]0x00FC+[char]0x6D4B+'.dmp'
# Review R0 (FIX-093): the GUI used these fixed names in Documents before.
# Whatever is there now belongs to the user and must keep its bytes.
$oldNames=@($snapshotName,'package-write-probe.txt')
$priorUserFiles=@{}
foreach($name in $oldNames) {
    $path=Join-Path $userWork $name
    if(Test-Path -LiteralPath $path) { $priorUserFiles[$path]=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
}
$snapshot=$null
# FIX-300: only a snapshot in a private directory that the GUI made during
# this run may be removed; these directories were there before.
$priorWorkFolders=@(Get-ChildItem -LiteralPath $userWork -Directory -Force -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
function Test-OwnSnapshot([string]$path) {
    try { if(-not $path -or [IO.Path]::GetFullPath($path) -ne $path) { return $false } } catch { return $false }
    $folder=[IO.Path]::GetDirectoryName($path)
    if([IO.Path]::GetFileName($path) -cne $snapshotName -or [IO.Path]::GetDirectoryName($folder) -ne $userWork) { return $false }
    $name=[IO.Path]::GetFileName($folder)
    if($name -cnotmatch '\Apackage-self-test-[A-Za-z0-9]{6}\z' -or $priorWorkFolders -contains $name) { return $false }
    foreach($item in $folder,$path) {
        if((Test-Path -LiteralPath $item) -and ((Get-Item -LiteralPath $item -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $false }
    }
    $true
}

# ---- the machine ------------------------------------------------------------
$tools=@{}
foreach($t in 'gcc','g++','cl','clang','cmake','qmake','qmake6','windeployqt','mingw32-make','make','iscc','python') {
    $c=Get-Command $t -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if($c -and $c.Source -notlike '*\WindowsApps\*') { $tools[$t]=$c.Source }
}
$qtDirs=@('C:\Qt') | Where-Object { Test-Path -LiteralPath $_ }
$wslDistros=@(Get-ChildItem -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Lxss' -ErrorAction SilentlyContinue)
$evolverPath=@([Environment]::GetEnvironmentVariable('EVOLVERPATH','User'),
               [Environment]::GetEnvironmentVariable('EVOLVERPATH','Machine'),
               $env:EVOLVERPATH) | Where-Object { $_ }
$clean=($tools.Count -eq 0) -and (-not $qtDirs) -and ($wslDistros.Count -eq 0) -and (-not $evolverPath)
$os=Get-CimInstance Win32_OperatingSystem
$gpus=Get-CimInstance Win32_VideoController | ForEach-Object { "$($_.Name) (driver $($_.DriverVersion))" }
$environment=@(
    "date $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz')"
    "computer $env:COMPUTERNAME user $env:USERNAME"
    "os $($os.Caption) $($os.Version) build $($os.BuildNumber) $($os.OSArchitecture)"
    "ansi code page $([Text.Encoding]::Default.CodePage)"
    "gpu $($gpus -join '; ')"
    "installer $Installer"
    "installer sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $Installer).Hash.ToLower())"
    "install directory $InstallDir"
    "command-line install directory $(if($cliNeedsOwn){$CliInstallDir}else{'the same'})"
    "developer tools on PATH: $(if($tools.Count){($tools.GetEnumerator()|ForEach-Object{"$($_.Key)=$($_.Value)"}) -join '; '}else{'none'})"
    "Qt directories: $(if($qtDirs){$qtDirs -join '; '}else{'none'})"
    "WSL distributions: $($wslDistros.Count)"
    "EVOLVERPATH: $(if($evolverPath){$evolverPath -join ' | '}else{'not set'})"
)
[IO.File]::WriteAllLines((Join-Path $Out 'environment.txt'),[string[]]$environment,$utf8)
foreach($line in $environment) { Note $line }
if(Test-Path -LiteralPath $uninstallKey) {
    Check $false 'no per-user Surface Evolver install is present before the test'
    throw 'nothing was installed or removed'
}
foreach($dir in @($InstallDir)+@(if($cliNeedsOwn -and $CliInstallDir) { $CliInstallDir })) {
    if(Test-Path -LiteralPath $dir) {
        Check $false "the install directory does not exist before the test ($dir)"
        throw 'nothing was installed or removed'
    }
}
Save

# Everything below runs without EVOLVERPATH and with only Windows on PATH.
Remove-Item Env:\EVOLVERPATH -ErrorAction SilentlyContinue
$env:PATH="$env:WINDIR\System32;$env:WINDIR;$env:WINDIR\System32\Wbem;$env:WINDIR\System32\WindowsPowerShell\v1.0"

# ---- install ------------------------------------------------------------------
$classes='HKCU:\Software\Classes'
$associations=@{ '.fe'='SurfaceEvolver.Datafile'; '.dmp'='SurfaceEvolver.Snapshot' }
# FIX-301: there was no uninstall entry and no such directory before, so an
# entry that names the directory now was made by this run.
function Test-OwnInstall([string]$dir) {
    $entry=Get-ItemProperty -LiteralPath $uninstallKey -ErrorAction SilentlyContinue
    [bool]($entry -and $entry.InstallLocation -and $entry.UninstallString -and
        "$($entry.InstallLocation)".TrimEnd('\') -eq $dir -and
        "$($entry.UninstallString)".Trim('"') -eq (Join-Path $dir 'unins000.exe'))
}
function Install-Package([string]$dir,[string]$log) {
    if((Test-Path -LiteralPath $uninstallKey) -or (Test-Path -LiteralPath $dir)) { throw "not installed: an installation or $dir is still present" }
    $p=Start-Process -FilePath $Installer -PassThru -Wait -ArgumentList @(
        @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CURRENTUSER',"/DIR=`"$dir`"","/LOG=`"$(Join-Path $Out $log)`"")+
        $(switch($Cad){ 'cad' { @('/COMPONENTS="main,cad"') } 'nocad' { @('/COMPONENTS="main"') } default { @() } }))
    $own=Test-OwnInstall $dir
    if($own) { $script:installed=$dir }
    Check ($p.ExitCode -eq 0) "silent per-user install exits 0 (got $($p.ExitCode))"
    Check $own "the uninstall entry is registered for the current user and names $dir"
    if($p.ExitCode -ne 0 -or -not $own) {
        if(-not $own -and (Test-Path -LiteralPath $dir)) { Note "left alone, not registered by this run: $dir" }
        throw 'the installation failed, so nothing installed was started'
    }
    Save
}
function Test-Manifest([string]$dir,[string]$name) {
    $bad=0; $listed=0
    $manifest=Join-Path $dir $name
    if(Test-Path -LiteralPath $manifest) {
        foreach($line in [IO.File]::ReadAllLines($manifest,$utf8)) {
            $hash,$rel=$line -split '  ',2; $listed++
            $file=Join-Path $dir $rel
            if(-not (Test-Path -LiteralPath $file) -or (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash.ToLower() -ne $hash) { $bad++ }
        }
    }
    [pscustomobject]@{ Listed=$listed; Bad=$bad }
}
function Uninstall-Package() {
    $dir=$script:installed
    $script:installed=$null   # one attempt only
    if(-not (Test-OwnInstall $dir)) { Check $false "the installation in $dir is still this run's, so it can be uninstalled"; return }
    $uninstaller=Join-Path $dir 'unins000.exe'
    if(Test-Path -LiteralPath $uninstaller) {
        $u=Start-Process -FilePath $uninstaller -PassThru -Wait -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
        Check ($u.ExitCode -eq 0) "silent uninstall exits 0 (got $($u.ExitCode))"
        # The uninstaller finishes from a temporary copy of itself.
        $deadline=(Get-Date).AddSeconds(120)
        while(((Test-Path -LiteralPath $dir) -or (Test-Path -LiteralPath $uninstallKey)) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
    } else { Check $false 'the uninstaller is installed' }
    Check (-not (Test-Path -LiteralPath $dir)) 'the install directory is removed'
    Check (-not (Test-Path -LiteralPath $uninstallKey)) 'the uninstall entry is removed'
    foreach($extension in $associations.Keys) {
        $progId=$associations[$extension]
        $handlers=Get-Item -LiteralPath "$classes\$extension\OpenWithProgids" -ErrorAction SilentlyContinue
        Check ((-not (Test-Path -LiteralPath "$classes\$progId")) -and
               (-not $handlers -or $handlers.GetValueNames() -notcontains $progId)) "the registration for $extension is removed"
    }
    Check (-not (Test-Path -LiteralPath "$classes\Applications\evolver-gui.exe")) 'the Open with app registration is removed'
    if($priorMenuFiles.Count -eq 0) {
        Check (-not (Test-Path -LiteralPath $startMenu)) 'the Start menu folder is removed'
    } else {
        $menuPreserved=$true
        foreach($entry in $priorMenuFiles.GetEnumerator()) {
            if(-not (Test-Path -LiteralPath $entry.Key) -or
               (Get-FileHash -LiteralPath $entry.Key -Algorithm SHA256).Hash -ne $entry.Value) {
                $menuPreserved=$false
            }
        }
        $remaining=@(Get-ChildItem -LiteralPath $startMenu -File -Recurse -ErrorAction SilentlyContinue)
        Check ($menuPreserved -and $remaining.Count -eq $priorMenuFiles.Count) 'test shortcuts removed and pre-existing Start menu files preserved byte for byte'
    }
}
Install-Package $InstallDir 'install.log'
$kind=@(); if($InstallDir -match ' ') { $kind+='spaces' }; if($InstallDir -match '[^\x00-\x7F]') { $kind+='non-ASCII characters' }
Check (Test-Path -LiteralPath (Join-Path $InstallDir 'evolver-gui.exe')) "the GUI is installed in a directory with $(if($kind){$kind -join ' and '}else{'a plain name'})"
$main=Test-Manifest $InstallDir 'MANIFEST.sha256'
Check ($main.Listed -gt 100 -and $main.Bad -eq 0) "all $($main.Listed) manifest files are installed with their recorded SHA-256 ($($main.Bad) differ)"
# Review R0: the optional CAD component has its own manifest (stage.ps1).
$cadManifest=Join-Path $InstallDir 'MANIFEST-cad.sha256'
$cadInstalled=Test-Path -LiteralPath $cadManifest
Note "CAD import component requested: $Cad; installed: $cadInstalled"
if($Cad -eq 'cad') { Check $cadInstalled 'the requested CAD import component is installed with MANIFEST-cad.sha256' }
if($Cad -eq 'nocad') {
    Check (-not $cadInstalled -and -not (Test-Path -LiteralPath (Join-Path $InstallDir 'evolver-cadimport.exe'))) 'without the CAD component neither its manifest nor its helper is installed'
}
if($cadInstalled) {
    $cadFiles=Test-Manifest $InstallDir 'MANIFEST-cad.sha256'
    Check ($cadFiles.Listed -gt 0 -and $cadFiles.Bad -eq 0) "all $($cadFiles.Listed) CAD manifest files are installed with their recorded SHA-256 ($($cadFiles.Bad) differ)"
}
Check (Test-Path -LiteralPath (Join-Path $startMenu 'Surface Evolver.lnk')) 'the Start menu shortcut exists'

$application=Get-Item -LiteralPath "$classes\Applications\evolver-gui.exe" -ErrorAction SilentlyContinue
Check ($application -and $application.GetValue('FriendlyAppName') -eq 'Surface Evolver') 'the Open with app is named Surface Evolver'
foreach($extension in $associations.Keys) {
    $progId=$associations[$extension]
    $handlers=Get-Item -LiteralPath "$classes\$extension\OpenWithProgids" -ErrorAction SilentlyContinue
    $command=Get-Item -LiteralPath "$classes\$progId\shell\open\command" -ErrorAction SilentlyContinue
    $expected='"'+(Join-Path $InstallDir 'evolver-gui.exe')+'" "%1"'
    Check ($handlers -and $handlers.GetValueNames() -contains $progId -and
           $command -and $command.GetValue('') -eq $expected) "Explorer can open $extension with the installed GUI and a quoted filename"
}

# ---- the installed GUI ------------------------------------------------------
# FIX-300: a new directory for each run (gui, gui-2, ...), so a log in it can
# only come from this run. New-Item fails if the directory exists.
$guiName='gui'; for($n=2;Test-Path -LiteralPath (Join-Path $Out $guiName);$n++) { $guiName="gui-$n" }
$guiOut=Join-Path $Out $guiName
New-Item -ItemType Directory -Path $guiOut | Out-Null
$argv=@()
if($OffDesktop) { $argv+=@('-qwindowgeometry','1400x900+-4000+-4000') }
$argv+=@('--verify-package',"`"$guiOut`"")
$gui=Start-Process -FilePath (Join-Path $InstallDir 'evolver-gui.exe') -ArgumentList $argv `
    -WorkingDirectory $InstallDir -PassThru
$null=$gui.Handle   # keeps the exit code readable
if(-not $gui.WaitForExit(300000)) { $gui.Kill(); Check $false 'the GUI self-test finishes within five minutes' }
else { Check ($gui.ExitCode -eq 0) "the installed GUI's package self-test passes (exit $($gui.ExitCode))" }
$guiChecks=Join-Path $guiOut 'checks.txt'
if(Test-Path -LiteralPath $guiChecks) {
    $lines=[IO.File]::ReadAllLines($guiChecks,$utf8)
    foreach($line in $lines) { if($line -match '^(PASS|FAIL) ') { $results.Add("  gui: $line") } else { Note "gui: $line" } }
    Check (($lines | Where-Object { $_ -like 'RESULT PASS*' }).Count -eq 1) "$guiName\checks.txt reads RESULT PASS"
    $guiCad=$lines -contains $(if($cadInstalled){'CAD import component: installed'}else{'CAD import component: not installed'})
    Check $guiCad "the GUI reports the CAD component the manifests say is installed ($cadInstalled)"
} else { Check $false "$guiName\checks.txt was written" }
# A malformed number is $null, which fails the energy check below.
function Get-Number([string]$text) {
    $value=0.0
    if([double]::TryParse($text,[Globalization.NumberStyles]::Float,[Globalization.CultureInfo]::InvariantCulture,[ref]$value)) { $value }
}
$guiEnergy=$null
if(Test-Path -LiteralPath $guiChecks) {
    $m=Select-String -LiteralPath $guiChecks -Pattern '^energy after g 5 (.+)$' | Select-Object -First 1
    if($m) { $guiEnergy=Get-Number $m.Matches[0].Groups[1].Value }
}
if(Test-Path -LiteralPath $guiChecks) {
    $m=[IO.File]::ReadAllLines($guiChecks,$utf8) | Select-String -Pattern '^snapshot (.+)$' | Select-Object -First 1
    if($m) { $snapshot=$m.Matches[0].Groups[1].Value }
}
$ownSnapshot=Test-OwnSnapshot $snapshot
Check ($ownSnapshot -and (Test-Path -LiteralPath $snapshot)) "the snapshot was saved in its own directory in Documents\Surface Evolver ($snapshot)"
$userFilesKept=$true
foreach($entry in $priorUserFiles.GetEnumerator()) {
    if(-not (Test-Path -LiteralPath $entry.Key) -or (Get-FileHash -LiteralPath $entry.Key -Algorithm SHA256).Hash -ne $entry.Value) { $userFilesKept=$false }
}
Check $userFilesKept "existing files with the old self-test names keep their bytes ($($priorUserFiles.Count) present)"
Check (-not (Get-Process -Name 'evolver-engine','evolver-gui' -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$InstallDir*" })) 'no installed GUI or engine process is left'

# ---- the installed command line -------------------------------------------
function Test-CommandLine([string]$dir) {
    $cliIn=Join-Path $Out 'cli-input.txt'
    [IO.File]::WriteAllText($cliIn,"g 5`nprint total_energy`nhelp refine`nq`nq`n",(New-Object System.Text.ASCIIEncoding))
    $cliOut=Join-Path $Out 'cli-stdout.txt'; $cliErr=Join-Path $Out 'cli-stderr.txt'
    $cli=Start-Process -FilePath "$env:WINDIR\System32\cmd.exe" -PassThru -Wait -NoNewWindow `
        -WorkingDirectory $Out -RedirectStandardInput $cliIn -RedirectStandardOutput $cliOut -RedirectStandardError $cliErr `
        -ArgumentList @('/d','/c',"`"`"$(Join-Path $dir 'evolver-cli.cmd')`" cube.fe`"")
    $text=[IO.File]::ReadAllText($cliOut)
    Check ($cli.ExitCode -eq 0) "evolver-cli cube.fe exits 0 (got $($cli.ExitCode))"
    $energy=[regex]::Matches($text,'(?m)^Enter command:\s+(\d+\.\d+(?:[eE][-+]?\d+)?)\s*$') | Select-Object -First 1
    $cliEnergy=if($energy){Get-Number $energy.Groups[1].Value}else{$null}
    Note "command-line energy after g 5: $cliEnergy; GUI: $guiEnergy"
    Check ($cliEnergy -ne $null -and $guiEnergy -ne $null -and [math]::Abs($cliEnergy-$guiEnergy) -le 1e-12*[math]::Abs($guiEnergy)) `
        'the command line finds cube.fe and gives the GUI energy after g 5 (1e-12 relative)'
    Check ($text -match 'refine' -and $text -notmatch 'EVOLVERPATH\?' -and $text -notmatch 'Cannot find help') 'the command line help reads the installed manual'
}
Save
if(-not $cliNeedsOwn) { Test-CommandLine $InstallDir; $cliChecked=$true }

# ---- uninstall ----------------------------------------------------------------
Uninstall-Package
Check ($snapshot -and (Test-Path -LiteralPath $snapshot)) "the user's saved snapshot in Documents\Surface Evolver is kept"

# ---- a second installation for the command line (FIX-303) ----------------------
if($cliNeedsOwn) {
    Note "the command line cannot run from $InstallDir, which ANSI code page $($ansi.CodePage) cannot represent"
    if($CliInstallDir -and (Test-Ansi $CliInstallDir)) {
        Install-Package $CliInstallDir 'install-cli.log'
        $second=Test-Manifest $CliInstallDir 'MANIFEST.sha256'
        Check ($second.Listed -gt 100 -and $second.Bad -eq 0) "all $($second.Listed) manifest files are installed for the command line ($($second.Bad) differ)"
        Test-CommandLine $CliInstallDir; $cliChecked=$true
        Uninstall-Package
    } else { Note 'command line NOT CHECKED: give -CliInstallDir a path the code page can represent' }
}

if($RemoveTestFiles -and $snapshot -and -not ($ownSnapshot -and (Test-OwnSnapshot $snapshot))) {
    Check $false "the snapshot path is not this run's private directory, so it was left alone ($snapshot)"
} elseif($RemoveTestFiles -and $snapshot) {
    # Only the file this run created, then its private directory if empty.
    $own=[IO.Path]::GetDirectoryName($snapshot)
    Remove-Item -LiteralPath $snapshot -ErrorAction SilentlyContinue
    foreach($folder in @($own)+@(if(-not $userWorkExisted) { $userWork })) {
        if((Test-Path -LiteralPath $folder) -and -not (Get-ChildItem -LiteralPath $folder -Force)) { Remove-Item -LiteralPath $folder -ErrorAction SilentlyContinue }
    }
    $removed=-not (Test-Path -LiteralPath $snapshot)
    Check $removed "the self-test snapshot can be removed (-RemoveTestFiles)"
    if($removed) { Note 'the self-test snapshot was removed afterwards (-RemoveTestFiles)' }
    if(Test-Path -LiteralPath $own) { Note "kept, not empty or in use: $own" }
}
$finished=$true
} catch {
    $stopped="$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
} finally {
    # This also runs after Ctrl+C. Save first, in case the cleanup is cut short.
    if(-not $finished) { Check $false "the test ran to its end: $stopped" }
    Save
    try {
        if($gui -and -not $gui.HasExited) { $gui.Kill(); $gui.WaitForExit() }
        if($script:installed) { Note "removing this run's installation in $($script:installed)"; Uninstall-Package }
    } catch { Check $false "the cleanup ran to its end: $($_.Exception.Message)" }
    $env:PATH=$callerPath
    if($null -eq $callerEvolverPath) { Remove-Item Env:\EVOLVERPATH -ErrorAction SilentlyContinue } else { $env:EVOLVERPATH=$callerEvolverPath }
    $count=@($results | Where-Object { $_ -match '^(PASS|FAIL) ' }).Count
    $verdict=if(-not $script:passed){'FAIL'}elseif($cliChecked){'PASS'}else{'PARTIAL'}
    $results.Add("RESULT $verdict $count checks$(if(-not $cliChecked){', command line not checked'})")
    Save
}
[IO.File]::ReadAllLines((Join-Path $Out 'checks.txt'),$utf8)
if($verdict -eq 'PASS') { exit 0 } else { exit 1 }
