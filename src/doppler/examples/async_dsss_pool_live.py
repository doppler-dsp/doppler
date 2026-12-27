"""async_dsss_pool_live.py -- a pool of ten receivers keeping up with a live
stream: one thread writes samples at the real rate, another feeds the pool.

A receiver front end does not wait. It hands over samples at their rate, and
a program that is busy when they come loses them, unless a buffer holds them
until it is free. This is that program, on
:class:`~doppler.buffer.F32Buffer` and :class:`~doppler.dsss.Ccsds415Pool`:

- the **writer** is the front end. :class:`~doppler.wfm.SampleClock` says when
  each block is due, counted from the start, so a late wake-up is made up by
  the next block and the rate stays right on a computer whose sleeps are
  coarse. The buffer never makes it wait: what does not fit is lost, and
  counted;
- the **reader** takes one group of code periods at a time, straight from the
  buffer without a copy, and pushes it. When there is none it sleeps for a
  moment and does not spin.

The pool runs its own workers inside ``push()``. A block may take longer than
it lasts, as when ten signals arrive together, as long as the average is
faster than real time and the buffer covers the rest. The run prints both: how
much of real time the pool took, and the most the buffer ever held. A block
that took longer than it lasts is printed with what the pool was doing.

The signal is ten emitters at the CCSDS 415.1-B-1 point, rendered first, since
rendering is slower than real time, and then played in a loop. The sources
send on one frame clock, so their code-only gaps line up; each has its own
code phase, Doppler and data. The loop is a whole number of frames. At its end
every emitter has been off the air for longer than the pool takes to let go,
so the seam falls in noise, where nothing tells it from any other sample. Each
turn of the loop is ten arrivals at once, ten signals held, and ten
departures.

Run:  python -m doppler.examples.async_dsss_pool_live
      python -m doppler.examples.async_dsss_pool_live --seconds 300

The C twin is ``native/examples/async_dsss_pool_live.c``.
"""

from __future__ import annotations

import argparse
import threading
import time

import numpy as np

from doppler.buffer import F32Buffer
from doppler.dsss import Ccsds415Pool
from doppler.examples.async_dsss_pool_demo import (
    FS,
    GOLD,
    POINT,
    PUSH,
    PUSH_S,
    Emitter,
)
from doppler.source import AWGN
from doppler.wfm import SampleClock, wfm_awgn_amplitude

N = 10  # emitters, and receivers
ESN0_DB = 4.0  # each emitter's Es/N0: the link's floor
FADE_HOLD_S = 0.3  # the signal gone this long before a receiver lets go
#: The loop: nine frames, 3 s. The emitters are on the air for seven.
FRAME = round(POINT.frame_sym * FS / POINT.symbol_rate * 3) / 3  # samples
LOOP = round(9 * FRAME)
ON = round(7 * FRAME)
WRITE = 11_000  # the writer's block, 1 ms: a divisor of LOOP
IDLE_S = 0.5e-3  # the reader's sleep when no group is ready
TRACKING = 2


def render() -> tuple[np.ndarray, list[Emitter]]:
    """The loop's samples, and its emitters."""
    assert LOOP % WRITE == 0
    ppm = 1e6 / POINT.carrier_freq_hz
    snr_db = ESN0_DB - 10.0 * np.log10(FS / POINT.symbol_rate)
    noise = AWGN(seed=5, amplitude=float(wfm_awgn_amplitude(snr_db, 1.0)))
    x = noise.generate(LOOP)
    emitters = []
    for k in range(N):
        hz = -1350.0 + 300.0 * k
        late = round(98.5 * k * POINT.samples_per_chip)  # its code phase
        em = Emitter(
            hz * ppm,
            (-1) ** k * POINT.doppler_rate * ppm,
            late,
            k,
            int(ON / FS * POINT.symbol_rate) + 64,
        )
        for a in range(late, ON, PUSH):
            b = min(a + PUSH, ON)
            x[a:b] += em.take(b - a)
        emitters.append(em)
    return x, emitters


# --8<-- [start:live]
def writer(ring: F32Buffer, signal: np.ndarray, blocks: int, out: dict):
    """The front end: a block of samples each time one is due."""
    clock = SampleClock(FS)
    try:
        for i in range(blocks):
            clock.pace(WRITE)  # sleeps until the block's last sample is due
            at = i * WRITE % len(signal)
            ring.write(signal[at : at + WRITE])  # no room: lost, and counted
            out["fullest"] = max(out["fullest"], ring.available)
    finally:
        ring.close()  # the reader's only way to tell slow from done


