# Build from Source

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/install/source/">Read it on the documentation site</a>.
</p>

## Get the source

Clone the release you want to build:

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=clones the repository -->

```sh
git clone --branch v0.96.0 https://github.com/doppler-dsp/doppler && cd doppler
```

<!-- doc-version:end -->

## Prerequisites

| Tool       | Minimum | Notes                                                                                                                                                                    |
| ---------- | ------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| CMake      | 3.16    |                                                                                                                                                                          |
| C compiler | C99     | GCC or Clang — builds the entire core library, including the optional NATS stream component (`libdoppler_stream`, vendors `nats.c`). No C++ compiler is needed anywhere. |

> [!NOTE]
> **Python extensions.**
>
> `make pyext` additionally requires Python 3.9+ with development
> headers and NumPy.

> [!WARNING]
> **Your own program, with Clang 23.1.**
>
> Clang 23.1, up to 23.1.8 at least, compiles some loops into wrong code
> from `-O2` on. doppler's build turns the optimizer pass at fault off for
> doppler. It cannot do so for your program: add
> `-mllvm=-enable-dfa-jump-thread=false` to your own compiler options. The
> code in doppler's headers was not changed by that pass in any program we
> tried; your own loops can be. What happened to doppler is in
> [#4318](https://github.com/doppler-dsp/doppler/issues/4318).

### Ubuntu / Debian

```sh
--8<-- "tests/install/build-apt-deps.sh:install"
```

### Arch (incl. Manjaro, EndeavourOS, CachyOS)

```sh
--8<-- "tests/install/build-pacman-deps.sh:install"
```

### Fedora / RHEL (incl. Rocky, AlmaLinux)

On RHEL, Rocky, AlmaLinux and CentOS Stream, `ccache` is in EPEL, so add that
first. Fedora needs no such step, and `make install-deps` does it by itself.

<!-- docs-snippet: no-exec=changes the system's package sources -->

```sh
sudo dnf install epel-release
```

```sh
--8<-- "tests/install/build-dnf-deps.sh:install"
```

On version 8 of these, `python3` is 3.6, which is too old for `make test` and
`make pyext`. They then take a newer Python from uv, which `make install-deps`
installs. If you installed the packages by hand, add it:

<!-- docs-snippet: no-exec=installs uv into ~/.local/bin -->

```sh
make install-uv-pin
```

### openSUSE (Leap / Tumbleweed)

```sh
--8<-- "tests/install/build-zypper-deps.sh:install"
```

### macOS

```sh
--8<-- "tests/install/build-brew-deps.sh:install"
```

### Windows

The **C library** builds natively on Windows and its full C test suite
passes, with either of clang's two drivers against the MSVC runtime:
`clang-cl` (the MSVC-style one, which `make` uses) and `clang`. MSVC's own
`cl.exe` **cannot** build doppler: it has no C99 `_Complex`, and the public
complex header stops the build with an `#error` saying so.

An x64 build is for processors with SSE4.2 (`x86-64-v2`), as on Linux;
`-DENABLE_SIMD=OFF` builds without it, and slower.

From PowerShell, in the clone (`winget install Git.Git` first, if the box has
no `git` to clone with), install what the build needs. This takes
[`jrx`](https://just-buildit.github.io/) and then `bootstrap.toml`'s
`[dev.winget]` list: GNU make, uv, Git, and the Visual Studio Build Tools
with clang-cl, CMake, Ninja and the Windows SDK:

```powershell
irm https://just-buildit.github.io/get-jb.ps1 | iex
jrx install-deps -Group dev
```

Open a **new** PowerShell, so that it sees what was installed, and build the
library and run the C tests:

```powershell
make test
```

It needs no *Developer PowerShell*: on Windows the Makefile picks clang-cl
and Ninja, loads the MSVC environment, and runs its recipes with the shell
that comes with Git. If one of them is missing it stops and names it.

Four of the C tests need a [NATS broker](broker.md) and are skipped without
one. To run them too, install the `nats` group, open a new PowerShell, and
start the broker first:

```powershell
jrx install-deps -Group nats
make nats-up
make test
make nats-down
```

Then the Python extensions and their tests:

```powershell
make pyext
make test-python
```

Any uv will do. doppler pins one version, because `uv.lock` depends on the uv
that writes it, and winget installs the newest. So `make` fetches the pinned
uv into your cache the first time, uses that one, and leaves yours as it is.

On Windows on Arm the same commands build for ARM64, and `make` asks uv for an
ARM64 Python. That needs the ARM64 libraries as well, about 400 MB to
download, so install them after the `dev` group. It changes the Build Tools
`dev` installed, which takes an administrator: expect a UAC prompt.

```powershell
jrx install-deps -Group dev-arm64
```

To build for x64 there instead, which runs emulated and needs only the `dev`
group, set `MSVC_ARCH` on every command:

```powershell
make test MSVC_ARCH=x64
make pyext MSVC_ARCH=x64
make test-python MSVC_ARCH=x64
```

The two architectures share `build/`. When it holds the other one, `make`
stops and says so, and `make clean` removes it. Two things need the x64 build:
Python 3.9 and 3.10, for which NumPy publishes no ARM64 wheel, and
`make lint-clang-tidy`, because clang-tidy publishes none at all.
`make toolchain-versions` prints which architecture is built, and what chose
it.

Without `make`, use CMake from a *Developer PowerShell for VS* (x64), which
puts the SDK and the linker on the path:

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl
cmake --build build
ctest --test-dir build --output-on-failure
```

The `make` build is `ci.yml`'s Windows job (`build-and-test-windows`),
which is **binding**, and it is what every release publishes as
`doppler-<version>-windows-x86_64.zip`, with `windows-arm64` beside it from
the native ARM64 build — see
[Install the C library → Windows](c.md#windows) to use it without building.
The GNU `clang` driver runs in `.github/workflows/windows.yml`, a non-binding
reference leg, on pushes to `main` and on pull requests that touch the C.
For Python on Windows, `pip install doppler-dsp` installs a pre-built wheel;
see [Install for Python](python.md). On Windows the static library is
`doppler_static.lib`, because `doppler.lib` is already the DLL's import
library. The CMake target names (`doppler::doppler`, `doppler::doppler-static`)
are the same on every platform.

The NATS stream layer (`libdoppler_stream`, `dp_pub_*` / `dp_sub_*`),
`doppler.stream` and the wfm `StreamSink` build on Windows with clang-cl,
using the vendored nats.c's own Windows port. The static stream library is
`doppler_stream_static.lib` there, for the same reason as the core's. A build
with the GNU `clang` driver leaves the stream layer out: nats.c's CMake passes
MSVC-style flags on every Windows build.

The `wfmgen` generator (`dp_doppler_wfmgen`) is in the Windows library, and
the `wfmgen` CLI and the streaming C examples build wherever the stream layer
does.

**Not available on Windows yet.** These are not ported, and CMake leaves them
out of a Windows build rather than failing:

- the Rust crate, which is built and tested on Linux and macOS only;
- a few tests of POSIX-only behaviour: signal chaining in `dp_interrupt`
    (Windows has no `sigaction`), and the async DSSS pool's memory soak, which
    reads `getrusage`.

Each carve-out is tracked on
[#1364](https://github.com/doppler-dsp/doppler/issues/1364).

## Build

```sh
--8<-- "tests/install/build-source.sh:make"
```

Or directly with CMake:

```sh
--8<-- "tests/install/build-source.sh:cmake"
```

> [!TIP]
> **Maximum performance.**
>
> `make blazing` adds `-march=native` to enable all CPU extensions
> (AVX2, NEON, SVE, …) for the current machine. Binaries built this
> way are **not portable** to other machines.

## CMake options

| Option               | Default | Description                                              |
| -------------------- | ------- | -------------------------------------------------------- |
| `BUILD_PYTHON`       | `OFF`   | Build Python C extensions (`make pyext` enables this)    |
| `ENABLE_SIMD`        | `ON`    | SIMD / fast-math flags (disable for strict portability)  |
| `Python3_EXECUTABLE` | auto    | Override Python interpreter (ensures correct ABI suffix) |

Example — build Python extensions against a specific interpreter:

```sh
--8<-- "tests/install/build-source.sh:cmake-python"
```

## Make targets

| Target             | Description                                 |
| ------------------ | ------------------------------------------- |
| `make`             | Configure + build (Release)                 |
| `make pyext`       | Build Python extensions into `src/doppler/` |
| `make test`        | Build + run the CTest suite                 |
| `make test-python` | Run pytest                                  |
| `make test-all`    | CTest + pytest + example smoke tests        |
| `make test-rust`   | Build C library + run Rust FFI tests        |
| `make bench`       | Run C + Python benchmarks on this machine   |
| `make debug`       | Debug build (no clean)                      |
| `make release`     | Clean + Release build                       |
| `make blazing`     | Clean + Release + `-march=native`           |
| `make clean`       | Remove `build/` and compiled `.so` files    |
| `make help`        | Show all targets and overrides              |
