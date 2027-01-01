---
description: "a matrix DFT for a small off-grid section of a 2-D array in the new dft module: why it mixes then multiplies by a fixed kernel, why conjugate bin pairs halve the work, why the contract is an error bound with its phasor term, and the two whole refinement pipelines it is measured against"
---

# Matrix DFT — a small off-grid section, `doppler.dft`

Status: **approved for build, steps 1 and 2 only.** Step 3 (switching the
refinement over) waits on the two-pipeline measurement below and on the user.
Nothing here is measured yet except the precedent numbers quoted from
[fft-many.md](fft-many.md); every new number is a bench row still to run.

## Module, names and layout

This is the start of doppler's own DFT code, a new module `dft`: Python
`doppler.dft`, manifest `modules/dft.toml`. No pocketfft and no pffft in it.
The module's shipped sources include none of their headers, call no
`dp_pocketfft_*`, `dp_fft_*` or `dp_fft2d_*` symbol, and the second stage uses
the dot kernel below.

Layout, following the repo's `<obj>/<obj>_core.h` pattern so later kernels
(small power-of-two codelets, a 1-D few-bin form) join the same tree without a
rename:

| piece                     | path                                                                                   | built now              |
| ------------------------- | -------------------------------------------------------------------------------------- | ---------------------- |
| public C API, 2-D object  | `native/inc/doppler/dft_matrix/dft_matrix_core.h`                                      | yes                    |
| 2-D object implementation | `native/src/dft_matrix/dft_matrix_core.c`                                              | yes                    |
| module CPython glue       | `native/src/dft/dft_ext.c`, `native/src/dft/dft_ext_dft_matrix.c`                      | yes                    |
| C tests                   | `native/tests/dft_matrix/test_dft_matrix_core.c`                                       | yes                    |
| C bench                   | `native/benchmarks/dft_matrix/bench_dft_matrix_core.c`                                 | yes                    |
| Python                    | `src/doppler/dft/__init__.py`, `src/doppler/dft/tests/`, `src/doppler/dft/benchmarks/` | yes                    |
| 1-D form                  | none yet                                                                               | **reserved, deferred** |

The 1-D object (`dp_dft_matrix1d_*`, Python `MatrixDFT1D`) waits for a caller.
Its kernel is the 1-D transform already in the tree, so nothing about the 2-D
object is shaped around it. Future codelets take `dp_dft_codelet_*` under the
same directory.

**The phasor source is pocketfft-free.** The phasors and kernels are computed
with `cos` and `sin` in double (`axis_build_phasor`, `axis_build_kernel`), not
through the NCO or the LO. The NCO candidate was not built (decision 5c), so
the object includes no NCO header. Its include graph reaches `clib_common.h`,
`jm_perf.h`, `jm_simd.h`, `dp_state.h` and `dp_simd.h`, none of which names an
FFT symbol (checked by grep at the time of writing; the gate below re-checks it).

**The isolation gate.** A rule without a gate is a wish, so the claim "the dft
objects reference no pocketfft, pffft or fft2d symbol (such as `dp_fft2d_execute_cf32`) and include none of
their headers" is a check: `scripts/check_dft_isolation.py`, run as
`make lint-dft-isolation`, in `lint` (in `GATES_DEPS`, so it runs on every PR).
It scans the shipped code: the module's own directories (`native/src/dft/**`,
`native/inc/doppler/dft/**`) and each object's directories, which
`modules/dft.toml` names (`native/src/<obj>/**`, `native/inc/doppler/<obj>/**`;
for this object, `dft_matrix`), for `#include` of `pocketfft`, `pffft`, `fft.h`, `fft2d` and for the
symbol patterns `dp_pocketfft_`, `dp_fft_`, `dp_fft2d_`, `pffft_`. Tests and
benches are outside the scan, because the FFT cross-check lives there by
design. It is proven by sabotage in `make test`: a scratch copy with one
forbidden include and one forbidden call must go red, and the clean tree must
go green.

