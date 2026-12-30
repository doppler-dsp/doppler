#!/usr/bin/env python3
"""What the chunk size costs: speed and memory of one recording, read, tuned
and written back in chunks of each size.

The loop is the one ``docs/guide/chunking.md`` shows: ``Reader.read``,
``DDC.execute``, ``Writer.write``. Each size runs in a process of its own,
because the memory reported is the most the process ever held, less what it
held before the loop. The speed is the best of ``ROUNDS`` passes, in input
samples; the recording is in the page cache, so a slow disk is not in it.
Small chunks read only the start of the recording, ``MOST_CALLS`` calls of it.

It prints a table and records nothing: ``make bench-chunk-size``. With
``--source composer`` it times ``Composer.stream()`` alone, the loop doing
nothing with the chunks, for a signal without noise and one with.
"""

from __future__ import annotations

import argparse
import multiprocessing
import resource
import sys
import tempfile
import time
from pathlib import Path

from doppler.ddc import DDC
from doppler.wfm import Composer, Reader, Segment, Writer

ROUNDS = 5
MOST_CALLS = 20_000
#: Powers of four, 64 samples to 16 Mi.
SIZES = [4**k for k in range(3, 13)]


def tune(recording: Path, result: Path, chunk: int) -> tuple[int, float]:
    """Read, tune and write; the samples read and the seconds it took."""
    ddc = DDC(-0.1, 0.25)
    done = 0
    start = time.perf_counter()
    with (
        Reader(recording) as r,
        Writer(result, r.fs * ddc.rate, sidecar=False) as w,
    ):
        for _ in range(MOST_CALLS):
            x = r.read(chunk)
            if not len(x):
                break
            w.write(ddc.execute(x))
            done += len(x)
    return done, time.perf_counter() - start


def held() -> int:
    """The most memory this process has held, in bytes."""
    most = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    return most if sys.platform == "darwin" else most * 1024


def measure(recording: Path, chunk: int) -> tuple[float, int]:
    """One size: input samples a second, and the bytes the loop added."""
    result = recording.with_suffix(".out")
    tune(recording, result, SIZES[0])  # what any size needs once
    before = held()
    passes = [tune(recording, result, chunk) for _ in range(ROUNDS)]
    return max(n / s for n, s in passes), held() - before


def stream_only(chunk: int, samples: int, **level: float) -> float:
    """``Composer.stream()`` alone: samples a second."""
    best = float("inf")
    for _ in range(ROUNDS):
        scene = Composer(Segment("qpsk", sps=8, num_samples=samples, **level))
        with scene as signal:
            start = time.perf_counter()
            for _x in signal.stream(chunk):
                pass
            best = min(best, time.perf_counter() - start)
    return samples / best


def composer_table(samples: int) -> None:
    """One row for each chunk size, without noise and at 10 dB."""
    print(f"{'chunk':>12}  {'no noise':>12}  {'10 dB':>12}")
    print(f"{'samples':>12}  {'MS/s':>12}  {'MS/s':>12}")
    for chunk in SIZES:
        if chunk > samples:
            break
        clean = stream_only(chunk, samples)
        noisy = stream_only(chunk, samples, snr=10.0)
        print(f"{chunk:12,}  {clean / 1e6:12.0f}  {noisy / 1e6:12.0f}")


def main() -> int:
    """Print one row for each chunk size."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--samples", type=int, default=SIZES[-1] * 2)
    ap.add_argument("--source", choices=["file", "composer"], default="file")
    args = ap.parse_args()
    if args.source == "composer":
        composer_table(args.samples)
        return 0
    spawn = multiprocessing.get_context("spawn")
    with tempfile.TemporaryDirectory() as tmp:
        recording = Path(tmp) / "recording.blue"
        scene = Composer(Segment("qpsk", sps=8, num_samples=args.samples))
        with Writer(recording, 1e6, file_type="blue", sample_type="ci16") as w:
            for x in scene.stream():
                w.write(x)
        print(f"{'chunk':>12}  {'speed':>12}  {'memory':>10}")
        print(f"{'samples':>12}  {'MS/s':>12}  {'MiB':>10}")
        for chunk in SIZES:
            if chunk > args.samples:
                break
            with spawn.Pool(1) as own:
                speed, memory = own.apply(measure, (recording, chunk))
            print(
                f"{chunk:12,}  {speed / 1e6:12.0f}  {memory / 2**20:10.1f}",
                flush=True,
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())
