---
description: "SIMD across the batch for dp_fft_execute_many: where the cf32 FFT spends its time, the four-lane kernel, its error bound, and where it runs"
---

# Many FFTs at once — SIMD across the batch

`dp_fft_execute_many_cf32` ([fft-many.md](fft-many.md)) used to transform
its sequences one at a time. This page is the plan for transforming four of
them at once, one per SIMD lane, without changing its signature or its
accuracy contract. It is item 8 of
[#3746](https://github.com/doppler-dsp/doppler/issues/3746) and the
"batch FFTs across the correlator's independent rows" step of
[#3047](https://github.com/doppler-dsp/doppler/issues/3047) phase 1.

**Status: built.** Four sequences at once in float lanes, at every
length pffft does not take ([Dispatch](#dispatch)): `execute_many` at
90 and 2046 runs in 0.40 to 0.52 of the time it took
([What the lanes bought](#what-the-lanes-bought)), with each bin within
the bound in [Accuracy](#accuracy).

## Where the time goes today

A cf32 transform takes one of two paths, chosen per length by
`pffft_cf32_ok` (`native/src/fft/pocketfft.c`):

- **pffft**, for a length that is a multiple of 16 and 5-smooth: NEON or
    SSE inside one transform. Both Stage-2 lengths of the refinement in
    [fft-many.md](fft-many.md) (1024 rows, 128 columns) take it, and so
    does 800.
- **everything else**, such as 2046 = 2·3·11·31 and the slow-time 90:
    the samples are promoted to double, run through the vendored scalar
    `pocketfft_c99.c`, and demoted back. No SIMD at all.

`bench_fft_core`'s `len_cf32`, `len_cf64`, `many_rows64` and
`many_cols64` rows, aarch64 (GCC 15.2, one thread, unpinned), ns per
output bin, min of 20 rounds; repeat runs agree within 3%:

| n    | path    | cf32 today | double alone | scalar float pocketfft | `execute_many`, 64 rows | `execute_many`, 64 columns |
| ---- | ------- | ---------- | ------------ | ---------------------- | ----------------------- | -------------------------- |
| 90   | promote | 2.00       | 1.86         | 1.19                   | 2.03                    | 2.60                       |
| 128  | pffft   | 0.83       | 1.61         | 1.19                   | 0.84                    | 1.42                       |
| 800  | pffft   | 1.01       | 2.30         | 1.51                   | 1.02                    | 1.65                       |
| 1024 | pffft   | 0.93       | 2.11         | 1.45                   | 0.95                    | 1.71                       |
| 2046 | promote | 4.86       | 4.77         | 3.36                   | 4.89                    | 5.53                       |
| 4096 | pffft   | 1.08       | 2.56         | 1.60                   | 1.12                    | 2.58                       |

What it says:

- **At an awkward length the cost is the scalar radix pass, not the
    conversion.** At 2046 the cf32 path costs what the double transform
    alone costs (4.86 against 4.77), and #3047's profile puts the generic
    pass for the factor 31 at 13% of the whole search on Snapdragon X2.
    Building the same pocketfft passes in float instead gives 3.36: the
    "stop promoting" gain is about 1.4x, and everything past it has to come
    from SIMD.
- **At a pffft length, one transform is already vectorised,** and a
    scalar float pass is 1.4 to 1.6x slower than pffft. A lane kernel has
    to beat pffft there, not pocketfft.
- **Columns cost up to 2.3x rows at a pffft length** (4096: 2.58 against
    1.12). That is the gather and scatter around each transform. The
    expectation was that a lane kernel, reading sample j of four
    neighbouring columns as one vector, would win that back. Measured, it
    does not: four lanes of pocketfft's passes lose to pffft one at a
    time by more than the transposition costs
    ([Dispatch](#dispatch)), so the columns at a pffft length still
    go one transform at a time. The gather itself is faster since
    ([Decisions](fft-many.md#decisions)).

The scalar float column is the one number no committed bench prints: the
vendored `pocketfft_c99.c` with `double` rewritten to `float` (`long double` twiddles kept), built outside the tree and timed on
`cfft_forward` the same way. It is the baseline for the "stop promoting"
gain only, and is never shipped. One run of the rows read
`many_rows64[n=128]` at 1.70, twice the 0.84 of six repeats; an
unpinned run can land on an efficiency core, which `make bench-ab`
avoids by pinning.

## What the kernel is

Four sequences per lane group. Sample j of the four is eight floats in the
gather: their real parts, then their imaginary parts, so each complex value
is a pair of four-float vectors and the gather writes it straight from the
input (weighted on the way) with no transposition. The radix passes are
`pocketfft_c99.c`'s own, built a second time over that type (route (ii)
below), with each twiddle one float pair broadcast to all four lanes. The
plan's factors are the double plan's, and its twiddles are that plan's
table rounded once to float. The bins are scattered straight from the lane
buffer to wherever `out` and its strides put them.

- **Where the one-at-a-time path stays.** The last `count % 4`
    sequences of a CF32 call; a length pocketfft runs by Bluestein (a
    large prime factor, such as 1021), which has no lane plan; a compiler
    without the GCC/Clang vector extension, which builds stubs
    (`test_fft_core_novec` is that build, run by ctest); and a gather the
    allocator cut below four columns.
- **What does not change.** The signature, the refusals, the scratch
    that degrades on an allocation refusal, and the error bound, which
    this change restated against the exact DFT ([Accuracy](#accuracy)).

## Accuracy

`fft_core.h` states it: each bin of `dp_fft_execute_many_cf32` and
`_cf64` is within `B(n) u sum_j |x_j w_j|` of the exact DFT of the
sequence, weighted exactly and padded, where

```text
B(n) = 6 + sum over the factors p of n of b(p),
b(4) = 10,  b(2) = 8,  b(p) = p + 13 for an odd p,
```

n factored as pocketfft factors it: fours first, then at most one two,
then the odd primes. `B(1024) = 56`, `B(2046) = 98`, `B(800) = 70`. For
an n whose prime factors are all at most 47, `B(n) <= 11 log2(n) + 6`,
because `b(p) / log2(p)` is at most 10.8 there (largest at 47; 10.1 at 3).

**The model.** `fl(a op b) = (a op b)(1 + d)`, `|d| <= u`, for each
`+`, `-` and `*`. The library builds with `-ffast-math`, so the compiler
may contract `a * b + c` into one fused operation, which rounds once
where two roundings were, and may add a sum's terms in any order; neither
raises the most roundings any path through a sum can meet, which is what
the bound counts. It does not distribute a product over a sum, which GCC
and Clang do not do under `-ffast-math`. No overflow. Underflow is counted
apart, [below](#underflow). First order in `u`: `B(n) u` is far below 1.

**One pass.** A radix-p pass forms each output as a twiddle times a sum
of the p inputs with unit-modulus constants. Let `D(p)` be the most
roundings on any path from an input component to an output component in
pocketfft's code, counting one more for a constant or twiddle stored
rounded:

| radix                        | the path                                                                                                                                                                      | `D(p)`          |
| ---------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------- |
| 2                            | the sum; the twiddle's product and sum; the twiddle's rounding                                                                                                                | 4               |
| 4                            | two sums (the rotation by `i` is exact); the twiddle's product and sum; its rounding                                                                                          | 5               |
| odd p (3 to 11, and `passg`) | the pair sum; a product by a constant; the sum of `(p + 1) / 2` terms in any order; the output pair; the twiddle's product and sum; the constant's and the twiddle's rounding | `(p - 1)/2 + 7` |

Each output component's error is then at most `D(p) u` times the sum of
`|coefficient x input component|` over its paths. With unit-modulus
constants, that sum is at most `sqrt(2) sum_m |x_m|` (Cauchy-Schwarz on
each cosine-sine pair, then `|re| + |im| <= sqrt(2) |z|`), and a complex
error is at most `sqrt(2)` times its larger component's. So a pass adds
at most `b(p) u sum_m |x_m|` to each output, with `b(p) = 2 D(p)`.

**Across passes.** After a pass, every value is a twiddled partial DFT
over one subset of the inputs, and the values that reach one bin come
from subsets that partition the input: each bin sees each input once
through every pass. Every later pass carries a value to a bin with a
unit-modulus coefficient. So pass s adds at most `b(p_s) u sum_j |x_j|`
to a bin, and the passes together `u sum_j |x_j| sum_s b(p_s)`.

**The ends: 6.** The weighted gather rounds `x_j w_j` once: two
roundings a component, at most `2 sqrt(2) u |x_j w_j|`, which is 3. The
promoted CF32 path rounds its double result to float once, at most
`u |X_k| <= u sum_j |x_j|`, which is 1 (its passes, in double, are
`2^-29` of that). pffft runs the same radices: its own factorization of
`n / 4` (FFTPACK's, fours first), and a radix-4 finalize stage of its
own. That stage's twiddles come from float `cosf`/`sinf`, which are up to
`2u` rather than `u` off, so it carries one more rounding, which is 2.

<a id="underflow"></a>

**Underflow: `2 B(n) n m`.** Let `m` be the type's smallest normal number.
`-ffast-math` links a start-up file that flushes subnormal results, and on
some targets subnormal operands, to zero; without it they are rounded to a
multiple of the smallest subnormal. Either way one operation is off by at
most `m` more than the model says, and the error reaches a bin through
coefficients of at most 1. So the cost is at most `m` times the real
operations in the transform:

| what                               | operations a point, at most |
| ---------------------------------- | --------------------------- |
| a radix-p pass                     | `2 p + 12`, or `2 b(p)`     |
| the input, the weights, the output | 10, under `2 x 6`           |

A pass is at most `2 p + 6` for the sums and products by constants, and 6
for the twiddle. Over `n` points and every pass that is `2 B(n) n m`, so

```text
|error| <= B(n) (u sum_j |x_j w_j| + 2 n m).
```

The second term is the smaller one once `sum_j |x_j w_j|` is above
`2 n m / u`: `n 2^-101` for CF32, `n 2^-968` for CF64. `test_fft_core` runs
inputs and products on both sides of that, with subnormal ones among them,
and shows that the first term alone does not hold there.

A weighted sequence has one condition: no sample or weight is itself
subnormal. Read as zero, a subnormal weight on a large sample loses their
whole product, which `m` does not bound.

**What it does not cover.** A length pocketfft runs by Bluestein is a
chirp convolution of length at least `2n - 1`, not a chain of radix
passes. Only the one-at-a-time path reaches it, never the lanes or
pffft. The formula still gives a number there (`B(1021) = 1040`), but it
was not derived for that structure, so it is held as measured:
`test_fft_core` reads 4.08 at 1021 for CF64 and 0.73 for CF32, the
second because CF32 runs Bluestein in double.

**What inputs reach.** `test_fft_core` prints each length's worst beside
its B, for the batched path and for the single transform, both in units of
`u sum_j |x_j w_j|`:

| path, n                             | worst | B    | under |
| ----------------------------------- | ----- | ---- | ----- |
| CF32 lanes, 40                      | 1.23  | 42   | 34x   |
| CF32 lanes, 48                      | 2.51  | 42   | 17x   |
| CF32 lanes, 90                      | 1.32  | 64   | 49x   |
| CF32 lanes, 2046                    | 2.02  | 98   | 48x   |
| CF32 one at a time (pffft), 48      | 3.07  | 42   | 14x   |
| CF32 one at a time (promoted), 2046 | 0.80  | 98   | 123x  |
| CF64, 40                            | 1.29  | 42   | 33x   |
| CF64, 48                            | 1.56  | 42   | 27x   |
| CF64 Bluestein, 1021                | 4.08  | 1040 | 255x  |

B is the contract, and it is 14 to 255 times looser than any input
reaches. So the test also pins the measured margin, 6.0, as a regression
check, not a promise. Each sabotage of the lanes (a wrong twiddle sign,
two lanes swapped in the scatter, a twiddle table read one place off)
errs by 1.2e7 to 2.7e7 u, far past both.

## What the lanes bought

The same rows, after: `bench_fft_core` pinned to one core, ns per output
bin, aarch64 (GCC 15.2). `make bench-ab A=aa619f67b B=e2aa2bec6 K=5`,
confirmed by a second run, gives the ratios, each the new time over the
old:

| n    | path      | `execute_many`, 64 rows | ratio | `execute_many`, 64 columns | ratio |
| ---- | --------- | ----------------------- | ----- | -------------------------- | ----- |
| 90   | lanes     | 1.02                    | 0.52  | 1.02                       | 0.40  |
| 128  | pffft     | 0.83                    | tie   | 1.39                       | tie   |
| 800  | pffft     | 1.00                    | tie   | 1.59                       | tie   |
| 1021 | Bluestein | 10.07                   | new   | 10.63                      | new   |
| 1024 | pffft     | 0.93                    | tie   | 1.65                       | tie   |
| 2046 | lanes     | 2.53                    | 0.51  | 2.69                       | 0.47  |
| 4096 | pffft     | 1.12                    | tie   | 2.58                       | tie   |

At 2046 the batched transform is now 1.9x the single `execute_cf32`
(4.78), and at 90 1.9x (1.94). The prime 1021 runs by Bluestein in
double for either type (9.9 ns a bin for one `execute_cf32` or
`execute_cf64`), one at a time; its rows are new, so they have no
ratio. Every other row of the suite ties: one read 1.7% slower in both
five-pass runs (`many_cols_gather8[n=256]`, a pffft length, the same
code as before) and tied in a nine-pass run of that row alone.

## Dispatch

The lanes run where pffft does not: `dp_pocketfft_plan_1d` builds the
four-lane plan only when it built no pffft setup. A first build ran
the lanes at every length, and at the pffft lengths they lost: 64 rows
19 to 28% slower at 128, 800, 1024 and 4096, and wide column batches
up to 1.38x slower (`many_cols_gather16[n=65536]`). Only 64 columns
gained there (0.60 to 0.81), and not enough to give the pffft lengths
two paths. `test_fft_core` pins the rule both ways (lanes at 40, 90 and
2046; none at 48, 128 and 1024), red when the lane plan is built at
every length.

## CF64: two at a time

CF64 has no pffft, so every CF64 length ran the scalar passes one sequence
at a time. A CF64 batch now runs two sequences at once at every length
with a lane plan, which is every length but a Bluestein one
([#3768](https://github.com/doppler-dsp/doppler/issues/3768)). The type is
two doubles instead of four floats, and the rest is the same kernel.

- **Every sequence takes the lanes, an odd last one included.** It fills
    both, and both write its bins. A pair of 128-point columns costs 1.07
    of what one sequence did on aarch64 and 0.94 on x86-64, so the
    leftover is nearly free. The scalar passes round differently, so
    sending it there made a column's bytes depend on its place in the
    batch, which `fft_core.h` promises they do not: `test_fft_core`'s
    place test was red on both machines for that version.

- **A batch may differ from `dp_fft_execute_cf64()` in the last bits**,
    which still runs one sequence through the scalar passes. The error
    bound is the same for both, so they are within `2 B(n) u sum|x w|` of
    each other. The bits differ because the vendored passes are compiled
    with `-ffast-math` and without `-ffp-contract=off`, so the compiler
    fuses and reorders the scalar and the vector build differently.
    `test_fft_core` holds the difference to that bound at each length it
    runs, and to 12 `u sum|x w|` as a regression check: twice the 6 it
    holds each side's own error to.

- **An engine has its lanes only together with a gather of two sequences.**
    Refused either, the instance runs CF64 one sequence at a time, which for
    contiguous sequences needs no memory, so the lanes add no way for a call
    to abort. Once an engine has the pair no later refusal takes it away:
    a buffer is let go only when a wider one replaces it.
    `test_cf64_refusals` refuses each allocation in turn.

- **The plan borrows the double plan's twiddles** and adds a scratch of
    `4 n` doubles, 32 bytes a point an engine. The first CF64 batch builds
    it, so an instance that runs none does not carry it. The gather is as
    wide as the call uses: 32 bytes a point for contiguous sequences, 64 or
    128 for strided ones, and no second buffer for the scatter. The first
    batch also pays for touching those new pages, which
    `make bench-fft-gather64-sweep` prints. Either every
    engine of an instance has it or none does: `lanes_ready_cf64()` decides
    once, before any worker runs, so a refused allocation cannot make a bin
    depend on the worker that computed it.

- **Columns are gathered eight at a time**, not a pair at a time. A pair
    read each cache line of the grid more than once, and on aarch64 that
    left 512x512 5% and 1024x1024 11% slower than one column at a time.
    From 800 points on aarch64 gathers four, because eight columns no
    longer fit beside the passes in its 96 KB of L1 data cache:
    `DP_FFT_MANY_GATHER64_BYTES` in `fft_private.h`.
    `make bench-fft-gather64-sweep` prints every width at every shape,
    with the shipped choice beside them.

`make bench-ab`, portable build, one thread, the new time over the old,
each the second of two runs (a row counts only where both agree):

| `FFT2D` CF64 | aarch64 | x86-64 |
| ------------ | ------- | ------ |
| 4x4          | tie     | 0.94   |
| 8x8          | 0.67    | 0.77   |
| 16x16        | 0.73    | 0.68   |
| 8x64         | 0.65    | 0.61   |
| 64x64        | 0.79    | 0.66   |
| 256x256      | 0.75    | 0.59   |
| 512x512      | 0.89    | 0.66   |
| 1024x1024    | 0.94    | 0.68   |
| 128x4096     | 0.87    | 0.74   |
| 4096x128     | 0.94    | 0.75   |

## One pass source, built three times

The passes exist once, in `vendor/pocketfft/`. The complex ones (from
`PMC` through `pass_all`) live in `pocketfft_cpass.inc`, with their
types and names made parameters, and `pocketfft_c99.c` includes it three
times: over `double` exactly as upstream has them, and over four-float and
two-double vectors through the GCC and Clang vector extension
(`__attribute__ ((vector_size (16)))`, element-wise arithmetic and a
scalar broadcast). One copy of the logic. The double build is the same
machine code as before: the disassembly of `pocketfft_c99.o` with the
template and without it is identical, all 60 functions, at the library's
`-O3 -ffast-math` (aarch64, GCC 15.2).

The cost is a vendored file that is no longer a plain copy, so
re-vendoring is a procedure, not a copy: `vendor/pocketfft/README.md`
lists the mechanical edit step by step, and ends with a function-by-function
disassembly comparison as the proof that the double build did not move.
The vector extension is GCC and Clang only. clang-cl, which builds
doppler's Windows wheels, has it. MSVC's cl.exe does not, and keeps the
one-at-a-time path.

Two alternatives were measured against it and set aside:

- **Write the passes again over a lane type** (about 600 lines): two
    implementations of the same passes, which drift, and nothing measured
    was a reason to accept that.
- **Vendor pocketfft's C++ header behind a C shim** (its `vtype_t`
    multi-transform): the least kernel code, but a C++ compiler in every
    build and the C++ runtime linked into `libdoppler` and everything
    that links it, in a project that states a C compiler is all it
    needs.

## FFT2D: the rows, then the columns

`FFT2D` is two passes of `execute_many` (#3746 item 6): the ny rows of
length nx into a grid-sized work buffer, then the nx columns of length ny
from there into the output. Each pass takes its own length's route, so a
grid with one awkward axis gets the lanes on that axis and pffft on the
other. pocketfft's own 2-D plan, with its transpose and column gather, is
deleted, and its three entry points with it.

**Accuracy.** The row pass leaves each row bin within B(nx) u S_r of the
exact row DFT, S_r the row's sum |x|. The column pass computes a DFT of
those rounded rows, within B(ny) u of their column's sum, and that sum is
at most S + O(u S), S the whole grid's sum |x|, because a DFT bin is at
most the sum of its input. The row errors themselves pass through the
column DFT, whose output is at most the sum of its input: at most
B(nx) u S. So to first order, like B, each 2-D bin is within
(B(nx) + B(ny)) u S of the exact 2-D DFT. `test_fft2d_core` holds every
execute, CF32 and CF64, both signs, to it on shapes that put each axis
on each route (pffft 48 and 64, the lanes 40 and 90, Bluestein 1021),
against a separable long-double reference, and pins the measured margin.

**Speed.** At c4229d8c3, the commit before the switch, `bench_fft2d_core`
timed the old 2-D plan against the two passes on one thread, interleaved
round by round, on top of the lanes.
Each row's minimum over five runs, aarch64 (GCC 15.2); the ratio is the
old time over the new, so above 1 the two passes are faster, and the
spread is the row's worst max/min across the five runs:

| ny x nx   | cf32 | cf32 inverse | cf64  | spread |
| --------- | ---- | ------------ | ----- | ------ |
| 512x512   | 1.19 | 1.22         | 1.11  | 1.026  |
| 1024x1024 | 1.32 | 1.33         | 1.17  | 1.019  |
| 128x1024  | 1.42 | 1.30         | 1.37  | 1.037  |
| 64x800    | 1.19 | 1.10         | 0.983 | 1.084  |
| 1024x128  | 1.18 | 1.18         | 1.18  | 1.028  |
| 4096x128  | 1.25 | 1.18         | 1.03  | 1.031  |
| 128x4096  | 1.48 | 1.46         | 1.22  | 1.061  |
| 90x1024   | 2.32 | 2.37         | 1.34  | 1.027  |
| 90x2046   | 1.86 | 1.89         | 0.991 | 1.038  |
| 2046x90   | 2.03 | 2.04         | 1.008 | 1.034  |

CF32 is faster at every shape, most where an axis is awkward. CF64 reads
slower at two shapes, 64 x 800 (0.983) and 90 x 2046 (0.991), both inside
their row's spread, so FFT2D takes the two passes at every shape with no
length test.

## x86-64

| ISA          | measured?                                                                                                                                                                            |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| aarch64 NEON | this page, on the development box                                                                                                                                                    |
| x86-64 SSE2  | not measured: no x86-64 box in this run. CI's `bench-run-check` runs the `len_*` and `many_*64` rows on its x86-64 runners once they land, but checks that they run, not their speed |
| x86-64 AVX2  | not measured, and (ii) would need a second, eight-lane instantiation                                                                                                                 |

## Unknowns

- Whether a smooth padded length (2048 instead of 2046) is the better
    fix for #3047's forward transform. That is a separate change, and not
    this one: it changes the caller's arithmetic, where this changes none.
