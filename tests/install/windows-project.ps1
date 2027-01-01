#Requires -Version 7.0
<#
.SYNOPSIS
    The C++ 415 project for Windows, as a user gets it, against a zip of
    this commit's library.

.DESCRIPTION
    Runs the first block of the project's README as written, in an empty
    folder, in one Windows PowerShell 5.1, with two substitutions: the
    release's archive becomes one of HEAD, and install-deps.ps1 is given the
    zip. Requires that it unpacked exactly the project's files. Then, as in a new window: install-deps.ps1 again, which must
    do nothing, zips that are not doppler's, a PREFIX that is not there,
    captures and a build in folders of their own, this machine's two CMake
    presets, `make tui` as a snapshot and in a terminal
    (windows-tui-terminal.py), a build that fails and the good one after it,
    and a run whose check fails.

    Those folders, and a second copy of the project, have a letter in their
    path that the machine's old code pages have not. GNU make finds no
    Makefile in such a folder, so that copy is run by make.ps1 alone.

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
$project = 'example-projects/windows-consumer/ccsds-415'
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
$user = Join-Path $work "$([char]0x141)ukasz"
$null = New-Item -ItemType Directory -Force $decoy, $user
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
$readme = Get-Content -Raw "$repo/$project/README.md"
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

$own = & $git -C $repo ls-files $project | Split-Path -Leaf
$want = @($own) | Sort-Object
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
# What is refused, in one sentence and none of PowerShell's own errors.
function Invoke-Refused([string]$What, [string]$Says, [scriptblock]$Run) {
    Write-Output "== $What"
    $out = & $Run 2>&1 | Out-String
    $rc = $LASTEXITCODE
    Write-Output $out
    if ($rc -eq 0) { Stop-Walk "$What`: exited 0" }
    if ($out -notmatch $Says) { Stop-Walk "$What`: did not say '$Says'" }
    if ($out -match 'CategoryInfo|FullyQualifiedErrorId|At line:|\.ps1:\d') { Stop-Walk "$What`: an error of PowerShell's" }
}
$bad = Join-Path $work 'bad'
$null = New-Item -ItemType Directory $bad
Compress-Archive README.md "$bad/other.zip"
'<html>Sign in</html>' | Set-Content "$bad/page.zip"
$bytes = [IO.File]::ReadAllBytes($Zip)
[IO.File]::WriteAllBytes("$bad/half.zip", $bytes[0..($bytes.Length / 2)])
foreach ($f in 'other', 'other', 'page', 'half') {
    Invoke-Refused "install-deps.ps1 with $f.zip" 'is as it was' {
        powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 -NoPlot -Zip "$bad/$f.zip" }
}
Invoke-Step 'install-deps.ps1, after the zips it refused' {
    powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 -Zip $Zip }
if ("$said" -notmatch 'nothing to install') { Stop-Walk 'a zip that was refused changed doppler' }
Invoke-Refused 'make run with a PREFIX that is not there' 'PREFIX: there is no folder' {
    make run PREFIX=C:/not/there }

# The letter in the project's own folder, from installing doppler to plotting.
$there = Join-Path $user 'ccsds-415'
$null = New-Item -ItemType Directory $there
Get-ChildItem -Force | Where-Object Name -notin 'build', '.doppler' | Copy-Item -Recurse -Destination $there
# As a Python older than 3.15 has it, where a redirected print is in the old
# code page; plot.py prints the folder.
$env:PYTHONUTF8 = '0'
Push-Location $there
Invoke-Step "install-deps.ps1, in $there" {
    powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 -Zip $Zip }
foreach ($goal in 'run', 'plot') {
    Invoke-Step "make.ps1 $goal, in $there" {
        powershell -NoProfile -ExecutionPolicy Bypass -File make.ps1 $goal }
}
if (@(Get-ChildItem build/out -Filter *.png).Count -ne 2) { Stop-Walk "$there has not two plots" }
Pop-Location

# Every folder named outright, and none of them in the project's. Set here and
# not on make's command line, which has the old code page.
$env:BUILD_DIR = Join-Path $user 'build'
$env:OUT = Join-Path $user 'captures'
$env:PREFIX = Join-Path $user 'doppler'
Copy-Item -Recurse .doppler $env:PREFIX
function Invoke-Make([string]$Goal) {
    Invoke-Step "make.ps1 $Goal, in folders of its own" {
        powershell -NoProfile -ExecutionPolicy Bypass -File make.ps1 $Goal }
}
Invoke-Make run
if (@(Get-ChildItem $env:OUT -Filter *.tlm).Count -ne 2) { Stop-Walk 'OUT has not two captures' }
Invoke-Make plot
if (@(Get-ChildItem $env:OUT -Filter *.png).Count -ne 2) { Stop-Walk 'OUT has not two plots' }
$env:V = '1'
Invoke-Make build
'BUILD_DIR', 'OUT', 'PREFIX', 'V' | ForEach-Object { Remove-Item "env:$_" }

# What Visual Studio does with CMakePresets.json: the developer environment,
# then the preset by name, which fetches doppler itself.
. ./find-tools.ps1
$arch = Get-MachineArch
foreach ($preset in "$arch-release", "$arch-debug") {
    @(
        '@echo off'
        "call `"$(Find-VisualStudio)\VC\Auxiliary\Build\vcvarsall.bat`" $arch >nul || exit /b 1"
        "cmake --preset $preset `"-DDOPPLER_ZIP=$($Zip -replace '\\', '/')`" || exit /b 1"
        "cmake --build --preset $preset || exit /b 1"
        "out\build\$preset\ccsds415.exe --carrier hi --out out"
    ) | Set-Content -Encoding ascii "$work\preset.cmd"
    Invoke-Step "the preset $preset" { & cmd.exe /d /c "$work\preset.cmd" }
    if ("$said" -notmatch 'all checks passed') { Stop-Walk "$preset did not say that its checks passed" }
}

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
# A failed check is a failed command: a signal too weak to lock on.
make run ARGS='--carrier hi --esn0 -6 --seconds 2'
if ($LASTEXITCODE -eq 0) { Stop-Walk 'a failed check exited 0' }
Write-Output 'windows-project: PASS'
exit 0