**Reference and cross-checks.** Correctness is measured against a
double-precision direct sum written in the test, not against an FFT. The
`FFT2D` section comparison is allowed in tests and benches only, labelled a
cross-check. The bench comparison against the row FFT stays, since that is the
claim being measured.

## The computation

For unpadded data `X` (`Ly` x `Lx`, no zero padding) and a section of `R` x `C`
output bins:

```
Y = E_y X E_x^T,      E_x[m][n] = exp(-/+ j 2 pi (fc_x + (m - c_x) df_x) n)
```

with `c = (count - 1) / 2` and `E_y` the same over `Ly` with `fc_y`, `df_y`,
`R`. Each axis is centre-based (decision 7). On-grid is the special case
`fc = k_centre / N`, `df = 1 / N`, where the phase index `k * n mod N` is an
integer and the kernel is exact up to the phasor term in decision 5. The DFT is
evaluated directly at the `R * C` points, so the bins need not sit on the FFT
grid and nothing is padded to make them do so.

`FFT2D` is unchanged. This object is for a few off-grid bins of a section, not
for the whole grid.

## Decision 1: mix, then one fixed baseband kernel

Write `E[m][n] = a[n] B[m][n]` with

- `a[n] = exp(-j 2 pi fc n)`, where `fc` is the axis centre,
- `B[m][n] = exp(-j 2 pi (m - c) df n)`, which depends only on `df`, `count`
    and `n`.

`B` is built once at create. Retuning the peak changes `fc` only, so it costs
one length-`L` phasor and never a new kernel.

**How `a[n]` is generated (decision 5c).** The object computes each phasor as
`cos` and `sin` of `2 pi frac(fc n)` in double: one `sincos` per sample, with
the reduction to `[-1/2, 1/2]` cycles before the trigonometric call. The NCO path
was not built, so no bound is claimed for it. Its phase error is the phase
lemma below with no word quantization. Retune is on the hot path (one per
candidate), and its cost is measured in the bench, not assumed.

The mix multiplies each input row by `a[n]` once, then the kernel `B` applies.
It is per row of `X` in the `x` stage, and per column in the `y` stage.

## Decision 2: conjugate bin pairs

With the `m` range centred on zero offset, `B[-m] = conj(B[m])`. Bins `+m` and
`-m` therefore share four real dot products:

```
xr.c = Re(x) . cos,   xi.c = Im(x) . cos,
xr.s = Re(x) . sin,   xi.s = Im(x) . sin,
```

and `Y[+m] = (xr.c + xi.s) + j(xi.c - xr.s)`, with `Y[-m]` the conjugate-pair
combination of the same four dots. That halves the multiplies for the pair.

An odd `count` has a zero-offset bin, with `B = 1` and no pair partner, so it
is one real pass. An even `count` has no zero bin, and every bin pairs. One
loop handles both cases; the zero-offset bin is the only special case.

## Decision 3: the dot kernels, one per shape

The inner loop is "one vector against a small matrix of real rows": the row
`x` (split into real and imaginary parts, aligned) against `C` real kernel
rows, with several bin pairs per pass, so each row of `x` is read once per
block. It is a generic primitive, so it lives in `native/inc/doppler/dp_simd.h`,
not in `dft/`, and `dft` is its first caller.

Existing dot kernels, searched first:

- `jm_dot_f32(a, b, n)` in `native/inc/doppler/jm_simd.h`: one vector against
    one vector. It is a vendored, create-only just-makeit file, so it cannot be
    extended in place.
- `dp_dot_q15`, `dp_dot_q8` in `arith/arith_core.h`: integer, different
    contract, not reusable here.
- The correlator and despreader have no float dot kernel of their own.

**The division, stated in the `dp_simd.h` comment:** a one-vector dot is
`jm_dot_f32`; one vector against many real rows, split complex, is
`dp_dot_rows_f32`. Neither grows into the other's case. There is **no**
`nrows = 1` fast path that duplicates `jm_dot_f32`. Call sites of `jm_dot_f32`
do not move in this branch. If `nrows = 1` proves hot somewhere later, that is
a question for jm-keeper through the architect.

