#!/usr/bin/env python3
"""The `DP_WORK_*` JetStream streams doppler leaves behind: count, or delete.

Every `Push(endpoint)` provisions a durable work-queue stream named
`DP_WORK_<endpoint>`, and nothing has ever removed one. `make nats-down`
cleans up a broker THIS repo started -- it kills the pidfile's process,
removes the container, and deletes its own temp store -- but
`scripts/start-nats.sh` deliberately REUSES a broker that is already
listening on 4222, and on that path there is no pidfile, no container and
no temp store, so `nats-down` does nothing at all and the streams stay.

CI never noticed, because a CI runner's broker is discarded with the job.
A dev box keeps the same broker for months. Measured on one 2026-08-30:
**5,236 leftover streams, 4,888 consumers, 40.8 GiB**, the oldest frames
dating from 2026-07-08 and carrying the retired `SGIS` wire magic that no
current build can parse.

That is not merely disk. A work queue is keyed by endpoint, and endpoints
repeat -- `dp-chain-5601` is whatever compose allocated port 5601 to, this
run and every previous one. So a new run opens onto the PREVIOUS era's
queue: `DP_WORK_dp-chain-5601` held 174,133 unreadable frames, and
`test_three_block_chain_spawns_and_moves_data` failed instantly and
permanently on this machine while passing in CI. The library is not at
fault -- `dp__nats_recv_signal` rejects the frame and Terms it, exactly as
designed -- but one recv per run against a 174k backlog never gets to a
good frame.

Three modes, one home for the logic:

    nats_streams.py --check [--max N]   count them; fail above N
    nats_streams.py --delete            delete every DP_WORK_* stream
    nats_streams.py --around -- CMD...  run CMD; fail if it left any

`--around` is the gate (#3908). `make test`, `test-fast`, `test-python`,
`test-stubs` and the three sanitizer suites run under it; the examples
(#3931) and `make coverage` do not yet. A PASSING run that leaves a
`DP_WORK_*` stream it did not find fails, naming each one. It compares
names, not counts, so a queue that was already there is not this run's.

- **Nothing to compare** -- no broker answered before the run, or none after
  it (a broker that dies, or one that accepts and never replies, waited on
  for a few seconds at most) -- is said, and is a pass unless
  `NATS_STREAMS_REQUIRE=1`: CI sets that on the steps that started a
  broker, where "not checked" means the gate did nothing.
- **A failed run** returns its own exit code, its leftovers listed but not
  judged, as `check_test_leaks.py` does for files. The gate's own trouble
  never replaces the command's result. A command killed by a signal reads
  as a shell reports it, 128 + the signal.
- **One stream stays**, `DP_KEEP`, empty and made before the run: nats-server
  before 2.15.3 can refuse a create that comes right after the delete of its
  last stream (#4338), and the suites delete and create all the time. It is
  left there, for another run on the broker may rely on it. `--delete` takes
  it along.
- **Two runs on one broker** cannot be told apart. Before failing, the gate
  reads the names again for a few seconds, so a neighbor's queue that its
  own finalizer deletes meanwhile is not counted; one the neighbor keeps
  longer is, and the failure says that another run can be the cause.

`--delete` is guarded by name: anything but a `DP_WORK_*` stream and the
`DP_KEEP` that `--around` leaves is reported and left alone, so a stream
belonging to something else on a shared broker cannot be removed by
accident.

The guard is about WHAT, not WHERE. Against the broker a parallel test
suite shares, `--delete` removes every other worker's work queue in the
middle of its test: `test_nats_teardown` drove `make nats-down` at the
shared broker, and a Pull read elsewhere stopped short when its stream
vanished (#2319). `--port` says where; a caller that reaches this through
`make` sets `NATS_STREAMS_PORT` instead, the way `NATS_PIDFILE` aims the
rest of `nats-down`.

Stdlib only, speaking the NATS wire protocol over a socket -- there is no
NATS client in this project's dependency tree and adding one to clean up
after ourselves would be its own kind of debt.
"""

from __future__ import annotations

import argparse
import contextlib
import json
import os
import socket
import subprocess
import sys
import time

HOST = "127.0.0.1"
PORT = 4222

#: Every stream doppler creates is named for its endpoint under this
#: prefix (`nats_ensure_stream` in native/src/stream/stream_nats.c).
PREFIX = "DP_WORK_"

#: The stream `--around` makes and leaves, so that no test deletes the last.
KEEP = "DP_KEEP"

