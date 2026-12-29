<#
.SYNOPSIS
    Install what this project needs on Windows, x64 or ARM64. The README's
    first block runs it; by itself:
    powershell -ExecutionPolicy Bypass -File install-deps.ps1

.DESCRIPTION
    What is there already is left alone:

      - a Visual Studio of any edition with clang-cl, CMake and Ninja;
      - a make on PATH;
      - a Python 3.9 or newer.

    What is missing it names first, with what asks for an administrator, and
    then installs:

      - the Visual Studio Build Tools and GNU make, through winget, by
        just-runit's install-deps.ps1 and the [dev.winget] table of
        doppler's bootstrap.toml, which is how doppler itself is built.
        just-runit needs PowerShell 7, so that comes first if it is missing;
      - doppler's zip for this machine, from its GitHub release, in the
        version CMakeLists.txt names, into .doppler\ in this folder;
      - numpy and matplotlib in .venv\ in this folder, with uv's Python if
        the machine has none.

    A second run changes nothing. Runs in Windows PowerShell 5.1 and in
    PowerShell 7.

.PARAMETER Zip
    doppler's zip, from a build of your own rather than from the release.
.PARAMETER NoPlot
    Without Python, numpy and matplotlib: no `make plot`.
.PARAMETER DryRun
    Say what is missing, and install nothing.
.PARAMETER Help
    This text.
#>
param([string]$Zip, [switch]$NoPlot, [switch]$DryRun, [switch]$Help)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue' # 5.1's bar slows a download tenfold
if ($PSVersionTable.PSVersion.Major -lt 6 -and $env:PSModulePath -match 'PowerShell\\7') {
    # Started from PowerShell 7, 5.1 inherits its module path and then finds
    # none of its own commands (Get-FileHash, Expand-Archive).
    $env:PSModulePath = [Environment]::GetEnvironmentVariable('PSModulePath', 'Machine')
}
if ($PSVersionTable.PSVersion.Major -lt 6) {
    [Net.ServicePointManager]::SecurityProtocol = 'Tls12'
}
if ($Help) { Get-Help $PSCommandPath -Full | Out-Host; exit 0 }

function Write-Step([string]$What) { [Console]::Out.WriteLine("install-deps: $What") }
function Stop-Install([string]$Why) {
    [Console]::Error.WriteLine("install-deps: $Why")
    exit 1
}
if ($Zip) {
    if (-not (Test-Path -LiteralPath $Zip -PathType Leaf)) { Stop-Install "-Zip: there is no $Zip" }
    $Zip = (Resolve-Path -LiteralPath $Zip).Path
}
Set-Location -LiteralPath $PSScriptRoot
. (Join-Path $PSScriptRoot 'find-tools.ps1')

# just-runit, by commit, and the hash of each file used. ci.yml checks out
# the same commit for its Windows jobs, and a test holds the two equal, so
# they are raised together.
$justRunit = 'b7925893bf907c939343a8f34bd94cbd453ee7a3' # v0.28.0
$justRunitFiles = @{
    'install-deps.ps1' = 'ff3371d80862eccd11eb28f49b25f215fba9fc89d6dc81562ba23829a0d323e2'
    'toml.ps1'         = '98a8010ca6b4b8ba75edf8f45b46d3bebbcf315deaab6b3835dfd2ded43a3afe'
    'pkg.ps1'          = 'c3d69a54380a3bf279729bd730e502b6e453d83d4baadf4f2a672152b77f7738'
}

function Get-File([string]$Url, [string]$To) {
    try { Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $To }
    catch { Stop-Install "could not download ${Url}: $($_.Exception.Message)" }
}
# What an installer adds to PATH reaches new processes only. Run as
# .\install-deps.ps1, as the README does, this changes the PATH of the window
# itself, so that the next line there finds make.
function Update-Path {
    $new = 'Machine', 'User' | ForEach-Object { [Environment]::GetEnvironmentVariable('Path', $_) }
    $env:Path = (@($env:Path) + $new | Where-Object { $_ }) -join ';'
}
function Test-Command([string]$Name) {
    [bool](Get-Command $Name -CommandType Application -ErrorAction SilentlyContinue)
}