The kernel keeps one accumulator vector per row and part
(`dp_dot_rows_f32`), so each dot has `S = w` partial sums, one per lane
(decision 5e settled `P = 1`). One source, built per platform, as item 8 did.

## Decision 4: stage order is a cost formula, tie-break x first

Stage x first costs `Ly Lx C` multiplies (each of `Ly` rows, `C` bins, `Lx`
samples), then stage y costs `R Ly C`. Total:

```
x first:  Ly Lx C  +  R Ly C
y first:  Lx Ly R  +  R Lx C
```

Choose the order with the smaller total. On a tie, x goes first. The code uses
the formula, not a rule of thumb about which count is smaller. The second stage
is the same kernel on the reduced `Ly` x `C` (or `R` x `Lx`) data.

## Decision 5: the contract is an error bound, with its terms named

Float rounding is traded for speed (allowed for this object). Symbols: `u_f = 2^-24` is the unit roundoff of float, `u = 2^-53` that of double, `S = JM_SIMD_WIDTH_F32` the build's width, `L` and `K` an axis's input length and
bin count, `fc` and `df` its centre and spacing, and `A = sum |x|` over the
section. Every phasor and kernel entry has modulus one, so `A` bounds the sum
of magnitudes every stage adds. One output bin is within

```
|y_hat - y| <= A [ (1 + c_x) (1 + c_y) - 1 ]
```

of the exact sum, with each axis's relative error `c` from the product of its
terms:

```
1 + c = (1 + mix) (1 + phasor) (1 + kernel) (1 + acc) (1 + final)
```

Each term, and why it is there:

- **`mix = sqrt(5) u_f`**: the mix `x[n] a[n]` is a complex float multiply,
    whose error is at most `sqrt(5) u_f |x| |a|` without FMA, the case the
    portable build is.
- **`phasor = 2 pi u (|fc| (L - 1) + 2) + sqrt(2) u_f`**: the phase lemma
    (below) at the last sample, then `cos` and `sin` each rounded to float.
- **`kernel = 8 pi u ((K - 1) / 2) |df| (L - 1) + sqrt(2) u_f`**: the phase
    lemma at the largest offset `(K - 1)/2` and the last sample, then the
    cosine and sine rows each rounded to float, separately, so `sqrt(2)`.
- \*\*`acc = sqrt(2) gamma_k`, `gamma_k = k u_f / (1 - k u_f)`, \`k = floor(L/S)
    - S + (L mod S)`**: `k`is the most roundings one term passes in`dp_dot_rows_f32`: its own product (counted, because portable x86 has no FMA), `floor(L/S)`lane steps, at most`S - 1`horizontal adds, and the`L mod S`adds of the scalar tail. A bin is assembled from four real dots,`(rc -/+ s is) + j (ic +/- s rs)`; each part's error is at most `gamma_k
        sum |z|`(by Cauchy-Schwarz,`|z_re| |cos| + |z_im| |sin| \<= |z|`), so the modulus is at most `sqrt(2)`times that, attained when`z_re = z_im`and`cos = sin\`.
- **`final = u_f + 2 u`**: the pair combine runs in double (one rounding),
    and the stage's output is stored as float (one more).

The terms compose as products, not sums, so the second-order terms are kept,
and the two stages compose the same way: the first stage's output, with its
error, is the second stage's input. The bound is a function of `L`, `K`, `fc`,
`df`, `S` and the float and double types alone, and the harness computes it
from exactly those (`dec5_bound` in `native/validation/dft_matrix_certify.c`).
The measured error is reported beside the bound in every row. `S` is the
number the implementation actually uses, not the number the page assumes; the
harness reads it back.

An earlier form of this bound was a sum, `(gamma_k + 2 u_f)` per axis plus the
phase terms with `k = ceil(L/S) + S`. It left out the scalar tail's `L mod S - 1` extra adds, the `sqrt(5)` of the complex mix, the final float rounding, the
`sqrt(2)` of the four-dot assembly and the `sqrt(2)` of the two kernel rows.
The committed sweeps measured a worst ratio of 0.127 under it; the ratio under
this bound is in the certification report.

**Build and width.** `-march=native` does not mean 256 bits. The build
tells the compiler to prefer 256-bit vectors for the code it generates
(`-mprefer-vector-width=256`, `CMakeLists.txt`), but the object's width is
a macro: `JM_SIMD_WIDTH_F32` in `native/inc/doppler/jm_simd.h` is 16 when
`__AVX512F__` is defined, 8 when `__AVX2__` and `__FMA__` are, and 4 on
SSE2 and NEON. A native build on a processor with AVX-512 therefore runs
the width-16 path, so `S = 16` in the bound, whatever the preference says.
The width is keyed on the feature macro, not on the flag: a reader who
wants the width reads `jm_simd.h`. Measured on the AMD Ryzen AI 9 465
(AVX-512F present): portable reports width 4, native reports width 16.

**Why the bound grows with the width.** The rounding depth \`k = floor(L/S)

- S + (L mod S)`is`S + 1`for a one-sample axis, so going from width 4 to width 16 raises it from 5 to 17, and the two`acc`terms grow by about 3.4 times. The width-independent terms do not move: the mix, the storage and the final rounding, and the phase terms, which vanish at`L = 1`but for the phasor's`+ 2`. They dilute the growth: for a 1 x 1 section, `bound / A`is`1.566e-6`on width 4 and`3.589e-6\` on width 16, a ratio of 2.29, computed
    from the formulas above. Each build is measured against its own bound; the two
    bounds are not compared with each other.

