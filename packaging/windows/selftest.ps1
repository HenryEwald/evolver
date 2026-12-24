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
# The result is labeled CLEAN-MACHINE GATE only when no compiler, CMake, Qt,
# WSL distribution or EVOLVERPATH is present; otherwise it is a
# DEVELOPER-MACHINE PRE-CHECK and does not count as the phase-23 gate.
param(
    [Parameter(Mandatory=$true)][string]$Installer,
    [string]$InstallDir,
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
$Installer=(Resolve-Path -LiteralPath $Installer).Path
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out=(Resolve-Path -LiteralPath $Out).Path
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

$results=New-Object System.Collections.Generic.List[string]
$script:passed=$true
function Check([bool]$ok,[string]$name) {
    $results.Add(($(if($ok){'PASS '}else{'FAIL '})+$name)); if(-not $ok) { $script:passed=$false }
}
function Note([string]$text) { $results.Add("NOTE $text") }
function Save() { [IO.File]::WriteAllLines((Join-Path $Out 'checks.txt'),[string[]]$results,$utf8) }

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
    "developer tools on PATH: $(if($tools.Count){($tools.GetEnumerator()|ForEach-Object{"$($_.Key)=$($_.Value)"}) -join '; '}else{'none'})"
    "Qt directories: $(if($qtDirs){$qtDirs -join '; '}else{'none'})"
    "WSL distributions: $($wslDistros.Count)"
    "EVOLVERPATH: $(if($evolverPath){$evolverPath -join ' | '}else{'not set'})"
)
[IO.File]::WriteAllLines((Join-Path $Out 'environment.txt'),[string[]]$environment,$utf8)
$results.Add($(if($clean){'CLEAN-MACHINE GATE'}else{'DEVELOPER-MACHINE PRE-CHECK (not the phase-23 gate)'}))
foreach($line in $environment) { Note $line }
if(Test-Path -LiteralPath $uninstallKey) {
    Check $false 'no per-user Surface Evolver install is present before the test'; Save; exit 1
}

# Everything below runs without EVOLVERPATH and with only Windows on PATH.
Remove-Item Env:\EVOLVERPATH -ErrorAction SilentlyContinue
$env:PATH="$env:WINDIR\System32;$env:WINDIR;$env:WINDIR\System32\Wbem;$env:WINDIR\System32\WindowsPowerShell\v1.0"

# ---- install ------------------------------------------------------------------
$installLog=Join-Path $Out 'install.log'
$p=Start-Process -FilePath $Installer -PassThru -Wait -ArgumentList @(
    @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CURRENTUSER',"/DIR=`"$InstallDir`"","/LOG=`"$installLog`"")+
    $(switch($Cad){ 'cad' { @('/COMPONENTS="main,cad"') } 'nocad' { @('/COMPONENTS="main"') } default { @() } }))