# A Python that numpy and matplotlib have wheels for: 3.9, or 3.11 where the
# Python itself is an ARM64 one. Run, not looked up: Windows has a python.exe
# that only opens the Store.
function Find-Python {
    $ok = 'import sys, platform; sys.exit(sys.version_info < ((3, 11) if platform.machine() == ''ARM64'' else (3, 9)))'
    foreach ($p in 'py', 'python', 'python3') {
        if (-not (Test-Command $p)) { continue }
        # cmd discards what the Store's stand-in prints on stderr.
        & cmd.exe /d /c "$p -c `"$ok`" >nul 2>&1"
        if ($LASTEXITCODE -eq 0) { return $p }
    }
}
function Test-Venv {
    (Test-Path '.venv\Scripts\python.exe') -and (Test-PlotPython '.venv\Scripts\python.exe')
}
function Get-DopplerVersion([string]$In) {
    $f = Join-Path $In 'lib\cmake\doppler\doppler-config-version.cmake'
    if (Test-Path -LiteralPath $f) {
        (Select-String -LiteralPath $f -Pattern 'set\(PACKAGE_VERSION "([^"]+)"\)').Matches[0].Groups[1].Value
    }
}

# -- what is missing --------------------------------------------------------
$arch = Get-MachineArch
$need = Get-DopplerNeeded
$packages = @()
if (-not (Find-VisualStudio)) {
    $packages += 'Microsoft.VisualStudio.BuildTools'
    $extra = if ($arch -eq 'arm64') { ' and the ARM64 libraries' } else { '' }
    Write-Step "missing: the Visual Studio Build Tools with clang-cl, CMake, the Windows SDK$extra. Several GB on disk, many minutes, and Windows asks for an administrator."
}
if (-not (Test-Command make)) {
    $packages += 'ezwinports.make'
    Write-Step 'missing: GNU make. Small, and needs no administrator.'
}
$plot = -not $NoPlot -and -not (Test-Venv)
$python = if ($plot) { Find-Python }
if ($plot) {
    Write-Step 'missing: numpy and matplotlib, in .venv\ in this folder. About 150 MB, no administrator.'
    if (-not $python) {
        Write-Step 'missing: a Python they run on. uv brings one, no administrator.'
        if (-not (Test-Command uv)) { $packages += 'astral-sh.uv' }
    }
}
if ($packages -and -not (Test-Command pwsh)) {
    Write-Step 'missing: PowerShell 7, which the installer above runs in. About 100 MB, and Windows may ask for an administrator.'
}
# A zip of your own can have the version of the one here and not its contents.
$same = '.doppler\zip.sha256'
$have = Get-DopplerVersion .doppler
if ($Zip) {
    $hash = (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash
    $getDoppler = -not (Test-Path $same) -or (Get-Content $same) -ne $hash
}
else { $getDoppler = $have -ne $need }
if ($getDoppler) {
    $from = if ($Zip) { $Zip } else { 'the GitHub release' }
    Write-Step "missing: doppler $need, from $from, in .doppler\ in this folder. About 4 MB, no administrator."
}
if (-not ($packages -or $plot -or $getDoppler)) {
    Write-Step "nothing to install, all of it is here (doppler $have)"
    exit 0
}
if ($DryRun) { exit 0 }

# -- winget's part, by just-runit -------------------------------------------
if ($packages) {
    if (-not (Test-Command pwsh)) {
        if (-not (Test-Command winget)) {
            Stop-Install 'there is no winget here. Install "App Installer" from the Microsoft Store, then run this again.'
        }
        Write-Step 'installing PowerShell 7'
        & winget install --id Microsoft.PowerShell --exact --source winget --silent `
            --accept-package-agreements --accept-source-agreements --disable-interactivity | Out-Host
        Update-Path
        if (-not (Test-Command pwsh)) { Stop-Install 'PowerShell 7 did not install: see winget''s message above.' }
    }
    $tmp = Join-Path ([IO.Path]::GetTempPath()) "ccsds415-deps-$PID"
    $null = New-Item -ItemType Directory -Force $tmp
    try {
        foreach ($f in $justRunitFiles.Keys) {
            $to = Join-Path $tmp $f
            Get-File "https://raw.githubusercontent.com/just-buildit/just-runit/$justRunit/src/just_runit/$f" $to
            if ((Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash -ne $justRunitFiles[$f]) {
                Stop-Install "just-runit's $f is not the file this project was made with"
            }
        }
        # doppler's table: the clone's, or that of the release named.
        $table = Join-Path $tmp 'bootstrap.toml'
        $mine = Join-Path $PSScriptRoot '..\..\..\bootstrap.toml'
        if (Test-Path -LiteralPath $mine) { Copy-Item -LiteralPath $mine $table }
        else { Get-File "https://raw.githubusercontent.com/doppler-dsp/doppler/v$need/bootstrap.toml" $table }
        # Of it, the packages missing here, each with all that the table asks
        # for on this machine: [dev.winget], and [dev-arm64.winget] on ARM64.
        $pick = Join-Path $tmp 'pick.ps1'
        @'
param([string]$Table, [string]$Packages, [string]$Groups, [string]$To)
. (Join-Path $PSScriptRoot 'toml.ps1')
$doc = Read-JbToml -Path $Table
$lines = @('[here.winget]', ('packages = ["' + ($Packages -replace ',', '", "') + '"]'))
foreach ($id in $Packages -split ',') {
    $ids = @()
    $known = $false
    foreach ($g in $Groups -split ',') {
        if ($id -in @(Get-JbTomlArray -Document $doc -Section $g, winget -Key packages)) { $known = $true }
        $ids += @(Get-JbTomlArray -Document $doc -Section $g, winget, $id -Key vs_requires)
    }
    if (-not $known) { throw "doppler's bootstrap.toml has no $id for Windows" }
    if ($ids) { $lines += "[here.winget.`"$id`"]", ('vs_requires = ["' + ($ids -join '", "') + '"]') }
}
Set-Content -LiteralPath $To -Value $lines
'@ | Out-File -LiteralPath $pick -Encoding ascii
        $groups = if ($arch -eq 'arm64') { 'dev,dev-arm64' } else { 'dev' }
        $here = Join-Path $tmp 'here.toml'
        & pwsh -NoProfile -ExecutionPolicy Bypass -File $pick $table ($packages -join ',') $groups $here
        if ($LASTEXITCODE -ne 0) { Stop-Install 'could not read doppler''s bootstrap.toml' }
        & pwsh -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tmp 'install-deps.ps1') -File $here -Group here | Out-Host
        if ($LASTEXITCODE -ne 0) { Stop-Install 'not everything was installed: see the messages above, then run this again.' }
    }
    finally { Remove-Item -Recurse -Force -LiteralPath $tmp }
    Update-Path
    if (-not (Find-VisualStudio)) {
        Stop-Install 'the Visual Studio Build Tools are installed without clang-cl, CMake or this machine''s libraries. If Windows asks for a restart, restart and run this again.'
    }
}

# -- doppler ----------------------------------------------------------------
if ($getDoppler) {
    # Unpacked beside the one that is here, which goes only once this is known
    # to be doppler's: a download can be cut short, or be a proxy's web page.
    $got = $Zip
    $new = '.doppler-new'
    try {
        if (-not $Zip) {
            $plat = if ($arch -eq 'arm64') { 'windows-arm64' } else { 'windows-x86_64' }
            $got = Join-Path ([IO.Path]::GetTempPath()) "doppler-$need-$plat-$PID.zip"
            Write-Step "getting doppler $need"
            Get-File "https://github.com/doppler-dsp/doppler/releases/download/v$need/doppler-$need-$plat.zip" $got
        }
        if (Test-Path $new) { Remove-Item -Recurse -Force $new }
        try { Expand-Archive -LiteralPath $got -DestinationPath $new -ErrorAction Stop }
        catch { Stop-Install "$from did not give a whole zip, and .doppler\ is as it was: $($_.Exception.Message)" }
        $have = Get-DopplerVersion $new
        if (-not $have) { Stop-Install "$from did not give doppler's zip, and .doppler\ is as it was: it has no lib\cmake\doppler" }
        (Get-FileHash -LiteralPath $got -Algorithm SHA256).Hash | Out-File -LiteralPath "$new\zip.sha256" -Encoding ascii
        if (Test-Path .doppler) { Remove-Item -Recurse -Force .doppler }
        Move-Item $new .doppler
    }
    finally {
        if (Test-Path $new) { Remove-Item -Recurse -Force $new }
        if (-not $Zip -and (Test-Path -LiteralPath $got)) { Remove-Item -LiteralPath $got }
    }
}

# -- numpy and matplotlib ---------------------------------------------------
if ($plot) {
    Write-Step 'installing numpy and matplotlib in .venv\'
    if ($python) {
        & $python -m venv --clear .venv
        if ($LASTEXITCODE -eq 0) {
            & .venv\Scripts\python.exe -m pip install --quiet --disable-pip-version-check --only-binary :all: numpy matplotlib
        }
    }
    else {
        if (-not (Test-Command uv)) { Stop-Install 'uv is installed and not on PATH yet: open a new PowerShell and run this again.' }
        & uv venv --quiet --clear --no-config --managed-python --python 3.13 .venv
        if ($LASTEXITCODE -eq 0) {
            & uv pip install --quiet --no-config --only-binary :all: --python .venv\Scripts\python.exe numpy matplotlib
        }
    }
    if (-not (Test-Venv)) { Stop-Install 'numpy and matplotlib did not install: see the message above. -NoPlot goes without them.' }
}

Write-Step "done, with doppler $have. Next: make run"
if ($packages -contains 'ezwinports.make') {
    Write-Step 'a PowerShell that says there is no make was open before it was installed: open a new one.'
}
