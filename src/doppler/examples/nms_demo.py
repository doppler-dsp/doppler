"""nms_demo.py -- streaming peak picking with a per-sample floor.

Drives :class:`doppler.detection.NMS` over a stream of triangular bumps. The
bumps are built so every expected peak can be read off the construction:

* a bump at 100 (amplitude 10) is the only maximum in its neighbourhood, and
  is emitted;
* two equal bumps at 300 and 301 (amplitude 10) form a plateau, and the first
  sample of the plateau wins (the tie rule: strict on the left, non-strict on
  the right), so only 300 is emitted;
* a bump at 500 (amplitude 6) clears the floor of 5 and is emitted;
* a bump at 700 (amplitude 2) sits below the floor and is never a peak, even
  though it is the largest value in its own neighbourhood.

The demo checks three things. The peaks are exactly the ones above. Feeding
the same stream in blocks of any size gives the same peaks, so the caller can
chunk the stream freely. A peak is emitted only ``W`` samples after it
arrives: a call that stops early has confirmed only the peaks it has seen
enough of.

Run:  python -m doppler.examples.nms_demo
"""

from __future__ import annotations

import numpy as np

from doppler.detection import NMS

HALF_WIDTH = 5
FLOOR = 5.0
EXPECTED_INDEX = [100, 300, 500]
EXPECTED_VALUE = [10.0, 10.0, 6.0]


def make_stream(n: int = 1000) -> np.ndarray:
    """Build the test stream: triangular bumps on a zero floor.

    Parameters
    ----------
    n : int, default 1000
        Stream length in samples.

    Returns
    -------
    numpy.ndarray
        float32 samples. Each bump is a triangle of half-width 5 whose apex is
        the bump's amplitude, and where bumps overlap the larger value wins.
    """
    x = np.zeros(n, dtype=np.float32)
    for centre, amplitude in [
        (100, 10.0),
        (300, 10.0),
        (301, 10.0),
        (500, 6.0),
        (700, 2.0),
    ]:
        for k in range(-5, 6):
            if 0 <= centre + k < n:
                value = amplitude - abs(k) * amplitude / 6.0
                x[centre + k] = max(x[centre + k], value)
    return x


def run_blocks(x: np.ndarray, block: int) -> tuple[list[int], list[float]]:
    """Feed the stream in blocks of @p block samples, then flush.

    Parameters
    ----------
    x : numpy.ndarray
        The stream.
    block : int
        Samples per ``update`` call.

    Returns
    -------
    tuple[list[int], list[float]]
        Every emitted peak's index and value, in order.
    """
    obj = NMS(half_width=HALF_WIDTH, floor=FLOOR)
    indices: list[int] = []
    values: list[float] = []
    for start in range(0, x.size, block):
        idx, val = obj.update(x[start : start + block])
        indices += idx.tolist()
        values += val.tolist()
    idx, val = obj.flush()
    indices += idx.tolist()
    values += val.tolist()
    obj.destroy()
    return indices, values


def main() -> None:
    """Run the demo and assert its three claims."""
    x = make_stream()

    whole_idx, whole_val = run_blocks(x, block=x.size)
    assert whole_idx == EXPECTED_INDEX, whole_idx
    assert whole_val == EXPECTED_VALUE, whole_val

    for block in (1, 7, 37, 256):
        idx, val = run_blocks(x, block=block)
        assert idx == whole_idx and val == whole_val, (block, idx)

    # Latency: the peak at 300 is decided only when sample 305 arrives, so a
    # call that stops at 302 has confirmed the bump at 100 and nothing more.
    lag = NMS(half_width=HALF_WIDTH, floor=FLOOR)
    idx, _ = lag.update(x[:302])
    assert idx.tolist() == [100], idx
    lag.destroy()

    print(f"peaks: {whole_idx}")
    print(
        "NMS demo: OK -- the plateau's first sample wins, the floor holds, "
        "and every block size agrees."
    )


if __name__ == "__main__":
    main()
