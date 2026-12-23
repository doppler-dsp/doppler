---
description: "many 1-D FFTs along one axis in one call: why strides and not copies, how the gather width was chosen and degrades, why the contract is an error bound and not bits, and what the refinement it was built for gains"
---

# Many FFTs along an axis — `dp_fft_execute_many_cf32` and `_cf64`

## The use case

A coarse-to-fine dechirp-first detector
([#3746](https://github.com/doppler-dsp/doppler/issues/3746) item 1) frames
a capture as rows of chirps (slow time) by samples (fast time). It
transforms every row, zero-padded, then refines a coarse peak by
transforming only a narrow band of columns, `±K` bins around the peak,
down slow time. Before the slow-time transform each column is multiplied
by a Doppler-rate de-rotation `exp(-j pi r t^2)`, which depends on slow
time alone and so commutes with the fast-time FFT.

The library had a 1-D transform of one vector and `FFT2D` of a whole
padded grid. Neither does a band of columns, so the Python caller fell
back to `scipy.fft.fft(..., axis=...)`. In C, the correlator's
delay-Doppler map carried its own gather-and-transform loop down slow
time (`dd_col_ffts`, under both of its schedules).

## The object

The general object is one transform length applied to many sequences laid
out at any regular strides. It covers rows, columns, a band of either, a
reversed view and a strided output, with optional per-sample weights
fused in. That is one call on the existing `FFT` plan, not a new object:

```text
dp_fft_execute_many_cf32 (plan, in, len, count, in_stride, in_dist,
                          w, out, out_stride, out_dist, max_out)
```

Sequence `k` is `len` samples at `in[k * in_dist + j * in_stride]`,
weighted by `w[j]`, zero-padded to the plan's `n`; its bins go to
`out[k * out_dist + b * out_stride]`. The application is a
configuration: the refinement is one call over the rows and one over the
band. The delay-Doppler map now calls it under both schedules, and its
private loop is gone.

`FFT2D` stays. It is the whole grid, both axes, and a caller who wants
that should not be asked for two calls and their strides. It is itself
those two calls now
([FFT2D: the rows, then the columns](fft-many-simd.md#fft2d-the-rows-then-the-columns)).

## Decisions

**Strides, not copies.** Strides are in elements and may be negative, so
a NumPy view (a slice, a transpose, a reversed axis) reaches C as it lies.
The binding takes the view's strides when they are whole elements and
copies only when they are not. A narrow band of a wide grid is the case
that matters: copying the band out first would cost as much as reading it.

**A gather of neighbouring sequences.** Reading one column at a time touches
one element per row. Gathering `DP_FFT_MANY_GATHER` neighbouring columns per
row turns each strided read into a contiguous run. The width is a
measured constant, cited in `fft_private.h` (internal, not part of the API):

- the correlator's column stage, (256, 4096): 16 at 2.2 ms against 3.9 ms
    for 8 and 81 ms for 1 (#2666);
- 512 columns at n = 256 to 65536 (`bench_fft_core`'s `many_cols_gather`
    rows): 16 is the fastest at n = 16384 and 65536 and within 11% of the
    fastest below.

The first version also capped the gather by bytes (256 KB) so the scratch
would not grow with `n`. The same rows measured that cap at 1.8x slower at
n = 16384 and 2.9x at n = 65536, so it was removed. The scratch is
`16 * n * 8` bytes, allocated by the first call that gathers, and asked
for with the non-aborting allocator: when it is refused the gather halves,
down to one sequence. The bins meet the same bound at any width, so a
refusal costs speed and nothing else (the "degrade, never fail" rule of
`dp_parallel.h`); `test_fft_core.c` refuses every request over 200 KB and
checks the plan took a 4-wide gather and gave the 1-wide bytes.

**Adjacent sequences are gathered two samples at a time.** When
neighbouring sequences sit side by side (`in_dist == 1`, the columns of a
row-major grid), the gather reads two rows at once and stores samples `j`
and `j + 1` of a sequence together. In CF32 that is one 16-byte store, the
width the transform reads back, where a store per sample was 8 bytes. It
moves the same bytes, so every bin is unchanged; `test_many_adjacent` in
`test_fft_core.c` holds each column to the bytes of that column
transformed alone.

It applies from 8 sequences in a gather, or at up to 256 samples. Outside
that, 2 to 5 sequences of 1024 samples or more were up to about 10% slower
on x86-64, so they keep the gather of one row at a time.

A gather one sequence wide is copied sample by sample, at any length and
wherever `in_dist` puts the sequence: a call of one, or the one a wider call
leaves over (the 17th of 17 columns).

`make bench-ab` on `bench_fft_core`'s rows, one thread, time against the
gather it replaced:

| row                   | aarch64 | x86-64 |
| --------------------- | ------- | ------ |
| `many_cols[16x16]`    | 0.88    | 0.92   |
| `many_cols[64x32]`    | 0.86    | 0.91   |
| `many_cols[256x4096]` | 0.84    | 0.99   |
| `many_cols64[16x16]`  | 0.93    | 0.93   |
| `many_cols64[n=4096]` | 0.71    | 0.82   |

**A few packed CF32 columns run one at a time.** A batch of at most
`DP_FFT_MANY_ALONE` sequences that are the packed columns of a grid
(`in_dist` 1, `in_stride` equal to the count) does not gather: each column
is a batch of one, copied in, transformed and copied out the way a
caller's loop does it, on the calling thread, through the same path any
batch of one takes. The constant is per target, in `fft_private.h`:

| target    | `DP_FFT_MANY_ALONE` | why                                                    |
| --------- | ------------------- | ------------------------------------------------------ |
| x86-64    | 3                   | never SLOWER at 3 columns, FASTER from 64 points       |
| aarch64   | 0                   | one at a time was never faster, at any count or stride |
| any other | 0                   | not measured                                           |

The criterion, on both x86-64 CPUs it was measured on (an Intel Core
Ultra and an AMD Zen 5, each under WSL2): one at a time is never SLOWER
than the batch on a `many_cols[Nx3]` row from 16 to 4096 points, and
FASTER from 64, in both runs of `make bench-ab`. At 16 points it was
FASTER on the Core Ultra and FASTER then TIE on the Zen 5; at 4 columns
the Core Ultra's rows are TIE and the Zen 5's 16-point row 1 to 2%
SLOWER, which is why the constant stops at 3. `make bench-fft-alone-sweep` prints the ratio for every
count, length and row stride, and it is where "packed" comes from: rows 8
elements apart already lose at 1024 and 4096 points, and 16 apart from 256.
CF64 always gathers: one at a time gained it under 10%, and not at every
length. `make bench-ab` against the batch, x86-64, both runs:

| row              | 16          | 64          | 128         | 256         | 1024        | 4096        |
| ---------------- | ----------- | ----------- | ----------- | ----------- | ----------- | ----------- |
| `many_cols[Nx2]` | 0.88 / 0.91 | 0.78 / 0.78 | 0.80 / 0.79 | 0.79 / 0.79 | 0.77 / 0.79 | 0.87 / 0.89 |
| `many_cols[Nx3]` | 0.95 / 0.95 | 0.88 / 0.88 | 0.84 / 0.83 | 0.85 / 0.85 | 0.92 / 0.92 | 0.95 / 0.96 |

**What it costs.** These rows were SLOWER in both runs of
`make bench-ab`, the first against the commit before each change. The
x86-64 column is an Intel Core Ultra under WSL2:

| change          | row                           | aarch64     | x86-64 Core Ultra |
| --------------- | ----------------------------- | ----------- | ----------------- |
| one-wide copies | `many_cols64[16x2]`           | 1.02 / 1.02 |                   |
|                 | `many_cols64[n=1024]`         | 1.03 / 1.03 |                   |
|                 | `many_cols_gather4[n=16384]`  | 1.02 / 1.02 |                   |
|                 | `many_cols64[16x3]`, `[16x4]` |             | 1.01 – 1.02       |
|                 | `many_cols_gather1[n>=4096]`  |             | 1.02 – 1.05       |
|                 | `many_cols_gather2[n>=16384]` |             | 1.01 – 1.02       |
| the rule        | `many_cols[16x2]`             | 1.02 / 1.01 |                   |
|                 | `many_cols[4096x5]`           |             | 1.02 / 1.01       |
|                 | `many_cols_gather64[n=4096]`  |             | 1.01 / 1.02       |

`many_cols_gather4` and the gather rows past it are forced-width rows: a
shipped call reaches a width of 4 only after two refused gather
allocations.

The rule's cost is its check, about 1 ns a call, paid where it never runs.
Its two plan fields cost nothing more. Placed as first written, a `size_t`
among the gather fields and an `int` at the end, they made CF64 column
batches 1 to 2.5% slower on the Core Ultra: `many_cols64[n=90]` 1.03 /
1.03, and `[64x2]`, `[64x3]`, `[1024x8]` and `many_cols_loop[256x8]` 1.01
to 1.02, in both runs. Two controls, each the parent commit with unused
fields and no other change, found the cause. Fields that move no other
field but grow the struct from 120 to 128 bytes give the same rows. Two
`int`s in the struct's two padding holes, size unchanged, tie on every one
of them. So the fields fill those holes; the controls are the evidence,
not a run of this commit.

`execute_cf32[n=256]`, 1.17 / 1.18 on the Core Ultra, is not the library.
The same library change with the parent's bench program ties, 0.99 /
1.01: the row moved because the commit also added the alone sweep to the
bench program, which moved the bench's own timing code. The sweep is its
own commit now ([#3845](https://github.com/doppler-dsp/doppler/issues/3845)).

The floor of these runs is as large. The parent commit against itself on
the Core Ultra gave a verdict in both runs to one row,
`many_cols[256x4096,threads=2]` SLOWER 1.02 / 1.03, and in one run to
thirteen more, up to `many_refine_band17[64x800,threads=all]` 1.22.
`many_rows[256x4096,threads=all]` read 0.92 to 1.03 against itself and
0.89 to 1.26 across this change's runs, so it says nothing about the
change. On aarch64, rows neither change touches were SLOWER in both runs
by the table's amounts: `many_cols_loop[256x4096]` 1.01 and 1.02.

A one-wide gather, the batch of one's and the one a refused allocation
degrades to, copies the way that loop does where the pairs would have
run. Longer columns keep the row loop: the plain loop in its place cost
512 columns of 16384 points 1.7x on aarch64.

Two costs remain ([#3831](https://github.com/doppler-dsp/doppler/issues/3831)).
A CF32 batch of 4 to 8 sequences of 4 to 12 points, which never uses the
pairs gather, takes 2 to 5 ns longer a call on aarch64: an 8 x 8 CF32
`FFT2D` is 4% slower there and 2% on x86-64. And `execute_many` still
loses to a caller's loop at a few short columns: on x86-64 one at a time
is 6 to 9 ns a column behind it at up to 256 points, 1.46x at 2 columns of
16, and a batch of 4 is 1.15x to 1.27x at 16 to 256 points; on aarch64
only 16-point columns lose, by 1.6 ns a column in CF32 and 2.5 to 3.8 in
CF64. Neither the gather's divisions nor 4K aliasing explain it: removing
the divisions changed nothing, and the loop is as fast at row spacings of
1024, 4096, 5120 and 8192 bytes.

**The weights are applied as each sample is gathered.** A separate pass
over the gathered sequences cost 13% of the 256 x 4096 column call; folding the
multiply into the gather costs 1% to 4% (`many_cols_weighted` against
`many_cols`).

**Accuracy, not bits.** Each bin is within `B(n) u sum_j |x_j w_j|` of
the exact DFT of the sequence weighted exactly (`u` the unit roundoff),
`B(n)` a sum over the length's radices that
[fft-many-simd.md](fft-many-simd.md#accuracy) derives. The last bits of a
bin differ between gather widths, batch sizes, platforms and releases,
which is what let the CF32 path transform four sequences at once in
float lanes.

**Refusals touch nothing.** A length of 0 or past `n`, a zero output
stride, an overflowing extent or a short `max_out` returns `SIZE_MAX`
before anything is read, written or allocated, and the binding turns it
into `ValueError`.

**One plan per thread.** The scratch belongs to the plan, so the
[threading](threading.md) contract covers it. The binding releases the GIL
around the kernel, as for the single transform.

## What it gains

Measured by `bench_fft_core` on aarch64, one thread. The refinement it was
built for is **2.45x faster end to end**:

| shape                                                       | against                              | gain                                               |
| ----------------------------------------------------------- | ------------------------------------ | -------------------------------------------------- |
| refinement, 64 x 800 padded to 128 x 1024, a 17-column band | every column                         | 2.45x end to end; 58x on the slow-time stage alone |
| 4096 columns of 256                                         | a loop gathering each column by hand | 1.6x                                               |
| 256 rows of 4096                                            | a loop of `execute_cf32`             | 1.00x                                              |

The issue expected about 10x on the refinement. The slow-time stage gains
far more than that, but end to end the row stage, which both paths run,
dominates, and batching does nothing for rows yet: each is one plan
execution, as it was in the loop.

What would move the row stage is SIMD across the batch: one pocketfft-style
pass over several rows at once, a row per lane, so that a batch is faster
than its rows one at a time. That is the planned next step, with
[#3047](https://github.com/doppler-dsp/doppler/issues/3047) phase 1 as the
reference ("batch FFTs across the correlator's independent rows"). The
signature and the accuracy contract stay as they are. The gather
would change layout: today it holds each sequence whole (`g[q * n + j]`),
and a kernel with a sequence per lane wants sample `j` of every sequence
side by side (`g[j * width + q]`). That is internal scratch, so no caller
sees it. Threading the batch comes after it, so that threads multiply a
faster kernel rather than stand in for one.

On the correlator, which now calls it for its column stage, there is no
measurable change. The one call shape a noise-only push makes, 16 columns
of 144 samples at stride 2048 padded to 288, runs 0.990 to 0.995x the
private loop it replaced (three runs, both compiled with the correlator's
flags), and that stage is about a sixth of the push. `make bench-ab`
across the migration (28916b325 against cf1bf8ccf) read rows 3 to 6%
faster and one 1% slower, but one commit's row moved 3 to 5% between
invocations, so neither is a result.

## Unknowns

- The gather width on x86-64: the sweep above is aarch64 only. The rows are in the
    bench, so a run there answers it.
- Whether a fast-time stage that transforms only the rows a detection
    needs is worth building. It is a different use case and not part of
    this one.
