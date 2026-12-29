#Requires -Version 7.0
<#
.SYNOPSIS
    The C++ 415 project for Windows, as a user gets it, against a zip of
    this commit's library.

.DESCRIPTION
    Runs the first block of the project's README as written, in an empty
    folder, in one Windows PowerShell 5.1, with two substitutions: the
    release's archive becomes one of HEAD, and install-deps.ps1 is given the
    zip. Requires that it unpacked exactly the project's own files and the
    shared ones. Then, as in a new window: install-deps.ps1 again, which must
    do nothing, `make check`, `make tui` as a snapshot and in a terminal
    (windows-tui-terminal.py), a build that fails and the good one after it,
    and a run whose check fails.

    A decoy clang-cl.exe is first on PATH throughout, which the build must
    not take: a standalone LLVM older than Visual Studio's own is refused by
    its C++ library.

.PARAMETER Zip
    The library's zip, as `make package-c-tarball` writes it.
.PARAMETER HideMake
    For a CI machine, which it changes: takes every folder with a make.exe
    off the machine's PATH first, so that install-deps.ps1 has to install one
    and the same window has to find it.
#>
param([Parameter(Mandatory)][string]$Zip, [switch]$HideMake)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$name = 'windows-consumer/ccsds-415'
$Zip = (Resolve-Path $Zip).Path

function Stop-Walk([string]$Why) {
    [Console]::Out.WriteLine("::error::windows-project: $Why")
    exit 1
}
function Invoke-Step([string]$What, [scriptblock]$Run) {
    Write-Output "== $What"
    $global:LASTEXITCODE = 0
    & $Run | Tee-Object -Variable script:said
    if ($LASTEXITCODE -ne 0) { Stop-Walk "$What exited $LASTEXITCODE" }
}

$work = Join-Path ([IO.Path]::GetTempPath()) "windows-project-$PID"
$decoy = Join-Path $work 'decoy'
$null = New-Item -ItemType Directory -Force $decoy
Copy-Item "$env:SystemRoot\System32\where.exe" (Join-Path $decoy 'clang-cl.exe')

if ($HideMake) {
    foreach ($scope in 'Machine', 'User') {
        $keep = [Environment]::GetEnvironmentVariable('Path', $scope) -split ';' |
            Where-Object { $_ -and -not (Test-Path (Join-Path $_ 'make.exe')) }
        [Environment]::SetEnvironmentVariable('Path', ($keep -join ';'), $scope)
    }
}
# The PATH a new window gets, the decoy first.
function Reset-Path {
    $env:Path = (@($decoy) + ('Machine', 'User' | ForEach-Object {
        [Environment]::GetEnvironmentVariable('Path', $_) }) | Where-Object { $_ }) -join ';'
}
$git = (Get-Command git -CommandType Application)[0].Source
Reset-Path
if ($HideMake -and (Get-Command make -ErrorAction SilentlyContinue)) { Stop-Walk 'make is still there' }

# The README's block, a command a line.
$readme = Get-Content -Raw "$repo/example-projects/$name/README.md"
$block = [regex]::Match($readme, '(?ms)^```powershell\r?\n(curl\.exe .*?)^```').Groups[1].Value
if (-not $block) { Stop-Walk 'the README has no block that fetches the project' }
$top = [regex]::Match($block, '(?m)^  (doppler-[0-9.]+)/').Groups[1].Value
$archive = Join-Path $work 'head.tar.gz'
& $git -C $repo archive --format=tar.gz "--prefix=$top/" -o $archive HEAD
if ($LASTEXITCODE -ne 0) { Stop-Walk 'git archive failed' }
function Set-Once([string]$Text, [string]$Pattern, [string]$With) {
    if ([regex]::Matches($Text, $Pattern).Count -ne 1) { Stop-Walk "the block has not one $Pattern" }
    [regex]::Replace($Text, $Pattern, $With.Replace('$', '$$'))
}
$block = Set-Once $block 'https://\S+\.tar\.gz' ('file:///' + ($archive -replace '\\', '/'))
$block = Set-Once $block '(?m)^\.\\install-deps\.ps1(?=\r?$)' ".\install-deps.ps1 -Zip '$Zip'"
Write-Output $block
# Stop at the first command that fails, which a pasted block would not.
$steps = ($block -replace '`\r?\n', '' -split '\r?\n' | Where-Object { $_ } | ForEach-Object {
    "`$global:LASTEXITCODE = 0; $_; if (-not `$? -or `$LASTEXITCODE) { Write-Output 'failed: $($_ -replace "'", "''")'; exit 1 }"
}) -join "`n"
$steps = "`$ErrorActionPreference = 'Stop'`nSet-Location '$work'`n" + $steps
$env:PLOT_ARGS = '--save'
Invoke-Step "the README's block" {
    powershell -NoProfile -OutputFormat Text -ExecutionPolicy Restricted -EncodedCommand (
        [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($steps)))
}
if ("$said" -notmatch 'all checks passed') { Stop-Walk 'make run did not say that its checks passed' }
if ($HideMake -and "$said" -notmatch 'missing: GNU make') { Stop-Walk 'install-deps.ps1 did not miss make' }
Set-Location (Join-Path $work 'ccsds-415')
$n = @(Get-ChildItem build/out -Filter *.png).Count
if ($n -ne 2) { Stop-Walk "make plot wrote $n plots, want 2" }