#: What `--check` tolerates by default. It was derived when one full
#: `make test-python` left **20** streams behind (counted 2026-08-30); since
#: #3908 a passing suite leaves none, and `--around` fails one that does. The
#: limit now stands for what that gate cannot see -- runs that were killed,
#: the examples (#3931), anything else on the broker -- and still fires an
#: order of magnitude before the 5,236 streams / 40.8 GiB that this exists
#: to prevent.
#:
#: Not zero, and not 64: a threshold that fires every third suite run is
#: read as a false alarm and then ignored, which is worse than no gate.
#: The number to watch is runaway growth, not the streams of the run in
#: flight.
DEFAULT_MAX = 500


class NatsError(RuntimeError):
    """The broker could not be reached or spoke unexpectedly."""


class Nats:
    """A minimal NATS request/reply client, enough for the JetStream API."""

    def __init__(
        self,
        host: str = HOST,
        port: int = PORT,
        timeout: float = 10.0,
        io_timeout: float = 30.0,
    ):
        try:
            self._sock = socket.create_connection(
                (host, port), timeout=timeout
            )
        except OSError as e:
            raise NatsError(f"no broker on {host}:{port}: {e}") from e
        self._io_timeout = io_timeout
        self._sock.settimeout(io_timeout)
        self._buf = b""
        self._readline()  # the server's INFO greeting
        self._sock.sendall(b'CONNECT {"verbose":false,"pedantic":false}\r\n')
        # Its own, or two runs at once read each other's replies.
        self._inbox = f"_INBOX.dpstreams.{os.urandom(8).hex()}"
        self._sock.sendall(f"SUB {self._inbox} 1\r\n".encode())

    def close(self) -> None:
        with contextlib.suppress(OSError):
            self._sock.close()

    def __enter__(self) -> Nats:
        return self

    def __exit__(self, *exc: object) -> None:
        self.close()

    def _fill(self) -> None:
        chunk = self._sock.recv(1 << 20)
        if not chunk:
            raise NatsError("broker closed the connection")
        self._buf += chunk

    def _readline(self) -> bytes:
        while b"\r\n" not in self._buf:
            self._fill()
        line, _, self._buf = self._buf.partition(b"\r\n")
        return line

    def _read(self, n: int) -> bytes:
        while len(self._buf) < n:
            self._fill()
        out, self._buf = self._buf[:n], self._buf[n:]
        return out

    def request(self, subject: str, payload: str = "{}") -> dict | None:
        """One JetStream API request; None if no reply arrives in time."""
        body = payload.encode()
        self._sock.sendall(
            f"PUB {subject} {self._inbox} {len(body)}\r\n".encode()
            + body
            + b"\r\n"
        )
        deadline = time.monotonic() + self._io_timeout
        while time.monotonic() < deadline:
            line = self._readline()
            if line.startswith(b"PING"):
                self._sock.sendall(b"PONG\r\n")
                continue
            if line.startswith(b"MSG "):
                n = int(line.split()[-1])
                data = self._read(n)
                self._read(2)  # the payload's trailing CRLF
                return json.loads(data)
        return None

    def stream_names(self) -> list[str]:
        """Every stream on the broker, following the API's paging."""
        names: list[str] = []
        offset = 0
        while True:
            page = self.request(
                "$JS.API.STREAM.NAMES", json.dumps({"offset": offset})
            )
            if not page:
                raise NatsError("$JS.API.STREAM.NAMES did not reply")
            got = page.get("streams") or []
            if not got:
                break
            names.extend(got)
            offset += len(got)
            if offset >= (page.get("total") or 0):
                break
        return names

    def account(self) -> dict:
        return self.request("$JS.API.INFO") or {}


def partition(
    names: list[str], prefix: str = PREFIX
) -> tuple[list[str], list[str]]:
    """Split into (ours, everyone else's). The safety guard, isolated so it
    can be tested without a broker.

    A plain prefix, never a substring: `backup-DP_WORK_x` is somebody's
    backup, not ours.
    """
    ours = [n for n in names if n.startswith(prefix)]
    theirs = [n for n in names if not n.startswith(prefix)]
    return ours, theirs


def narrowed(prefix: str) -> str:
    """Validate a caller-supplied prefix, which may only NARROW the default.

    `--prefix` exists so a test can operate on its own streams while the
    rest of the suite runs in parallel against the same broker -- an
    unscoped `--delete` would remove the work queues of whatever else is
    mid-flight. Since the whole point of the guard is that this tool
    cannot reach another owner's data, a prefix that does not itself start
    with the default is refused rather than honoured.
    """
    if not prefix.startswith(PREFIX):
        raise ValueError(
            f"--prefix must start with {PREFIX!r} (got {prefix!r}); it may "
            "narrow the guard, never widen it"
        )
    return prefix


