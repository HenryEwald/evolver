# Phase 23: stage the Windows package and build its installer.
#
# Collects the GUI (with its Qt and MinGW runtime through windeployqt), the
# engine and command-line program, the samples, the manual and the license
# notices into <Out>\stage, writes MANIFEST.sha256 for every staged file, then
# writes <Out>\SurfaceEvolver-<version>-win64-update.evup for the updater,
# builds <Out>\SurfaceEvolver-<version>-win64-setup.exe with Inno Setup and
# records the toolchain, inputs and hashes in <Out>\build.txt.
#
# Pinned toolchain (D-139): Qt 6.8.3 with MinGW-w64 GCC 13.1.0 for the GUI,
# TDM-GCC 10.3.0 for the engine and CLI (build-native), Inno Setup 6.7.3.
# Run from the repository root in Windows PowerShell after building:
#   cmake --build build-native --parallel 8
#   cmake --build build-21-gui --parallel 8
#   packaging\windows\stage.ps1
# D-259 Task 13: when the GUI build holds evolver-cadimport.exe (configured
# with EVOLVER_WITH_OCCT), it is staged with its OCCT DLLs and licence
# notices into <Out>\stage-cad, the installer's optional component "CAD
# import (STEP and IGES)". -NoCad leaves it out.
param(
    [string]$GuiBuild='build-21-gui',
    [string]$EngineBuild='build-native',
    [string]$Out='build-package',
    [string]$Version,
    [string]$Qt='C:\Qt\6.8.3\mingw_64',
    [string]$MinGW='C:\Qt\Tools\mingw1310_64',
    [string]$Iscc="$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    [string]$Occt='C:\occt\7.8.1-mingw1310',
    [switch]$NoCad
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
# FIX-443: the finally block below gives the caller's folder and PATH back.
$callerPath=$env:PATH; $callerFolder=Get-Location
try {
Set-Location -LiteralPath $repo
$utf8=New-Object System.Text.UTF8Encoding($false)

function Need($path,$what) { if(-not (Test-Path -LiteralPath $path)) { throw "$what not found: $path" } }
$release=[IO.File]::ReadAllText((Join-Path $repo 'VERSION')).Trim()
if($release -cnotmatch '\A([0-9]+)\.([0-9]+)[a-z]?\z') {
    throw 'VERSION must contain a release such as 2.70a'
}
$fileVersion="$($Matches[1]).$($Matches[2]).0.0"
if($Version -and $Version -cne $release) { throw "Installer version must match VERSION ($release)" }
$Version=$release
$gui=Join-Path $repo "$GuiBuild\gui\bin\evolver-gui.exe"
$mcp=Join-Path $repo "$GuiBuild\gui\bin\evolver-mcp.exe"
$engine=Join-Path $repo "$EngineBuild\bin\evolver-engine.exe"
$cli=Join-Path $repo "$EngineBuild\bin\evolver.exe"
$deploy=Join-Path $Qt 'bin\windeployqt.exe'
Need $gui 'GUI'; Need $engine 'engine'; Need $cli 'command-line program'
Need $mcp 'MCP server (build with EVOLVER_BUILD_MCP=ON)'
$objdump=Join-Path $MinGW 'bin\objdump.exe'
Need $objdump 'objdump'
Need $deploy 'windeployqt'; Need $Iscc 'Inno Setup compiler'
# The compiler for the record. The cache type depends on how CMake got the
# value: FILEPATH, STRING, or UNINITIALIZED for one given without a type.
$cache=Join-Path $repo "$EngineBuild\CMakeCache.txt"
Need $cache 'engine CMakeCache.txt'
$engineCompiler=@(Select-String -LiteralPath $cache -Pattern '^CMAKE_C_COMPILER:[A-Z]+=(.+)$' | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() })[0]
if(-not $engineCompiler) { throw "no CMAKE_C_COMPILER in $cache" }
# ISCC.exe carries no version resource; evolver.iss enforces the pin with
# ISPP's Ver, and the installed version is read back here for the record.
$isccVersion=$null
foreach($key in 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1',
                'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1',
                'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1') {
    if(-not $isccVersion) { $isccVersion=(Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).DisplayVersion }
}
if(-not $isccVersion) { $isccVersion='unknown (pinned by evolver.iss)' }

$outDir=Join-Path $repo $Out
$stage=Join-Path $outDir 'stage'
$cadStage=Join-Path $outDir 'stage-cad'
# Review R0: remove only a stage this script created. <Out>\stage-owner.txt
# holds one line per stage directory: its identity, a tab and its path.
# FIX-305: the identity (volume, file ID and creation time) belongs to that
# one directory, so a later directory with the same name is refused, as are
# links, junctions and the older records that held only paths.
$owner=Join-Path $outDir 'stage-owner.txt'
Add-Type -Namespace Packaging -Name Folder -MemberDefinition @'
[StructLayout(LayoutKind.Sequential, Pack=4)] struct Info {
    public uint Attributes; public long Created, Accessed, Written;
    public uint Volume, SizeHigh, SizeLow, Links, IndexHigh, IndexLow; }
[DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string name, uint access, uint share,
    IntPtr security, uint disposition, uint flags, IntPtr template);
[DllImport("kernel32.dll", SetLastError=true)]
static extern bool GetFileInformationByHandle(Microsoft.Win32.SafeHandles.SafeFileHandle handle, out Info info);
public static string Identity(string path) {
    // Share everything; open existing; backup semantics (directories) and the link itself.
    using(var handle=CreateFileW(path, 0, 7, IntPtr.Zero, 3, 0x02200000, IntPtr.Zero)) {
        Info info;
        if(handle.IsInvalid || !GetFileInformationByHandle(handle, out info)) throw new System.ComponentModel.Win32Exception();
        return String.Format("{0:x8}-{1:x8}{2:x8}-{3:x16}", info.Volume, info.IndexHigh, info.IndexLow, info.Created);
    }
}
'@
function Get-StageRecord($path) { "$([Packaging.Folder]::Identity($path))`t$path" }
# The records without any for this path, which a removal or a new stage ends.
function Set-StageRecords($path,[string[]]$new=@()) {
    $kept=@(if(Test-Path -LiteralPath $owner) { [IO.File]::ReadAllLines($owner,$utf8) | Where-Object { $_ -and ($_ -split "`t")[-1] -ne $path } })
    [IO.File]::WriteAllLines($owner,[string[]]($kept+$new),$utf8)
}
function Assert-OwnedStage($path) {
    if(-not (Test-Path -LiteralPath $path)) { return }
    $item=Get-Item -LiteralPath $path -Force
    $owned=(Test-Path -LiteralPath $owner) -and ([IO.File]::ReadAllLines($owner,$utf8) -contains (Get-StageRecord $path))
    if(($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or -not $owned) {
        throw "$path is not the directory stage.ps1 made (no matching record in $owner) or is a link: choose a new -Out"
    }
    $links=@(Get-ChildItem -LiteralPath $path -Recurse -Force | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
    if($links) { throw "$path holds a link or junction ($($links[0].FullName)): choose a new -Out" }
}
function Clear-OwnedStage($path) {
    Assert-OwnedStage $path
    if(Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
    Set-StageRecords $path
}
function New-OwnedStage($path) {
    New-Item -ItemType Directory -Path $path | Out-Null
    Set-StageRecords $path @(Get-StageRecord $path)
}
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
# Refuse either directory before removing anything.
Assert-OwnedStage $stage
Assert-OwnedStage $cadStage
Clear-OwnedStage $stage
Clear-OwnedStage $cadStage
New-OwnedStage $stage

# The GUI and its Qt/MinGW runtime. windeployqt finds the compiler runtime
# through the MinGW bin directory on PATH. Desktop OpenGL is required
# (main.cpp), so the software OpenGL and D3D compiler are not deployed. The
# engine socket is loopback; only the optional console AI help (D-221) uses
# HTTPS, through the Windows Schannel TLS plugin.
Copy-Item -LiteralPath $gui,$mcp -Destination $stage
$env:PATH="$MinGW\bin;$Qt\bin;$env:PATH"
& $deploy --release --no-translations --no-opengl-sw --no-system-d3d-compiler `
    --verbose 0 (Join-Path $stage 'evolver-gui.exe')
if($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }
# windeployqt 6.8.3 deploys these for Qt6Network whatever --skip-plugin-types
# and --exclude-plugins say. Network reachability is never used, and the
# certificate-only TLS backend cannot make an HTTPS connection; Schannel stays.
foreach($unused in 'networkinformation','tls\qcertonlybackend.dll') {
    Remove-Item -LiteralPath (Join-Path $stage $unused) -Recurse -Force -ErrorAction SilentlyContinue
}
Need (Join-Path $stage 'tls\qschannelbackend.dll') 'staged Schannel TLS plugin (console AI help)'

# The GUI draws its Lucide icons through Qt6Svg (theme.cpp): the module and
# its icon-engine and image-format plugins must be staged.
foreach($svg in 'Qt6Svg.dll','iconengines\qsvgicon.dll','imageformats\qsvg.dll') {
    Need (Join-Path $stage $svg) "staged $svg"
}

# The engine and the command-line program, with its EVOLVERPATH wrapper.
Copy-Item -LiteralPath $engine,$cli -Destination $stage
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'evolver-cli.cmd') -Destination $stage

# Samples and manual, without the repository's agent instructions.
Copy-Item -LiteralPath (Join-Path $repo 'gui\user-guide.html') -Destination $stage
Copy-Item -LiteralPath (Join-Path $repo 'gui\user-guide-images') -Destination $stage -Recurse
foreach($dir in 'fe','doc') {
    $target=Join-Path $stage $dir
    New-Item -ItemType Directory -Force -Path $target | Out-Null
    Get-ChildItem -LiteralPath (Join-Path $repo $dir) -File |
        Where-Object { $_.Name -ne 'AGENTS.md' } |
        Copy-Item -Destination $target
}
Copy-Item -LiteralPath (Join-Path $repo 'doc\agent') -Destination (Join-Path $stage 'doc') -Recurse

# License notices.
$licenses=Join-Path $stage 'licenses'
New-Item -ItemType Directory -Force -Path $licenses | Out-Null
$notices=@{
    'NOTICES.txt'=(Join-Path $PSScriptRoot 'NOTICES.txt')
    'LGPL-3.0.txt'="$MinGW\licenses\gcc\COPYING3.LIB"
    'GPL-3.0.txt'="$MinGW\licenses\gcc\COPYING3"
    'GCC-RUNTIME-EXCEPTION.txt'="$MinGW\licenses\gcc\COPYING.RUNTIME"
    'MinGW-w64-runtime.txt'="$MinGW\licenses\mingw-w64\COPYING.MinGW-w64-runtime.txt"
    'winpthreads.txt'="$MinGW\licenses\winpthreads\COPYING"
    'QScintilla-LICENSE.txt'=(Join-Path $repo 'gui\third_party\qscintilla\LICENSE')
    'cJSON-LICENSE.txt'=(Join-Path $repo 'gui\protocol\vendor\LICENSE')
    'Lucide-LICENSE.txt'=(Join-Path $repo 'gui\resources\icons\lucide\LICENSE')
    'earcut-LICENSE.txt'=(Join-Path $repo 'gui\fluid\vendor\LICENSE-earcut')
}
foreach($name in $notices.Keys) {
    Need $notices[$name] "license $name"
    Copy-Item -LiteralPath $notices[$name] -Destination (Join-Path $licenses $name)
}

# FIX-306: the DLL names a binary imports. Every Windows binary imports some,
# so a scan that fails or names none is an error, not an empty list.
function Get-Imports($binary) {
    # Under Stop, Windows PowerShell turns redirected native stderr into an exception.
    $ErrorActionPreference='Continue'
    $global:LASTEXITCODE=-1
    $text=@(& $objdump -p $binary 2>&1 | ForEach-Object { "$_" })
    $code=$LASTEXITCODE
    $dlls=@($text | Select-String 'DLL Name: (.+)$' | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() })
    if($code -ne 0 -or $dlls.Count -eq 0) {
        $said=@($text | Where-Object { $_.Trim() } | Select-Object -Last 5) -join '; '
        throw "import scan failed for ${binary}: objdump exit $code, $($dlls.Count) DLL names: $said"
    }
    $dlls
}

# Every staged file must be found here: nothing may come from PATH at run time.
foreach($exe in 'evolver-gui.exe','evolver-mcp.exe','evolver-engine.exe','evolver.exe') {
    $dlls=Get-Imports (Join-Path $stage $exe)
    foreach($dll in $dlls) {
        $system=Test-Path -LiteralPath (Join-Path "$env:WINDIR\System32" $dll)
        if(-not $system -and -not (Test-Path -LiteralPath (Join-Path $stage $dll))) {
            throw "$exe imports $dll, which is neither staged nor a Windows system DLL"
        }
    }
}

# Manifest of every staged file.
$lines=Get-ChildItem -LiteralPath $stage -Recurse -File | Sort-Object FullName | ForEach-Object {
    $rel=$_.FullName.Substring($stage.Length+1)
    '{0}  {1}' -f (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash.ToLower(),$rel
}
[IO.File]::WriteAllLines((Join-Path $stage 'MANIFEST.sha256'),[string[]]$lines,$utf8)

# The optional CAD import component: the helper, the OCCT DLLs it loads
# (followed through their imports; Qt and MinGW come from the main stage)
# and the OCCT licence notices, with their own manifest.
$cadHelper=Join-Path $repo "$GuiBuild\gui\bin\evolver-cadimport.exe"
$withCad=(-not $NoCad) -and (Test-Path -LiteralPath $cadHelper)
if($withCad) {
    $occtBin=Join-Path $Occt 'win64\gcc\bin'
    Need $occtBin 'OCCT 7.8.1 DLL directory'
    New-OwnedStage $cadStage
    New-Item -ItemType Directory -Force -Path (Join-Path $cadStage 'licenses') | Out-Null
    Copy-Item -LiteralPath $cadHelper -Destination $cadStage
    $pending=New-Object System.Collections.Queue
    $pending.Enqueue((Join-Path $cadStage 'evolver-cadimport.exe'))
    $scanned=@{}
    while($pending.Count -gt 0) {
        $binary=$pending.Dequeue()
        if($scanned[$binary]) { continue }
        $scanned[$binary]=$true
        foreach($dll in (Get-Imports $binary)) {
            $source=Join-Path $occtBin $dll
            $target=Join-Path $cadStage $dll
            $main=Join-Path $stage $dll
            $fromOcct=Test-Path -LiteralPath $source
            if(Test-Path -LiteralPath $main) {
                # FIX-307: both components install into one directory, so the
                # main stage's copy serves both, if OCCT has no other one.
                if($fromOcct) {
                    if((Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash -ne (Get-FileHash -Algorithm SHA256 -LiteralPath $main).Hash) {
                        throw "$binary imports $dll, and the copy in $occtBin differs from the one in the main stage: both would install to the same path"
                    }
                    $pending.Enqueue($main)
                }
            } elseif($fromOcct) {
                if(-not (Test-Path -LiteralPath $target)) { Copy-Item -LiteralPath $source -Destination $target }
                $pending.Enqueue($target)
            } elseif(-not (Test-Path -LiteralPath $target) -and
                     -not (Test-Path -LiteralPath (Join-Path "$env:WINDIR\System32" $dll))) {
                throw "$binary imports $dll, which is neither OCCT, staged nor a Windows system DLL"
            }
        }
    }
    foreach($notice in 'LICENSE_LGPL_21.txt','OCCT_LGPL_EXCEPTION.txt') {
        Need (Join-Path $Occt $notice) "OCCT $notice"
        Copy-Item -LiteralPath (Join-Path $Occt $notice) -Destination (Join-Path $cadStage 'licenses')
    }
    $cadLines=Get-ChildItem -LiteralPath $cadStage -Recurse -File | Sort-Object FullName | ForEach-Object {
        $rel=$_.FullName.Substring($cadStage.Length+1)
        '{0}  {1}' -f (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash.ToLower(),$rel
    }
    # FIX-307: no path may be in both components.
    $mainPaths=@($lines | ForEach-Object { ($_ -split '  ',2)[1] })
    $shared=@($cadLines | ForEach-Object { ($_ -split '  ',2)[1] } | Where-Object { $mainPaths -contains $_ })
    if($shared) { throw "both components hold $($shared -join ', ')" }
    [IO.File]::WriteAllLines((Join-Path $cadStage 'MANIFEST-cad.sha256'),[string[]]$cadLines,$utf8)
}

# D-314: the package that the desktop's own updater downloads. The staged
# program writes it, so its format and version are those of this release.
$package=Join-Path $outDir "SurfaceEvolver-$Version-win64-update.evup"
Remove-Item -LiteralPath $package -Force -ErrorAction SilentlyContinue
$packArguments="--pack-update `"$stage`" `"$package`""
if($withCad) { $packArguments+=" --cad `"$cadStage`"" }
$packing=Start-Process -FilePath (Join-Path $stage 'evolver-gui.exe') -ArgumentList $packArguments -PassThru -WindowStyle Hidden
$null=$packing.Handle
if(-not $packing.WaitForExit(600000)) { $packing.Kill(); throw 'the update package was not finished in 10 minutes' }
if($packing.ExitCode -ne 0) { throw "packing the update failed ($($packing.ExitCode))" }
Need $package 'update package'

# The installer.
$cadDefine=if($withCad){"/DCadStage=$cadStage"}else{'/DNoCadStage'}
$defines=@("/DStage=$stage",$cadDefine,"/DOutputDir=$outDir","/DAppVersion=$Version","/DAppFileVersion=$fileVersion")
& $Iscc /Q @defines (Join-Path $PSScriptRoot 'evolver.iss')
if($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)" }
$installer=Join-Path $outDir "SurfaceEvolver-$Version-win64-setup.exe"
Need $installer 'installer'
$properties=(Get-Item -LiteralPath $installer).VersionInfo
# Inno Setup pads the product version resource with spaces.
$installerProductVersion=$properties.ProductVersion.TrimEnd()
$installerFileVersion="$($properties.FileMajorPart).$($properties.FileMinorPart).$($properties.FileBuildPart).$($properties.FilePrivatePart)"
if($installerProductVersion -cne $Version -or $installerFileVersion -cne $fileVersion) {
    throw "Installer version properties mismatch: product $installerProductVersion, file $installerFileVersion"
}

$commit=(git rev-parse HEAD).Trim()
$dirty=if((git status --porcelain) ){'yes (uncommitted changes)'}else{'no'}
$size=(Get-ChildItem -LiteralPath $stage -Recurse -File | Measure-Object Length -Sum).Sum
$report=@(
    "Surface Evolver Windows package"
    "built $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz') on $env:COMPUTERNAME"
    "commit $commit, working tree modified: $dirty"
    "installer $installer"
    "installer bytes $((Get-Item -LiteralPath $installer).Length)"
    "installer product version $installerProductVersion, numeric file version $installerFileVersion"
    "installer sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $installer).Hash.ToLower())"
    "update package $package"
    "update package bytes $((Get-Item -LiteralPath $package).Length)"
    "update package sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $package).Hash.ToLower())"
    "staged files $($lines.Count), staged bytes $size"
    "toolchain: Qt 6.8.3 ($Qt), MinGW-w64 $((& "$MinGW\bin\gcc.exe" --version)[0])"
    "engine/CLI compiler: $engineCompiler"
    "Inno Setup $isccVersion ($Iscc)"
    "gui sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $gui).Hash.ToLower())"
    "engine sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $engine).Hash.ToLower())"
    "cli sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $cli).Hash.ToLower())"
    $(if($withCad){"CAD import component: $($cadLines.Count) files from $Occt, helper sha256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $cadHelper).Hash.ToLower())"}else{'CAD import component: not staged'})
)
[IO.File]::WriteAllLines((Join-Path $outDir 'build.txt'),[string[]]$report,$utf8)
$report
} finally {
    $env:PATH=$callerPath
    Set-Location -LiteralPath $callerFolder.Path
}