**Not timed.** The crossover against the FFT is an operation count from
the cost formulas, reported and not gated. Nothing was timed on the
width-16 build, so the page makes no speed claim for it.

**The phase lemma.** Every double operation rounds once, so a computed value
differs from its exact value by at most `u` times its magnitude, `u = 2^-53`.
Both phase sites use it, and the kernel comment and the harness state the same
two results:

- **Kernel** (`theta = (2 pi) d df n`, computed as `((2 pi) d) df n`): the
    constant and three products, so the relative error is at most `4u` and
    `|theta_computed - theta_exact| <= 4u |theta|`. At `|d df n| <= 2^20` cycles
    that is under `3e-9` rad.
- **Phasor** (`cyc = fc n`, then `frac = cyc - rint(cyc)`, then
    `theta = 2 pi frac`): the product gives `u |fc| n` cycles of error; the
    reduction is exact (`cyc` and `rint(cyc)` are within half a cycle, so the
    difference is `cyc` itself or exact by Sterbenz's lemma; `cyc - floor(cyc)`
    was not, for `-1/2 < cyc < 0`);
    the `2 pi` multiply adds two roundings. So
    `|theta_computed - theta_exact| <= 2 pi u (|fc| n + 2)` rad.

Each stored float (`cos` and `sin` in the kernel, and in the phasor) adds at most
`sqrt(2) 2^-24` to the complex error, so a stored value differs from
`exp(j theta_exact)` by at most the phase bound plus that storage term. The
harness reads the stored rows through `dft_matrix_private.h` and checks this
against the exact phase, at `L = 800` and a larger `L`, so a phase computed in
float is caught by measurement, not by argument.

**Configuration, not frequency, fixes the bits.** An output is a function of
the object's configuration (geometry, both centres, counts, order) and the input
block only. The same absolute frequency asked through a different centre or count
agrees within the decision-5 bound, not bit for bit, because the object factors
each frequency into a centre phasor times a kernel offset, and the split depends on
the configuration. This is the speed design (pairs share a dot, the phasor is
built once per centre), and the trade is last bits between configurations, not
within one. The bound is the limit, and it holds on every machine type measured.
The bit-identical counts and worst ratios per machine type, and the dyadic
diagnostic that shows the cause is the split and not angle rounding, are in the
validation report, §2.3 (`src/doppler/dft/tests/validation/dft_matrix/`).

## Decision 6: threads

