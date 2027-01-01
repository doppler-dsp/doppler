"""ctrl_c_demo.py -- doppler at full speed, until you press Ctrl+C.

    python ctrl_c_demo.py            # ten 415 receivers
    python ctrl_c_demo.py disk       # captures of 1 GB, over and over
    python ctrl_c_demo.py record     # a paced signal into a file
    python ctrl_c_demo.py follow     # reads that file as it grows
    python ctrl_c_demo.py send       # over NATS, as fast as it goes
    python ctrl_c_demo.py receive    # and takes them again
    python ctrl_c_demo.py request    # asks, and waits for the reply
    python ctrl_c_demo.py reply      # answers

Samples into a pipe, on Linux and macOS, and in PowerShell:

    python ctrl_c_demo.py stdout | cat > /dev/null
    python ctrl_c_demo.py stdout | Out-Null

Start a pair in two windows and stop whichever you like: the other one waits.
Only `follow` needs its `record` first. The last four need a NATS server on
this machine: `nats-server -js`.
"""

import errno
import os
import sys
import time

import numpy as np

from doppler.ccsds import ccsds415_point
from doppler.dsss import Ccsds415Pool
from doppler.stream import CF32, Publisher, Replier, Requester, Subscriber
from doppler.wfm import (
    PN,
    Ccsds415Frame,
    Composer,
    Gold,
    Reader,
    Segment,
    Synth,
    Writer,
)

ENDPOINT = "nats://127.0.0.1:4222/ctrl_c_demo"
DISK = "ctrl_c_demo.blue"
RECORD = "ctrl_c_demo.cf32"
FS = 1e6  # of the file's signal, samples a second
BLOCK = 1 << 17  # samples


def receivers():
    point = ccsds415_point()
    code = Gold().generate(point.code_len)
    fs = 2 * point.chip_rate
    signal = Synth(
        type="dsss",
        fs=fs,
        sps=2,
        symbol_rate=point.symbol_rate,
        data_code=code,
        frame=Ccsds415Frame(2),
        data=PN(length=9).generate(100 * 16),
        snr=10.0,
        snr_mode="esno",
    ).steps(int(fs))
    pool = Ccsds415Pool(
        code, n_receivers=10, sample_rate=fs, threads=os.cpu_count()
    )
    while True:
        pool.push(signal)
        yield len(signal)


def stdout():
    tone = Synth(type="tone", fs=FS, freq=1e3)
    try:
        # Unbuffered: nothing is left to write when the program ends.
        with open(sys.stdout.fileno(), "wb", 0, closefd=False) as pipe:
            while True:
                left = tone.steps(BLOCK).view(np.uint8)
                while left.size:  # one write may take only a part
                    left = left[pipe.write(left) :]
                yield BLOCK
    except OSError as why:
        if why.errno == errno.ENOSPC:
            raise
        # The reader has ended. A Ctrl+C that ended it arrives here too.
        time.sleep(0.5)


def save(capture, block):
    if capture.write(block) < len(block):
        raise OSError("The disk is full: the file is not complete.")
    return len(block)


def disk():
    block = Synth(type="tone", fs=FS, freq=1e3).steps(BLOCK)
    while True:
        with Writer(DISK, FS, file_type="blue") as capture:
            for _ in range(2**30 // block.nbytes):
                yield save(capture, block)


def record():
    scene = Composer(
        Segment("tone", fs=FS, num_samples=BLOCK), continuous=True
    )
    with Writer(RECORD, FS) as capture:
        for block in scene.stream(block=BLOCK, realtime=FS):
            yield save(capture, block)


def follow():
    if not os.path.exists(RECORD):
        sys.exit("There is no recording yet: start `record` first.")
    with Reader(RECORD, "cf32") as capture:
        while True:
            yield len(capture.read_follow(BLOCK))


def send():
    out = Publisher(ENDPOINT, CF32)
    block = np.zeros(BLOCK, np.complex64)
    while True:
        out.send(block)
        yield BLOCK


def receive():
    source = Subscriber(ENDPOINT)
    while True:
        samples, _ = source.recv()
        yield len(samples)


def request():
    line = Requester(f"{ENDPOINT}_ask", CF32)
    question = np.zeros(1024, np.complex64)
    while True:
        line.send(question)
        try:
            answer, _ = line.recv(timeout_ms=1000)
        except TimeoutError:  # not started yet, or ended before it answered
            print("\rWaiting for `reply`.", end="", file=sys.stderr)
            continue
        yield len(answer)


def reply():
    line = Replier(f"{ENDPOINT}_ask", CF32)
    while True:
        question, _ = line.recv()
        line.send(question)
        yield len(question)


MODES = [
    receivers,
    stdout,
    disk,
    record,
    follow,
    send,
    receive,
    request,
    reply,
]
work = {mode.__name__: mode for mode in MODES}
name = sys.argv[1] if len(sys.argv) > 1 else "receivers"
if name not in work:
    sys.exit(f"usage: ctrl_c_demo.py [{' | '.join(work)}]")

# The status goes to stderr: stdout is for samples.
start = time.monotonic()
total = shown = 0
try:
    print("Press Ctrl+C to exit.", file=sys.stderr)
    for n in work[name]():
        total += n
        now = time.monotonic()
        if now - shown > 0.25:  # seconds
            shown = now
            rate = total / (now - start) / 1e6
            status = f"\r{total / 1e6:10.0f} MSa  {rate:7.1f} MSa/s"
            print(status, end="", file=sys.stderr)
except KeyboardInterrupt:
    print("\nStopped.", file=sys.stderr)
except (OSError, RuntimeError) as why:  # no server, or a full disk
    # The first one: closing the file that is not complete adds its own.
    sys.exit(f"\n{why.__context__ or why}")
