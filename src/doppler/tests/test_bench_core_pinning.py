"""The published benchmarks are measured on ONE core class.

`scripts/bench_report.fastest_cpus` exists because a heterogeneous CPU makes
an unpinned benchmark bimodal: on the machine the published numbers come from
(4 Zen 5 + 6 Zen 5c) one binary measured 3.5 us/call on a Zen 5 core and 5.6 on
a Zen 5c one, and the v0.53.0 snapshot published a 1.6x `awgn` "regression"
with no source change behind it. Nothing under `scripts/` has its doctests
run, so the behaviour is pinned here, where `make test-python` reaches it.
"""

from __future__ import annotations

import doctest
import importlib.util
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPTS = repo_root() / "scripts"


def _load(name: str):
    """Import `scripts/<name>.py` by path (scripts/ is not a package)."""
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


def _fake_sysfs(
    root: Path,
    ceilings_khz: list[int | None],
    ranks: list[int] | None = None,
) -> str:
    """A per-CPU sysfs tree; None omits that CPU's cpufreq entirely.

    `ranks`, when given, writes each CPU's amd_pstate_prefcore_ranking.
    """
    for n, khz in enumerate(ceilings_khz):
        d = root / f"cpu{n}" / "cpufreq"
        d.mkdir(parents=True)
        if khz is not None:
            (d / "cpuinfo_max_freq").write_text(f"{khz}\n")
        if ranks is not None:
            (d / "amd_pstate_prefcore_ranking").write_text(f"{ranks[n]}\n")
    return str(root)


#: swiftgo-ai9465 as read on 2026-11-10 (Debian 6.12.115, amd-pstate-epp):
#: the same Ryzen AI 9 465 as the published machine, but every CPU reports
#: 4310000 kHz, and only the prefcore ranking tells Zen 5 from Zen 5c.
SWIFTGO_RANKS = [202, 208, 196, 208] + [129] * 6 + [202, 208, 196, 208]
SWIFTGO_RANKS += [129] * 6


def test_a_uniform_ceiling_falls_back_to_the_prefcore_ranking(tmp_path):
    """#2987: one max freq everywhere pinned nothing, so swiftgo's runs
    bounced between core classes and swung 1.2-1.4x on untouched rows. The
    whole Zen 5 class is picked, not only its best-binned cores (208)."""
    report = _load("bench_report")
    root = _fake_sysfs(tmp_path, [4_310_000] * 20, SWIFTGO_RANKS)
    assert report._cpu_ranges(report.fastest_cpus(root)) == "0-3,10-13"


def test_ranks_binned_within_one_class_leave_the_machine_unpinned(tmp_path):
    """A homogeneous CPU still ranks its cores a few percent apart; that is
    boost binning, not a slower class, and must not narrow the affinity."""
    report = _load("bench_report")
    root = _fake_sysfs(
        tmp_path, [4_000_000] * 8, [236, 231, 226] * 2 + [231] * 2
    )
    assert report.fastest_cpus(root) is None


def test_picks_the_fastest_class_in_the_published_machines_layout(tmp_path):
    """cpus 0-3 and 10-13 are Zen 5, 4-9 and 14-19 are Zen 5c."""
    fast, slow = 5_090_000, 3_350_000
    layout = [fast] * 4 + [slow] * 6 + [fast] * 4 + [slow] * 6
    report = _load("bench_report")
    cpus = report.fastest_cpus(_fake_sysfs(tmp_path, layout))
    assert cpus == [0, 1, 2, 3, 10, 11, 12, 13]
    assert report._cpu_ranges(cpus) == "0-3,10-13"


@pytest.mark.parametrize(
    "layout",
    [
        [4_000_000] * 8,  # one class: nothing to choose between
        [None] * 8,  # a container with no cpufreq to read
        [],  # no CPUs visible at all
    ],
)
def test_leaves_a_uniform_or_unreadable_machine_unpinned(tmp_path, layout):
    """None means "do not pin" -- never an empty affinity set, which
    sched_setaffinity refuses."""
    report = _load("bench_report")
    assert report.fastest_cpus(_fake_sysfs(tmp_path, layout)) is None


def test_the_snapshot_records_what_it_was_pinned_to():
    """A published number is not comparable without its core class."""
    report = _load("bench_report")
    meta = report.collect_meta({}, "cc", "-O3", "abc1234", "", [0, 1])
    assert meta["pinned_cpus"] == [0, 1]
    assert (
        report.collect_meta({}, "cc", "-O3", "abc1234", "")["pinned_cpus"]
        is None
    )


