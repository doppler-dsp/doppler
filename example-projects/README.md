# example-projects — doppler seen from the outside

Self-contained projects that consume doppler the way you would: their
own `CMakeLists.txt`, their own `Makefile`, `find_package(doppler)` against an
install rather than a path into this source tree.

That is what separates them from [`native/examples/`](https://github.com/doppler-dsp/doppler/tree/v0.95.0/native/examples),
which builds against this repo's headers and links its targets directly.
Those demonstrate the API; these demonstrate *depending on it*.

| project                                                      | what it is for                                                                                                                                               |
| ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| [`consumer/`](consumer/)                                     | The smallest project that links doppler. Start here if you are adding doppler to an existing build.                                                          |
| [`standalone/`](standalone/)                                 | One AWGN call, in C and in Python. The only one that can build against a doppler **build tree**, with no install step.                                       |
| [`burst-pipeline/`](burst-pipeline/)                         | A burst waveform end to end: describe a frame, generate the train, sweep it through a `Plan`, write BLUE, read it back.                                      |
| [`uno-q/`](uno-q/)                                           | An RTL-SDR front end: `cu8` → `U8ToF32` → DDC → PSD, self-testing or live from a dongle. Measured on an Arduino UNO Q.                                       |
| [`rpm-consumer/ccsds-415/`](rpm-consumer/ccsds-415/)         | The async DSSS receiver at the CCSDS 415.1-B-1 point, from C++, linked statically from the `-devel` RPM: chunked, timed, its telemetry captured and plotted. |
| [`windows-consumer/ccsds-415/`](windows-consumer/ccsds-415/) | The same program on Windows, x64 or ARM64, from an ordinary PowerShell, against the release's zip.                                                           |

`rpm-consumer/` and `windows-consumer/` are families: each directory under
them is its own project, with its own page. Each project has a `README.md` and takes the same three
commands:

<!-- docs-snippet: skip=run inside any one project; each project's own page checks these goals against its Makefile -->

```sh
make build      # configure and compile
make run        # build, then run it
make clean
```

`make help` in any of them lists the knobs. `PREFIX=<dir>` points at an
install; `standalone` additionally takes `DOPPLER_BUILD_DIR=<dir>`.

## They are gated, not merely present

Each is built and run in CI, so a directory users are told to copy keeps
building the way they will build it:

| project                         | gate                                | how                                                                                                |
| ------------------------------- | ----------------------------------- | -------------------------------------------------------------------------------------------------- |
| `consumer/`                     | `make link-check`                   | bare `cc` against `libdoppler.a` with `-lm -lpthread`                                              |
| `standalone/`                   | `make test-examples-c`              | `make -C example-projects/standalone run`                                                          |
| `burst-pipeline/`               | `make burst-pipeline-check`         | `make -C example-projects/burst-pipeline run`, both link modes                                     |
| `uno-q/`                        | `make uno-q-check`                  | `make -C example-projects/uno-q run`, both link modes                                              |
| `uno-q/` (NATS)                 | `make uno-q-nats-check`             | `make -C example-projects/uno-q nats-check`: pub/sub + push/pull against a broker                  |
| `rpm-consumer/ccsds-415/`       | `make rpm-consumer-check`           | `make -C example-projects/rpm-consumer/ccsds-415 run plot` against an install prefix               |
| `rpm-consumer/ccsds-415/` (RPM) | `make package-linux-smoke`          | its `make run` against the installed RPM, on Fedora and EL8                                        |
| `windows-consumer/ccsds-415/`   | `tests/install/windows-project.ps1` | its page's fetch command and its README's commands, on Windows, against the zip of the same commit |

Those run the same `make` command this file tells you to use, so the
documented path is the tested one — a gate that configured CMake its own way
would prove something adjacent to what you are about to type.

`consumer/` is deliberately the exception. `link-check` spells the compiler
line out by hand because its whole question is *what does a downstream typing
the documented command get* — routing it through a Makefile would make it
agree with itself rather than with the docs. `tests/install/release-smoke.sh`
additionally builds this same program all three ways (CMake, `cc`,
`pkg-config`) against a published release tarball.
