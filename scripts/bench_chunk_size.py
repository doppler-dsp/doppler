#!/usr/bin/env python3
"""What the chunk size costs: speed and memory of one recording, read, tuned
and written back in chunks of each size.

The loop is the one ``docs/guide/chunking.md`` shows: ``Reader.read``,
``DDC.execute``, ``Writer.write``. Each size has a process of its own,
because the memory reported is the most the process ever held, less what it
held before the loop. The sizes take turns, ``ROUNDS`` times each, so a
machine that slows down slows every size. The speed is the median, in input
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
import statistics
import sys
import tempfile
import time
from pathlib import Path

from doppler.ddc import DDC
from doppler.wfm import Composer, Reader, Segment, Writer

ROUNDS = 9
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
    """The most memory this process has held, in bytes.

    Linux starts a child's ``ru_maxrss`` at its parent's, which hides what
    the child adds below that; its ``VmHWM`` is the process's own.
    """
    status = Path("/proc/self/status")
    if status.exists():
        return int(status.read_text().split("VmHWM:")[1].split()[0]) * 1024
    most = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    return most if sys.platform == "darwin" else most * 1024


def one_pass(recording: Path, chunk: int) -> tuple[float, int]:
    """One pass at one size: samples a second, and the bytes it added."""
    result = recording.with_suffix(f".{chunk}")
    tune(recording, result, SIZES[0])  # what any size needs once
    before = held()
    done, seconds = tune(recording, result, chunk)
    result.unlink()
    return done / seconds, held() - before


def stream_only(chunk: int, samples: int, **level: float) -> float:
    """One pass of ``Composer.stream()`` alone: samples a second."""
    scene = Composer(Segment("qpsk", sps=8, num_samples=samples, **level))
    with scene as signal:
        start = time.perf_counter()
        for _x in signal.stream(chunk):
            pass
        return samples / (time.perf_counter() - start)


def file_table(sizes: list[int], samples: int) -> None:
    """One row for each chunk size: the speed of the loop, and its memory."""
    spawn = multiprocessing.get_context("spawn")
    with tempfile.TemporaryDirectory() as tmp:
        recording = Path(tmp) / "recording.blue"
        scene = Composer(Segment("qpsk", sps=8, num_samples=samples))
        with Writer(recording, 1e6, file_type="blue", sample_type="ci16") as w:
            for x in scene.stream():
                w.write(x)
        own = {chunk: spawn.Pool(1) for chunk in sizes}
        try:
            passes = [
                {c: own[c].apply(one_pass, (recording, c)) for c in sizes}
                for _ in range(ROUNDS)
            ]
        finally:
            for pool in own.values():
                pool.terminate()
    print(f"{'chunk':>12}  {'speed':>12}  {'memory':>10}")
    print(f"{'samples':>12}  {'MS/s':>12}  {'MiB':>10}")
    for chunk in sizes:
        speed = statistics.median(p[chunk][0] for p in passes)
        # The first pass adds the memory; the later ones use it again.
        memory = sum(p[chunk][1] for p in passes)
        print(f"{chunk:12,}  {speed / 1e6:12.2f}  {memory / 2**20:10.1f}")


def composer_table(sizes: list[int], samples: int) -> None:
    """One row for each chunk size, without noise and at 10 dB."""
    clean = []
    noisy = []
    for _ in range(ROUNDS):
        clean.append({c: stream_only(c, samples) for c in sizes})
        noisy.append({c: stream_only(c, samples, snr=10.0) for c in sizes})
    print(f"{'chunk':>12}  {'no noise':>12}  {'10 dB':>12}")
    print(f"{'samples':>12}  {'MS/s':>12}  {'MS/s':>12}")
    for chunk in sizes:
        a, b = (statistics.median(p[chunk] for p in x) for x in (clean, noisy))
        print(f"{chunk:12,}  {a / 1e6:12.2f}  {b / 1e6:12.2f}")


def main() -> int:
    """Print one row for each chunk size."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--samples", type=int, default=SIZES[-1] * 2)
    ap.add_argument("--source", choices=["file", "composer"], default="file")
    args = ap.parse_args()
    sizes = [size for size in SIZES if size <= args.samples]
    table = composer_table if args.source == "composer" else file_table
    table(sizes, args.samples)
    return 0


if __name__ == "__main__":
    sys.exit(main())
