"""transmitter.py — NATS PUB transmitter example.

Generates a complex tone and publishes 8 192-sample packets via a NATS PUB
subject.  Mirrors the C transmitter example using the Python stream API.
Requires a running nats-server (e.g. `nats-server -js`).

Usage:
  python transmitter.py [endpoint]
  python transmitter.py                  # nats://127.0.0.1:4222/iq
  python transmitter.py nats://127.0.0.1:4222/iq2

Press Ctrl+C to stop.
"""

import argparse
import sys
import time

import numpy as np

from doppler.stream import CF64, Publisher, get_timestamp_ns

SAMPLE_RATE = 1_000_000  # 1 MHz
CENTER_FREQ = 2_400_000_000  # 2.4 GHz
BUFFER_SIZE = 8_192
SIGNAL_FREQ = 10_000  # 10 kHz tone


def _make_tone(
    n: int, freq: float, sample_rate: float, phase: float
) -> np.ndarray:
    t = np.arange(n) / sample_rate
    return np.exp(1j * (2 * np.pi * freq * t + phase))


def main() -> None:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "endpoint", nargs="?", default="nats://127.0.0.1:4222/iq"
    )
    args = parser.parse_args()

    print("doppler Transmitter (Python)")
    print(f"  Endpoint    : {args.endpoint}")
    print(f"  Sample rate : {SAMPLE_RATE / 1e6:.2f} MHz")
    print(f"  Centre freq : {CENTER_FREQ / 1e9:.4f} GHz")
    print(f"  Signal freq : {SIGNAL_FREQ / 1e3:.1f} kHz")
    print(f"  Packet size : {BUFFER_SIZE} samples")
    print("\nWaiting 1 s for subscribers to connect...")
    sys.stdout.flush()

    with Publisher(args.endpoint, CF64) as pub:
        total_samples = 0
        packet_count = 0
        phase = 0.0

        try:
            time.sleep(1.0)

            while True:
                samples = _make_tone(
                    BUFFER_SIZE, SIGNAL_FREQ, SAMPLE_RATE, phase
                )
                pub.send(
                    samples, sample_rate=SAMPLE_RATE, center_freq=CENTER_FREQ
                )

                phase = (
                    phase + 2 * np.pi * SIGNAL_FREQ * BUFFER_SIZE / SAMPLE_RATE
                ) % (2 * np.pi)
                total_samples += BUFFER_SIZE
                packet_count += 1

                if total_samples % SAMPLE_RATE == 0:
                    ts = get_timestamp_ns()
                    hh, rem = divmod(ts // 1_000_000_000, 3600)
                    mm, ss = divmod(rem, 60)
                    mb = (
                        total_samples * 16 / 1_048_576
                    )  # CF64 = 16 bytes/sample
                    print(
                        f"\033[2J\033[H"
                        f"doppler Transmitter (Python)\n"
                        f"============================\n"
                        f"  Timestamp : {hh % 24:02d}:{mm:02d}:{ss:02d}\n"
                        f"  Packets   : {packet_count}\n"
                        f"  Total     : {total_samples} samples "
                        f"({mb:.2f} MB)\n\n"
                        f"Press Ctrl+C to stop."
                    )
                    sys.stdout.flush()

                time.sleep(0.008)  # ~8 ms throttle for 8192 @ 1 MHz
        except KeyboardInterrupt:
            pass  # Ctrl+C

        # Drain on the way out, and only now: the loop above has ended,
        # so this program has stopped producing, which is the condition a
        # drain wants. It stops new work, flushes everything still
        # buffered and closes -- and it WAITS for that to finish, which
        # the underlying client's own drain does not. No flush before it:
        # a drain ends with that same flush as its final phase.
        try:
            pub.drain()
        except TimeoutError as exc:
            print(f"warning: {exc}", file=sys.stderr)


if __name__ == "__main__":
    main()
