# Python Install

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/install/python/">Read it on the documentation site</a>.
</p>

## pip

```sh
--8<-- "tests/install/pip-core.sh:install"
```

> [!NOTE]
> **No system libraries needed.**
>
> The wheel bundles all native dependencies — the streaming extension
> statically links a vendored copy of `nats.c`. `pip install` works
> out of the box on Linux (x86_64, aarch64), macOS (arm64) and Windows
> (x64), for Python 3.9+, and on Windows on Arm for Python 3.11+.

> [!NOTE]
> **Windows.**
>
> The Windows wheel is the same package as on Linux and macOS, including
> the NATS stream layer (`doppler.stream`, `doppler.wfm.StreamSink`) and
> the `wfmgen` command, which it has carried since
> [#1575](https://github.com/doppler-dsp/doppler/issues/1575).
>
> The x64 wheel needs a processor with SSE4.2 (`x86-64-v2`), as the x86_64
> wheel on Linux does.
>
> On Windows on Arm the wheel is native, and needs an ARM64 Python 3.11 or
> later, because NumPy publishes no ARM64 wheel for an older one. With 3.9
> or 3.10, use an x64 Python: it runs emulated and takes the x64 wheel.

## Verify

```sh
--8<-- "tests/install/pip-core.sh:verify"
```

## Optional extras

| Extra        | Install command                         | Adds                                                              |
| ------------ | --------------------------------------- | ----------------------------------------------------------------- |
| `cli`        | `pip install "doppler-dsp[cli]"`        | `doppler compose` pipeline orchestrator (pydantic, pyyaml, rich)  |
| `specan`     | `pip install "doppler-dsp[specan]"`     | Terminal spectrum analyzer (rich)                                 |
| `examples`   | `pip install "doppler-dsp[examples]"`   | What the example scripts draw and design with (matplotlib, scipy) |
| `specan-web` | `pip install "doppler-dsp[specan-web]"` | Browser spectrum analyzer (FastAPI + WebSocket)                   |

**Install multiple extras at once.**

```sh
--8<-- "tests/install/pip-extras.sh:multiple"
```
