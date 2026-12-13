# Minimal minidump reader for GUI crash triage (architecture review R2).
# This host has no cdb or WinDbg; gdb cannot read minidumps. The script reads
# the exception stream, the module list and the faulting thread's stack, and
# lists stack words that point into a loaded module: a crude, unverified
# backtrace (any stale pointer on the stack also appears). With -Exe, words
# inside that module are matched to the nearest preceding symbol from nm.
#
# Windows Error Reporting writes dumps of crashed processes to
# %LOCALAPPDATA%\CrashDumps\<exe>.<pid>.dmp on this host.
#
# Usage: planning/gui/validation/minidump-triage.ps1 -Dump file.dmp [-Exe build-r/gui/bin/evolver-gui.exe] [-Words 400]
param([Parameter(Mandatory)][string]$Dump,[string]$Exe,[int]$Words=400)
$ErrorActionPreference='Stop'
$b=[IO.File]::ReadAllBytes((Resolve-Path $Dump).Path)
function U32($o){ [BitConverter]::ToUInt32($b,[int]$o) }
function U64($o){ [BitConverter]::ToUInt64($b,[int]$o) }
if([Text.Encoding]::ASCII.GetString($b,0,4) -ne 'MDMP'){ throw 'not a minidump' }
$streams=U32 8; $dir=U32 12
$at=@{}
for($i=0;$i -lt $streams;$i++){ $e=$dir+12*$i; $at[[int](U32 $e)]=@{Size=(U32 ($e+4));Rva=(U32 ($e+8))} }
function Name($rva){ $len=U32 $rva; [Text.Encoding]::Unicode.GetString($b,[int]$rva+4,[int]$len) }

$modules=@()
if($at[4]){
    $n=U32 $at[4].Rva
    for($i=0;$i -lt $n;$i++){
        $m=$at[4].Rva+4+108*$i
        $modules+=[pscustomobject]@{ Base=(U64 $m); Size=(U32 ($m+8)); Name=(Split-Path -Leaf (Name (U32 ($m+20)))) }
    }
}
function ModuleOf([uint64]$a){ $modules | Where-Object { $a -ge $_.Base -and $a -lt $_.Base+[uint64]$_.Size } | Select-Object -First 1 }

$symbols=$null
if($Exe){
    $exeName=Split-Path -Leaf $Exe
    $nm='C:\Qt\Tools\mingw1310_64\bin\nm.exe'
    # Image base from the PE optional header, to convert addresses to RVAs.
    $pe=[IO.File]::ReadAllBytes((Resolve-Path $Exe).Path)
    $peOff=[BitConverter]::ToInt32($pe,0x3c); $imageBase=[BitConverter]::ToUInt64($pe,$peOff+24+24)
    $symbols=& $nm -C --defined-only $Exe 2>$null | ForEach-Object {
        if($_ -match '^([0-9a-f]{16}) [tT] (.+)$'){ [pscustomobject]@{ Rva=([Convert]::ToUInt64($Matches[1],16)-$imageBase); Name=$Matches[2] } }
    } | Sort-Object Rva
    $rvas=[uint64[]]@($symbols | ForEach-Object { $_.Rva })
}
function Symbol($mod,[uint64]$a){
    if(-not $symbols -or $mod.Name -ne $exeName){ return '' }
    $rva=$a-$mod.Base
    $i=[Array]::BinarySearch($rvas,$rva); if($i -lt 0){ $i=(-bnot $i)-1 }
    if($i -lt 0){ return '' }
    ' '+$symbols[$i].Name+'+0x'+('{0:x}' -f ($rva-$symbols[$i].Rva))
}

if(-not $at[6]){ 'no exception stream'; exit 1 }
$x=$at[6].Rva; $thread=U32 $x; $code=U32 ($x+8); $addr=U64 ($x+24); $np=U32 ($x+32)
$params=@(0..([Math]::Min($np,15)-1) | Where-Object { $np -gt 0 } | ForEach-Object { '0x{0:x}' -f (U64 ($x+40+8*$_)) })
$mod=ModuleOf $addr
'dump        {0}' -f (Resolve-Path $Dump).Path
'exception   0x{0:X8} at 0x{1:x} ({2}){3}' -f $code,$addr,$(if($mod){"$($mod.Name)+0x$('{0:x}' -f ($addr-$mod.Base))"}else{'no module'}),$(if($mod){Symbol $mod $addr})
'parameters  {0}' -f ($params -join ' ')
'thread      {0}' -f $thread
if($at[3]){
    $n=U32 $at[3].Rva
    for($i=0;$i -lt $n;$i++){
        $t=$at[3].Rva+4+48*$i
        if((U32 $t) -ne $thread){ continue }
        $start=U64 ($t+24); $size=U32 ($t+32); $rva=U32 ($t+36)
        'stack       0x{0:x}, {1} bytes; module words, innermost first:' -f $start,$size
        $shown=0
        for($o=0; $o+8 -le $size -and $shown -lt $Words; $o+=8){
            $v=U64 ($rva+$o); $m=ModuleOf $v
            if($m -and $m.Name -notmatch '^(ntdll|KERNELBASE|kernel32)\.dll$' -or ($m -and $shown -lt 12)){
                '  +0x{0:x4} {1}+0x{2:x}{3}' -f $o,$m.Name,($v-$m.Base),(Symbol $m $v); $shown++
            }
        }
    }
}