def _doctests(monkeypatch, name: str) -> doctest.TestResults:
    """Run `doctest` over a by-path copy of `scripts/<name>.py`.

    The copy is registered as `sys.modules[name]` for the run only.
    `doctest` keeps a function only when `inspect.getmodule` resolves its
    `__module__` to the module under test, and that lookup goes through
    `sys.modules`; a different module already registered under the name
    (one that another script imported) would drop every function, and the
    run would report `attempted=0` and pass. The monkeypatch restores it.
    """
    mod = _load(name)
    monkeypatch.setitem(sys.modules, name, mod)
    return doctest.testmod(mod)


def test_the_doctests_in_bench_report_run(monkeypatch):
    """scripts/ has no doctest gate of its own; this is it for this file."""
    result = _doctests(monkeypatch, "bench_report")
    assert result.attempted >= 6
    assert result.failed == 0


def test_an_earlier_import_of_bench_report_does_not_hide_its_doctests(
    monkeypatch,
):
    """The failing case the doctest run must survive.

    `bench_levels` does `from bench_report import ...`, which puts that
    module into `sys.modules`. `doctest` then resolves a function's module
    by NAME through `sys.modules`, so a second by-path copy of bench_report
    loses every function to the first and reports `attempted=0`, which
    passes a `failed == 0` check silently. Before the fix this test reads
    attempted=0 and fails; with the copy registered under its own name it
    reads the 98 examples bench_report has.
    """
    _load("bench_levels")
    result = _doctests(monkeypatch, "bench_report")
    assert result.attempted >= 6
    assert result.failed == 0


def _fake_machine(
    root: Path, governors: list[str], profile: str | None, load: str
) -> tuple[str, str, str]:
    """A cpu sysfs, a platform-profile file (or none) and a loadavg file."""
    for i, g in enumerate(governors):
        d = root / "cpu" / f"cpu{i}" / "cpufreq"
        d.mkdir(parents=True)
        (d / "scaling_governor").write_text(g + "\n")
    prof = root / "platform_profile"
    if profile is not None:
        prof.write_text(profile + "\n")
    (root / "loadavg").write_text(f"{load} 0.30 0.40 1/500 1\n")
    return str(root / "cpu"), str(prof), str(root / "loadavg")


def test_a_ready_machine_has_no_problems(tmp_path):
    """Governor and profile `performance`, quiet: nothing stops the run."""
    report = _load("bench_report")
    paths = _fake_machine(tmp_path, ["performance"] * 4, "performance", "0.4")
    assert report.machine_not_ready(*paths) == []


def test_a_machine_without_a_platform_profile_is_not_refused_for_it(
    tmp_path,
):
    """A desktop has no /sys/firmware/acpi/platform_profile; that is fine."""
    report = _load("bench_report")
    paths = _fake_machine(tmp_path, ["performance"] * 2, None, "0.1")
    assert report.machine_not_ready(*paths) == []


@pytest.mark.parametrize(
    ("governors", "profile", "load", "names"),
    [
        (["performance", "powersave"], "performance", "0.2", "governor"),
        (["performance"] * 2, "balanced", "0.2", "platform profile"),
        (["performance"] * 2, "performance", "3.5", "load"),
    ],
)
def test_each_wrong_state_refuses_the_run(
    tmp_path, governors, profile, load, names
):
    """v0.56.0's first run had the governor right and the other two wrong.

    Each of the three is checked on its own, so fixing one cannot hide
    another, and each problem names its fix.
    """
    report = _load("bench_report")
    problems = report.machine_not_ready(
        *_fake_machine(tmp_path, governors, profile, load)
    )
    assert len(problems) == 1 and names in problems[0], problems
    assert ":" in problems[0]  # "<what is wrong>: <the fix>"


# ── bench-publish publishes a WHOLE run, or nothing ─────────────────────────
#
# `make bench BENCH_ARGS="..."` filters the C side only, so a run with a
# component filter leaves a full Python snapshot beside a partial C one, and
# `bench-publish` used to copy the newest pair unchecked: a release's numbers
# could ship with most of the C components silently gone (#1975's review).


