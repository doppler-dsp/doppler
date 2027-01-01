---
description: "Put a Doppler shift on a signal the way motion does: DopplerChannel moves the carrier and every clock together, from one number in ppm."
---

# Doppler on a Signal

[`DopplerChannel`][doppler.impairment.DopplerChannel] takes a complex signal
and gives back what a receiver hears when the transmitter moves. Motion
rescales time, so the carrier, the chips, the symbols and the frames all
change by the same share. A frequency offset alone moves only the carrier, and
a receiver tested with that never has to follow a code that runs fast.

```python
import numpy as np

from doppler.impairment import DopplerChannel

fs, fc = 1e6, 2.2e9
x = np.ones(300_000, np.complex64)

ch = DopplerChannel(fs=fs, carrier_hz=fc, doppler_ppm=20.0)
y = ch.execute(x)
assert round(ch.offset_hz) == 44_000  # the carrier, in Hz
assert len(y) == 299_995  # the clocks: 20 ppm fast, so 5 samples fewer
```

- **`doppler_ppm`** is the speed over the speed of light, in millionths.
    Positive is closing: the clocks run fast and fewer samples come out than
    go in. Negative is opening, and more come out.
- **`carrier_hz`** turns ppm into Hz. Leave it 0 to move the clocks and hold
    the carrier still.
- **`doppler_rate_ppm_s`** moves the Doppler along a straight line. For any
    other path, a satellite pass for one, give
    [`execute_profile`][doppler.impairment.DopplerChannel.execute_profile] one
    value per sample.

## Blocks of any length

The channel keeps its place between calls. A stream in blocks gives the same
samples as one call, bit for bit, and a block can have any length:

```python
ch.reset()
blocks = [ch.execute(b) for b in np.array_split(x, 7)]
assert np.array_equal(np.concatenate(blocks), y)
```

To write into a buffer of your own, ask `execute_max_out` how long it has to
be for the next block. With a `doppler_rate_ppm_s` the answer changes as the
stream goes on, so ask before each call:

```python
away = DopplerChannel(fs=fs, carrier_hz=fc, doppler_ppm=-1000.0)
out = np.empty(away.execute_max_out(len(x)), np.complex64)
z = away.execute(x, out=out)  # a view of out
assert len(z) == 300_301
```

A call that could not take its whole block raises `RuntimeError` instead of
returning a short array: [what to do then](resampling.md#if-a-block-is-lost).

## See also

- [The gallery page](../gallery/doppler-channel.md) shows the carrier, the
    code slip and a ramp, and [a satellite pass](../gallery/doppler-channel-profile.md)
    is the array form.
- [wfmgen's options](wfmgen/options.md) put the same channel on a source of a
    scene with `doppler` and `doppler_rate`.
- [Why it is built this way](../design/doppler-channel.md).