#: Set to 1 where a broker is expected (CI's steps after `make nats-up`):
#: then a run whose queues could not be checked fails instead of passing.
REQUIRE_ENV = "NATS_STREAMS_REQUIRE"

#: How long the gate gives a neighbor's finalizer before it counts a queue
#: that is still there, and how long it waits on a broker that does not
#: answer. Seconds; both bound a FAILURE, neither is paid on a clean run.
SETTLE_S = 5.0
ASK_S = 3.0


def _ours_now(port: int, prefix: str) -> tuple[set[str] | None, str]:
    """The ``prefix`` streams on the broker, or None and why not.

    Bounded: a broker that accepts and never answers (JetStream off, or a
    port held by something else) is given ``ASK_S`` and then reported, not
    waited on for the client's default 30 s.
    """
    try:
        with Nats(port=port, timeout=ASK_S, io_timeout=ASK_S) as nc:
            return set(partition(nc.stream_names(), prefix)[0]), ""
    except (NatsError, OSError, ValueError) as e:
        return None, str(e) or type(e).__name__


def _keep_one(port: int) -> None:
    """See that the broker has a stream that no test deletes (#4338).

    Asked for again when it fails: the run before this one can have deleted
    the last stream a moment ago, and that is the very fault. A broker that
    still refuses is said and not judged, for the tests will say more.
    """
    config = {"name": KEEP, "subjects": ["dp.keep"], "max_msgs": 1}
    why = ""
    for _ in range(3):
        try:
            with Nats(port=port, timeout=ASK_S, io_timeout=ASK_S) as nc:
                got = nc.request(
                    f"$JS.API.STREAM.CREATE.{KEEP}", json.dumps(config)
                )
        except (NatsError, OSError, ValueError) as e:
            why = str(e) or type(e).__name__
            break
        if got and "error" not in got:
            return
        why = str((got or {}).get("error", "no reply"))
        time.sleep(0.1)
    print(f"nats-streams: no {KEEP} stream ({why}); a create can fail, #4338")


def around(
    cmd: list[str], port: int, prefix: str = PREFIX, settle: float = SETTLE_S
) -> int:
    """Run ``cmd``, then fail if it left a ``prefix`` stream on the broker.

    Returns ``cmd``'s own exit code when it failed (a signal death as
    128 + the signal), and when the queues could not be checked -- unless
    ``NATS_STREAMS_REQUIRE=1``, which turns that into 1. Else 1 if a stream
    appeared and stayed, else 0.
    """
    required = os.environ.get(REQUIRE_ENV) == "1"
    before, why = _ours_now(port, prefix)
    if before is not None:
        _keep_one(port)
    try:
        rc = subprocess.run(cmd).returncode
    except OSError as e:
        print(f"nats-streams: cannot run {cmd[0]!r}: {e}", file=sys.stderr)
        return 127
    if rc < 0:
        rc = 128 - rc  # killed by a signal: what a shell would report

    def unchecked(what: str) -> int:
        print(
            f"nats-streams: {what} ({why}) -- its work queues were not checked"
        )
        if required and rc == 0:
            print(
                f"nats-streams: FAIL -- {REQUIRE_ENV}=1: this step started a "
                "broker, so a run it could not check is not a pass"
            )
            return 1
        return rc

    if before is None:
        return unchecked(
            f"no answer from a broker on {HOST}:{port} before the run"
        )
    after, why = _ours_now(port, prefix)
    if after is None:
        return unchecked(
            f"no answer from the broker on {HOST}:{port} after the run"
        )
    left = sorted(after - before)
    if rc != 0:
        if left:
            print(f"nats-streams: the failed run left {len(left)}: {left}")
        return rc
    deadline = time.monotonic() + settle
    while left and time.monotonic() < deadline:
        time.sleep(0.5)
        again, _ = _ours_now(port, prefix)
        if again is None:
            break
        left = [n for n in left if n in again]
    if left:
        print(
            f"nats-streams: FAIL -- the run left {len(left)} {prefix}* "
            "stream(s) on the broker. A test that makes a work queue "
            "deletes it on every exit path (owns_work_queue() in "
            "src/doppler/tests/_nats.py; dp_ctx_delete_stream() in C). "
            "Another run against this broker at the same time can be the "
            "cause instead: its queues are counted as this run's."
        )
        for name in left:
            print(f"  {name}")
        return 1
    print(
        f"nats-streams: OK -- the run left no {prefix}* stream "
        f"({len(before)} there before it, {len(after)} after)"
    )
    return 0


