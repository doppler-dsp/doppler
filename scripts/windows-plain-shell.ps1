#Requires -Version 7.0
<#
.SYNOPSIS
    Make a CI runner's PowerShell look like a provisioned contributor's box,
    and check what make then finds there.

.DESCRIPTION
    ci.yml's bootstrap-winget job proves that `make` works from a plain
    PowerShell on a box set up only by bootstrap.toml's [dev.winget]
    (#3694). A hosted runner carries much more than such a box, and every
    extra is a way for the proof to pass when a contributor's run would not.
    This script takes the extras away and checks what is left. It is the one
    copy of that rule, for every Windows job that runs the proof, whatever
    its architecture: nothing here names one.

    -Phase Path, DOT-SOURCED, so that it changes the caller's environment:

        . ./scripts/windows-plain-shell.ps1 -Phase Path

    PATH becomes the Machine and User PATH a new PowerShell would get, less
    what a provisioned box does not have:
      - every directory holding an sh.exe, and the runner's mingw64: the
        Makefile must find Git's sh itself;
      - every directory holding a python.exe or python3.exe, other than the
        Store's WindowsApps, and the Scripts directory beside each, whose
        pip.exe and the like start that Python by its absolute path:
        [dev.winget] lists no Python, because uv brings one.
    uv also reads the registry, where the runner keeps Pythons that are on
    no PATH, so UV_PYTHON_PREFERENCE=only-managed is set too, after the step
    prints what uv would find without it.

    A box with no Python has the Store's python.exe and python3.exe aliases,
    which print a line on stderr and exit 9009. The hosted image has them
    too, in WindowsApps; an image without them would let a missing python3
    pass for the alias, so a compiled stand-in that does the same goes LAST
    on PATH. Which of the two answers is printed, and either way python3
    must be found and must not run.

    -Phase Venv, after `make pyext`: the venv make built must sit on a Python
    that uv installed, under `uv python dir`, or the run proved nothing
    about a box with no Python of its own.

.PARAMETER Phase
    Path or Venv, as above.

.NOTES
    Exit status: 0 when every check holds, 1 when one does not, with a
    GitHub ::error:: line naming it.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Path', 'Venv')][string]$Phase
)

function Stop-Plain([string]$Why) {
    Write-Output "::error::$Why"
    exit 1
}

if ($Phase -eq 'Path') {
    $path = 'Machine', 'User' | ForEach-Object {
        [Environment]::GetEnvironmentVariable('Path', $_) -split ';' } |
        Where-Object { $_ }
    $isPy = { param($d) ('python.exe', 'python3.exe' | Where-Object {
        Test-Path (Join-Path $d $_) }) -and $d -notlike '*\WindowsApps' }
    # The Scripts directory beside a Python's own (#3828).
    $isPyScripts = { param($d)
        (Split-Path $d -Leaf) -eq 'Scripts' -and (& $isPy (Split-Path $d)) }
    $gone = $path | Where-Object { (& $isPy $_) -or (& $isPyScripts $_) }
    Write-Output 'Pythons and their Scripts taken off PATH:'
    $gone | Write-Output
    $env:Path = ($path | Where-Object {
        -not (Test-Path (Join-Path $_ 'sh.exe')) -and
        $_ -notlike '*mingw64*' -and $_ -notin $gone }) -join ';'
    if (Get-Command sh -ErrorAction Ignore) {
        Stop-Plain 'sh is on PATH: this step tests nothing' }

    $stub = Join-Path ($env:RUNNER_TEMP ?? [IO.Path]::GetTempPath()) 'store-stub'
    New-Item -ItemType Directory -Force $stub | Out-Null
    Set-Content "$stub/stub.cs" ('class S { static int Main() { ' +
        'System.Console.Error.WriteLine("Python was not found; run ' +
        'without arguments to install from the Microsoft Store"); ' +
        'return 9009; } }')
    $csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
    & $csc /nologo /out:"$stub\python3.exe" "$stub\stub.cs"
    if ($LASTEXITCODE -ne 0) { Stop-Plain 'csc could not build the stand-in' }
    Copy-Item "$stub\python3.exe" "$stub\python.exe"
    $env:Path += ";$stub"

    Get-Command make, uv, git | Format-Table Name, Source -AutoSize
    Get-Command python, python3, py -All -ErrorAction Ignore |
        Format-Table Name, Source -AutoSize
    $py3 = Get-Command python3 -ErrorAction Ignore
    if (-not $py3) { Stop-Plain 'no python3 on PATH, not even the stand-in' }
    $who = if ($py3.Source -like "$stub\*") { 'the stand-in' }
           else { 'not the stand-in' }
    Write-Output "python3 that answers: $($py3.Source) ($who)"
    if ((python3 -c 'print(1)' 2>$null) -eq '1') {
        Stop-Plain "python3 runs ($($py3.Source)): a box with no Python has none" }

    Write-Output 'Pythons uv finds off PATH, before only-managed:'
    uv --no-config python list --only-installed --python-preference only-system
    $env:UV_PYTHON_PREFERENCE = 'only-managed'
}

if ($Phase -eq 'Venv') {
    $base = (Select-String -Path .venv/pyvenv.cfg `
        -Pattern '^home\s*=\s*(.+)$').Matches[0].Groups[1].Value.Trim()
    $managed = (uv --no-config python dir | Out-String).Trim()
    Write-Output "make's venv is on $base; uv's Pythons are in $managed"
    # An empty answer would make every path its prefix, and without the
    # separator ...\uv\python would also take ...\uv\python-x\ (#3828).
    if (-not $managed) { Stop-Plain 'uv python dir printed nothing' }
    $prefix = $managed.TrimEnd('\', '/') + '\'
    if (-not $base.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        Stop-Plain "make's venv is on $base, not under uv's $prefix" }
    exit 0
}
# Path is dot-sourced: `exit` there would end the caller's step, so it only
# returns, and its failures above end the step on purpose.
return
