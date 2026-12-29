#Requires -Version 7.0
<#
.SYNOPSIS
    The C++ 415 project for Windows, as a user gets it, against a zip of
    this commit's library.

.DESCRIPTION
    Runs the "Get the code" command of the project's page on an archive of
    HEAD, in an empty folder outside the repository; requires that it
    unpacked exactly the project's own files and the shared ones; then runs
    the README's commands there, with nothing else around: install-deps.ps1
    twice, `make run`, `make check`, `make tui` as a snapshot, `make plot`.

.PARAMETER Zip
    The library's zip, as `make package-c-tarball` writes it.
#>
param([Parameter(Mandatory)][string]$Zip)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$name = 'windows-consumer/ccsds-415'
$Zip = (Resolve-Path $Zip).Path

function Stop-Walk([string]$Why) { Write-Output "::error::windows-project: $Why"; exit 1 }
function Invoke-Step([string]$What, [scriptblock]$Run) {
    Write-Output "== $What"
    $global:LASTEXITCODE = 0
    & $Run | Tee-Object -Variable script:said
    if ($LASTEXITCODE -ne 0) { Stop-Walk "$What exited $LASTEXITCODE" }
}

$work = Join-Path ([IO.Path]::GetTempPath()) "windows-project-$PID"
$null = New-Item -ItemType Directory -Force (Join-Path $work 'ccsds-415')
$archive = Join-Path $work 'head.tar.gz'
git -C $repo archive --format=tar.gz --prefix=doppler-head/ -o $archive HEAD
if ($LASTEXITCODE -ne 0) { Stop-Walk 'git archive failed' }
$url = 'file:///' + ($archive -replace '\\', '/')
$get = (python "$repo/scripts/gen_example_projects.py" --windows-fetch $name $url doppler-head) -join "`n"
if ($LASTEXITCODE -ne 0 -or -not $get) { Stop-Walk 'the page has no command' }
Write-Output $get
Set-Location (Join-Path $work 'ccsds-415')
Invoke-Expression $get

$shared = Get-Content shared-files.txt | Where-Object { $_ -and $_ -notmatch '^(#|from )' }
$own = git -C $repo ls-files "example-projects/$name" | Split-Path -Leaf
$want = @($own) + @($shared) | Sort-Object
$have = Get-ChildItem -Recurse -File -Force -Name | Sort-Object
if (Compare-Object $want $have) {
    Stop-Walk "it unpacked $($have -join ' '), and should $($want -join ' ')"
}
Write-Output "unpacked: $($have -join ' ')"

$deps = { powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 -Zip $Zip }
Invoke-Step 'install-deps.ps1' $deps
Invoke-Step 'install-deps.ps1, again' $deps
if ("$said" -notmatch 'nothing to install') { Stop-Walk 'a second install-deps.ps1 did something' }
Invoke-Step 'make run' { make run }
if ("$said" -notmatch 'all checks passed') { Stop-Walk 'make run did not say that its checks passed' }
Invoke-Step 'make check' { make check }
Invoke-Step 'make tui, as a snapshot' { make tui ARGS='--snapshot --seconds 10' }
$said | Set-Content -Encoding utf8NoBOM snapshot.txt
& "$env:ProgramFiles\Git\bin\bash.exe" "$repo/tests/install/tui-snapshot-check.sh" snapshot.txt 2
if ($LASTEXITCODE -ne 0) { Stop-Walk 'a TUI panel is missing a value' }
Invoke-Step 'make plot' { make plot PLOT_ARGS=--save }
$n = @(Get-ChildItem build/out -Filter *.png).Count
if ($n -ne 2) { Stop-Walk "make plot wrote $n plots, want 2" }
# A failed check is a failed command: a symbol dropped on purpose.
make run ARGS='--carrier hi --seconds 20 --drop-symbol 30000'
if ($LASTEXITCODE -eq 0) { Stop-Walk 'a failed check exited 0' }
Write-Output 'windows-project: PASS'
exit 0