def _report(nc: Nats) -> tuple[int, float]:
    info = nc.account()
    gib = (info.get("storage") or 0) / (1024**3)
    return int(info.get("streams") or 0), gib


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument(
        "--check",
        action="store_true",
        help="count leftovers; fail above --max",
    )
    mode.add_argument(
        "--delete", action="store_true", help=f"delete every {PREFIX}* stream"
    )
    mode.add_argument(
        "--around",
        action="store_true",
        help="run the command after `--`; fail if it left a stream",
    )
    ap.add_argument("--max", type=int, default=DEFAULT_MAX)
    ap.add_argument(
        "--prefix",
        default=PREFIX,
        help=f"narrow the guard below {PREFIX}* (a test scoping itself so a "
        "parallel suite's queues are untouched); may not widen it",
    )
    ap.add_argument(
        "--port",
        type=int,
        # A string from the environment goes through `type` like a typed
        # value would, so a bad one is a usage error, not a traceback.
        default=os.environ.get("NATS_STREAMS_PORT", PORT),
        help=f"the broker's client port (default {PORT}, or "
        "$NATS_STREAMS_PORT): a test aims a purge away from the broker "
        "the rest of the suite is using",
    )
    ap.add_argument(
        "--quiet-when-absent",
        action="store_true",
        help="exit 0 when no broker is listening (teardown after a run that "
        "never started one)",
    )
    argv = sys.argv[1:]
    cmd = argv[argv.index("--") + 1 :] if "--" in argv else []
    args = ap.parse_args(argv[: len(argv) - len(cmd) - (1 if cmd else 0)])

    try:
        prefix = narrowed(args.prefix)
    except ValueError as e:
        print(f"nats-streams: {e}", file=sys.stderr)
        return 2

    if args.around:
        if not cmd:
            print("nats-streams: --around needs `-- CMD...`", file=sys.stderr)
            return 2
        return around(cmd, args.port, prefix)

    try:
        nc = Nats(port=args.port)
    except NatsError as e:
        if args.quiet_when_absent:
            print(f"nats-streams: no broker — nothing to do ({e})")
            return 0
        print(f"nats-streams: {e}", file=sys.stderr)
        return 2

    with nc:
        try:
            names = nc.stream_names()
        except NatsError as e:
            # JetStream disabled is not the same as "clean", and saying
            # "OK" here would be the absent-output-is-a-pass mistake.
            print(f"nats-streams: cannot list streams: {e}", file=sys.stderr)
            return 2

        ours, theirs = partition(names, prefix)
        _total, gib = _report(nc)

        if args.check:
            print(
                f"nats-streams: {len(ours)} {prefix}* stream(s), "
                f"{len(theirs)} other, {gib:.1f} GiB total"
            )
            if len(ours) > args.max:
                print(
                    f"\n{len(ours)} leftover work queues (limit {args.max}). "
                    "Nothing removes these:\n"
                    "  `make nats-down` only cleans a broker this repo "
                    "started, and start-nats.sh\n"
                    "  reuses one already listening on 4222. A reused "
                    "endpoint then opens onto the\n"
                    "  PREVIOUS run's queue -- which is how a compose test "
                    "came to fail on 174,133\n"
                    "  frames in a retired wire format. Run `make "
                    "nats-purge`."
                )
                return 1
            return 0

        if prefix == PREFIX and KEEP in theirs:
            theirs.remove(KEEP)
            ours.append(KEEP)
        if theirs:
            print(
                f"nats-streams: leaving {len(theirs)} non-{prefix} "
                f"stream(s) alone: {theirs[:10]}"
            )
        if not ours:
            print(f"nats-streams: no {prefix}* streams to delete")
            return 0

        print(f"nats-streams: deleting {len(ours)} stream(s) ({gib:.1f} GiB)")
        ok = 0
        failed: list[str] = []
        for name in ours:
            reply = nc.request(f"$JS.API.STREAM.DELETE.{name}")
            if reply and reply.get("success"):
                ok += 1
            else:
                failed.append(name)

        after, after_gib = _report(nc)
        print(
            f"nats-streams: deleted {ok}, failed {len(failed)}; "
            f"{after} stream(s) / {after_gib:.1f} GiB remain"
        )
        if failed:
            print(f"  failed: {failed[:10]}", file=sys.stderr)
            return 1
        return 0


if __name__ == "__main__":
    sys.exit(main())
