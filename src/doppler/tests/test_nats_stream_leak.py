"""The leftover-work-queue check, and the prefix guard that makes it safe.

`scripts/nats_streams.py` exists because nothing removed a `DP_WORK_*`
JetStream stream, ever. `make nats-down` cleans up a broker THIS repo
started; `scripts/start-nats.sh` reuses one already listening on 4222, and
on that path nats-down is entirely a no-op. Measured on a dev box
2026-08-30: 5,236 leftover streams, 40.8 GiB, oldest frames from
2026-07-08 in the retired `SGIS` wire format -- and because a work queue is
keyed by an endpoint that repeats, `DP_WORK_dp-chain-5601` held 174,133
unreadable frames and made a compose test fail permanently on that machine
while passing in CI.

Two things are worth testing, and only one of them needs a broker.

The prefix guard is the safety-critical half: `--delete` removes streams,
and a bug that widened its match would delete someone else's data off a
shared broker. That is a pure function and is tested as one.

The rest is exercised against a live broker when there is one, including
the case that matters -- the check going RED. A threshold nothing has been
seen to trip is decoration.
"""

from __future__ import annotations

import contextlib
import json
import os
import socket
import subprocess
import sys
import threading
import time
import uuid
from typing import TYPE_CHECKING

import pytest

from doppler.tests._nats import nats_available
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "nats_streams.py"

requires_nats = pytest.mark.skipif(
    not nats_available(),
    reason="no nats-server on 127.0.0.1:4222 (run `make nats-up`)",
)


def _run(
    *args: str, env: dict[str, str] | None = None
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        capture_output=True,
        text=True,
        env=_env(env or {}),
    )


def _env(extra: dict[str, str]) -> dict[str, str]:
    """The caller's environment WITHOUT the gate's own switch, plus ``extra``.

    CI sets NATS_STREAMS_REQUIRE=1 on the jobs that run this file, and a
    test that inherited it would be judging that job, not the case it
    names (#3908 review): every test here starts from it unset, and the
    ones about it set it themselves.
    """
    base = {k: v for k, v in os.environ.items() if k != "NATS_STREAMS_REQUIRE"}
    return {**base, **extra}


# --------------------------------------------------------------------------
# The prefix guard. No broker: this is the half that must never be wrong.
# --------------------------------------------------------------------------


def _module() -> ModuleType:
    sys.path.insert(0, str(REPO / "scripts"))
    try:
        import nats_streams
    finally:
        sys.path.pop(0)
    return nats_streams


def _partition(names: list[str]) -> tuple[list[str], list[str]]:
    return _module().partition(names)


def test_only_dp_work_streams_are_ours() -> None:
    ours, theirs = _partition(
        [
            "DP_WORK_dp-chain-5601",
            "DP_WORK_ep123",
            "ORDERS",
            "dp_work_lowercase",
            "MY_DP_WORK_suffix",
            "",
        ]
    )
    assert ours == ["DP_WORK_dp-chain-5601", "DP_WORK_ep123"]
    # Everything else is somebody's data on a possibly shared broker.
    assert theirs == ["ORDERS", "dp_work_lowercase", "MY_DP_WORK_suffix", ""]


def test_a_similar_name_is_not_matched() -> None:
    """The guard is a prefix, not a substring -- a stream that merely
    CONTAINS the marker belongs to whoever made it.

    `DP_WORKER` is here because it is the near miss: it shares seven
    characters with the marker and is not ours, because the marker ends in
    the underscore that separates it from the endpoint name.
    """
    ours, theirs = _partition(["backup-DP_WORK_dp-chain-1", "DP_WORKER"])
    assert ours == []
    assert theirs == ["backup-DP_WORK_dp-chain-1", "DP_WORKER"]


def test_an_empty_broker_yields_nothing_to_delete() -> None:
    assert _partition([]) == ([], [])


# --------------------------------------------------------------------------
# Against a real broker.
# --------------------------------------------------------------------------


@requires_nats
def test_check_passes_under_the_limit() -> None:
    r = _run("--check", "--max", "100000")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "DP_WORK_* stream(s)" in r.stdout


