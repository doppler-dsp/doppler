"""Benchmark for the Writer / Reader file type codecs.

Round-trip throughput per file type and sample type: the Writer quantises +
frames, the Reader parses + dequantises. Both delegate the hot loop to C.
A write is measured in memory and on disk (``media_dir``); a read takes its
file from disk (``disk_dir``), out of the system's cache.

Run: pytest src/doppler/wfm/benchmarks/bench_compose.py --benchmark-only
"""

import pytest

from doppler.wfm.compose import Composer, Reader, Writer

BLOCK = 65_536


@pytest.fixture
def samples():
    return Composer(type="qpsk", sps=8, num_samples=BLOCK).compose()


@pytest.mark.parametrize(
    "file_type,stype",
    [("raw", "cf32"), ("raw", "ci16"), ("blue", "cf32"), ("csv", "cf32")],
)
def test_bench_writer(benchmark, samples, media_dir, file_type, stype):
    p = str(media_dir / f"b_{file_type}.{stype}")

    def write():
        with Writer(p, fs=1e6, file_type=file_type, sample_type=stype) as w:
            w.write(samples)

    benchmark(write)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = BLOCK / benchmark.stats["mean"] / 1e6


@pytest.mark.parametrize(
    "file_type,stype", [("raw", "cf32"), ("raw", "ci16"), ("blue", "cf32")]
)
def test_bench_reader(benchmark, samples, disk_dir, file_type, stype):
    p = str(disk_dir / f"b_{file_type}.{stype}")
    with Writer(p, fs=1e6, file_type=file_type, sample_type=stype) as w:
        w.write(samples)

    def read():
        r = Reader(p, sample_type=stype)
        while len(r.read(65536)):
            pass
        r.close()

    benchmark(read)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = BLOCK / benchmark.stats["mean"] / 1e6
