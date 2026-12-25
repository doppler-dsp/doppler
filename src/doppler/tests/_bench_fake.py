"""The stub harness for `bench_interleaved.main()` (#3685).

`fake_interleaved` replaces every slow or machine-bound step of a
bench-interleaved run, so a test drives the real `main()` through its
refusals and its pass loop. Shared by test_bench_core_pinning and
test_bench_rerun, so one harness is the one place the stubs live.
"""

from __future__ import annotations

import sys


def fake_interleaved(inter, monkeypatch, tmp_path, c_names):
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
    # The interpreter gate is real, but reads the temp published root: its
    # default reads benchmarks/published in the checkout.
    real_check = inter.check_interpreters
    monkeypatch.setattr(
        inter,
        "check_interpreters",
        lambda ids, ver, ov, root=None: real_check(
            ids, ver, ov, root=str(published)
        ),
    )
    # The timing record and the fragment directory are written under the
    # checkout's build/ tree by default; REPO moves them under tmp_path, and
    # the stubs below keep the clear step off the disk as well.
    monkeypatch.setattr(inter, "REPO", str(tmp_path))
    runs = tmp_path / "bench-runs"
    monkeypatch.setattr(
        inter,
        "timing_path",
        lambda name: str(runs / f"{name}-timing.json"),
    )
    monkeypatch.setattr(inter, "clear_fragment", lambda dst: None)
    # No previous set: every row has no previous number, so each pass
    # re-runs. The stub keeps the test off the real benchmarks/published.
    monkeypatch.setattr(
        inter, "previous_numbers", lambda *a, **k: (None, {}, {})
    )
    monkeypatch.delenv("MAKEFLAGS", raising=False)
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    monkeypatch.setattr(inter, "machine_not_ready", lambda: [])
    monkeypatch.setattr(inter.bench_media, "problems", lambda: [])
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
    monkeypatch.setattr(
        inter, "build_info", lambda wt, build_dir=None: ("cc 1.0", "-O2")
    )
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
        lambda wt, cpus=None, tag=None, timing=None, group="", units=None: (
            {"benchmarks": []},
            {"benchmarks": rows},
        ),
    )
    monkeypatch.setattr(
        sys, "argv", ["bench_interleaved.py", "9.9.9", "-k", "1"]
    )
    return published
