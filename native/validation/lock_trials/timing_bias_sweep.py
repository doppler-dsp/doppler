"""The demodulator's timing bias against the symbol edge's sub-sample place.

usage: timing_bias_sweep.py --sps N RECORD TRACE

RECORD is one trial's stdout and TRACE its ``--tau-trace`` file, from a
noiseless ``validate_payload_ber_trial`` run with ``--sym-ppm P``. The
emitter's symbol clock then runs P ppm off the code's, and the
demodulator's sample grid follows the code, so the symbol edge slides
against the grid at ``P * 1e-6 * 3000 * sps`` samples a second: one trial
walks the edge through every sub-sample place, at a known rate, inside the
receiver as it ships (the band-limited stimulus, the DLL's partials
resampled to ``sps`` a symbol, the timing loop on DTTL).

The meter is the trial's own (docs/design/payload-ber-genie.md, section 3):
each strobe's place in its transmitted symbol less one half, in symbols,
read on the acquisition sequence's and the TC frame's symbols from the
later of T0 and the trial's sync. Each strobe is binned by its edge place,
the fraction of a grid sample the edge has slid since sync,
``frac((t - t_sync) * P * 1e-6 * 3000 * sps)``. Its origin is the trial's
and unknown, so the curve's shape and its peak are the result, not where
along the sample the peak falls.

Prints one row a bin (64 over one grid sample: its place, strobes, mean
and sd), then the peak of the absolute mean, the curve's mean and its
swing, peak to peak. The loop tracks the slide with no standing error (a
second-order loop on a constant rate), so the curve is the bias at each
place, not a lag.

Examples
--------
>>> phase_of(1.5, 1.0, 20.0, 4)
0.12
"""

import math
import re
import sys

SYM = 3000.0  # DP_CCSDS_415_SYM
NBIN = 64
ACQ, TC = 1, 3  # the trace's class column: the meter's symbols


def phase_of(t: float, t_sync: float, ppm: float, sps: int) -> float:
    """The edge's place on the grid sample, 0 to 1, since sync."""
    x = (t - t_sync) * ppm * 1e-6 * SYM * sps
    return round(x - math.floor(x), 12)


def header_value(head: str, key: str) -> float:
    """One ``key=value`` of the record's provenance line, as a number."""
    m = re.search(rf" {key}=(\S+)", head)
    if not m:
        raise SystemExit(f"refused: the record has no {key}")
    return float(m.group(1))


def main(argv: list[str]) -> int:
    if len(argv) != 4 or argv[0] != "--sps":
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    sps = int(argv[1])
    with open(argv[2]) as f:
        head = f.readline()
    t_sync = header_value(head, "t_sync_s")
    t0 = header_value(head, "t0_s")
    m = re.search(r"--sym-ppm (\S+)", head)
    if not m or not math.isfinite(t_sync):
        print(
            "refused: no --sym-ppm, or the trial never synced", file=sys.stderr
        )
        return 2
    ppm = float(m.group(1))
    n = [0] * NBIN
    s1 = [0.0] * NBIN
    s2 = [0.0] * NBIN
    with open(argv[3]) as f:
        for line in f:
            t, _sym, pos, _step, cls = line.split()
            if int(cls) not in (ACQ, TC) or float(t) < max(t_sync, t0):
                continue
            b = int(phase_of(float(t), t_sync, ppm, sps) * NBIN) % NBIN
            tau = float(pos) - 0.5
            n[b] += 1
            s1[b] += tau
            s2[b] += tau * tau
    if min(n) == 0:
        print("refused: a bin has no strobes; run longer", file=sys.stderr)
        return 2
    means = [s1[b] / n[b] for b in range(NBIN)]
    print(
        f"sps {sps}, --sym-ppm {ppm:g}: {sum(n)} strobes, "
        f"{(max(t_sync, t0)):.3f} s on"
    )
    print("| edge place, of a sample | strobes | bias, symbols | sd |")
    print("| --- | --- | --- | --- |")
    for b in range(NBIN):
        sd = math.sqrt(max(s2[b] / n[b] - means[b] ** 2, 0.0))
        print(
            f"| {(b + 0.5) / NBIN:.4f} | {n[b]} | {means[b]:+.5f} | {sd:.5f} |"
        )
    pk = max(range(NBIN), key=lambda b: abs(means[b]))
    print(
        f"peak |bias| {abs(means[pk]):.5f} symbol at {(pk + 0.5) / NBIN:.4f}"
        f"; mean {sum(s1) / sum(n):+.5f}; swing "
        f"{max(means) - min(means):.5f}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
