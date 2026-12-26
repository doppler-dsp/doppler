# Rust FFI

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/install/rust/">Read it on the documentation site</a>.
</p>

`ffi/rust/` provides idiomatic Rust wrappers around the C library.
All DSP logic runs in C; the crate is pure glue.

> [!NOTE]
> **Prerequisites.**
>
> - Rust toolchain — [rustup](https://rustup.rs/)
> - C library built first: `make build`

## Build and test

```sh
--8<-- "tests/install/rust-test.sh:test"
```

## Examples

```sh
--8<-- "tests/install/rust-test.sh:examples"
```

> [!TIP]
> **rpath on Linux/macOS.**
>
> `build.rs` bakes an rpath into each binary so they run without
> setting `LD_LIBRARY_PATH`.

## Modules

| Module | C functions wrapped                                                                    |
| ------ | -------------------------------------------------------------------------------------- |
| `acc`  | `dp_acc_f32_*`, `dp_acc_cf64_*`                                                        |
| `fft`  | `dp_fft_create`, `dp_fft_execute_cf32/cf64`                                            |
| `fir`  | `dp_fir_create`, `dp_fir_execute`                                                      |
| `lo`   | `dp_lo_create`, `dp_lo_steps`, `dp_lo_steps_ctrl`                                      |
| `nco`  | `dp_nco_create`, `dp_nco_steps_u32`, `dp_nco_steps_u32_scaled`, `dp_nco_steps_u32_ovf` |

## Using from another crate

```toml
[dependencies]
doppler = { path = "path/to/doppler/ffi/rust" }
```

## Sample types

| Rust type | C layout          | Description                               |
| --------- | ----------------- | ----------------------------------------- |
| `DpCf32`  | `float _Complex`  | `{i: f32, q: f32}` — `From<Complex<f32>>` |
| `DpCf64`  | `double _Complex` | `{i: f64, q: f64}` — `From<Complex<f64>>` |
| `DpCi8`   | `{int8_t i, q}`   | Complex i8 IQ pair                        |
| `DpCi16`  | `{int16_t i, q}`  | Complex i16 IQ pair                       |
| `DpCi32`  | `{int32_t i, q}`  | Complex i32 IQ pair                       |