$shared = Get-Content shared-files.txt | Where-Object { $_ -and $_ -notmatch '^(#|from )' }
$own = & $git -C $repo ls-files "example-projects/$name" | Split-Path -Leaf
$want = @($own) + @($shared) | Sort-Object
$have = Get-ChildItem -Recurse -File -Force -Name |
    Where-Object { $_ -notmatch '^(build|__pycache__|\.venv|\.doppler)\\' } | Sort-Object
if (Compare-Object $want $have) {
    Stop-Walk "it unpacked $($have -join ' '), and should $($want -join ' ')"
}
Write-Output "unpacked: $($have -join ' ')"

Reset-Path
Invoke-Step 'install-deps.ps1, again' {
    powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 -Zip $Zip }
if ("$said" -notmatch 'nothing to install') { Stop-Walk 'a second install-deps.ps1 did something' }
Invoke-Step 'make check' { make check }
Invoke-Step 'make tui, as a snapshot' { make tui ARGS='--snapshot --seconds 10' }
$said | Set-Content -Encoding utf8NoBOM snapshot.txt
& "$env:ProgramFiles\Git\bin\bash.exe" "$repo/tests/install/tui-snapshot-check.sh" snapshot.txt 2
if ($LASTEXITCODE -ne 0) { Stop-Walk 'a TUI panel is missing a value' }
Invoke-Step 'the TUI in a terminal' {
    & .venv\Scripts\python.exe -m venv "$work\pty"
    & "$work\pty\Scripts\python.exe" -m pip install -q --disable-pip-version-check `
        pywinpty==3.1.2 pyte==0.8.2 wcwidth==0.9.6
    $env:PYTHONIOENCODING = 'utf-8'
    & "$work\pty\Scripts\python.exe" "$repo/tests/install/windows-tui-terminal.py" (Resolve-Path build/ccsds415-tui.exe)
}
# A build that fails, twice, the last run's log held open by this process: the
# compiler's message each time and no error of PowerShell's. Then one that
# passes, and one with nothing to build.
function Invoke-Build([string]$What, [bool]$Fails, [bool]$Builds) {
    Write-Output "== $What"
    $out = make run ARGS='--carrier hi' 2>&1 | Out-String
    $rc = $LASTEXITCODE
    Write-Output $out
    if (($rc -ne 0) -ne $Fails) { Stop-Walk "$What`: make run exited $rc" }
    if (($out -match 'broken on purpose') -ne $Fails) { Stop-Walk "$What`: the compiler's message" }
    if (($out -match '(?m)^Building\S') -ne $Builds) { Stop-Walk "$What`: Building… said or not" }
    if ($out -match 'CategoryInfo|Remove-Item|another process') { Stop-Walk "$What`: an error of PowerShell's" }
    if ((Test-Path build/built) -eq $Fails) { Stop-Walk "$What`: build/built is there or not" }
}
$file = Join-Path (Get-Location) 'main.cpp'
$main = [IO.File]::ReadAllText($file)
[IO.File]::WriteAllText($file, "#error broken on purpose`n$main")
foreach ($try in 'a build that fails', 'it fails again') {
    $held = Get-ChildItem build/build*.log | ForEach-Object { [IO.File]::Open($_, 'Open', 'Read', 'None') }
    if (-not $held) { Stop-Walk 'there is no log to hold open' }
    Invoke-Build $try $true $true
    $held | ForEach-Object Dispose
}
[IO.File]::WriteAllText($file, $main)
Invoke-Build 'a good build after it' $false $true
Invoke-Build 'nothing to build' $false $false
# A failed check is a failed command: a symbol dropped on purpose.
make run ARGS='--carrier hi --seconds 20 --drop-symbol 30000'
if ($LASTEXITCODE -eq 0) { Stop-Walk 'a failed check exited 0' }
Write-Output 'windows-project: PASS'
exit 0
