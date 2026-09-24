# V14 regressions: every earlier native GUI route on the V14 build and the
# current engine, each into planning/gui/validation/V14-<route>, then the
# workflow route (no model, it asserts the startup prompt) and the shell route.
# By default each window is placed off the desktop (Qt's -qwindowgeometry
# 1400x900+-4000+-4000): it is shown, exposed and painted like any window, but
# does not cover the screen. -Minimized starts them minimized instead; a
# minimized window is not exposed, so the routes that assert an exposed window,
# paint labels or take keyboard focus fail those checks.
# Usage (PowerShell, repository root):
#   planning/gui/validation/V14-native/regressions.ps1 [build directory] [-Minimized] [-Routes a,b]
param([string]$Build='build-v14-gui',[switch]$Minimized,[string[]]$Routes)
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
$gui="$Build/gui/bin/evolver-gui.exe"
$style=if($Minimized){'Minimized'}else{'Normal'}
$place=if($Minimized){@()}else{@('-qwindowgeometry','1400x900+-4000+-4000')}
$suffix=if($Minimized){'-minimized'}else{''}
if(-not $Routes) {
    $Routes='bridge','state','geometry','viewport','actions','selection','evolution','mesh','model','analysis','display',
            'source','files','checkpoints','authoring','expressions','constraints','quantities','models','periodic',
            'simplex','programs','control','procedures','roundtrip','integration','workflow','shell'
}
foreach($route in $Routes) {
    $dir="planning/gui/validation/V14-$route$suffix"
    if($route -eq 'workflow') {
        $p=Start-Process -Wait -PassThru -WindowStyle $style -FilePath $gui -ArgumentList ($place+@('--engine',"$PWD\bin\evolver-engine.exe",'--directory','.','--verify-workflow',$dir))
    } elseif($route -eq 'shell') {
        $p=Start-Process -Wait -PassThru -WindowStyle $style -FilePath $gui -ArgumentList ($place+@('--verify',$dir))
    } else {
        $p=Start-Process -Wait -PassThru -WindowStyle $style -FilePath $gui -ArgumentList ($place+@('--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.',"--verify-$route",$dir))
    }
    $file=Get-ChildItem $dir -Filter 'checks.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
    $summary=if($file){(Get-Content $file.FullName | Select-String -Pattern '^(checks|RESULT)') -join ' '}else{''}
    $fails=if($file){(Get-Content $file.FullName | Select-String -Pattern '^FAIL').Count}else{'?'}
    "$route exit $($p.ExitCode) fails $fails $summary"
}
