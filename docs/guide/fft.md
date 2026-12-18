---
description: "FFT plans in Python and C: one transform, and many along one axis of a 2-D array, zero-padded, column-sliced and weighted in one call"
---

# FFTs — one transform, or many along an axis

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

## Reference

- Python: `doppler.spectral.FFT` in the API reference.
- C: `dp_fft_execute_many_cf32()` and `dp_fft_execute_many_cf64()` in
    `fft_core.h`.
