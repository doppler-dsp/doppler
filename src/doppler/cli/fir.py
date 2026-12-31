"""
doppler-fir — streaming FIR filter chain block.

Pulls IQ frames from an upstream doppler pipeline stage, applies a FIR
filter, and pushes the filtered frames to the next stage.

Usage
-----
    doppler-fir --connect nats://127.0.0.1:4222/dp-chain-5600 \\
                --bind nats://127.0.0.1:4222/dp-chain-5601 \\
                [--taps T0 T1 T2 ...]
"""

from __future__ import annotations

import argparse
import signal
import time
from datetime import datetime, timezone
from typing import TYPE_CHECKING

import numpy as np

if TYPE_CHECKING:
    from collections.abc import Callable

    from doppler.interrupt import Interrupt
    from doppler.stream import Pull

CONNECT_TIMEOUT_S = 30.0  # how long to wait for the upstream stage to exist


def _log(msg: str) -> None:
    ts = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    print(f"[{ts}] {msg}", flush=True)


def _connect(
    open_pull: Callable[[str], Pull], endpoint: str, stop: Interrupt
) -> Pull | None:
    """Attach to the upstream stage, waiting for it to exist.

    That stage's own Push() creates the JetStream work queue. Until it has,
    because it is still starting, Pull() raises at once rather than wait, and
    every chain of several blocks meets that race.

    Returns
    -------
    Pull or None
        None after a stop, or after CONNECT_TIMEOUT_S, which is logged.
    """
    deadline = time.monotonic() + CONNECT_TIMEOUT_S
    last_err: Exception | None = None
    while time.monotonic() < deadline:
        if stop.interrupted():
            return None
        try:
            return open_pull(endpoint)
        except RuntimeError as e:
            last_err = e
            time.sleep(0.2)
    _log(
        f"doppler-fir: giving up connecting to {endpoint} after "
        f"{CONNECT_TIMEOUT_S:.0f}s: {last_err}"
    )
    return None


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="doppler-fir",
        description="doppler streaming FIR filter chain block",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument(
        "--connect",
        required=True,
        metavar="ADDR",
        help="NATS PULL endpoint to read from, e.g. "
        "nats://127.0.0.1:4222/dp-chain-5600",
    )
    parser.add_argument(
        "--bind",
        required=True,
        metavar="ADDR",
        help="NATS PUSH endpoint to write to, e.g. "
        "nats://127.0.0.1:4222/dp-chain-5601",
    )
    parser.add_argument(
        "--taps",
        type=float,
        nargs="+",
        default=[1.0],
        metavar="T",
        help="FIR tap coefficients (real-valued). Defaults to a single "
        "unity tap (pass-through) when omitted.",
    )

    args = parser.parse_args()

    from doppler.filter import FIR
    from doppler.interrupt import Interrupt
    from doppler.stream import CF64, Pull, Push

    _log(
        f"doppler-fir started — connect={args.connect} bind={args.bind}"
        f" ntaps={len(args.taps)}"
    )

    fir = FIR(np.array(args.taps, dtype=np.complex64))

    # Ctrl+C, and the SIGTERM a container sends: each ends a recv() at once.
    stop_on = np.array([signal.SIGINT, signal.SIGTERM], dtype=np.int32)
    try:
        with Interrupt(stop_on) as stop:
            pull = _connect(Pull, args.connect, stop)
            if pull is None:
                return
            with pull, Push(args.bind, CF64) as push:
                while True:
                    samples, hdr = pull.recv()
                    y = fir.execute(samples.astype(np.complex64))
                    # Forward the incoming frame's own origin timestamp instead
                    # of letting send() auto-stamp "now" -- otherwise every hop
                    # silently replaces the true sample-capture time with
                    # whenever THIS hop got around to sending it, and a
                    # multi-hop chain's final timestamp ends up reflecting
                    # cumulative queueing/processing latency rather than the
                    # original samples' true time. A straight passthrough is
                    # used here (FIR's own group delay would shift this by
                    # group_delay_samples/sample_rate for exact per-sample
                    # precision -- a follow-on refinement, not required for
                    # this hop to stop DESTROYING the timestamp outright).
                    push.send(
                        y.astype("complex128"),
                        sample_rate=hdr["sample_rate"],
                        center_freq=hdr["center_freq"],
                        timestamp_ns=hdr["timestamp_ns"],
                    )
                    pull.ack(samples)
    except KeyboardInterrupt:
        pass
    finally:
        _log("doppler-fir stopped")


if __name__ == "__main__":
    main()
