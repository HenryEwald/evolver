# Checks the repository layout rules in AGENTS.md and planning/README.md.
# Read-only. Looks at tracked files and at new files Git does not ignore.
$ErrorActionPreference='Stop'
$root=(git rev-parse --show-toplevel)
$rootNames=@('.claude','.gitattributes','.github','.gitignore','.impeccable','.mcp.json',
    'AGENTS.md','CLAUDE.md','CMakeLists.txt','DESIGN.md','PRODUCT.md','README.md','VERSION','opencode.json',
    'cmake','doc','fe','gui','man','packaging','planning','reference','research','scripts','src','tools')
$areas=@('agent','development','engine','fluid','gui','gui-qa','ide','viewport')
# Living documents. Everything else directly inside an area needs a dated name.
$living=@('agent/evolver-bug-tester-prompt.md','agent/evolver-desktop-debugging-handoff.md',
    'agent/local-model-driver-loop-prompt.md','development/REMAINING-ISSUES.md','development/WORKFLOW.md',
    'engine/engine-perf-prompts.md','gui-qa/GOAL.md','gui-qa/HANDOFF.md','gui-qa/LEDGER-ARCHIVE.md','gui-qa/LEDGER.md',
    'gui/DECISIONS.md','gui/GUI_PLAN.md','gui/SE-FIT-HANDOFF.md','gui/SE-FIT-PLAN.md','gui/STATUS.md',
    'gui/chrome-spec.md','gui/coverage-authoring.md','gui/coverage-operational.md','gui/fix-ledger.md',
    'gui/gui-latency-audit.md','gui/proposed-changes.md','gui/protocol.md','gui/release-checklist.md',
    'gui/release-index.md','gui/validation.md')
$files=@(git -C $root -c core.quotepath=off ls-files --cached --others --exclude-standard) |
    Where-Object {Test-Path -LiteralPath (Join-Path $root $_)}
$problems=@(foreach ($file in $files) {
    $part=$file -split '/'
    if ($rootNames -cnotcontains $part[0]) {"$file  not an approved root entry"}
    if ($file -match '\.(pid|tmp|bak|orig|rej|exe|dll)$') {"$file  generated file"}
    if ($part[0] -ne 'planning') {continue}
    if ($part.Count -eq 2) {
        if ($part[1] -cnotin 'README.md','ideas.md') {"$file  belongs in a planning area"}
        continue
    }
    if ($areas -cnotcontains $part[1]) {"$file  unknown planning area"}
    if ($part.Count -eq 3 -and $part[2] -like '*.md' -and $living -cnotcontains "$($part[1])/$($part[2])" -and
        $part[2] -cnotmatch '^\d{4}-\d\d-\d\d-[a-z0-9-]+\.md$') {"$file  needs a YYYY-MM-DD-topic-kind.md name"}
})
$status=@(Get-Content -LiteralPath (Join-Path $root 'planning/gui/STATUS.md')).Count
if ($status -gt 250) {Write-Warning "planning/gui/STATUS.md has $status lines. Archive older entries."}
if ($problems) {$problems | Select-Object -Unique; throw "$($problems.Count) layout problems. See planning/README.md"}
"Layout checked for $($files.Count) files"