`nthreads` defaults to 1. **Build the matrix single-threaded first.** Threads
come after the shared helper exists.

**Until then `nthreads` is accepted and ignored.** `1`, `4` and `0` give the
same bits and the same state blob (`test_nthreads_is_accepted_and_ignored` in C,
`test_nthreads_does_not_change_the_result` in Python). Once threads land, `0`
means every core (per the shared resolver below), so that test's `0` case will then
check that the threaded path matches the serial one, not that the argument is
ignored; it must be rewritten at that point, not kept.

- The helper is the shared thread-count resolver in
    `native/inc/doppler/dp_parallel.h`, landing on branch `fft-threads` (implementer).
    Its contract: `<= 0` means every core, capped at `cap` (the most workers that
    could ever get work), never below 1, and a result of 1 builds no pool. This
    object does **not** write a second resolver.
- The first-stage rows partition over `dp_pool_t` once the helper is in: the
    resolver applied to `nthreads` and `rows` gives a count `nt`, and a pool is built only when `nt > 1`.
- Output is byte-identical at every thread count: each row is written by one
    worker and no reduction crosses rows.
- **A split hands each worker whole bins of the same factorization.** Every
    worker uses the same centre phasor, the same kernel rows and the same pair
    grouping as the serial object. A worker never re-centres a sub-request, because
    a re-centred sub-request is a different configuration and agrees with the
    serial result only within the bound. Then every thread count gives the bytes
    of one configuration. The byte-identity test for threads pins this: it runs
    the same configuration at `nthreads` 1, 2 and the resolver's maximum and
    requires identical bits. That test lands with the threads, not before.

## Decision 7: API

Names follow the module prefix and the repo's object convention:

```
typedef struct { double fc, df; size_t count; } dp_dft_axis_t;

dp_dft_matrix_state_t *dp_dft_matrix_create (size_t ly, size_t lx,
                                             dp_dft_axis_t rows,
                                             dp_dft_axis_t cols,
                                             int sign, int nthreads);
dp_dft_matrix_state_t *dp_dft_matrix_create_flat (size_t ly, size_t lx,
    double fc_rows, double df_rows, size_t count_rows,
    double fc_cols, double df_cols, size_t count_cols, int sign, int nthreads);
void dp_dft_matrix_destroy (dp_dft_matrix_state_t *s);
int dp_dft_matrix_retune (dp_dft_matrix_state_t *s,
                          double fc_rows, double fc_cols);
/* DP_OK, or DP_ERR_INVALID with nothing written when a centre is not finite. */
size_t dp_dft_matrix_execute (dp_dft_matrix_state_t *s,
                              const float _Complex *in, size_t n_in,
                              size_t in_row_stride,
                              float _Complex *out, size_t max_out);
```

The shipped header is the SSOT; this page states the same contract:

- `execute` takes `n_in`, the input length, so a short input is refused rather
    than read past. The stride is in samples. A stride of `0` selects the
    contiguous block (`Lx`); `1` to `Lx - 1` is refused, as rows would overlap.
    `(Ly - 1) * in_row_stride + Lx` must fit in a `size_t`.

- A strided window gives the same bits as its contiguous copy. The tree is
    built with `-ffast-math`, so the language does not promise this: the
    sweep test `test_stride_lx1_is_bit_exact` holds it, and the mix spells
    its multiply-adds out with `fmaf` so that the compiler's per-stride copies
    of the loop round alike. Unverified: clang for ARMv8.3 and later (Apple
    silicon) may emit FCMLA for a vectorized complex multiply whatever the
    source says, as `native/src/ddc/ddc_extra.cmake` notes for the DDC; no run
    has covered that target.

- `execute` returns `SIZE_MAX`, and writes nothing, on any refusal: a short
    input, a stride between `1` and `Lx - 1`, an overflowing row extent, or an
    output shorter than `R * C`. The Python face raises `ValueError` for the
    first three; the binding sizes the output itself, so the fourth is C-only.

