<#
.SYNOPSIS
    The project's commands, for `make` and for a machine without one:
    powershell -ExecutionPolicy Bypass -File make.ps1 run

.DESCRIPTION
    Runs in Windows PowerShell 5.1 and in PowerShell 7. The build goes
    through a small .cmd file that calls Visual Studio's own vcvarsall.bat
    first, so no Developer PowerShell has to be open.

    Settings come from the environment, which is how the Makefile passes
    `make run ARGS='--carrier hi'` on:

      ARGS              the program's options (--help lists them)
      OUT               captures and plots (default build\out)
      PLOT_ARGS         --save writes PNGs rather than showing them
      DEPS_ARGS         install-deps.ps1's options
      V                 1 shows the build
      PREFIX            where doppler is (default: what install-deps got)
      CMAKE_ARGS        more CMake options
      CMAKE_BUILD_TYPE  default Release
      BUILD_DIR         default build
      PYTHON            plot.py's Python (default: .venv's)
#>
param([string]$Goal = 'help')

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 6 -and $env:PSModulePath -match 'PowerShell\\7') {
    # Started from PowerShell 7, 5.1 inherits its module path and then finds
    # none of its own commands (Get-FileHash, Expand-Archive).
    $env:PSModulePath = [Environment]::GetEnvironmentVariable('PSModulePath', 'Machine')
}
Set-Location -LiteralPath $PSScriptRoot

function Stop-Make([string]$Why) {
    [Console]::Error.WriteLine("make: $Why")
    exit 1
}
function Get-Setting([string]$Name, [string]$Default) {
    $v = [Environment]::GetEnvironmentVariable($Name)
    if ($v) { $v } else { $Default }
}
$build = Get-Setting BUILD_DIR 'build'
$out = Get-Setting OUT (Join-Path $build 'out')
$installDeps = 'powershell -ExecutionPolicy Bypass -File install-deps.ps1'

. (Join-Path $PSScriptRoot 'find-tools.ps1')

function Invoke-Build([switch]$Quiet, [switch]$Tui) {
    $vs = Find-VisualStudio
    if (-not $vs) { Stop-Make "there is no Visual Studio with clang-cl for this machine. Run: $installDeps" }
    $prefix = Get-Setting PREFIX (Find-Doppler)
    if (-not $prefix) { Stop-Make "there is no doppler here. Run: $installDeps" }
    if (-not (Test-Path -LiteralPath $prefix -PathType Container)) { Stop-Make "PREFIX: there is no folder $prefix" }
    $null = New-Item -ItemType Directory -Force $build
    $flags = Get-Setting CMAKE_ARGS ''
    if ($Tui) { $flags += ' -DCCSDS415_FETCH_FTXUI=ON' }
    $type = Get-Setting CMAKE_BUILD_TYPE 'Release'
    # A log for each run: a helper of Visual Studio's can outlive a build with
    # its log open, which then can be neither deleted nor written again.
    $log = Join-Path $build "build-$PID.log"
    $built = Join-Path $build 'built'
    $cmd = Join-Path $build 'build.cmd'
    # Visual Studio's own clang-cl, before any other LLVM on PATH: its C++
    # library refuses an older one.
    $arch = Get-MachineArch
    $llvm = "$vs\VC\Tools\Llvm\$(if ($arch -eq 'arm64') { 'ARM64' } else { 'x64' })\bin"
    # vcvarsall.bat otherwise starts a PowerShell for its telemetry, and one
    # that starts in this console, now in UTF-8, can give an old console window
    # a font that lacks the display's characters. No check in CI goes red
    # without this line: the CI machine never showed the fault.
    $env:VSCMD_SKIP_SENDTELEMETRY = '1'
    # cmd reads its files in an old code page, which has not every letter a
    # path may have. The environment has, so the file only names variables.
    $env:CCSDS415_VCVARS = "$vs\VC\Auxiliary\Build\vcvarsall.bat"
    $env:CCSDS415_LLVM = $llvm
    $env:CCSDS415_BUILD = $build
    $env:CCSDS415_PREFIX = (Resolve-Path -LiteralPath $prefix).Path -replace '\\', '/'
    $env:CCSDS415_FLAGS = $flags
    @(
        '@echo off'
        "call `"%CCSDS415_VCVARS%`" $arch >nul || exit /b 1"
        'set "PATH=%CCSDS415_LLVM%;%PATH%"'
        "cmake -S . -B `"%CCSDS415_BUILD%`" -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=$type `"-DCMAKE_PREFIX_PATH=%CCSDS415_PREFIX%`" %CCSDS415_FLAGS% || exit /b 1"
        'cmake --build "%CCSDS415_BUILD%"'
    ) | Out-File -LiteralPath $cmd -Encoding ascii
    if (-not $Quiet) {
        & cmd.exe /d /c $cmd
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        return
    }
    $new = -not (Test-Path (Join-Path $build 'ccsds415.exe')) -or -not (Test-Path $built) -or
        ($Tui -and -not (Test-Path (Join-Path $build 'ccsds415-tui.exe')))
    if (-not $new) {
        # Or a source was edited since the last build that passed.
        $since = (Get-Item -LiteralPath $built).LastWriteTime
        $sources = @('CMakeLists.txt') + @(Get-Content shared-files.txt | Where-Object { $_ -match '^\w+\.[ch]pp$' })
        $new = [bool]($sources | Where-Object { (Get-Item -LiteralPath (Get-Shared $_)).LastWriteTime -gt $since })
    }
    if ($new) { [Console]::Out.WriteLine("Building$([char]0x2026)") }
    Remove-Item (Join-Path $build 'build-*.log'), $built -ErrorAction SilentlyContinue
    # cmd does the redirection: PowerShell 5.1 turns a program's stderr lines
    # into error records.
    & cmd.exe /d /s /c "`"$cmd`" >`"$log`" 2>&1"
    if ($LASTEXITCODE -ne 0) {
        $rc = $LASTEXITCODE
        Get-Content -LiteralPath $log | ForEach-Object { [Console]::Out.WriteLine($_) }
        exit $rc
    }
    $null = New-Item -ItemType File -Force $built
}

