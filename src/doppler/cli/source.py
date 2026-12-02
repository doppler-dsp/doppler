"""
doppler-source — streaming IQ source entry point.

Generates synthetic IQ samples and pushes them over a NATS PUSH endpoint
so they can be consumed by downstream blocks in a doppler pipeline.

It sends in real time, at ``--fs``, as a radio would. ``--no-realtime`` sends
as fast as the broker stores the blocks, for a throughput test; a consumer
that cannot keep up then leaves a backlog on the broker's disk.

Usage
-----
    doppler-source --type tone --bind nats://127.0.0.1:4222/iq [options]
"""

from __future__ import annotations

import argparse
import signal
from datetime import datetime, timezone
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from doppler.specan.source import Source
    from doppler.stream import Push

BLOCK_SIZE = 4096  # samples per push frame


def _log(msg: str) -> None:
    ts = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    print(f"[{ts}] {msg}", flush=True)


def _stream(push: Push, source: Source, fs: float, *, realtime: bool) -> None:
    """Send blocks from *source* until a stop is requested.

    In real time, each block is sent and then paced to ``fs``. After a stall
    the schedule restarts from now (``resync``), so the consumer gets a gap
    in time, not a burst of late blocks.

    ``Interrupt`` takes SIGINT and SIGTERM, rather than a Python handler,
    because it also ends the wait in ``SampleClock.pace``. At a low ``fs``
    that wait is seconds long, and Python runs no handler until it returns.
    """
    from doppler.interrupt import Interrupt
    from doppler.wfm import SampleClock

    blocks = 0
    with Interrupt([signal.SIGINT, signal.SIGTERM]) as stop:
        clock = SampleClock(fs, resync=1) if realtime else None
        while not stop.interrupted():
            iq, rate, center = source.read(BLOCK_SIZE)
            push.send(
                iq.astype("complex128"),
                sample_rate=rate,
                center_freq=center,
            )
            blocks += 1
            if clock is not None:
                clock.pace(len(iq))
    if clock is not None:
        _log(
            f"real time: {clock.underruns} of {blocks} blocks late,"
            f" by up to {clock.max_lateness * 1e3:.1f} ms"
        )


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="doppler-source",
        description="doppler streaming IQ source",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument(
        "--type",
        required=True,
        choices=["tone"],
        help="Source type",
    )
    parser.add_argument(
        "--bind",
        required=True,
        metavar="ADDR",
        help="NATS PUSH endpoint, e.g. nats://127.0.0.1:4222/iq",
    )
    parser.add_argument(
        "--fs",
        type=float,
        default=2.048e6,
        metavar="Hz",
        help="Sample rate",
    )
    parser.add_argument(
        "--center",
        type=float,
        default=0.0,
        metavar="Hz",
        help="Center frequency (metadata only)",
    )
    parser.add_argument(
        "--tone-freq",
        type=float,
        default=100e3,
        metavar="Hz",
        help="Tone offset from DC",
    )
    parser.add_argument(
        "--tone-power",
        type=float,
        default=-20.0,
        metavar="DBM",
        help="Tone power in dBm",
    )
    parser.add_argument(
        "--noise-floor",
        type=float,
        default=-90.0,
        metavar="DBM",
        help="AWGN noise floor in dBm",
    )
    parser.add_argument(
        "--realtime",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="Send at --fs; --no-realtime sends as fast as it can",
    )

    args = parser.parse_args()

    from doppler.specan.source import DemoSource
    from doppler.stream import CF64, Push

    _log(
        f"doppler-source started — type=tone bind={args.bind}"
        f" fs={args.fs:.0f} realtime={args.realtime}"
        f" tone_freq={args.tone_freq:.0f}Hz"
        f" tone_power={args.tone_power}dBm noise_floor={args.noise_floor}dBm"
    )

    source = DemoSource(
        sample_rate=args.fs,
        center_freq=args.center,
        tone_freq=args.tone_freq,
        tone_power=args.tone_power,
        noise_floor=args.noise_floor,
    )

    try:
        with Push(args.bind, CF64) as push:
            _stream(push, source, args.fs, realtime=args.realtime)
    except KeyboardInterrupt:
        pass
    finally:
        source.close()
        _log("doppler-source stopped")


if __name__ == "__main__":
    main()
