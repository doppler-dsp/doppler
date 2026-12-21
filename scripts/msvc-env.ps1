#Requires -Version 7
<#
.SYNOPSIS
    Put the MSVC developer environment into this PowerShell session and, on a
    GitHub Actions runner, into every later step.

.DESCRIPTION
    The pwsh twin of msvc-env.sh, for native Windows with no bash anywhere:
    what "open a Developer PowerShell" does, for any pwsh.

    ``vswhere`` finds the newest Visual Studio with the C++ tools for the
    target (the ARM64 component for an arm64 target, else the x86/x64 one),
    ``vcvarsall.bat <Arch>`` sets the environment inside cmd.exe, and every
    variable it added or changed -- compared with the same cmd.exe's ``set``
    before the call -- is applied to this process (``$env:``), so cl.exe,
    link.exe, clang-cl and the SDK are found by the next command. When
    ``$env:GITHUB_ENV`` is set (a runner step) the same variables are also
    appended to it, which the runner applies to every later step. Path is
    exported whole, as msvc-env.sh and ilammy/msvc-dev-cmd do.

    ``$Arch`` is vcvarsall's (x64, x86, arm64, x86_amd64, ...). It is checked
    by reading back VSCMD_ARG_TGT_ARCH rather than trusted, because vcvarsall
    reports a bad one on stdout and can still exit 0.

    Run it as a script, not dot-sourced: ``$env:`` is process-wide, so the
    changes outlive the script either way.

.PARAMETER Arch
    The argument vcvarsall.bat takes. Default ``x64``.

.PARAMETER VcvarsPath
    A vcvarsall.bat to call instead of the one vswhere finds. The test seam
    for tests/msvc-env.Tests.ps1, which passes stubs; leave it unset.

    A session that already has the wanted arch is not an error: a re-run
    that changes nothing succeeds.

.PARAMETER VswherePath
    A vswhere to ask instead of the installer's own. The test seam for which
    component an arch asks for; leave it unset.

.EXAMPLE
    PS> scripts/msvc-env.ps1 x64
    PS> clang-cl /nologo t.c

.EXAMPLE
    # A Windows job with `shell: pwsh`:
    - name: MSVC developer environment (x64)
      run: scripts/msvc-env.ps1 x64
#>
[CmdletBinding()]
param(
    [string]$Arch = 'x64',
    [string]$VcvarsPath,
    [string]$VswherePath
)

$ErrorActionPreference = 'Stop'

function Stop-MsvcEnv([string]$Message) {
    throw "msvc-env: $Message"
}

if (-not $IsWindows) { Stop-MsvcEnv 'this runs on Windows' }

# The target is what follows the last `_` (x64_arm64 builds FOR arm64).
$want = ($Arch -split '_')[-1]

if ($VcvarsPath) {
    # The test seam: tests/msvc-env.Tests.ps1 supplies a stub vcvarsall.bat,
    # so each guard below is exercised alone. Nothing else passes it.
    $vs = '(-VcvarsPath)'
    $vcvars = $VcvarsPath
}
else {
    $vswhere = if ($VswherePath) { $VswherePath }
    else {
        Join-Path ${env:ProgramFiles(x86)} `
            'Microsoft Visual Studio/Installer/vswhere.exe'
    }
    if (-not (Test-Path -LiteralPath $vswhere)) {
        Stop-MsvcEnv "no vswhere at $vswhere"
    }
    # The ARM64 tools are a component of their own: a Visual Studio can have
    # either one without the other. `-eq` ignores case, as vcvarsall does.
    $tools = if ($want -eq 'arm64') {
        'Microsoft.VisualStudio.Component.VC.Tools.ARM64'
    }
    else { 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }
    $vs = & $vswhere -latest -products '*' -requires $tools `
        -property installationPath
    if (-not $vs) {
        Stop-MsvcEnv "no Visual Studio with the C++ tools for $Arch ($tools)"
    }
    $vcvars = Join-Path $vs 'VC/Auxiliary/Build/vcvarsall.bat'
}

# Batch files, not a `cmd /c "..."` one-liner: the quoted path would pass
# through PowerShell's quoting and cmd's own, and a space in "Program Files"
# has to survive both.
$tmp = Join-Path ([IO.Path]::GetTempPath()) "msvc-env.$PID"
$null = New-Item -ItemType Directory -Path $tmp -Force
try {
    $beforeBat = Join-Path $tmp 'before.bat'
    $afterBat = Join-Path $tmp 'after.bat'
    Set-Content -LiteralPath $beforeBat -Value "@set`r`n" -NoNewline
    # The arch variable is cleared first. vcvarsall's usage error leaves it
    # alone and exits 0, so an inherited x64 would otherwise pass the readback
    # for an argument vcvarsall never accepted.
    Set-Content -LiteralPath $afterBat -NoNewline -Value (
        "@set VSCMD_ARG_TGT_ARCH=`r`n@call `"$vcvars`" $Arch >nul`r`n@echo MSVCENV_RC=%errorlevel%`r`n@set`r`n")

    $before = @{}
    foreach ($line in (& cmd.exe /d /c $beforeBat)) {
        if ($line -match '^([^=]+)=(.*)$') { $before[$Matches[1]] = $Matches[2] }
    }
    # vcvarsall's exit code rides out as a marker line, ahead of `set`, so the
    # environment is still printed after a failure and the exit-code guard
    # and the arch readback below each refuse on their own.
    $rc = $null
    $afterLines = foreach ($line in (& cmd.exe /d /c $afterBat)) {
        # The FIRST marker only: `set` prints after it, so an environment
        # variable named MSVCENV_RC would otherwise overwrite the real one.
        if ($null -eq $rc -and $line -match '^MSVCENV_RC=(\d+)$') {
            $rc = [int]$Matches[1]
        }
        else { $line }
    }
    if ($rc -ne 0) { Stop-MsvcEnv "vcvarsall.bat $Arch failed" }
}
finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

# NAME=VALUE per line; none of these values can hold a newline. A line with
# no name before its first `=` is cmd's per-drive directory (`=C:=C:\...`),
# not a variable.
$after = [ordered]@{}
foreach ($line in $afterLines) {
    if ($line -match '^([^=]+)=(.*)$') { $after[$Matches[1]] = $Matches[2] }
}

$got = $after['VSCMD_ARG_TGT_ARCH']
# vcvarsall accepts amd64 as an alias and reports it back as x64.
if ($want -eq 'amd64') { $want = 'x64' }
if ($got -ne $want) {
    Stop-MsvcEnv "vcvarsall.bat $Arch set target arch '$(if ($got) { $got } else { 'nothing' })'"
}

# `$before` is a case-insensitive hashtable, which is what Windows variable
# names are. A variable is changed when it is absent before or differs.
$changed = @($after.Keys | Where-Object {
        (-not $before.ContainsKey($_)) -or ($before[$_] -cne $after[$_])
    })

foreach ($name in $changed) {
    Set-Item -LiteralPath "Env:$name" -Value $after[$name]
}
if ($env:GITHUB_ENV) {
    $changed | ForEach-Object { "$_=$($after[$_])" } |
        Add-Content -LiteralPath $env:GITHUB_ENV -Encoding utf8
}

Write-Output "msvc-env: $Arch from $vs"
Write-Output "  exported: $($changed -join ' ')"
