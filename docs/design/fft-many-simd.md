---
description: "SIMD across the batch for dp_fft_execute_many: where the cf32 FFT spends its time at each length, three ways to get a lane kernel, and the dispatch rule"
---

# Many FFTs at once — SIMD across the batch

`dp_fft_execute_many_cf32` ([fft-many.md](fft-many.md)) transforms its
sequences one at a time. This page is the plan for transforming four of
them at once, one per SIMD lane, without changing its signature or its
accuracy contract. It is item 8 of
[#3746](https://github.com/doppler-dsp/doppler/issues/3746) and the
"batch FFTs across the correlator's independent rows" step of
[#3047](https://github.com/doppler-dsp/doppler/issues/3047) phase 1.

**Status: measured, not built.** The kernel waits on the choice in
[Three ways to get the kernel](#three-ways-to-get-the-kernel).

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
    1.12). That is the gather and scatter around each transform. A lane
    kernel reads sample j of four neighbouring columns as one vector, which
    is how a row-major grid already stores them, so the transposition goes
    away. This is the one gain that applies at the Stage-2 lengths.

The scalar float column is the one number no committed bench prints: the
vendored `pocketfft_c99.c` with `double` rewritten to `float` (`long double` twiddles kept), built outside the tree and timed on
`cfft_forward` the same way. It is the baseline for the "stop promoting"
gain only, and is never shipped. One run of the rows read
`many_rows64[n=128]` at 1.70, twice the 0.84 of six repeats; an
unpinned run can land on an efficiency core, which `make bench-ab`
avoids by pinning.

## What the kernel is

Four sequences per lane group, sample j of sequence q at `g[j * 4 + q]`:
the gather already reads four neighbouring columns per row, so it writes
them interleaved instead of one sequence after another. The radix passes
of `pocketfft_c99.c` run unchanged in structure, with each complex value
a pair of four-float vectors and each twiddle a scalar broadcast to all
lanes. The plan's factorisation and twiddles are pocketfft's, computed
once per plan as today.

- **Accuracy.** The contract stays the one in `fft_core.h`: each bin
    within 4 u sum_j |x_j w_j| of `dp_fft_execute_cf32` on the same
    sequence. A float pass rounds at float, where today's awkward-length
    path rounds at double, so that bound is the one to recheck: it is
    derived from pocketfft's per-stage error and gated by the same
    harness as item 1 (`MANY_CASE_DEFINE` in `test_fft_core.c`), with a
    sabotage that a wrong twiddle sign or lane goes red.
- **Where the scalar path stays.** A count that is not a multiple of four
    leaves up to three sequences, which take today's path. A length pffft
    takes keeps pffft for rows, where it is already one transform's SIMD;
    for columns the lane kernel is used where it measures faster than
    pffft plus the transposition, and the crossover is recorded here. A
    CF64 call keeps today's path.
- **What does not change.** The signature, the refusals, the error bound,
    and the scratch that degrades on an allocation refusal down to O(n).
    Only the internal gather layout changes, and `fft_private.h` holds it.

## Three ways to get the kernel

The passes exist once today, in `vendor/pocketfft/pocketfft_c99.c`,
double-precision and scalar.

### (i) A fresh C lane kernel

Write the radix passes again (2, 3, 4, 5, 7, 11, the generic one and the
driver, about 600 lines) over a four-lane type.

- Cost: the most new code; every pass has to be written and tested.
- Risk: two peer implementations of the same passes, which drift. A fix
    to one (pocketfft's own history has them) does not reach the other.
    The repository's rule is that this needs an extremely good reason, and
    nothing measured here is one.

### (ii) One pass source, instantiated twice

Turn the pass code into a template over the element type: include it
twice, once with a scalar double complex (today) and once with a
four-float-vector complex, using the GCC and Clang vector extension
(`__attribute__ ((vector_size (16)))`, element-wise `+ - *` and scalar
broadcast). One copy of the logic.

- Cost: a mechanical edit of the vendored file (types and the
    complex-arithmetic macros made parameters), plus the lane driver.
- Risk: `pocketfft_c99.c` stops being a clean vendor copy. It already
    carries one local change (an include renamed). Re-vendoring becomes a
    three-way merge of upstream onto the parameterised file; upstream's C
    version changes rarely, and the diff is mechanical. The vector
    extension is GCC and Clang only: Windows builds use clang-cl, which
    has it; MSVC proper does not, and would keep the scalar path.
- Portability: the same source compiles to NEON on aarch64 and SSE2 on
    x86-64 with no intrinsics; AVX's eight lanes would be a second
    instantiation.

### (iii) Vendor pocketfft's C++ header behind a C shim

The C++ `pocketfft_hdronly.hpp` already transforms several sequences per
vector (its `vtype_t` multi-transform). One C++ translation unit would
wrap it in a C function.

- Cost: the least kernel code, and upstream's tested implementation.
- Risk: the build. The project declares `LANGUAGES C` and states that a
    C compiler is all it needs (root `CMakeLists.txt`). This adds a C++
    compiler to every build and every wheel, and links the C++ runtime
    into `libdoppler` (libstdc++ on Linux, the MSVC runtime under
    clang-cl), which the Rust crate and every C consumer then inherit.
    `cxx-headers-check` is unaffected (it checks that the public headers
    parse as C++, not how the library is built). The static library's
    consumers would need to link the C++ runtime themselves.

### Recommendation

(ii). It is the only one with a single copy of the passes and no new
language in the build. Its cost is a parameterised vendor file, which is
a smaller and more visible risk than (i)'s drift or (iii)'s runtime
dependency. (iii) is the fallback if the vector extension cannot reach a
platform the project must support.

## x86-64

| ISA          | measured?                                                                                                                                                                            |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| aarch64 NEON | this page, on the development box                                                                                                                                                    |
| x86-64 SSE2  | not measured: no x86-64 box in this run. CI's `bench-run-check` runs the `len_*` and `many_*64` rows on its x86-64 runners once they land, but checks that they run, not their speed |
| x86-64 AVX2  | not measured, and (ii) would need a second, eight-lane instantiation                                                                                                                 |

## Unknowns

- The pffft crossover for columns: whether the lane kernel beats pffft
    plus the transposition at 128 and 1024, which decides the Stage-2
    end-to-end gain. It is the first number the kernel's bench reports.
- Whether a smooth padded length (2048 instead of 2046) is the better
    fix for #3047's forward transform. That is a separate change, and not
    this one: it changes the caller's arithmetic, where this changes none.