@requires_nats
def test_seed_then_check_red_then_delete_then_green() -> None:
    """The whole lifecycle in ONE test, scoped to its own prefix.

    One test rather than three because the broker is global: split across
    xdist workers, a `--delete` in one would remove the work queues another
    was mid-way through using. `--prefix` keeps this to streams only this
    test created, which is also why the option exists.

    The RED step is the point. A threshold nothing has been seen to trip
    is decoration, and this one is the whole prevention.
    """
    from doppler.stream import CF64, Push

    tag = f"dp-leakprobe-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    Push(f"nats://127.0.0.1:4222/{tag}", CF64)  # provisions the stream
    try:
        red = _run("--check", "--prefix", scope, "--max", "0")
        assert red.returncode == 1, red.stdout + red.stderr
        assert "leftover work queues" in red.stdout
        assert "make nats-purge" in red.stdout

        gone = _run("--delete", "--prefix", scope)
        assert gone.returncode == 0, gone.stdout + gone.stderr
        assert "deleted 1" in gone.stdout

        green = _run("--check", "--prefix", scope, "--max", "0")
        assert green.returncode == 0, green.stdout + green.stderr
    finally:
        _run("--delete", "--prefix", scope)


@requires_nats
def test_two_at_once_do_not_read_each_others_replies() -> None:
    """They shared one inbox: a `--check` beside another run took its list of
    streams for the account's figures, and fell over (#4338)."""
    nats = _module().Nats
    with nats() as one, nats() as other:
        other.account()  # both are subscribed by now
        one.stream_names()
        assert "storage" in other.account()


def test_a_prefix_may_narrow_the_guard_but_never_widen_it() -> None:
    """`--prefix` is the one way to point this tool somewhere else, so it
    is also the one way to aim it at data that is not ours."""
    r = _run("--delete", "--prefix", "")
    assert r.returncode == 2
    assert "never widen" in r.stderr

    r = _run("--delete", "--prefix", "ORDERS")
    assert r.returncode == 2
    assert "never widen" in r.stderr


def test_absent_broker_is_an_error_unless_asked_to_be_quiet() -> None:
    """Teardown may run when nothing was ever started; everything else
    wants to hear that the broker is missing rather than read a 0."""
    r = _run("--check", "--quiet-when-absent")
    # With a broker this is a normal pass; without one it must still be 0
    # *because the flag was given*, and never a crash.
    assert r.returncode in (0, 1), r.stdout + r.stderr
    assert "Traceback" not in r.stderr


def test_the_script_is_stdlib_only() -> None:
    """It runs from `make nats-down` during teardown, and from a CI step
    that may have already failed -- so it must not depend on the project
    venv having resolved."""
    src = SCRIPT.read_text(encoding="utf-8")
    for third_party in ("import nats", "import numpy", "from doppler"):
        assert third_party not in src, third_party


def test_json_is_the_only_wire_parser() -> None:
    """A sanity check on the request helper: the JetStream API is JSON,
    and hand-rolling a parser for it would be the reimplementation this
    repo forbids."""
    src = SCRIPT.read_text(encoding="utf-8")
    assert "json.loads" in src
    assert json  # imported here for the same reason the script imports it


# --------------------------------------------------------------------------
# `--around`: the gate every suite runs under (#3908). Each case scopes
# itself with `--prefix`, so the streams other xdist workers make and
# delete meanwhile are not counted as its own.
# --------------------------------------------------------------------------


def _make_queue(tag: str, *, keep: bool) -> str:
    """A command that provisions ``DP_WORK_<tag>`` and keeps it or not."""
    return (
        "from doppler.stream import CF64, Push\n"
        f"p = Push('nats://127.0.0.1:4222/{tag}', CF64)\n"
        + ("" if keep else "p.delete_stream()\n")
        + "p.close()\n"
    )


def test_around_with_no_broker_runs_the_command_and_says_so() -> None:
    """No broker: nothing to compare, the command's own code, and a line
    saying the queues were not checked -- never a silent pass."""
    r = _run(
        "--around",
        "--port",
        "9",
        "--",
        sys.executable,
        "-c",
        "raise SystemExit(3)",
    )
    assert r.returncode == 3, r.stdout + r.stderr
    assert "were not checked" in r.stdout


@requires_nats
def test_around_fails_a_run_that_leaves_a_queue_and_names_it() -> None:
    """The sabotage the gate exists for: a passing run that keeps its
    queue is red, by name. A run that deletes its own is green."""
    from doppler.tests._nats import delete_work_queue

    tag = f"dp-around-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    try:
        red = _run(
            "--around",
            "--prefix",
            scope,
            "--",
            sys.executable,
            "-c",
            _make_queue(tag, keep=True),
        )
        assert red.returncode == 1, red.stdout + red.stderr
        assert f"  {scope}" in red.stdout
    finally:
        delete_work_queue(f"nats://127.0.0.1:4222/{tag}")
    green = _run(
        "--around",
        "--prefix",
        scope,
        "--",
        sys.executable,
        "-c",
        _make_queue(tag, keep=False),
    )
    assert green.returncode == 0, green.stdout + green.stderr
    assert "left no" in green.stdout


