# C Quick Start

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/quickstart-c/">Read it on the documentation site</a>.
</p>

Get the library, build a small program against it three ways, and run it.
The commands below are the tested ones — copy them as they are.

## Get the library

No toolchain needed — [`jrx`](install/c.md#get-jrx) `get-doppler` grabs
the pre-built release tarball (headers + `libdoppler.a`/`.so` + the optional
stream component):

> [!TIP]
> **Don't have `jrx` yet?**
>
> Install it once, then run the command below:
>
> ```sh
> . <(curl -sSL https://just-buildit.github.io/get-jb.sh)
> ```
>
> It lands in `$HOME/.local/bin` and the leading `.` puts that on `PATH`
> for this shell. Details: [Get `jrx`](install/c.md#get-jrx).

```sh
jrx get-doppler                          # extracts to $HOME/.local/doppler
```

Other routes (manual tarball, custom prefixes, system install, building
from source): [Install → C Library](install/c.md).

## The consumer

Save this as `app.c` in an empty folder; the commands below build that
file. It is the FFT example plus one *optional* streaming call.
`dp_pub_*`/`dp_sub_*` live in the optional `libdoppler_stream`, and
publishing needs a running [NATS broker](install/broker.md); drop that call
and the `_stream` bits below for a core-only app (then the whole link line is
`libdoppler.a -lm -lpthread`):

```c
--8<-- "tests/install/stream-consumer/app.c:app"
```

## Compile it — three ways

Set the prefix once (wherever [`jrx get-doppler`](install/c.md#get-jrx)
extracted), then pick any face; they build the same program, so use whichever
matches your build system.

```sh
PREFIX="$HOME/.local/doppler"
```

=== "cc (static, self-contained)"

    ```sh
    --8<-- "tests/install/stream-consumer/build-three-ways.sh:cc"
    ```

=== "CMake"

    Save as `CMakeLists.txt` next to `app.c`:

    ```cmake
    --8<-- "tests/install/stream-consumer/CMakeLists.txt:cmake"
    ```

    then, from that folder:

    ```sh
    --8<-- "tests/install/stream-consumer/build-three-ways.sh:cmake-commands"
    ```

=== "pkg-config"

    ```sh
    --8<-- "tests/install/stream-consumer/build-three-ways.sh:pkg-config"
    ```

The `cc` face is static and self-contained. The CMake and pkg-config faces
link the shared libraries in `$PREFIX/lib`, which is not on the system loader
path, so each records where they are in the executable (an rpath): CMake does
it for you, and the pkg-config command says it with `-Wl,-rpath`. That is what
lets `./app` run as built. (After a `.deb`/`.rpm` install the library is
already on the loader path, so the flag is unnecessary there, and harmless.)
If you move the binary off this machine, or delete the prefix, set
`LD_LIBRARY_PATH` (`DYLD_LIBRARY_PATH` on macOS) or re-link.

## Next steps

- [C Examples](gallery/c-examples.md) — worked, runnable C programs for every
    major subsystem
- [Streaming Examples](gallery/streaming.md) — the NATS PUB/SUB wire
    layer in C and Python
- [C API Reference](c-api/index.md) — every header, generated from the
    Doxygen source
- [Install → C Library](install/c.md) — `find_package` details, static
    vs shared, custom prefixes
