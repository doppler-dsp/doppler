# find-tools.ps1 -- what make.ps1 and install-deps.ps1 both have to find.
# Dot-sourced; runs in Windows PowerShell 5.1 and in PowerShell 7.

# The machine's own architecture, as vcvarsall.bat names it. PROCESSOR_
# ARCHITEW6432 is set in a process that is emulated or 32-bit.
function Get-MachineArch {
    $a = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 }
         else { $env:PROCESSOR_ARCHITECTURE }
    if ($a -eq 'ARM64') { return 'arm64' }
    # An x64 PowerShell on an ARM64 Windows sees AMD64 in both.
    $os = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Environment').PROCESSOR_ARCHITECTURE
    if ($os -eq 'ARM64') { 'arm64' } else { 'x64' }
}

# The newest Visual Studio of any edition with clang-cl, this machine's C++
# libraries, and CMake and Ninja unless PATH has both: its folder, or nothing.
function Find-VisualStudio {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) { return }
    $libs = if ((Get-MachineArch) -eq 'arm64') { 'ARM64' } else { 'x86.x64' }
    $want = @('Microsoft.VisualStudio.Component.VC.Llvm.Clang',
        "Microsoft.VisualStudio.Component.VC.Tools.$libs")
    if (@(Get-Command cmake, ninja -CommandType Application -ErrorAction SilentlyContinue |
            Select-Object -Unique -ExpandProperty Name).Count -lt 2) {
        $want += 'Microsoft.VisualStudio.Component.VC.CMake.Project'
    }
    & $vswhere -latest -products '*' -property installationPath -requires $want |
        Select-Object -First 1
}

# The doppler install-deps.ps1 unpacked beside this file, or nothing.
function Find-Doppler {
    $d = Join-Path $PSScriptRoot '.doppler'
    if (Test-Path -LiteralPath (Join-Path $d 'lib\cmake\doppler')) { $d }
}

function Get-DopplerNeeded {
    (Select-String -LiteralPath (Join-Path $PSScriptRoot 'CMakeLists.txt') `
        -Pattern '^set\(DOPPLER_NEEDED ([0-9.]+)\)').Matches[0].Groups[1].Value
}

# A shared file: beside this one, or in the RPM project of a clone.
function Get-Shared([string]$Name) {
    $from = (Select-String -LiteralPath (Join-Path $PSScriptRoot 'shared-files.txt') `
        -Pattern '^from (.+)$').Matches[0].Groups[1].Value
    foreach ($d in $PSScriptRoot, (Join-Path $PSScriptRoot $from)) {
        $f = Join-Path $d $Name
        if (Test-Path -LiteralPath $f) { return $f }
    }
    [Console]::Error.WriteLine("$Name is missing. Get the project again with the first commands of its README.")
    exit 1
}

# Whether this Python runs plot.py: asked by `make plot`, and by
# install-deps.ps1 before it leaves a .venv\ alone. cmd discards what a
# Python that does not start prints.
function Test-PlotPython([string]$Python) {
    $needs = Get-Shared plot_needs.py
    & cmd.exe /d /c "`"$Python`" `"$needs`" >nul 2>&1"
    $LASTEXITCODE -eq 0
}