- `dp_dft_matrix_create_flat` is the Python constructor. It unpacks scalars into
    the two axes and calls `dp_dft_matrix_create`, so the two are bit-identical.

- `dp_dft_matrix_execute_order` is a test seam with the same contract and an
    explicit stage order. It is not part of the Python face.

- The object's directory is `dft_matrix`, not `dft`: jm names a C symbol from
    the object name (`dp_` plus the name), and the page's `dp_dft_matrix_*`
    names follow from that.

- **Centre-based axes.** `fc` is the centre of the `count` bins, and bin `m` is at
    `fc + (m - (count - 1) / 2) df`. `create` and `retune` take the same
    quantity, so retuning to a peak needs no arithmetic in the caller. On-grid
    callers pass `fc = k_centre / N`.

- **`execute` takes a non-const state.** It owns the mix scratch and the
    stage-1 intermediate, so `const` would be false and would hide that one
    instance is one caller at a time. The header says so. Exclusive access comes
    with item 7 (the `exclusive` manifest key), not before.

- **Refusals.** Any refusal listed above returns `SIZE_MAX` and writes nothing.

- `create` returns a pointer, as the NMS object's create does. `sign` is an `int` of `+1`
    or `-1`. The out stride is contiguous (`R * C` cf32), so it is not a parameter.

- `dp_dot_rows_f32` in `dp_simd.h`, one vector against `nrows` real rows:

    ```
    void dp_dot_rows_f32 (const float *x_re, const float *x_im,
                          const float *rows, size_t nrows, size_t n,
                          float *out_re, float *out_im);
    ```

    A row alone and the same row in a batch agree within rounding, each within
    `n * eps * Σ|x·k|` of the exact sum. Equal bits are not promised, since the
    caller's compiler orders the sum. The object does not rely on it: an axis
    has the same number of rows at every call.

## Decision 8: no cf64

Not needed for this use case. The refinement path is cf32 end to end. Not built
on speculation; revisit only if a caller needs the double-precision path.

## Decision 9: state, and the serialization gate

**Stateful.** `retune` changes the two centres, and the mixed kernel and phasors
follow from them. The object declares `serializable = "true"` in
`objects/dft_matrix.toml`, and its state blob is the create geometry (`ly, lx`,
both axes' centre, spacing and count, and `sign`) plus the two centres, under
the `dp_state.h` triplet with its own magic and version. `nthreads` is not in
the blob: it is accepted and ignored (Decision 6), so a blob taken at one thread
count restores at any. The phasors are recomputed on restore, not stored.
`check_serializable` and `test_state_serialization.py` then require a row for it.

**`retune` refuses a non-finite centre.** It returns `DP_ERR_INVALID` with
nothing written, so the object keeps the centres it had; the Python method raises
`ValueError` (`status_return` in `objects/dft_matrix.toml`). Tests:
`test_retune_refuses_nonfinite` (C) and
`test_retune_refuses_a_non_finite_centre_and_keeps_the_old_one` (Python).

**`reset` does not clear the scratch.** An execute in x-first order fills all of
`t` before stage y reads it; the y-first order fills all of `u` the same way. So
no value from an earlier call is ever read. `reset` used to `memset` both buffers
for a guarantee the code already gives; that was dropped, and
`test_scratch_does_not_leak` holds the property in both orders and across a reset.

**The phase argument.** The kernel and phasor phase bounds are the phase lemma
above. A float phase is caught by the harness's phase block (red under that
sabotage), because the float error at `fc n` of several hundred cycles is orders
of magnitude above the double bound. The unit test `test_large_phase_argument`
is a regression guard at a large argument; it does not detect a float phase.

## The refinement: two whole pipelines to measure

