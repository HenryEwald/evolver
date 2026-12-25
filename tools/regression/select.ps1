# Called from check.ps1 after importing context.ps1.
. "$PSScriptRoot/references.ps1"
function Get-RoutePlan {
    $why = [ordered]@{}
    $notes = [Collections.Generic.List[string]]::new()
    function Add-Selection($names,$reason) {
        foreach ($name in ($names -split '[, ]+')) {
            if (!$name) {continue}
            if ($matrix -cnotcontains $name) {throw "Not a matrix route: $name"}
            if (!$why.Contains($name)) {$why[$name]=@()}
            if ($why[$name] -notcontains $reason) {$why[$name]+=$reason}
        }
    }
    if ($Profile -eq 'Static') {return}
    if ($Profile -in 'Full','Release') {Add-Selection $matrix 'full matrix'}
    $groups = @($Subsystem -split ',' | Where-Object {$_})
    if ($Profile -in 'Smoke','Integration') {$groups+=$Profile}
    if ($Issue) {
        if (!$owners[$Issue]) {throw "No route mapping for $Issue. Supply -Routes instead."}
        Add-Selection $owners[$Issue].routes "$Issue $($owners[$Issue].owner)"
    }
    if ($Routes) {Add-Selection $Routes 'explicit'}
    if ($Profile -in 'Auto','Targeted','Subsystem') {
        if (!$Files -and !$Issue -and !$Routes -and !$Subsystem) {$Files=@(Get-WorkChanges $Base)}
        foreach ($path in $Files) {
            $path=$path.Replace('\','/')
            if ($path -match '\.(md|rst)$|^doc/') {continue}
            # Expected values and fixtures that a verifier reads, also under validation.
            foreach ($reader in (Get-ReferenceReaders $path)) {
                if ($reader -eq '*') {$groups+='Integration'} else {Add-Selection $reader "reference $path"}
            }
            # Anything else there is generated evidence, except scripts and sources.
            if ($path -match '^planning/gui/validation/[^/]+/(?!.*\.(ps1|py|cpp|c|h|sh)$)') {continue}
            $hits=@($map.psobject.Properties | Where-Object {$_.Value.pattern -and $path -match $_.Value.pattern})
            if ($path -match '^gui/verify_(\w+)\.cpp$') {
                $handler=$Matches[1]
                $direct=@($matrix | Where-Object {($_ -replace '-','') -eq ($handler -replace '_','')})
                if ($direct) {Add-Selection $direct $path; if (!$hits) {continue}}
            }
            if (!$hits) {
                $notes.Add("Unmapped $path. Review coverage before sign-off.")
                $groups+='Integration'
            }
            foreach ($hit in $hits) {
                $groups+=$hit.Name
                if ($hit.Value.broad) {$groups+='Integration'}
            }
            if ($path -match '\.(h|hpp|inc)$|CMakeLists\.txt$') {$groups+='Integration'}
        }
        if (!$Files -and !$groups -and !$why.Count) {throw 'No changes. Supply -Base, -Files, -Subsystem, -Issue or -Routes.'}
    }
    if ($groups -contains 'Integration') {$groups+='Smoke'}
    foreach ($name in ($groups | Sort-Object -Unique)) {
        $group=$map.$name
        if (!$group.routes) {throw "Unknown subsystem $name"}
        Add-Selection $group.routes $name
        if ($Profile -eq 'Subsystem' -or $Subsystem) {Add-Selection $group.extra "$name extended"}
        if ($group.gate) {$notes.Add($group.gate)}
    }
    foreach ($message in $notes) {Write-Warning $message}
    foreach ($name in $why.Keys) {
        [pscustomobject]@{Route=$name; Reason=$why[$name] -join ', '}
    }
}