# Runs one of the programs, its options split as cmd splits them.
function Invoke-Program([string]$Name, [string]$Options) {
    $env:CCSDS415_EXE = Join-Path $build "$Name.exe"
    $env:CCSDS415_OPTIONS = $Options
    $cmd = Join-Path $build 'run.cmd'
    '@"%CCSDS415_EXE%" %CCSDS415_OPTIONS%' | Out-File -LiteralPath $cmd -Encoding ascii
    & cmd.exe /d /c $cmd
    exit $LASTEXITCODE
}

$quiet = -not (Get-Setting V '')
$options = "--out `"$out`" $(Get-Setting ARGS '')"
# The table and the display have characters no old code page has.
$before = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
    switch ($Goal) {
        'install-deps' {
            $deps = @((Get-Setting DEPS_ARGS '') -split ' ' | Where-Object { $_ })
            & powershell -NoProfile -ExecutionPolicy Bypass -File install-deps.ps1 @deps
            exit $LASTEXITCODE
        }
        'build' { Invoke-Build }
        'run' {
            Invoke-Build -Quiet:$quiet
            $null = New-Item -ItemType Directory -Force $out
            Invoke-Program ccsds415 $options
        }
        'check' {
            Invoke-Build -Quiet:$quiet
            Invoke-Program ccsds415-scene-check ''
        }
        'tui' {
            Invoke-Build -Quiet:$quiet -Tui
            $null = New-Item -ItemType Directory -Force $out
            Invoke-Program ccsds415-tui $options
        }
        'plot' {
            $python = Get-Setting PYTHON '.venv\Scripts\python.exe'
            $ok = $false
            if (Get-Command $python -ErrorAction SilentlyContinue) {
                $ok = Test-PlotPython $python
            }
            if (-not $ok) { Stop-Make "plot needs Python 3.9 or newer with numpy and matplotlib. Run: $installDeps" }
            $env:PYTHONUTF8 = '1' # it prints the folder's name
            $plotArgs = @((Get-Setting PLOT_ARGS '') -split ' ' | Where-Object { $_ })
            & $python (Get-Shared plot.py) $out @plotArgs
            exit $LASTEXITCODE
        }
        'clean' {
            if (Test-Path -LiteralPath $build) { Remove-Item -Recurse -Force -LiteralPath $build }
        }
        'help' {
            @'
windows-consumer/ccsds-415 -- the 415.1-B-1 receiver from C++, on Windows

  make install-deps       install what the project needs
  make build              configure and compile
  make run                build, then run and self-check
  make check              measure the scene's Es/N0
  make tui                the same run drawn live
  make plot               plot the captures
  make clean              remove build\

  DEPS_ARGS='<options>'   install-deps.ps1's options (-Help lists them)
  PREFIX=<dir>            where doppler is, if not from install-deps
  CMAKE_ARGS='<flags>'    more CMake options
  ARGS='<options>'        the program's options (--help lists them)
  OUT=<dir>               captures and plots (default build\out)
  PLOT_ARGS=--save        write PNGs rather than showing them
  V=1                     show the build
'@
        }
        default { Stop-Make "no goal '$Goal': make help lists them" }
    }
}
finally { [Console]::OutputEncoding = $before }