The caller is the coarse-to-fine dechirp-first detector
([fft-many.md](fft-many.md), issue #3746 item 1). Its current shape:

- Input: `64` chirps (slow time) of `800` samples (fast time), padded to
    `128 x 1024`.
- Stage 1: one zero-padded FFT per row, `1024` fast bins, for all `64` rows.
- Stage 2: the slow-time transform, length `128`, on a band of **17 on-grid
    columns** around the coarse peak (`±8`).
- Measured earlier: **2.45x end to end** against transforming every column, and
    58x on the slow-time stage alone. The row stage is common to both and dominates
    the end-to-end time.

The matrix DFT replaces a stage. Whether that stage is worth replacing depends
on what the row stage costs, so the page defines and measures **two whole
pipelines**, not one stage:

- **(A) today:** padded `128 x 1024` rows, then the 17-column band.
- **(B) new:** coarse detection on the **unpadded `64 x 800`** grid (800 is a
    pffft length, so the row stage is SIMD), then the matrix DFT at `R x C` fine
    points per candidate.

For each pipeline the bench reports:

- cost per frame;
- cost per candidate;
- the detection-side price of dropping the padding: the **scalloping loss at the
    coarse stage**, worst case and mean over the bin offsets, as a dB figure at the
    peak.

Padding exists to limit scalloping, so B may need a modest coarse oversampling
on one axis. That oversampling is a **parameter of the measurement**, not a
decision: the bench sweeps it, and the report says what each setting buys and
costs.

Proposed refinement shape, to be confirmed or changed by the measurement:

| axis        | `Lx` or `Ly` | centre      | spacing (cycles per sample) | points  | reason                                 |
| ----------- | ------------ | ----------- | --------------------------- | ------- | -------------------------------------- |
| slow (rows) | `Ly = 64`    | coarse peak | `1/(4 * 128)`               | `R = 9` | 4 points per padded-grid bin, `±1` bin |
| fast (cols) | `Lx = 800`   | coarse peak | `1/(4 * 1024)`              | `C = 9` | 4 points per padded-grid bin, `±1` bin |

With these, the direct sum is `Ly Lx C + R Ly C = 64*800*9 + 9*64*9 = 460,800 + 5,184` complex multiplies per candidate, before the phasor cost. The fast axis
carries the cost: the stage-1 sum reads all `800` samples of every row for each
of `C` fine fast bins.

**The win is not established.** The row FFT stage is common to both paths only
in (A); in (B) the coarse detection and the refinement are both new work, and
the detector needs the coarse grid for detection either way. The bench decides,
and the end-to-end number is the one that counts.

**Accuracy target.** The nearest measured reference is the correlator's two-stage
bank, `L_d = 2` with `L_r = 4` holding "L = 4's sensitivity within 0.16 dB"
against an oracle that corrects the exact offset. **Proposed:** the refined peak
within 0.16 dB of the exact-offset oracle. It is a precedent, not a requirement
for this caller, and the first measurement confirms or replaces it.

## Build order

1. **The dot kernel alone**, with labelled bench rows: sweep the bin count `C`
    over `1, 2, 4, 8, 17, 32, 64` at `L = 800`, against the row FFT at `N = 1024`,
    on aarch64 here. Also time the two phasor generators (decision 1) at
    `L = 800` and a larger `L`, and the retune cost of each.
1. **The 2-D object** with mix and pairing. Validated against the `FFT2D` section
    within the bound (cross-check, tests and benches only) and against a
    double-precision direct sum (the reference).
1. **The refinement**, switched over only where the two-pipeline numbers say
    so, with the end-to-end before and after. **Waits on the numbers and on the
    user.**

x86 numbers come from an x86 workstation through the architect (GCC 15.2, Clang
21, the pinned image); bench timing goes on the aarch64 boxes through the
architect.

## Open decisions for review

- **Decision 5c:** resolved in the code: the per-`n` `sincos` path is built; the
    NCO candidate is not. The retune cost is measured in the bench.
- **Decision 5e:** settled: one accumulator vector per row and part, so
    `S = w = JM_SIMD_WIDTH_F32`, and the bound's `k` follows it.
- **Refinement shape:** the `9 x 9` at quarter-bin spacing is a proposal; the
    two-pipeline measurement may show a different `R`, `C`, spacing, or coarse
    oversampling.
- **Accuracy target:** `0.16 dB` is a precedent, not a requirement.
