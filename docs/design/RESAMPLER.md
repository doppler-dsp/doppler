---
description: "polyphase resampler architecture, testing, and performance optimizations"
---

# Continuously Variable Resampler

- Any rate change: from imperceptible to several orders of magnitude
- 32-bit resolution

**This page has two parts.** [Architecture](#architecture) and
[Testing](#testing) describe the polyphase resampler as shipped (the
`resamp` core behind `Resampler`/`RateConverter` — see the
[gallery walkthrough](../gallery/rate-converter.md) and the
[Python API](../guide/resampling.md)). [Performance Optimizations](#performance-optimizations)
is a Day-1 brainstorm, not a description of what ships today. In particular,
today's Farrow-family interpolator (`native/src/farrow/farrow_core.c`, used
by the timing loop and `Farrow.delay`) is a simple selectable-order Lagrange
form (linear / piecewise-parabolic / cubic) — **not** the DPMFS structure
Idea 1 proposes below. DPMFS itself *was* built and shipped as
`doppler.polyphase.ResamplerDpmfs` in v0.2.6, then removed in v0.3.0,
with all of `doppler.polyphase`, in favor of the simpler, always-sufficient
`Resampler` fixed-bank design: its built-in 4096-phase × 19-tap Kaiser
bank (about 60 dB rejection) needs no coefficient design step, and a
tighter one is passed as `bank=` — so
Idea 1 below is a tried, shipped, and retired approach, not an untried one.

# Architecture

## Interpolator (r = Fout/Fin ≥ 1, output-driven)

- NCO step = 1/r of a period per output tick
- Every output tick: select polyphase branch from NCO phase,
    dot-product with delay line, emit one output sample
- **Emit first, then load when the accumulator fails to advance:**
    `u(k) <= u(k-1)`, not a carry-out

> [!WARNING]
> **The load test is `<=`, and that is the whole `r == 1` story.**
>
> A step of one full period per tick is `2^32`, which **is zero** in the
> phase word — so at `r == 1` the accumulator never moves, a carry-out
> never fires, and a `<` test loads nothing. Equality is what decodes "a
> full period elapsed": one input loads per output, one arm is used
> forever, and `r == 1` falls out of the general rule as a single all-pass
> filter rather than needing a `memcpy` special case.
>
> Thirty-two bits are *sufficient* precisely because of this. `u(k) <= u(k-1)` is an exact integer comparison, so nothing is lost at the
> boundary and widening the accumulator would be avoiding the rule instead
> of using it.
>
> The ordering matters as much as the test. Nothing enters an
> interpolator's delay line without a load request: a tick emits, the
> accumulator fails to advance, and only *then* is an input consumed.
> Pushing on entry is an unrequested load and shows up as exactly one
> sample of group-delay difference between the block and per-sample entry
> points.

**The step is cut to 32 bits, and the cut accumulates.** The rate `execute`
runs at is the step's, `dp_resamp_get_actual_rate()`; `dp_resamp_get_rate()` is
the one asked for. They differ by less than `2^-32` of a sample a tick, which no
block shows. A caller that counts outputs for minutes and maps them back to the
input does see it: at 11 million ticks a second the bound is one sample in
6.5 minutes (`2^32 / 11e6` s). So it divides by the actual rate.
The control forms take a step from the asked rate and the control at each
output, and the actual rate does not describe them.

**The same step says how much room a block needs.**
`dp_resamp_execute_max_out(r, n)` counts the ticks that load `n` inputs from
phase 0, `ceil(n * 2^32 / step)`: a later phase is nearer its next load and
emits no more. The decimator stops offering input once `out` is full, so there
the last input needs a place free even when it emits nothing. Both hold for any
phase, so a caller sizes one buffer before the first block and keeps it until
the rate changes. `dp_RateConverter_execute_max_out()` passes the length through
its stages and asks the resampler for the last one. A matched converter's last
stage runs on the control port, where a steered call can leave a sample ahead of
its request. The next block then owes that sample's output too, so its caller
asks again after a steered call.

```
                                  ┌────────────────────────────┐
                                  │   Polyphase filter bank    │
                                  │                            │
                    *** phase ────|────────► h[0..N-1]         │
                                  └─────────────┬──────────────┘
                                                │ h
                                                ▼
x[n] ──► push ──► [ delay line, N taps ] ──dot(ptr, h)──► y[k]
           ▲                                    │
           │                                    │
           └──── on overflow ◄── NCO (freq=1/r) ┘
                                  │
                                  └──► phase ***
```

**Per output tick:**

1. Look up branch: `h = bank[phase >> (32 − log₂L)]`
1. Compute and emit: `y[k] = Σ delay[j] · h[j]`, j = 0 … N−1
1. Advance the accumulator: `u ← u + inc`
1. If `u <= u_prev`: `delay.push(x[next])`; advance input pointer

**Arm direction.** The phase word runs forward, so the sampling instant moves
*ahead* of the newest loaded sample and the filter must reach *less* far back:
arm `p` is a **lag** of `p/L` of one input interval, and the family descends.
The default Kaiser bank has this by construction (arm `p` peaks at tap
`(halflen − p)/L`); a hand-built bank — a matched pulse bank, say — has to be
laid out the same way or the arm and the accumulator fight, and the effective
sampling instant becomes a sawtooth that still "works" and merely jitters. See
`rc_build_bank()` in `RateConverter_core.c` for the derivation from the
matched-filter identity.

## How a long call reads its samples

One output a push is the rule above, and for a long call it is the slow way to
run it. The dot product loads a vector of samples of which the newest was
stored a moment before, by itself. A processor hands a store on to a later load
only when the store covers the load; here it does not, so the load waits until
the store has reached the cache. On x86-64 that wait was up to three quarters
of the filter's time.

So on x86-64 a long call copies a block of inputs to the stack first, newest at
the lowest address as in the ring, and lets the window walk down over it. At the
end the ring gets the samples that pushing one by one would have left. The two
half-band decimators, `HalfbandDecimator` and the real-input
`HalfbandDecimatorR2C`, do it with one block for the even samples and one for
the odd: `native/inc/doppler/hbdecim/hbdecim_private.h` holds it once for both.
The interpolator does it in `execute()` and `dp_resamp_interp_fill()`.

- **The result does not depend on the call.** An output, a count and a saved
    state are the same to the bit however a stream is cut into calls. The C
    tests of the three objects hold this, for lengths and room around every
    edge of a block.
- **A half-band adds up every output in one place**, for a long call and for a
    single sample. Of two compiled copies of a sum, one may add the products in
    another order, and the last bits then differ.
- **A block starts where it pays.** In the half-bands that is 16 pairs; from 3
    pairs on, those that fit the ring together are filtered together. In the
    interpolator it is 8 inputs.
- **A filter of more than 128 taps stays with the ring**, which bounds the
    stack a call uses.
- **The half-bands filter in place**, `out` and `in` being one buffer: each
    block is read whole before its outputs are written.

On other processors every call reads from the ring, a pair or an input at a
time. On a Snapdragon X2 the interpolator gains next to nothing by blocks. The
half-bands by themselves do gain with Clang, but the choice between the two ways
costs a receiver more, whose half-band runs in calls of a pair or two.

`validate_resample_call_length` prints the cost of an input sample by the
length of the call, and its `--check` holds the first point.

What the repository's benchmarks took, as a part of their time before, in the
portable build and, after the slash, in one for the machine's own instruction
set. Each is the median over 16 links of the same build with its objects in
random order, since the order alone moves some rows by several percent.
`make bench-ab` prints the same rows for one order.

| call                             | x86-64 (Zen 5), gcc | x86-64, Clang | ARM64 (Snapdragon X2), gcc | ARM64, Clang |
| -------------------------------- | ------------------- | ------------- | -------------------------- | ------------ |
| `RateSync`, 4 samples a symbol   | 0.69 / 0.59         | 0.71 / 0.69   | 0.90                       | 0.94         |
| `RateSync`, 8 samples a symbol   | 0.49 / 0.42         | 0.51 / 0.48   | 0.62                       | 0.70         |
| `DDC` at a rate of 0.25          | 0.61 / 0.42         | 0.65 / 0.65   | 0.99                       | 0.95         |
| `Ddcr` at a rate of 0.25         | 0.49 / 0.40         | 0.50 / 0.50   | 1.01                       | 0.98         |
| `RateConverter` at a rate of 0.5 | 0.56 / 0.37         | 0.58 / 0.60   | 0.97                       | level        |
| `RateConverter` at a rate of 2   | 0.49 / 0.38         | 0.50 / 0.45   | 1.00                       | level        |

**What got slower is a half-band on short calls, on x86-64 only.** By
itself, called with 1 to 4 samples at a time, it takes 2 to 28% longer, most at
one sample. `execute_ctrl_push()`, which is one sample a call, took up to 15.9%
longer at a rate of 0.25. That was `Ddcr` in the portable build with Clang;
`DDC` took 10.2%, and with gcc it was 4.2% and 4.7%. Built for the machine, it
was 6.6% and 9.1% with Clang, and with gcc level and 3.2%. On ARM64 the
half-bands are level and that call took up to 3.4% longer.

A half-band of 31 to 127 taps needs longer calls before blocks pay, and is
slower until then, by itself and on x86-64 only. In the portable build with
Clang, complex input took 8 to 26% longer in calls of 32 samples from 33 taps
on, and up to 13% in calls of 256. At 4,096 samples it gained with 33 and 47
taps (23 and 8% less), and from 63 taps on took 0 to 3% longer. With gcc it was
up to 9% at 32 samples; at 8 and 16 it was 12 and 4% with 31 taps, and 15 to 16%
with 64. Real input took up to 10% longer at 8 to 16.

One longer call got slower as well: `AsyncDsssReceiver`'s slowest push, the one
that ends a search dwell. In the benchmark's row for 415.1 at 2.8 GHz it took
4.1% longer in the portable build with Clang on x86-64, and 3.0% at 2.2 GHz. In
the build for the machine it was level, 1.7% less to 0.5% more.

## Decimator (r = Fout/Fin < 1, input-driven, transposed form)

- NCO frequency = r (overflows once per output sample emitted)
- Every input tick: scalar `x[n]` × all N branch coefficients,
    products accumulate in N integrate-and-dump (I&D) registers
- On NCO overflow: dump all N I&D values into a transposed tapped
    delay line, shift the line, emit one output sample, reset I&D

```
     ┌────────────────────────────┐
     │   Polyphase filter bank    │
     │                            │
     │  phase ──► h[0..N-1]       │
     └─────────────┬──────────────┘
                   │ h (reversed, scaled by r)
                   ▼
         x[n] ──► (×) ──► [ N integrate-and-dump registers ]
                   │                     │
                   │            on overflow: dump + reset
                   │                     │
                   │                     ▼
                   │       d[N-1]     d[N-2]       d[1]       d[0]
                   │         │  ┌───┐   │           |   ┌───┐   │
                   │         └─►│ T ├─►(+)─► ··· ─►(+)─►│ T ├─►(+)──► y[k]
                   │            └───┘                   └───┘
                   │
              NCO (freq=r) ──► phase
```

**Per input tick:**

1. Advance NCO → `(phase, overflow)`
1. Look up branch: `h = bank[phase >> (32 − log₂L)]`
1. Accumulate: `iad[j] += x[n] · h[j]`, j = 0 … N−1
1. If overflow:
    - `d = iad;  iad = 0` (dump and reset)
    - Shift transposed delay line and emit:
        ```
        y[k]     = d[0] + s[0]
        s[0]     = d[1] + s[1]
          ⋮
        s[N−3]   = d[N−2] + s[N−2]
        s[N−2]   = d[N−1]
        ```
    - Emit `y[k]`

**The built-in bank's loop.** At 19 taps, `decim_run_19()` keeps the I&D and
delay-line registers as one set of sums, `y[j] = d[j] + s[j]`, in ten vector
registers: an arm is added in its own order, and an output is a one-lane
shift. The phase word is the scalar loop's, and the sums are the same
products added in another order: `test_resamp_core` §23 holds both loops to
an integer phase model and to a double-precision sum of the bank. Any other
tap count runs the scalar loop. The arm is read as five vectors of four, one
float past its end, so the bank `execute` reads carries one spare zero after
its last arm. A state saved with the delay line running, by the scalar loop
or by a release before this one, resumes in it.

Two other ways to speed up a search that correlates after resampling were
tried and not taken
([doppler#3970](https://github.com/doppler-dsp/doppler/issues/3970)): a
shorter filter, which gives up alias rejection, and
resampling inside the code period's own transform, whose length there is not
a whole number of input samples. Keeping the filter speeds up every caller
that decimates with it.

**Where the interpolator's inner loop sits in memory.** On aarch64 it is 32
bytes long and has two speeds, by where the linker puts it in a 64-byte
cache line. At commit 22cff8a82, on a Snapdragon X2 Elite (gcc 15), the
`execute[rate=1.0001,block=20480]` row's median over 16
starts, in input samples per second:

| C flags                                             | loop starts at | row       |
| --------------------------------------------------- | -------------- | --------- |
| `-falign-functions=64`                              | byte 0         | 335 MSa/s |
| `-falign-functions=64 -fpatchable-function-entry=8` | byte 32        | 314 MSa/s |

```sh
make build CMAKE_ARGS="-DDOPPLER_NATIVE=OFF -DCMAKE_C_FLAGS='<the flags>'"
make bench-levels VARIANT=portable N=16 COMPONENTS=resamp
objdump -d --disassemble=dp_resamp_execute \
    build/native/src/resamp/bench_resamp_core
```

The second row's eight no-ops only move the code, so an edit anywhere above
the loop can turn the slow speed on. Why that position is slow is not known.

The loop is left where the linker puts it. Aligning this file's loops, with

```cmake
dp_gnu_source_options(SOURCES resamp_core.c OPTIONS -falign-loops=64)
```

in `native/src/resamp/CMakeLists.txt`, holds it at byte 0, but slows other
callers of the same file on the same machine: `make bench-ab` of a commit
with that line against its parent reads the three `doppler_channel` rows 4 to
5% slower and the four root-raised-cosine `wfm_synth` rows 6 to 7% slower, in
two runs out of two.

## The built-in bank is one table

What a caller may rely on is the header's: `dp_Resampler_create()` and
`dp_Resampler_create_custom()` (`Resampler_core.h`), and
`dp_resamp_create()` (`resamp_core.h`) beneath them. This is why it is so.

The bank does not depend on the rate, so every resampler built without a
bank of its own can read the same 4096 x 19 table (`def_bank`,
`resamp_core.c`). The first create computes it under `dp_once()`
([#3775](https://github.com/doppler-dsp/doppler/issues/3775)).

- **It is static, not allocated.** Its size is fixed at compile time
    (4096 x 19 floats and one spare zero) and building it cannot fail, so
    `create()` gains no new way to fail and the table needs no owner to free
    it. A counted, allocated one would free it with the last resampler and
    compute it again for the next.
- **It is not committed as a generated table.** The design functions are the
    library's own, and a copy of their output would be a second source.
- **It is one a linked image, not one a process.** Each program, shared
    library and Python extension module that links the resampler has its own.
- **It is never written again.** A state holds it as `const`.
- **A bank passed in is the state's own.** The copy is in `bank_own`, and
    `dp_resamp_destroy()` frees that, never `bank`; it is NULL on a default
    resampler.

`test_resamp_core.c` section 22 holds the sharing and the ownership, and
`test_dp_once.c` the first create from eight threads. A create after the
first is timed by the benchmark row `resamp::create[default]`.

# Testing

- Python reference implementation made with native components
- Reference validation
    - Passband flatness
    - Stopband / alias attenuation

## Interpolator Test Procedure

- Purpose: validate passband flatness and image / artifact suppression.
- Rate change = Fout/Fin = r = 2.0333
- Method: two complex tones at 0.1·Fin and 0.4·Fin, both of which
    should appear in the output unmolested
- Measure
    - Frequency of each tone: f/r ± measurement error
    - Amplitude: ±0.1 dB
    - Relative level of largest non-tone peak: ≤ −60 dBc

## Decimator Test Procedure

- Purpose: validate passband flatness and alias rejection.
- Rate change = Fout/Fin = r = 0.50333
- Method: two complex tones at 0.4·Fout and 0.6·Fout — tone 1 lands
    in the passband; tone 2 is above Nyquist_out and must be rejected
    by the anti-alias filter before it can fold back
- Measure
    - Frequency of tone 1: 0.4 ± measurement error
    - Amplitude of tone 1: ±0.1 dB
    - Relative level of largest non-tone peak: ≤ −60 dBc

# Performance Optimizations

**Status:** proposed future work from the project's earliest design pass.
The benchmark numbers under "Current numbers" reflect the *shipped*
polyphase resampler, not any of Ideas 1–5. Idea 1 (DPMFS) is the exception —
it *was* built and shipped as `ResamplerDpmfs`, then removed in v0.3.0 (see
the note above) — and Idea 4 (halfband cascade) ships as `RateConverter`'s
planner; Ideas 2, 3 and 5 remain untried.

## Current numbers (cf32, AVX-512, -march=native)

| filter        | rate  | mode   | MSa/s |
| ------------- | ----- | ------ | ----- |
| 80 dB, L=4096 | 4.0×  | interp | 48.5  |
| 80 dB, L=4096 | 0.25× | decim  | 145.4 |
| 65 dB, L=1024 | 4.0×  | interp | 47.8  |
| 65 dB, L=1024 | 0.25× | decim  | 126.2 |

The 80 dB filter's coefficient table is 304 KB — spills past L2.
Branch strides at rate=0.25× jump 1024 rows per input sample,
guaranteeing L2/L3 misses on every iad_madd. The 65 dB table
(76 KB) fits in L2 but not L1, so it's slower at low rates where
branch locality is bad. Getting the table into L1 is the dominant
leverage point.

## Idea 1 — DPMFS: Dual Phase Modified Farrow Structure

Reference: M. T. Hunter and W. B. Mikhael, "A Novel Farrow
Structure with Reduced Complexity," ICASSP 2009.

Instead of a large phase table, compute coefficients on-the-fly
as polynomials in the fractional phase. The target structure is
the **DPMFS** (J=2, M=3), which combines two prior improvements:

- **MFS** (Modified Farrow): exploits linear phase symmetry →
    ~½ the multiplications of standard Farrow
- **GFS** (Generalized Farrow): uses J-fold oversampling to
    reduce polynomial order for a given frequency response

The DPMFS unifies both. J=2 splits the fractional interval μ
into a 1-bit coarse select and a fine residual:

```
j   = ⌊2μ⌋        ∈ {0, 1}   — selects polyphase branch
μ_J = 2μ − j      ∈ [0, 1)   — fine fractional offset
```

Each of the two subfilters c_m(p, j) is odd-length and symmetric
(linear phase), so each requires only ~½ the multiplications of a
non-symmetric filter. Both savings compound.

### Complexity comparison (70 dB, 0.3/0.7 transition — Table 2)

| Structure   | J   | M   | Multipliers | Coeff storage |
| ----------- | --- | --- | ----------- | ------------- |
| Standard FS | 1   | 3   | ~44         | ~44 floats    |
| MFS         | 1   | 4   | 32          | 28 floats     |
| GFS         | 8   | 2   | 32          | 240 floats    |
| **DPMFS**   | 2   | 3   | **27**      | 46 floats     |

DPMFS beats every prior structure: **~39% fewer multiplications
than naive cubic Farrow**, 15% fewer than MFS or GFS, and
coefficient storage of 46 floats = 184 bytes — a few cache lines,
fully L1-resident.

### Per output sample (runtime)

1. NCO gives raw phase word → μ = phase / 2³²
1. j = top bit of fractional phase (1 shift); μ_J = 2μ − j (1
    MAC)
1. Horner evaluation: 3 MACs (M=3 polynomial in μ_J)
1. Dot product with symmetric subfilter c_m(p, j): ~P/2
    multiplications + P additions (symmetry folds the tap pairs)
1. Emit output sample

### Design tool (shipped, then removed with the rest of `doppler.polyphase`)

This wasn't hypothetical — `doppler.polyphase` shipped `fit_dpmfs()` and
`optimize_dpmfs()` (plus a `to_c_header()` coefficient exporter) doing
exactly this:

1. Design optimal symmetric PBF with J=2 and odd length
1. Polyphase decompose: c_m(p, j) = d_m(2p + j)
1. Return two coefficient arrays (j=0, j=1) ready for the C
    runtime

Removed along with `doppler.polyphase` in v0.3.0 (see the note at the top of
this page) — `ResamplerDpmfs` and its design tooling both went in the same
cut.

## Idea 2 — Vectorize across output samples (interpolator)

For rate ≈ N (near-integer), consecutive outputs share the same
delay-line window — the window only advances on NCO overflow, once
every ~N outputs. Those N outputs are fully independent (different
branch / μ, same signal data).

Current: N sequential dot products, each reloading the delay line.
Proposed: load delay window once, compute N dot products in parallel.

```
delay window (19 taps, 76 bytes — stays in registers):
  output k+0: dot(window, h(μ₀))   ─┐
  output k+1: dot(window, h(μ₁))    ├─ all independent
  output k+2: dot(window, h(μ₂))    │
  output k+3: dot(window, h(μ₃))   ─┘
```

With Farrow coefficients the μᵢ are computed from the NCO phase
and the h vectors are tiny — fully register-resident. This turns
the interpolator hot path into a pure FMA chain with no memory
traffic between outputs.

## Idea 3 — Coefficient producer / FIFO pipeline

A producer thread precomputes coefficient vectors (advancing the NCO,
evaluating polynomials) and writes them into a lock-free ring buffer.
The filter thread reads coefficient vectors and does dot products.

**When this wins:** only if coefficient generation is the bottleneck
AND it can fully overlap with the filter computation.

**For our case:** with Farrow order-3, coefficient generation costs
~3N FLOPs ≈ 57 FLOPs per output. AVX-512 executes that in ~4
cycles — far below thread synchronization overhead (~100–1000
cycles). The bottleneck is the dot product, not the lookup.

**More useful form:** double-buffer the *input samples*. One thread
reads from DMA / network / file into a ring buffer; the filter thread
reads from it. This hides I/O latency without touching the inner
loop. Standard producer/consumer on the sample stream, not the
coefficient stream.

**Verdict:** coefficient FIFO — no; input sample double-buffer — yes,
for real streaming pipelines.

## Idea 4 — Halfband cascade pre-decimation

For large decimation ratios, prepend one or more halfband stages
before the polyphase resampler. A halfband filter:

- Cuts at fs/4 (passes 0–fs/4, rejects fs/4–fs/2)
- Exactly half its taps are zero — costs ≈ N/2 MACs/sample
- Decimates by exactly 2×

Cost of three halfband stages to pre-decimate by 8× before a fine
polyphase stage operating on the residual rate:

```
Stage 1: N/2 MACs at full rate  = N/2   MACs/input
Stage 2: N/2 MACs at fs/2       = N/4   MACs/input
Stage 3: N/2 MACs at fs/4       = N/8   MACs/input
Fine polyphase (on decimated stream): much shorter filter needed
```

The polyphase resampler then handles only the fractional part of the
rate (e.g., ÷1.0333 instead of ÷8.0333), which requires far fewer
taps for the same stopband attenuation. Both the filter length and
the sample rate it operates at shrink simultaneously.

Best fit: integer-ratio coarse decimation followed by arbitrary-rate
fine resampling.

**Shipped:** `doppler.resample.RateConverter` plans exactly this. Its
constructor picks the cheapest cascade of CIC, `HalfbandDecimator` and a
terminal polyphase `Resampler` for the requested rate (the selection table
is in `native/inc/doppler/RateConverter/RateConverter_core.h`).

## Idea 5 — Parallel phase computation / threading

The polyphase branches are independent, so the question is whether
computing them in parallel pays off.

**Per-output threading (inner loop):** for N=19 taps, one dot
product takes ~2 AVX-512 iterations ≈ a handful of cycles. Thread
launch overhead is 100–10000× that. Never worth it.

**Multi-output threading:** Ideas 1+2 above vectorize M outputs using
SIMD. Using threads instead of SIMD lanes for those M outputs gives
no advantage — SIMD is zero-overhead, threads are not.

**Block-level threading:** split a large input block (e.g., 1M
samples) into B chunks, replicate the delay-line state at each
boundary using the tail of the previous chunk, process B chunks on B
cores. Overhead is: B state copies + B thread launches + join.
Amortizes for blocks ≳ 100 K samples and B ≤ core count.

**Real-time SDR context:** single-core vectorized throughput is
already 50–150 MSa/s. Typical SDR sample rates are 1–30 MSa/s.
We are already well ahead. Threading adds latency and complexity
for a use case that doesn't need it yet.

**Verdict:** block-level threading is the right granularity if we
ever need it; leave the inner loop single-threaded.

## Priority order

1. **Farrow cubic (Idea 1)** — eliminates the cache-miss penalty
    that dominates at high phase counts; table shrinks from 304 KB
    to 304 *bytes*.
1. **Multi-output vectorization (Idea 2)** — once the table is
    register-resident, this removes the remaining memory traffic
    from the interpolator hot path.
1. **Halfband cascade (Idea 4)** — shipped as `RateConverter`'s
    cascade planner (see Idea 4).
1. **Input sample double-buffer (Idea 3, revised)** — for streaming
    pipelines where I/O and compute should overlap.
1. **Block threading (Idea 5)** — only if we ever saturate a single
    core, which current benchmarks suggest won't happen at SDR rates.
