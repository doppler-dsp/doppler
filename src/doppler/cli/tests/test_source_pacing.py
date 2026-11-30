"""``doppler-source`` sends in real time unless it is told not to.

No broker: a fake ``Push`` takes the blocks. ``SampleClock``'s own behaviour
is checked in ``native/tests/timing``; what is checked here is that the
source uses it, and that a stop request ends its wait.
"""

from __future__ import annotations

import subprocess
import sys
import textwrap

import numpy as np
import pytest

import doppler.interrupt
import doppler.wfm
from doppler.cli import source as cli


class _Source:
    def read(self, n):
        return np.zeros(n, np.complex64), 1e6, 0.0

    def close(self):
        pass


def _run(monkeypatch, *, realtime: bool, blocks: int = 3):
    """Send *blocks* blocks; return the events in order, and the clocks."""
    events: list[tuple[str, int]] = []
    clocks: list[tuple[float, int]] = []

    class _Clock:
        underruns = 2
        max_lateness = 0.0125

        def __init__(self, fs, resync=0):
            clocks.append((fs, resync))

        def pace(self, count):
            events.append(("pace", count))
            return 0.0

    class _Stop:
        def __init__(self, signals):
            pass

        def __enter__(self):
            return self

        def __exit__(self, *exc):
            return None

        def interrupted(self):
            return int(sum(kind == "send" for kind, _ in events) >= blocks)

    class _Push:
        def send(self, samples, sample_rate, center_freq):
            events.append(("send", len(samples)))

    monkeypatch.setattr(doppler.wfm, "SampleClock", _Clock)
    monkeypatch.setattr(doppler.interrupt, "Interrupt", _Stop)
    cli._stream(_Push(), _Source(), 48e3, realtime=realtime)
    return events, clocks


def test_each_block_is_sent_then_paced_by_its_length(monkeypatch, capsys):
    events, clocks = _run(monkeypatch, realtime=True)

    n = cli.BLOCK_SIZE
    assert events == [("send", n), ("pace", n)] * 3
    # resync: a stall is not followed by a burst of late blocks.
    assert clocks == [(48e3, 1)]
    out = capsys.readouterr().out
    assert "2 of 3 blocks late, by up to 12.5 ms" in out


def test_no_realtime_never_paces(monkeypatch, capsys):
    events, clocks = _run(monkeypatch, realtime=False)

    assert events == [("send", cli.BLOCK_SIZE)] * 3
    assert clocks == []
    assert "late" not in capsys.readouterr().out


@pytest.mark.parametrize(
    ("flags", "realtime"),
    [([], True), (["--realtime"], True), (["--no-realtime"], False)],
)
def test_real_time_is_the_default(monkeypatch, flags, realtime):
    import doppler.stream

    seen = []

    class _Push:
        def __init__(self, *args):
            pass

        def __enter__(self):
            return self

        def __exit__(self, *exc):
            return None

    monkeypatch.setattr(doppler.stream, "Push", _Push)
    monkeypatch.setattr(
        cli,
        "_stream",
        lambda push, source, fs, *, realtime: seen.append((fs, realtime)),
    )
    argv = ["doppler-source", "--type", "tone", "--bind", "nats://x/y"]
    monkeypatch.setattr(sys, "argv", [*argv, "--fs", "48000", *flags])
    cli.main()
    assert seen == [(48e3, realtime)]


@pytest.mark.skipif(
    sys.platform == "win32", reason="Windows cannot send a process SIGTERM"
)
def test_sigterm_ends_a_long_wait():
    # At 10 Sa/s the second block is due 409.6 s after the first, so the
    # child can only exit inside the timeout if SIGTERM ends that wait.
    child = textwrap.dedent(
        """
        import numpy as np
        from doppler.cli.source import _stream

        class Source:
            def read(self, n):
                return np.zeros(n, np.complex64), 10.0, 0.0

        class Push:
            def send(self, *args, **kwargs):
                print("sent", flush=True)

        _stream(Push(), Source(), 10.0, realtime=True)
        """
    )
    proc = subprocess.Popen(
        [sys.executable, "-c", child], stdout=subprocess.PIPE, text=True
    )
    try:
        assert proc.stdout is not None
        assert proc.stdout.readline() == "sent\n"
        proc.terminate()
        out, _ = proc.communicate(timeout=60)
    finally:
        proc.kill()
        proc.wait()
    assert proc.returncode == 0
    assert "0 of 1 blocks late" in out