def _publish_tree(root, c_rows, *, with_c=True, sources=("fir", "rs")):
    """A repo-shaped tmp tree: bench sources, and one local snapshot pair."""
    bench = root / "native" / "benchmarks"
    bench.mkdir(parents=True)
    for x in sources:  # the mirrored layout: native/benchmarks/<x>/
        (bench / x).mkdir()
        (bench / x / f"bench_{x}_core.c").write_text("")
    hist = root / "benchmarks" / "history"
    hist.mkdir(parents=True)
    (hist / "T1.json").write_text('{"benchmarks": []}')
    if with_c:
        rows = ", ".join(f'{{"name": "{r}"}}' for r in c_rows)
        (hist / "T1-c.json").write_text(f'{{"benchmarks": [{rows}]}}')


def _quiet_publish(report, monkeypatch):
    """Stub the parts of cmd_publish that probe this machine and repo."""
    monkeypatch.setattr(report, "_build_info", lambda: ("cc 1.0", "-O2"))
    monkeypatch.setattr(report, "_git_short_sha", lambda: "abc1234")
    monkeypatch.setattr(report, "collect_meta", lambda *a, **k: {})


def test_publish_refuses_a_c_snapshot_short_of_the_tree(
    tmp_path, monkeypatch, capsys
):
    """A C half holding `fir` but not `rs`, the shape a BENCH_ARGS run
    leaves, is refused, the missing component is named, and nothing is
    written."""
    report = _load("bench_report")
    _publish_tree(tmp_path, ["fir::step"])
    monkeypatch.chdir(tmp_path)
    _quiet_publish(report, monkeypatch)
    assert report.cmd_publish("9.9.9", "portable") == 1
    assert "rs" in capsys.readouterr().out
    assert not (tmp_path / "benchmarks" / "published").exists()


def test_publish_refuses_a_run_with_no_c_half(tmp_path, monkeypatch):
    """A Python-only snapshot (--python-only, `make bench-save`) is half a
    release."""
    report = _load("bench_report")
    _publish_tree(tmp_path, [], with_c=False)
    monkeypatch.chdir(tmp_path)
    _quiet_publish(report, monkeypatch)
    assert report.cmd_publish("9.9.9", "portable") == 1
    assert not (tmp_path / "benchmarks" / "published").exists()


def test_publish_accepts_a_whole_run(tmp_path, monkeypatch):
    """The precondition: every component present publishes both halves, so
    the refusals above are the check and not a publish that never works."""
    report = _load("bench_report")
    _publish_tree(tmp_path, ["fir::step", "rs::decode", "rs::encode"])
    monkeypatch.chdir(tmp_path)
    _quiet_publish(report, monkeypatch)
    assert report.cmd_publish("9.9.9", "portable") == 0
    out = tmp_path / "benchmarks" / "published" / "v9.9.9"
    assert (out / "portable.json").exists()
    assert (out / "portable-c.json").exists()


# ── bench-interleaved, the RELEASE path, is held to the same two rules ──────


def test_the_doctests_in_bench_interleaved_run(monkeypatch):
    """bench_args_set's examples are its MAKEFLAGS / environment contract."""
    result = _doctests(monkeypatch, "bench_interleaved")
    assert result.attempted >= 4
    assert result.failed == 0


def test_interleaved_refuses_a_leaked_bench_args_before_building(
    monkeypatch, capsys
):
    """`make bench-interleaved VERSION=X BENCH_ARGS=...` puts the variable in
    MAKEFLAGS, which every inner `make bench` reads: refused up front."""
    inter = _load("bench_interleaved")
    monkeypatch.setenv("MAKEFLAGS", " -- VERSION=9.9.9 BENCH_ARGS=--c-only")
    monkeypatch.delenv("BENCH_ARGS", raising=False)

    def no_build(build):
        raise AssertionError("built a worktree after BENCH_ARGS was seen")

    monkeypatch.setattr(inter, "setup_worktree", no_build)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    assert inter.main() == 2
    assert "BENCH_ARGS" in capsys.readouterr().out