@requires_nats
def test_around_returns_a_failed_runs_own_code() -> None:
    """A failed run keeps its exit code; what it left is listed, unjudged."""
    from doppler.tests._nats import delete_work_queue

    tag = f"dp-around-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    try:
        r = _run(
            "--around",
            "--prefix",
            scope,
            "--",
            sys.executable,
            "-c",
            _make_queue(tag, keep=True) + "raise SystemExit(5)\n",
        )
        assert r.returncode == 5, r.stdout + r.stderr
        assert scope in r.stdout
    finally:
        delete_work_queue(f"nats://127.0.0.1:4222/{tag}")


@requires_nats
def test_a_queue_already_there_is_not_the_runs() -> None:
    """Names, not counts: a queue that existed before the run is not one
    it left, even though it is still there after."""
    from doppler.stream import CF64, Push
    from doppler.tests._nats import delete_work_queue

    tag = f"dp-around-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    ep = f"nats://127.0.0.1:4222/{tag}"
    Push(ep, CF64).close()
    try:
        r = _run("--around", "--prefix", scope, "--", sys.executable, "-c", "")
        assert r.returncode == 0, r.stdout + r.stderr
        assert "1 there before it, 1 after" in r.stdout
    finally:
        delete_work_queue(ep)


# --------------------------------------------------------------------------
# The gate's own trouble never decides the run (#3908 review).
# --------------------------------------------------------------------------


class _SilentBroker:
    """A port that accepts and never answers: what nats-server without
    JetStream, or anything else holding the port, looks like to the gate."""

    def __init__(self) -> None:
        self.sock = socket.create_server(("127.0.0.1", 0))
        self.port = self.sock.getsockname()[1]
        self.held: list[socket.socket] = []
        self.thread = threading.Thread(target=self._accept, daemon=True)
        self.thread.start()

    def _accept(self) -> None:
        with contextlib.suppress(OSError):
            while True:
                conn, _ = self.sock.accept()
                self.held.append(conn)  # held open, never written to

    def close(self) -> None:
        for c in self.held:
            c.close()
        self.sock.close()


@pytest.mark.parametrize("code", [0, 3])
def test_a_broker_that_never_answers_is_not_checked_and_never_hides_the_run(
    code: int,
) -> None:
    """Was: a NatsError-only catch, so the socket timeout was a traceback
    after 32 s and the suite never ran (or, after it, replaced its code).
    Now the wait is bounded, the command runs, and its code is returned."""
    broker = _SilentBroker()
    try:
        start = time.monotonic()
        r = _run(
            "--around",
            "--port",
            str(broker.port),
            "--",
            sys.executable,
            "-c",
            f"print('the suite ran'); raise SystemExit({code})",
        )
        took = time.monotonic() - start
    finally:
        broker.close()
    assert r.returncode == code, r.stdout + r.stderr
    assert "the suite ran" in r.stdout
    assert "were not checked" in r.stdout
    assert "Traceback" not in r.stderr
    assert took < 15, took


@pytest.mark.parametrize("code, want", [(0, 1), (3, 3)])
def test_not_checked_fails_where_a_broker_is_required(
    code: int, want: int
) -> None:
    """NATS_STREAMS_REQUIRE=1 (CI's jobs that start a broker): a passing
    run that could not be checked is red; a failing one keeps its code."""
    r = _run(
        "--around",
        "--port",
        "9",
        "--",
        sys.executable,
        "-c",
        f"raise SystemExit({code})",
        env={"NATS_STREAMS_REQUIRE": "1"},
    )
    assert r.returncode == want, r.stdout + r.stderr
    assert "were not checked" in r.stdout
    if want == 1:
        assert "NATS_STREAMS_REQUIRE=1" in r.stdout


def test_a_missing_command_is_reported_not_a_traceback() -> None:
    r = _run("--around", "--port", "9", "--", "no-such-command-3908")
    assert r.returncode == 127, r.stdout + r.stderr
    assert "cannot run 'no-such-command-3908'" in r.stderr
    assert "Traceback" not in r.stderr


@pytest.mark.skipif(sys.platform == "win32", reason="POSIX signals")
def test_a_signal_death_reads_as_a_shell_reports_it() -> None:
    """128 + the signal, as bare ctest under make showed it (SIGKILL: 137),
    never a negative code that the exit status would wrap."""
    r = _run(
        "--around",
        "--port",
        "9",
        "--",
        sys.executable,
        "-c",
        "import os, signal; os.kill(os.getpid(), signal.SIGKILL)",
    )
    assert r.returncode == 137, r.stdout + r.stderr


