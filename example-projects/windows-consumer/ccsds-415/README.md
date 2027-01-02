# ccsds-415 — the 415.1-B-1 receiver from C++, on Windows

<!-- --8<-- [start:body] -->

The async DSSS receiver at the CCSDS 415.1-B-1 specification point, driven
from a C++17 program that links doppler statically from the zip of a doppler
release. It streams the point's scene through the receiver one chunk at a
time, takes the frames' data, checks itself, and prints one table. It is the program of
[the RPM project](https://doppler-dsp.github.io/doppler/example-projects/rpm-consumer/ccsds-415/),
whose page says what it runs, what it checks and what it measures; this one
builds it on Windows, x64 or ARM64, with clang-cl.

This receiver is set up for the CCSDS 415 link. For another link, use the
general `async_dsss_receiver` (`AsyncDsssReceiver` in Python): the same
receiver with every setting open. [The guide on receivers](https://doppler-dsp.github.io/doppler/guide/dsss-receivers/)
covers both.

## In Visual Studio

1. *Clone a repository*: `https://github.com/doppler-dsp/doppler`.
1. *File*, *Open*, *Folder*: `example-projects\windows-consumer\ccsds-415` in
    that clone.
1. Choose the startup item `ccsds415.exe` and start it.

For the same on a screen it needs the option `--console`. *Debug*, *Debug and
Launch Settings for ccsds415.exe* opens `launch.vs.json`: add
`"args": ["--console"]` to the program's entry.

The first configure fetches doppler's released package for this machine, so
there is nothing to install or build before. Visual Studio needs the workload
*Desktop development with C++* and its component *C++ Clang tools for Windows*.

## From PowerShell

On Windows 10 or 11, x64 or ARM64, from an ordinary PowerShell in any folder:

<!-- doc-version:start -->

```powershell
curl.exe -fsSL -o doppler.tar.gz https://github.com/doppler-dsp/doppler/archive/refs/tags/v0.96.0.tar.gz
tar.exe -xzf doppler.tar.gz --strip-components=3 `
  doppler-0.96.0/example-projects/windows-consumer/ccsds-415
Remove-Item doppler.tar.gz
cd ccsds-415
Set-ExecutionPolicy -Scope Process Bypass -Force
.\install-deps.ps1
make run
make plot
```

<!-- doc-version:end -->

The first commands get the project from the latest release, and this page
describes the development branch. The folder you downloaded has its own
`README.md`, which describes the version you have: if a command here is
missing there, follow that one.
If `tar.exe` finds no `windows-consumer` in the archive, that release is older
than this project. `Set-ExecutionPolicy` lets this one window run the
project's scripts, and changes nothing else.

`.\install-deps.ps1` leaves alone what is there: a Visual Studio of any
edition with clang-cl and CMake, a `make`, a Python 3.9 or newer. It names
what is missing first, and what will ask for an administrator, and then
installs it:

- the Visual Studio Build Tools and GNU make, through winget, with
    [just-runit](https://just-buildit.github.io/)'s installer and the list
    doppler itself is built from (`[dev.winget]` in its `bootstrap.toml`).
    That installer needs PowerShell 7, which comes first if it is missing;
- doppler's zip for this machine, from its GitHub release, in `.doppler\`;
- numpy and matplotlib for the plots, in `.venv\`, with uv's Python if the
    machine has none. uv keeps that Python outside the project's folder.

`-DryRun` only says what is missing, `-NoPlot` goes without Python, and
`-Help` lists the options. A second run changes nothing.

In the window that ran it, `make` works at once. One that was already open
before `make` was installed has to be opened anew.

`make run` prints the table, `make tui` shows the same on a screen at real
time, `make console` runs both carriers side by side on one, and `make plot`
runs it with its telemetry and draws that. No *Developer
PowerShell* is needed: `make.ps1` finds Visual Studio and calls its
`vcvarsall.bat` itself.

`make help` lists the settings. The program's own options go through `ARGS`,
for example `make run ARGS="--carrier hi --esn0 6"`; `--help` lists them.
`make.ps1` does the same without a `make`:
`powershell -ExecutionPolicy Bypass -File make.ps1 run`. Use it if `make` says
`No rule to make target 'run'`: GNU make finds no Makefile in a folder whose
path has a letter that Windows' own code page has not, such as `Łukasz` on an
English Windows.

## Another doppler

On a clone of the repository, the project may need something newer than the
released zip: `make run` then stops at a compile error that names something
doppler's headers do not have. If so, build one at the clone's root with
`make package-c-tarball VERSION=dev`, and here run
`.\install-deps.ps1 -Zip <the zip in dist>`. `PREFIX` names any
other install: `make run PREFIX=C:\doppler`.

In Visual Studio, give the zip to the preset you use: *Project*, *Edit CMake
Presets*, and add `"DOPPLER_ZIP": "C:/.../doppler-dev-windows-arm64.zip"` to its
`cacheVariables`.

## The files

The `.cpp`, `.hpp` and `.py` files are the same as the RPM project's. To change
one in the doppler repository, edit it there and run `make docs-relink`, which
copies the files `shared-files.txt` names. CI runs
that block as written, on Windows, against the zip of the same commit, with
no `make` on the machine when it starts.

<!-- --8<-- [end:body] -->