def _fake_interleaved(inter, monkeypatch, tmp_path, c_names):
    """Stub every slow or machine-bound step; the C passes record c_names."""
    bench = tmp_path / "native" / "benchmarks"
    bench.mkdir(parents=True)
    # The mirrored layout the tree uses: native/benchmarks/<x>/bench_<x>_core.c
    for x in ("fir", "rs"):
        (bench / x).mkdir()
        (bench / x / f"bench_{x}_core.c").write_text("")
    published = tmp_path / "published"
    monkeypatch.setattr(inter, "BENCH_SRC", str(bench))
    monkeypatch.setattr(inter, "PUBLISHED", str(published))
    # No previous set: every row has no previous number, so each pass
    # re-runs. The stub keeps the test off the real benchmarks/published.
    monkeypatch.setattr(
        inter, "previous_numbers", lambda *a, **k: (None, {}, {})
    )
    monkeypatch.delenv("MAKEFLAGS", raising=False)
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    monkeypatch.setattr(inter, "machine_not_ready", lambda: [])
    # The preflight fetches and reads the real clone (test_bench_preflight
    # covers it); these tests are about what the measurement publishes.
    monkeypatch.setattr(inter, "clear_published_copies", lambda base: 0)
    monkeypatch.setattr(
        inter, "setup_worktree", lambda b, commit: str(tmp_path / b)
    )
    # The provenance line asks the real repository about the stamp (#1976);
    # these tests are about the completeness refusal, so it is held fixed.
    monkeypatch.setattr(
        inter, "_provenance", lambda commit, base: f"measuring {commit}"
    )
    monkeypatch.setattr(inter, "_build_info", lambda wt: ("cc 1.0", "-O2"))
    # The fake worktrees have no .venv to ask; both builds report one
    # interpreter, so the interpreter gate passes (test_bench_interpreter).
    monkeypatch.setattr(
        inter,
        "python_identity",
        lambda python: {
            "python_version": "3.13.13",
            "python_compiler": "Clang 22.1.3 ",
        },
    )
    monkeypatch.setattr(inter, "fastest_cpus", lambda: None)
    monkeypatch.setattr(inter, "collect_meta", lambda *a, **k: {})

    class _Done:
        stdout = "abc1234\n"
        returncode = 0

    monkeypatch.setattr(inter, "_run", lambda *a, **k: _Done())
    rows = [{"name": f"{n}::x", "stats": {"mean": 1.0}} for n in c_names]
    monkeypatch.setattr(
        inter,
        "bench_once",
        lambda wt, cpus=None, timing=None, group="", units=None: (
            {"benchmarks": []},
            {"benchmarks": rows},
        ),
    )
    monkeypatch.setattr(
        sys, "argv", ["bench_interleaved.py", "9.9.9", "-k", "1"]
    )
    return published


def test_interleaved_refuses_a_c_set_short_of_the_tree(
    tmp_path, monkeypatch, capsys
):
    """A merged set short of the tree's C benchmarks is refused, nothing
    written. jm fails a crashed binary first (just-makeit#2189); this is the
    backstop for a set short any other way."""
    inter = _load("bench_interleaved")
    published = _fake_interleaved(inter, monkeypatch, tmp_path, ["fir"])
    assert inter.main() == 1
    assert "rs" in capsys.readouterr().out
    assert not published.exists() or not any(published.rglob("*.json"))


def test_a_failed_bench_run_replays_its_stderr(tmp_path, monkeypatch, capsys):
    """A failed `make bench` stops the measurement with the benchmark's own
    reason on stderr, not a bare CalledProcessError (#2062). `jm bench`
    fails a run whose binary exited non-zero (just-makeit#2189), and the
    binary said why on stderr, so the run must capture it to replay it."""
    inter = _load("bench_interleaved")
    why = 'jm_bench: row "push[nfft=1024,hop=64]": out of memory\n'

    # The make's stderr is read from a file by _timed_make_bench; a failed
    # run hands it back, and bench_once must replay it.
    monkeypatch.setattr(
        inter,
        "_timed_make_bench",
        lambda argv, wt, cpus, on_start=None: (2, why, []),
    )
    with pytest.raises(SystemExit, match=r"`make bench` failed .*exit 2"):
        inter.bench_once(str(tmp_path))
    assert why in capsys.readouterr().err


def test_interleaved_publishes_a_whole_run(tmp_path, monkeypatch):
    """The precondition: with every component recorded, both builds publish,
    so the refusal above is the check and not a path that never works."""
    inter = _load("bench_interleaved")
    published = _fake_interleaved(inter, monkeypatch, tmp_path, ["fir", "rs"])
    assert inter.main() == 0
    out = published / "v9.9.9"
    for build in ("portable", "native"):
        assert (out / f"{build}.json").exists()
        assert (out / f"{build}-c.json").exists()