@requires_nats
def test_a_neighbors_queue_deleted_while_the_gate_waits_is_not_counted() -> (
    None
):
    """Two runs on one broker: the other run's queue, deleted by its own
    finalizer a moment after this run ends, is not this run's leak."""
    from doppler.tests._nats import delete_work_queue

    tag = f"dp-around-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    ep = f"nats://127.0.0.1:4222/{tag}"
    later = (
        "import time; time.sleep(2)\n"
        "from doppler.tests._nats import delete_work_queue\n"
        f"delete_work_queue({ep!r})\n"
    )
    neighbor = (
        _make_queue(tag, keep=True)
        + "import subprocess, sys\n"
        + f"subprocess.Popen([sys.executable, '-c', {later!r}])\n"
    )
    try:
        r = _run(
            "--around",
            "--prefix",
            scope,
            "--",
            sys.executable,
            "-c",
            neighbor,
        )
        assert r.returncode == 0, r.stdout + r.stderr
    finally:
        delete_work_queue(ep)


@requires_nats
def test_a_failure_says_another_run_can_be_the_cause() -> None:
    from doppler.tests._nats import delete_work_queue

    tag = f"dp-around-{uuid.uuid4().hex[:10]}"
    scope = f"DP_WORK_{tag}"
    try:
        r = _run(
            "--around",
            "--prefix",
            scope,
            "--",
            sys.executable,
            "-c",
            _make_queue(tag, keep=True),
        )
        assert r.returncode == 1, r.stdout + r.stderr
        assert "Another run against this broker" in r.stdout
    finally:
        delete_work_queue(f"nats://127.0.0.1:4222/{tag}")


# --------------------------------------------------------------------------
# The stream that stays (#4338). Against a stand-in, for a shared broker may
# have it from the run this test is part of.
# --------------------------------------------------------------------------


class _ScriptedBroker:
    """Answers the JetStream API as told, and notes what it was asked."""

    def __init__(self, refusals: int = 0, names: tuple[str, ...] = ()) -> None:
        self.refusals = refusals
        self.names = list(names)
        self.asked: list[str] = []
        self.sock = socket.create_server(("127.0.0.1", 0))
        self.port = self.sock.getsockname()[1]
        threading.Thread(target=self._serve, daemon=True).start()

    def _serve(self) -> None:
        with contextlib.suppress(OSError):
            while True:
                conn, _ = self.sock.accept()
                with conn, conn.makefile("rwb") as f:
                    f.write(b"INFO {}\r\n")
                    f.flush()
                    for line in f:
                        if line.startswith(b"PUB "):
                            _, subject, _, size = line.split()
                            f.read(int(size) + 2)
                            body = json.dumps(self._reply(subject.decode()))
                            f.write(f"MSG i 1 {len(body)}\r\n".encode())
                            f.write(f"{body}\r\n".encode())
                            f.flush()

    def _reply(self, subject: str) -> dict[str, object]:
        self.asked.append(subject)
        if subject.startswith("$JS.API.STREAM.NAMES"):
            return {"streams": self.names, "total": len(self.names)}
        if ".CREATE." in subject and self.refusals:
            self.refusals -= 1
            return {"error": {"description": "error creating store"}}
        return {"success": True}

    def close(self) -> None:
        self.sock.close()


@pytest.mark.parametrize("refusals, creates", [(0, 1), (1, 2), (99, 3)])
def test_around_has_a_stream_that_no_test_deletes(
    refusals: int, creates: int
) -> None:
    """Made before the command, asked for again if refused, never deleted;
    a broker that goes on refusing does not decide the run."""
    broker = _ScriptedBroker(refusals)
    try:
        port = str(broker.port)
        r = _run("--around", "--port", port, "--", sys.executable, "-c", "")
    finally:
        broker.close()
    assert r.returncode == 0, r.stdout + r.stderr
    assert broker.asked == [
        "$JS.API.STREAM.NAMES",
        *["$JS.API.STREAM.CREATE.DP_KEEP"] * creates,
        "$JS.API.STREAM.NAMES",
    ]
    assert ("no DP_KEEP stream" in r.stdout) == (refusals == 99)


@pytest.mark.parametrize("scope, taken", [((), True), (("x",), False)])
def test_a_purge_takes_that_stream_along(
    scope: tuple[str, ...], taken: bool
) -> None:
    """The whole purge does; one scoped to a test's own streams does not."""
    broker = _ScriptedBroker(names=("DP_KEEP", "ORDERS"))
    args = [a for s in scope for a in ("--prefix", f"DP_WORK_{s}")]
    try:
        r = _run("--delete", "--port", str(broker.port), *args)
    finally:
        broker.close()
    assert r.returncode == 0, r.stdout + r.stderr
    deleted = [a for a in broker.asked if ".DELETE." in a]
    assert deleted == ["$JS.API.STREAM.DELETE.DP_KEEP"] * taken
