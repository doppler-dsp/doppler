---
description: "FFT plans in Python and C: one transform, and many along one axis of a 2-D array, zero-padded, column-sliced and weighted in one call"
---

# FFTs — one transform, or many along an axis

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/fft/">Read it on the documentation site</a>.
</p>

`FFT(n)` is a plan for transforms of length `n`, made once and reused. It
transforms one vector at a time with `execute_cf32` / `execute_cf64`, or a
whole stack of them along one axis of a 2-D array with `execute_many_cf32`
/ `execute_many_cf64`. `FFT2D` transforms a whole grid.

One plan per thread: each execute releases the GIL, so separate plans on
separate threads run at the same time, and one plan shared between threads
is a data race ([threading](../design/threading.md)).

## One transform

```python
import numpy as np
from doppler.spectral import FFT

x = np.exp(2j * np.pi * 3 * np.arange(16) / 16).astype(np.complex64)
X = FFT(16).execute_cf32(x)
print(int(np.argmax(np.abs(X))))
```

```text
3
```

## Many transforms along one axis

`execute_many_cf32(x, axis=-1, weights=None, out=None)` transforms every
1-D slice of a 2-D `x` along `axis`, each zero-padded from its length to
the plan's `n`. The result has `n` along that axis. It is what
`np.fft.fft(x, n=n, axis=axis)` computes, without leaving C. The
coarse-to-fine refinement of a dechirp-first detector
([#3746](https://github.com/doppler-dsp/doppler/issues/3746)) is the
shape it was built for; its whole worked example is
`src/doppler/examples/fft_many_demo.py`.

A capture framed as chirps (rows, slow time) of samples (columns, fast
time):

```python
--8<-- "src/doppler/examples/fft_many_demo.py:setup"
```

**Rows.** One zero-padded FFT per row, in one call:

```python
--8<-- "src/doppler/examples/fft_many_demo.py:rows"
```

**A band of columns, weighted.** Only the columns around a coarse peak are
transformed along slow time. `band` is a view of `spec`, and a view is
read where it lies: the strides are passed to C rather than copied into a
contiguous array. `weights` multiplies each slice sample-by-sample before
its transform, so a Doppler-rate de-rotation, which depends only on slow
time, is one argument:

```python
--8<-- "src/doppler/examples/fft_many_demo.py:slice"
```

**One output buffer.** `out=` is written in place and returned, so a
search over hypotheses allocates nothing per call:

```python
--8<-- "src/doppler/examples/fft_many_demo.py:out"
```

What a caller decides:

- **`axis`** — `-1` (or `1`) transforms rows, `0` (or `-2`) columns.
- **the plan's `n`** — at least the slice length along `axis`; the rest is
    zero padding. A slice longer than `n` is refused with `ValueError`.
- **`weights`** — 1-D, one per sample along `axis`, applied as each
    sample is gathered.
- **`out`** — exactly the result's shape and dtype, writeable; it may be
    strided, but it may not overlap `x` or `weights`.

**A column batch on a wide power-of-two grid can run faster from a padded
array.** With `axis=0` the step from one sample to the next is a whole row,
and at some power-of-two row lengths that step is slow, probably because
the samples compete for the same few cache sets. Allocate the rows a
little longer and pass a view of the part you want; the bins are the same:

```python
--8<-- "src/doppler/examples/fft_padded_columns_demo.py:padded"
```

```python
grid, bins = padded(256, 4096), padded(256, 4096)
grid[:] = np.random.default_rng(1).standard_normal(grid.shape)
FFT(256).execute_many_cf32(grid, axis=0, out=bins)
same = FFT(256).execute_many_cf32(grid.copy(), axis=0)
assert np.array_equal(bins, same)
```

Time without padding over time with `x` and `out` both padded, one thread,
as printed by `python -m doppler.examples.fft_padded_columns_demo` on
2026-12-22 in the portable build, which is the one the wheels ship. Each
range is the three runs of one start of the program:

| grid        | x86-64 (Core Ultra X7 358H) | aarch64 (Snapdragon X2 Elite) |
| ----------- | --------------------------- | ----------------------------- |
| 256 x 4096  | 1.17 to 1.19                | 1.59 to 1.68                  |
| 1024 x 1024 | 1.13 to 1.14                | 1.29 to 1.40                  |
| 1024 x 2048 | 1.11 to 1.12                | 1.77 to 1.93                  |
| 64 x 8192   | 1.40 to 1.41                | 1.18 to 1.20                  |
| 512 x 512   | 1.08 to 1.10                | 0.96 to 0.98                  |

Another start can land outside its range, since the arrays move: 256 x
4096 on the same x86-64 machine has also read 1.07. So run it, or time your
own shape, before relying on a number. Making the padding unnecessary is
[#3880](https://github.com/doppler-dsp/doppler/issues/3880), whose ratios
are timed from C and differ from these at some shapes.

From C, the same call takes element strides for the input and the output,
so a column of a row-major grid is `in_stride = width`, `in_dist = 1`.
`native/examples/fft_many_demo.c` does the column band above, then checks
each column against the exact DFT of the weighted, padded column. The
contract is accuracy, not bits: each bin is within `B(n) u sum|x w|` of
that exact transform (`u` the unit roundoff), where `B(n)` comes from the
length's factors (`B(1024) = 56`, `B(2046) = 98`; the formula is in
`fft_core.h`), and the last bits may differ between batch sizes,
platforms and releases. `B` is a guarantee, not an estimate: what is
typically measured is 1 to 4 `u sum|x w|` at every length the tests
sweep, so a CF32 bin is good to a few parts in `2^24` of the input's
total magnitude, and a CF64 bin to a few parts in `2^53`.

## A whole grid — `FFT2D`

`FFT2D(ny, nx)` transforms a whole `ny x nx` grid along both axes, read as
a flat row-major array. A tone at one cycle a column and three a row lands
in bin `(1, 3)`:

```python
from doppler.spectral import FFT2D

ny, nx = 4, 8
r, c = np.arange(ny)[:, None], np.arange(nx)[None, :]
tone = np.exp(2j * np.pi * (r * 1 / ny + c * 3 / nx)).astype(np.complex64)
Y = FFT2D(ny, nx).execute_cf32(tone.ravel()).reshape(ny, nx)
peak = np.unravel_index(np.argmax(np.abs(Y)), Y.shape)
print(tuple(int(i) for i in peak))
```

```text
(1, 3)
```

`FFT2D` is itself two `execute_many` passes, the rows and then the
columns, so it runs as fast as each axis's length allows and is held to
the sum of the two 1-D bounds: each bin within `(B(nx) + B(ny)) u sum|x|`
of the exact 2-D DFT, `B(nx) + B(ny) = 112` at 1024 x 1024.

When only some rows or columns are wanted, or each axis has its own
length or weights, call the two `execute_many` passes yourself, as the
band of columns above does.

## A window that slides a row at a time

A 2-D transform over the last `NY` rows of a stream does not have to start
over when a row arrives. The row pass of a row never changes, so transform
each row once, keep it in a ring, and redo only the columns at each step:

```python
import numpy as np
from doppler.spectral import FFT, FFT2D

NY, NX = 64, 128
rng = np.random.default_rng(0)
noise = rng.standard_normal((2, 100, NX))
stream = (noise[0] + 1j * noise[1]).astype(np.complex64)

row_fft, col_fft = FFT(NX), FFT(NY)
ring = np.zeros((NY, NX), np.complex64)  # transformed rows
out = np.empty((NY, NX), np.complex64)
for t, row in enumerate(stream):
    ring[t % NY] = row_fft.execute_cf32(row)
    col_fft.execute_many_cf32(ring, axis=0, out=out)

# The ring's oldest row is not its first, which turns each Doppler bin by a
# known phase and leaves the power alone.
full = FFT2D(NY, NX).execute_cf32(stream[-NY:]).reshape(NY, NX)
print(np.allclose(np.abs(out), np.abs(full), rtol=1e-3, atol=1e-2))
```

```text
True
```

Each step costs one row and one column pass. The
[benchmarks](../benchmarks.md) track both passes and `FFT2D` at this size.

## Workers in one instance

`FFT(n, sign, nthreads)` and `FFT2D(ny, nx, sign, nthreads)` split a
batch across `nthreads` workers, created once with the instance:
`execute_many_cf32` / `_cf64` hands each worker whole sequences, and
`FFT2D` does the same for its rows and then its columns. One transform
always runs on one thread, so `nthreads` does nothing for a single
`execute_cf32`. `nthreads=0` is every usable processor; the
default is 1.

The split never changes a bit: every thread count gives the bytes one
worker gives. `threads` says how many workers the instance got:

```python
grid = (np.random.default_rng(7).standard_normal((256, 1024))
        .astype(np.complex64))
one = FFT(1024).execute_many_cf32(grid)
four = FFT(1024, -1, 4)
print(four.threads, bool(np.array_equal(four.execute_many_cf32(grid), one)))
```

```text
4 True
```

`nthreads` is a switch, and it is yours: above 1, every batch of 8 or more
sequences is split, up to one worker per 4 sequences, however little work
that is. Fewer than 8 run on the calling thread. A small batch can be
slower split than not, so leave `nthreads=1` until each worker's share is
longer than the [measured break-even](threads.md#how-much-work-is-enough).
On your own machine, `make bench-fft-split-sweep` in a source checkout
prints the speedup by length and batch size.

That break-even is larger for calls with gaps between them. An instance
called once a frame, after milliseconds of idling, also waits for processor
cores to leave their sleep states and speed up again. On an x86 machine with
20 threads, two workers called back to back were 1.2 times faster than one from
4 us of work each. After 10 ms idle they needed between 40 and 400 us,
depending on the run. Large work gains less too: four workers with 1 ms of
work each were 4.0 times faster than one back to back, and 2.0 to 2.1 times
after 10 ms idle. Time such a caller at its own frame rate, and keep
`nthreads=1` unless its batches are large.

Each instance brings its own workers, so calling `N` threaded instances
at once from `N` Python threads runs up to `N * nthreads` threads.

## Reference

- Python: `doppler.spectral.FFT` in the API reference.
- C: `dp_fft_execute_many_cf32()` and `dp_fft_execute_many_cf64()` in
    `fft_core.h`.
