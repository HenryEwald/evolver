# Snapshot of the user data a GUI verification run must not touch
# (architecture review R1 step 3). Prints one sorted line per registry value
# or file: its location, size or value hash, and write time. Take one before
# and one after a run and compare them:
#   $a = planning/gui/validation/user-data-snapshot.ps1
#   ... run routes ...
#   $b = planning/gui/validation/user-data-snapshot.ps1
#   Compare-Object $a $b
# Covers the GUI's registry keys, its standard application data, discovery
# and temporary folders, the Documents working folder and the repository fix
# ledger that defaultFixLedgerPath finds from a development build. Other
# programs or sessions writing these places at the same time also show up.
$ErrorActionPreference='SilentlyContinue'
$root=(Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) '../../..')).Path
$lines=[Collections.Generic.List[string]]::new()
function Hash([byte[]]$bytes){
    $sha=[Security.Cryptography.SHA256]::Create()
    ([BitConverter]::ToString($sha.ComputeHash($bytes)) -replace '-','').Substring(0,16)
}
foreach($key in 'HKCU:\Software\SurfaceEvolver','HKCU:\Software\Unknown Organization','HKCU:\Software\evolver-gui'){
    if(-not (Test-Path $key)){ $lines.Add("registry $key absent"); continue }
    foreach($k in @(Get-Item $key)+@(Get-ChildItem -Recurse $key)){
        foreach($name in $k.GetValueNames()){
            $value=[string]$k.GetValue($name)
            $lines.Add("registry $($k.Name)\$name $(Hash ([Text.Encoding]::UTF8.GetBytes($value)))")
        }
    }
}
$folders=@(
    "$env:LOCALAPPDATA\SurfaceEvolver","$env:LOCALAPPDATA\evolver-gui","$env:APPDATA\SurfaceEvolver",
    "$env:APPDATA\evolver-gui","$env:LOCALAPPDATA\Unknown Organization","$env:APPDATA\Unknown Organization",
    "$env:TEMP\evolver-refs","$([Environment]::GetFolderPath('MyDocuments'))\Surface Evolver")
foreach($folder in $folders){
    if(-not (Test-Path -LiteralPath $folder)){ $lines.Add("folder $folder absent"); continue }
    foreach($f in Get-ChildItem -LiteralPath $folder -Recurse -File -Force){
        $lines.Add("file $($f.FullName) $($f.Length) $($f.LastWriteTimeUtc.ToString('o'))")
    }
}
$ledger=Join-Path $root 'planning/gui/fix-ledger.md'
$lines.Add("file $ledger $(Hash ([IO.File]::ReadAllBytes($ledger)))")
$lines | Sort-Object
