# Parse the same aggregate initializers compiled into the desktop application.
param([string]$Table="$PSScriptRoot/../../../gui/verificationroutes.inc")
$ErrorActionPreference='Stop'
$routes=@{}
foreach($line in Get-Content -LiteralPath $Table){
    if($line -match '^\s*(//|$)'){ continue }
    if($line -cnotmatch '^\s*\{"([a-z0-9-]+)",\s*(verify\w+),\s*(Serial|Parallel),\s*(Cube|NoModel),\s*(Preference|Verify)\},\s*$'){
        throw "Malformed verification route in $Table - $line"
    }
    $name=$Matches[1]
    if($routes.ContainsKey($name)){ throw "Duplicate verification route $name" }
    $routes[$name]=[pscustomobject]@{
        Handler=$Matches[2]
        Serial=$Matches[3] -eq 'Serial'
        NoModel=$Matches[4] -eq 'NoModel'
    }
}
if(!$routes.Count){ throw "Empty verification table $Table" }
$routes