Check ($p.ExitCode -eq 0) "silent per-user install exits 0 (got $($p.ExitCode))"
$kind=@(); if($InstallDir -match ' ') { $kind+='spaces' }; if($InstallDir -match '[^\x00-\x7F]') { $kind+='non-ASCII characters' }
Check (Test-Path -LiteralPath (Join-Path $InstallDir 'evolver-gui.exe')) "the GUI is installed in a directory with $(if($kind){$kind -join ' and '}else{'a plain name'})"
$manifest=Join-Path $InstallDir 'MANIFEST.sha256'
$bad=0; $listed=0
if(Test-Path -LiteralPath $manifest) {
    foreach($line in [IO.File]::ReadAllLines($manifest,$utf8)) {
        $hash,$rel=$line -split '  ',2; $listed++
        $file=Join-Path $InstallDir $rel
        if(-not (Test-Path -LiteralPath $file) -or (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash.ToLower() -ne $hash) { $bad++ }
    }
}
Check ($listed -gt 100 -and $bad -eq 0) "all $listed manifest files are installed with their recorded SHA-256 ($bad differ)"
# Review R0: the optional CAD component has its own manifest (stage.ps1).
$cadManifest=Join-Path $InstallDir 'MANIFEST-cad.sha256'
$cadInstalled=Test-Path -LiteralPath $cadManifest
Note "CAD import component requested: $Cad; installed: $cadInstalled"
if($Cad -eq 'cad') { Check $cadInstalled 'the requested CAD import component is installed with MANIFEST-cad.sha256' }
if($Cad -eq 'nocad') {
    Check (-not $cadInstalled -and -not (Test-Path -LiteralPath (Join-Path $InstallDir 'evolver-cadimport.exe'))) 'without the CAD component neither its manifest nor its helper is installed'
}
if($cadInstalled) {
    $cadBad=0; $cadListed=0
    foreach($line in [IO.File]::ReadAllLines($cadManifest,$utf8)) {
        $hash,$rel=$line -split '  ',2; $cadListed++
        $file=Join-Path $InstallDir $rel
        if(-not (Test-Path -LiteralPath $file) -or (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash.ToLower() -ne $hash) { $cadBad++ }
    }
    Check ($cadListed -gt 0 -and $cadBad -eq 0) "all $cadListed CAD manifest files are installed with their recorded SHA-256 ($cadBad differ)"
}
Check (Test-Path -LiteralPath $uninstallKey) 'the uninstall entry is registered for the current user'
Check (Test-Path -LiteralPath (Join-Path $startMenu 'Surface Evolver.lnk')) 'the Start menu shortcut exists'

$classes='HKCU:\Software\Classes'
$associations=@{ '.fe'='SurfaceEvolver.Datafile'; '.dmp'='SurfaceEvolver.Snapshot' }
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
$guiEnergy=$null
if(Test-Path -LiteralPath $guiChecks) {
    $m=Select-String -LiteralPath $guiChecks -Pattern '^energy after g 5 (.+)$' | Select-Object -First 1
    if($m) { $guiEnergy=[double]::Parse($m.Matches[0].Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture) }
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
# evolver.exe is the legacy CLI: it reads EVOLVERPATH and file names in the
# ANSI code page, so an install path outside that code page cannot work.
$ansi=[Text.Encoding]::Default
if($ansi.GetString($ansi.GetBytes($InstallDir)) -ne $InstallDir) {
    Note "command line not run: the install path is not representable in ANSI code page $($ansi.CodePage) (known CLI limitation)"
} else {
    $cliIn=Join-Path $Out 'cli-input.txt'
    [IO.File]::WriteAllText($cliIn,"g 5`nprint total_energy`nhelp refine`nq`nq`n",(New-Object System.Text.ASCIIEncoding))
    $cliOut=Join-Path $Out 'cli-stdout.txt'; $cliErr=Join-Path $Out 'cli-stderr.txt'
    $cli=Start-Process -FilePath "$env:WINDIR\System32\cmd.exe" -PassThru -Wait -NoNewWindow `
        -WorkingDirectory $Out -RedirectStandardInput $cliIn -RedirectStandardOutput $cliOut -RedirectStandardError $cliErr `
        -ArgumentList @('/d','/c',"`"`"$(Join-Path $InstallDir 'evolver-cli.cmd')`" cube.fe`"")
    $text=[IO.File]::ReadAllText($cliOut)
    Check ($cli.ExitCode -eq 0) "evolver-cli cube.fe exits 0 (got $($cli.ExitCode))"
    $energy=[regex]::Matches($text,'(?m)^Enter command:\s+(\d+\.\d+(?:[eE][-+]?\d+)?)\s*$') | Select-Object -First 1
    $cliEnergy=if($energy){[double]::Parse($energy.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)}else{$null}
    Note "command-line energy after g 5: $cliEnergy; GUI: $guiEnergy"
    Check ($cliEnergy -ne $null -and $guiEnergy -ne $null -and [math]::Abs($cliEnergy-$guiEnergy) -le 1e-12*[math]::Abs($guiEnergy)) `
        'the command line finds cube.fe and gives the GUI energy after g 5 (1e-12 relative)'
    Check ($text -match 'refine' -and $text -notmatch 'EVOLVERPATH\?' -and $text -notmatch 'Cannot find help') 'the command line help reads the installed manual'
}

# ---- uninstall ----------------------------------------------------------------
$uninstaller=Join-Path $InstallDir 'unins000.exe'
if(Test-Path -LiteralPath $uninstaller) {
    $u=Start-Process -FilePath $uninstaller -PassThru -Wait -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
    Check ($u.ExitCode -eq 0) "silent uninstall exits 0 (got $($u.ExitCode))"
    # The uninstaller finishes from a temporary copy of itself.
    $deadline=(Get-Date).AddSeconds(120)
    while(((Test-Path -LiteralPath $InstallDir) -or (Test-Path -LiteralPath $uninstallKey)) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
} else { Check $false 'the uninstaller is installed' }
Check (-not (Test-Path -LiteralPath $InstallDir)) 'the install directory is removed'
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
Check ($snapshot -and (Test-Path -LiteralPath $snapshot)) "the user's saved snapshot in Documents\Surface Evolver is kept"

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
$count=($results | Where-Object { $_ -match '^(PASS|FAIL) ' }).Count
$results.Add("RESULT $(if($script:passed){'PASS'}else{'FAIL'}) $count checks")
Save
$results
if($script:passed) { exit 0 } else { exit 1 }