def reader(ring: F32Buffer, pool: Ccsds415Pool, after_push):
    """The receiver: a group at a time, as soon as it is there."""
    while True:
        try:
            x = ring.peek(PUSH)
        except EOFError:  # closed, and less than a group left
            return
        if x is None:
            time.sleep(IDLE_S)
            continue
        t0 = time.perf_counter()
        pool.push(x)
        took = time.perf_counter() - t0
        ring.consume(PUSH)
        after_push(took)


# --8<-- [end:live]


class Watch:
    """What the reader saw: the time each push took, the slow ones with the
    pool's state before and after, and whether every emitter was held."""

    def __init__(self, pool, emitters):
        self.pool, self.emitters = pool, emitters
        self.pushes, self.busy_s, self.worst_s = 0, 0.0, 0.0
        self.slow, self.turns_held = [], 0
        self.before = self.look()

    def look(self):
        """Receivers tracking and refining, periods searched, releases."""
        states = [self.pool.status(i).state for i in range(N)]
        return (
            states.count(TRACKING),
            states.count(1),
            self.pool.search_periods,
            self.pool.released_lost,
        )

    def __call__(self, took):
        now = self.look()
        if took > PUSH_S:
            self.slow.append((self.pushes, took, self.before, now))
        self.before = now
        self.pushes += 1
        self.busy_s += took
        self.worst_s = max(self.worst_s, took)
        at = self.pushes * PUSH % LOOP
        if ON - PUSH < at <= ON:  # the emitters' last whole group
            self.turns_held += self.all_held(at)

    def all_held(self, at):
        """Each emitter has a receiver at its Doppler, with every lock up."""
        st = [self.pool.status(i) for i in range(N)]
        got = sorted(s.doppler_hz for s in st if s.locked)
        want = [float(em.doppler_hz(at)) for em in self.emitters]
        return len(got) == N and np.allclose(got, want, rtol=0, atol=50.0)

    def report(self):
        for i, took, a, b in self.slow:
            print(
                f"  block {i}: {took * 1e3:.2f} ms of {PUSH_S * 1e3:.2f};"
                f" tracking {a[0]} -> {b[0]}, refining {a[1]} -> {b[1]},"
                f" searched {b[2] - a[2]} periods, let go {b[3] - a[3]}"
            )


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--seconds", type=float, default=3.0)
    ap.add_argument("--buffer-ms", type=float, default=500.0)
    ap.add_argument(
        "--most",
        type=float,
        default=0.8,
        help="the share of real time above which it is not run live",
    )
    ap.add_argument("--threads", type=int, default=0, help="0: the pool's own")
    args = ap.parse_args()

    signal, emitters = render()
    pool = Ccsds415Pool(
        GOLD,
        n_receivers=N,
        carrier_freq_hz=POINT.carrier_freq_hz,
        fade_hold_s=FADE_HOLD_S,
        threads=args.threads,
    )

    # First as fast as it goes: is this computer fast enough at all?
    watch = Watch(pool, emitters)
    for a in range(0, LOOP - PUSH + 1, PUSH):
        t0 = time.perf_counter()
        pool.push(signal[a : a + PUSH])
        watch(time.perf_counter() - t0)
    assert watch.turns_held == 1, "not every emitter was held"
    share = watch.busy_s / (watch.pushes * PUSH_S)
    print(f"unpaced: {N} receivers take {share:.3f} of real time on average")
    if share > args.most:
        print(
            f"NOT RUN: the live part; this computer needs {share:.2f} of"
            f" real time and at most {args.most:.2f} is allowed"
        )
        return

    pool.reset()
    ring = F32Buffer(int(args.buffer_ms * 1e-3 * FS))
    watch = Watch(pool, emitters)
    out = {"fullest": 0}
    blocks = int(args.seconds * FS) // WRITE
    front_end = threading.Thread(
        target=writer, args=(ring, signal, blocks, out)
    )
    front_end.start()
    reader(ring, pool, watch)
    front_end.join()

    secs = blocks * WRITE / FS
    print(f"live: {secs:.1f} s at {FS / 1e6:.0f} MSa/s, {ring.dropped} lost")
    print(
        f"  the pool took {watch.busy_s / secs:.3f} of real time on average;"
        f" its slowest block {watch.worst_s * 1e3:.2f} ms"
        f" of {PUSH_S * 1e3:.2f}"
    )
    print(
        f"  the buffer held {out['fullest'] / FS * 1e3:.1f} ms at the most,"
        f" of {ring.capacity / FS * 1e3:.0f}"
    )
    print(f"  {len(watch.slow)} blocks took longer than they last")
    watch.report()
    assert ring.dropped == 0, "the buffer was too small: samples were lost"
    turns = (watch.pushes * PUSH + LOOP - ON) // LOOP
    assert watch.turns_held == turns, "not every emitter was held"
    print(f"  all {N} emitters held in each of {turns} turns of the loop")


if __name__ == "__main__":
    main()
