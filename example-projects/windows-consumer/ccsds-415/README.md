# ccsds-415 — the 415.1-B-1 receiver from C++, on Windows

<!-- --8<-- [start:body] -->

The async DSSS receiver at the CCSDS 415.1-B-1 specification point, driven
from a C++17 program that links doppler statically from the zip of a doppler
release. It streams the point's scene through the receiver one chunk at a
time, captures every telemetry probe the receiver has to a file, checks
itself, and prints one table. It is the program of
[the RPM project](https://doppler-dsp.github.io/doppler/example-projects/rpm-consumer/ccsds-415/), whose page says
what it runs, what it checks and what it measures; this one builds it on
Windows, x64 or ARM64, with clang-cl.

## Build and run it

In this folder, from an ordinary PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File install-deps.ps1
```

It leaves alone what is there: a Visual Studio of any edition with clang-cl
and CMake, a `make`, a Python 3.9 or newer. It names what is missing first,
and what will ask for an administrator, and then installs it:

- the Visual Studio Build Tools and GNU make, through winget, with
    [just-runit](https://just-buildit.github.io/)'s installer and the list
    doppler itself is built from (`[dev.winget]` in its `bootstrap.toml`).
    That installer needs PowerShell 7, which comes first if it is missing;
- doppler's zip for this machine, from its GitHub release, in `.doppler\`;
- numpy and matplotlib for the plots, in `.venv\`, with uv's Python if the
    machine has none.

`-DryRun` only says what is missing, `-NoPlot` goes without Python, and
`-Help` lists the options. A second run changes nothing.

If it installed `make`, open a new PowerShell, which sees it. Then:

```powershell
make run
make tui
make check
make plot
```

`make run` prints the table, `make tui` draws the same run live, `make check`
measures the scene's Es/N0, and `make plot` draws what was captured. No
*Developer PowerShell* is needed: `make.ps1` finds Visual Studio and calls
its `vcvarsall.bat` itself. The first `make tui` also fetches and builds
FTXUI 7.0.3, a pinned and hashed release.

`make help` lists the settings. The program's own options go through `ARGS`,
for example `make run ARGS="--carrier hi --esn0 6"`; `--help` lists them.
Without a `make`, `powershell -ExecutionPolicy Bypass -File make.ps1 run`
does the same.

## Another doppler

On a clone of the repository, the project may need something newer than the
released zip. Build one at the clone's root with
`make package-c-tarball VERSION=dev`, and here run
`make install-deps DEPS_ARGS="-Zip <the zip in dist>"`. `PREFIX` names any
other install: `make run PREFIX=C:\doppler`.

## The files

`main.cpp`, `run.cpp`, `report.cpp`, `tui.cpp`, `scene_check.cpp` and
`plot.py` are the RPM project's own, listed in `shared-files.txt`: the
command that fetches this project unpacks them beside its other files, and a
clone's build takes them from the RPM project's folder. CI unpacks the
project with that command, on Windows, and builds it with nothing else
around it, against the zip of the same commit.

<!-- --8<-- [end:body] -->
