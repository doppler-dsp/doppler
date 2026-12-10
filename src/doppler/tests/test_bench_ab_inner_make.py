"""The `make bench` that bench-ab runs in a worktree is the plain suite.

bench-ab's own GROUP= and ROW= reach the inner `make bench` as command-line
variables. Left in place, they route that make through bench_select, which
judges the selection's rows and refuses a binary that runs several of them:
a ROW run failed on its first pass for that reason (#3663). The inner make
must clear both.
"""

from __future__ import annotations

import importlib.util
import sys

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root(__file__) / "scripts"


def _load(name: str):
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            name, SCRIPTS / f"{name}.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


bi = _load("bench_interleaved")


class _LaunchedError(Exception):
    """Raised by the fake Popen, which records the argv and stops there."""


@pytest.mark.parametrize("tag", [None, "pass00"])
def test_the_inner_make_bench_clears_the_selection(
    monkeypatch: pytest.MonkeyPatch, tag: str | None
) -> None:
    """bench_once builds the one argv every pass runs, sequential (untagged)
    and parallel (tagged): both must clear GROUP= and ROW=."""
    seen: list[list[str]] = []

    def fake_timed(argv, wt, cpus, on_start=None):
        seen.append(list(argv))
        raise _LaunchedError

    monkeypatch.setattr(bi, "_timed_make_bench", fake_timed)
    with pytest.raises(_LaunchedError):
        bi.bench_once(".", tag=tag)
    (argv,) = seen
    assert argv[:2] == ["make", "bench"]
    assert "GROUP=" in argv and "ROW=" in argv


def test_a_failed_pass_replays_the_error_its_child_printed_on_stdout(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture
) -> None:
    """The failing case: the child writes its reason to stdout only and exits
    2, as jm does. Before #3665 the replay was stderr alone, so the reason was
    lost and the message said "its stderr is above"."""
    stdout = [(0.0, "build ok"), (0.1, "bench-select: ROW=x produced 2 rows")]
    monkeypatch.setattr(
        bi,
        "_timed_make_bench",
        lambda argv, wt, cpus, on_start=None: (2, "", stdout),
    )
    with pytest.raises(SystemExit):
        bi.bench_once("/nowhere")
    err = capsys.readouterr().err
    assert "bench-select: ROW=x produced 2 rows" in err
