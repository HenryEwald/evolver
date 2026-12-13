param([string]$Cards="$PSScriptRoot/cards.csv")
$ErrorActionPreference='Stop'
$rows=@(Import-Csv -LiteralPath $Cards)
if(!$rows.Count){ '0/10 cards recorded'; return }
if($rows.Count -gt 10){ throw 'Expected at most ten cards' }
$seen=@{}
foreach($row in $rows){
    if(!$row.Card -or $seen[$row.Card] -or !$row.Unit -or !$row.Route -or
       $row.RegistrationFiles -notmatch '^\d+$' -or $row.Seconds -notmatch '^\d+(\.\d+)?$' -or
       $row.FirstAttempt -notin 'pass','fail'){ throw "Invalid or duplicate card $($row.Card)" }
    $seen[$row.Card]=$true
}
function Get-CardMedian($values){
    $sorted=@($values | ForEach-Object { [double]$_ } | Sort-Object)
    $middle=($sorted.Count-1)/2
    ($sorted[[Math]::Floor($middle)]+$sorted[[Math]::Ceiling($middle)])/2
}
$passed=@($rows | Where-Object FirstAttempt -eq 'pass').Count
"$($rows.Count)/10 cards recorded"
"Median registration files $(Get-CardMedian $rows.RegistrationFiles)"
"Median seconds $(Get-CardMedian $rows.Seconds)"
"First-attempt passes $passed/$($rows.Count)"
