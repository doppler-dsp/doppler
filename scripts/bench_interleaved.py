#!/usr/bin/env python3
"""Interleaved portable-vs-native benchmark measurement.

`make bench-publish` measures the two builds in separate runs minutes apart, so
the page's *%Δ* column picks up cross-run system drift (a build looking
slower than itself). This measures both builds **interleaved**, so a pass's
drift falls on both builds, and keeps each benchmark's minimum over the passes
that measured it. The minimum is a noise filter, not a drift cancel: a row
that is not re-run keeps one sample per build, a pass apart:

1. check out the current commit into two throwaway git worktrees and build each
   — one **portable** (the wheel baseline), one **native**
   (``-DDOPPLER_NATIVE=ON``). Worktrees give each build its own ``.so`` and C
   bench binaries, so they can't collide;
2. run the whole group once per build, alternately, portable / native;
   later passes re-run only the units whose rows moved (more than 5% slower or
   faster than their previous number), up to K passes. The
   order alternates by pass: odd passes run portable then native, even passes
   native then portable. So a row measured only in pass 1 is always sampled
   portable first;
3. per benchmark, keep the run with the **lowest mean** (the least-disturbed
   sample) — its ``MSa_s`` is already consistent with that mean;
4. stamp each merged snapshot with full reproducibility metadata (when,
   commit, compiler + flags, CPU state, lib versions — see
   ``bench_report.collect_meta``) and write it to
   ``benchmarks/published/v<version>/``.

This replaces the two manual `bench-publish` passes — one command publishes
both columns. Run it on a representative machine, from ONE persistent clone
(docs/dev/release.md §2b). It first clears the previous release's outputs
once main has them, and refuses over any main lacks
(`clear_published_copies`).

Usage::

    make bench-preflight                             # before `git checkout`
    make bench-interleaved VERSION=0.10.1            # up to K=3 passes
    python scripts/bench_interleaved.py 0.10.1 -k 7
"""

from __future__ import annotations

import argparse
import contextlib
import glob
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench_groups as bg
import bench_media
from bench_assemble import _committed as _committed_at
from bench_levels import GAP
from bench_report import (
    PYTHON_CHANGE_ENV,
    _version_key,
    build_info,
    canon,
    check_interpreters,
    cmake_cache_value,
    collect_meta,
    compiler_refusal,
    fastest_cpus,
    fmt_time,
    fragment_meta,
    machine_not_ready,
    missing_components,
    publishable,
    python_identity,
    read_renames,
    row_id,
    run_root,
    seconds_per_unit,
)
from bench_select import is_python_only, jm_args, selection
from check_bench_commits import verdict

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PUBLISHED = os.path.join(REPO, "benchmarks", "published")
#: The tree's C benchmarks, the set a published C snapshot must cover.
BENCH_SRC = os.path.join(REPO, "native", "benchmarks")
BUILD_ARGS = {"portable": [], "native": ["-DDOPPLER_NATIVE=ON"]}


def _run(cmd, cwd, **kw):
    return subprocess.run(cmd, cwd=cwd, text=True, **kw)


def _run_own_session(cmd, cwd, env=None):
    """`_run` with stdout dropped and stderr kept, in the child's own
    session: anything raised while it waits kills the whole session (the
    child and every process below it), waits for it, then re-raises."""
    proc = subprocess.Popen(
        cmd,
        cwd=cwd,
        env=env,
        text=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )
    try:
        _, err = proc.communicate()
    except BaseException:
        with contextlib.suppress(OSError):
            os.killpg(proc.pid, signal.SIGKILL)
        proc.wait()
        raise
    return subprocess.CompletedProcess(cmd, proc.returncode, "", err)


def bench_args_set(environ=None) -> str:
    r"""The BENCH_ARGS a release measurement would inherit, or "" if none.

    Every inner ``make bench`` this script runs reads MAKEFLAGS, and
    ``make bench-interleaved VERSION=X BENCH_ARGS="--c-only conv"`` puts
    the variable there -- so the release would be measured over a filtered
    set and published as if it were the whole suite (#1975's review). An
    exported BENCH_ARGS reaches it through the environment the same way.
    An empty value is harmless and reads as unset.

    The command line is asked first, as make does: ``make bench-ab GROUP=g
    BENCH_ARGS=x`` exports the group's own list, and the inner make still
    runs ``x``. Make writes a space inside a value as backslash-space there.

    >>> bench_args_set({"MAKEFLAGS": " -- VERSION=1 BENCH_ARGS=--c-only"})
    '--c-only'
    >>> bench_args_set({"MAKEFLAGS": " -- VERSION=1 BENCH_ARGS="})
    ''
    >>> bench_args_set({"MAKEFLAGS": " -- BENCH_ARGS=--c-only\\ conv K=5"})
    '--c-only conv'
    >>> bench_args_set({"MAKEFLAGS": " -- BENCH_ARGS=x", "BENCH_ARGS": "g"})
    'x'
    >>> bench_args_set({"BENCH_ARGS": "rs"})
    'rs'
    >>> bench_args_set({})
    ''
    """
    env = os.environ if environ is None else environ
    flags = env.get("MAKEFLAGS", "")
    m = re.search(r"(?:^|\s)BENCH_ARGS=((?:\\.|\S)*)", flags)
    if m:
        return re.sub(r"\\(.)", r"\1", m.group(1)).strip()
    return env.get("BENCH_ARGS", "").strip()


#: What a release's bench run leaves in the clone it ran from: the snapshot
#: (untracked until its PR merges), the page `make bench-docs` renders from
#: it, the small Arm board's file and the example project's page drawn
#: from both, and the label files `make bench-labels-fix` and a new row's label
#: change for it (tracked, so left modified; legacy-units.toml is deleted
#: by the first release that records every C row's unit). Paths are
#: relative to the root.
BENCH_OUTPUTS = (
    "benchmarks/published",
    "docs/benchmarks.md",
    "benchmarks/boards",
    "example-projects",
    "benchmarks/labels.toml",
    "benchmarks/.labels-exempt",
    "benchmarks/legacy-units.toml",
)


def _unit(path: str) -> str:
    """The thing a path belongs to, as a report names it: a snapshot's
    version directory, or the file itself.

    >>> _unit("benchmarks/published/v0.71.0/native-c.json")
    'benchmarks/published/v0.71.0/'
    >>> _unit("docs/benchmarks.md")
    'docs/benchmarks.md'
    """
    parts = path.split("/")
    if path.startswith("benchmarks/published/") and len(parts) > 3:
        return "/".join(parts[:3]) + "/"
    return path


def clear_published_copies(base: str = "origin/main", root=None) -> int:
    """Remove the bench outputs ``base`` already holds; refuse any it lacks.

    Each release is measured in a clone, and the run leaves its snapshot
    there untracked, with ``docs/benchmarks.md`` modified. Once the
    snapshot's PR merges, that copy is redundant, and nothing removed it:
    26 per-release clones, about 10 GB, on the bench box by 2026-10-14.
    In ONE persistent clone it is worse than disk, because ``git checkout``
    of the next release commit refuses while the copy is there, identical
    or not.

    So, for every untracked file and every modified tracked file under
    `BENCH_OUTPUTS`:

    - **On** ``base`` **as the same blob**: a stale copy. Each file is
      hashed with its path's filters (``.gitattributes``, ``core.autocrlf``)
      the way ``git status`` compares, so a CRLF-only copy of main's file on
      a Windows checkout is the same blob. The untracked file is removed and
      the tracked one restored (``git checkout -- <file>``), which loses
      nothing, because ``base`` has the content. What was cleared is
      printed.
    - **Absent from** ``base`` **or different**: an unpublished result.
      Nothing is measured over it; the run is refused, with what to do,
      and no file is touched, stale ones included. A file STAGED but not
      committed, and a symlink, are refused the same way: checkout would
      carry the one into the next commit, and the other cannot be hashed
      as a file.

    ``base``'s remote is fetched first, and a failed fetch refuses: a stale
    ``base`` would call a published snapshot unpublished, or the reverse.

    Returns 0 when nothing unpublished remains, else 2.
    """
    root = root or REPO
    remotes = _run(["git", "remote"], root, capture_output=True)
    remote = next(
        (r for r in remotes.stdout.split() if base.startswith(r + "/")), None
    )
    # In ci-run the container has no git credentials, so the host fetches
    # first (make ci-bench-preflight) and says so here: the refs are current
    # and the fetch is skipped (#3709).
    if remote and os.environ.get("DOPPLER_FETCHED_ON_HOST") != "1":
        f = _run(
            ["git", "fetch", "--quiet", remote], root, capture_output=True
        )
        if f.returncode != 0:
            print(
                f"bench-preflight: `git fetch {remote}` failed, so whether a "
                f"snapshot is on {base} cannot be known:\n"
                f"{(f.stderr or f.stdout).strip()}"
            )
            return 2
    ok = _run(
        ["git", "rev-parse", "--verify", "--quiet", base + "^{commit}"],
        root,
        capture_output=True,
    )
    if ok.returncode != 0:
        print(f"bench-preflight: {base} does not name a commit here")
        return 2

    def lines(*args):
        out = _run(
            ["git", *args, "--", *BENCH_OUTPUTS], root, capture_output=True
        )
        return [p for p in out.stdout.split("\0") if p]

    untracked = lines("ls-files", "-z", "--others", "--exclude-standard")
    # Working tree against the INDEX, the same pair `git checkout -- f`
    # restores between: what is staged is never what this drops.
    modified = lines("diff", "-z", "--name-only", "--diff-filter=M")
    # Staged and not committed: neither untracked nor different from the
    # index, so neither list above sees it, and `git checkout` carries it
    # into the next commit. It is refused, never cleared.
    staged = lines("diff", "-z", "--cached", "--name-only", "HEAD")
    paths = list(dict.fromkeys(untracked + modified + staged))
    if not paths:
        print(
            f"bench-preflight: no bench outputs here that {base} lacks "
            f"(checked {', '.join(BENCH_OUTPUTS)})"
        )
        return 0

    tree = {}
    for entry in lines("ls-tree", "-r", "-z", base):
        meta, path = entry.split("\t", 1)
        tree[path] = meta.split()[2]
    # Git lists a symlink as a file and hash-object follows it, so a
    # dangling one, or one to a directory, cannot be hashed: refused by name.
    regular = [
        p
        for p in paths
        if p not in staged and not os.path.islink(os.path.join(root, p))
    ]
    hashed = {}
    if regular:
        # WITH the paths' filters, as `git status` compares. Raw bytes
        # (--no-filters) made every CRLF copy of an LF blob "differ" on a
        # Windows checkout, so the gate refused everything there.
        h = _run(
            ["git", "hash-object", "--stdin-paths"],
            root,
            input="\n".join(regular) + "\n",
            capture_output=True,
        )
        if h.returncode != 0:
            print(
                "bench-preflight: cannot read a bench output to compare it "
                f"with {base}, so nothing was touched:\n{h.stderr.strip()}"
            )
            return 2
        hashed = dict(zip(regular, h.stdout.split()))

    units = {}  # unit -> [(path, why-not-stale or None)]
    for path in paths:
        why = None
        if path in staged:
            why = f"{path} is staged and not committed"
        elif path not in hashed:
            why = f"{path} is a symlink"
        elif path not in tree:
            why = f"{path} is not on {base}"
        elif tree[path] != hashed[path]:
            why = f"{path} differs from {base}'s"
        units.setdefault(_unit(path), []).append((path, why))

    refused = {u: [w for _, w in ps if w] for u, ps in units.items()}
    refused = {u: ws for u, ws in refused.items() if ws}
    if refused:  # all or nothing: a refusal touches no file
        print(
            f"bench-preflight: results here that {base} does not clear; "
            "nothing was touched:"
        )
        for unit, whys in refused.items():
            print(f"  {unit}")
            for why in whys:
                print(f"    {why}")
        print(
            "Publish each through its PR, or remove it, then run this again."
        )
        return 2
    for unit, ps in units.items():
        for path, _ in ps:
            if path in modified:
                _run(["git", "checkout", "--", path], root, check=True)
            else:
                os.remove(os.path.join(root, path))
        _prune_empty(os.path.join(root, unit.rstrip("/")), root)
        print(
            f"bench-preflight: cleared {unit} ({len(ps)} file(s) {base} "
            "already has, as git compares it)"
        )
    return 0


def _prune_empty(path: str, root: str) -> None:
    """Remove ``path`` and its parents while empty, stopping at ``root``."""
    while os.path.isdir(path) and path != root and not os.listdir(path):
        os.rmdir(path)
        path = os.path.dirname(path)


def _remove_worktrees(wts, own_session=False):
    """Remove every worktree in ``wts``; the paths still on disk after.

    ``own_session`` runs each ``git worktree remove`` in its own session,
    out of the terminal's foreground group, so a Ctrl-C typed while it runs
    reaches bench-ab (which holds it) and not git. A path that remains is
    returned rather than raised: the caller names it.
    """
    for wt in wts.values():
        _run(
            ["git", "worktree", "remove", "--force", wt],
            REPO,
            capture_output=True,
            start_new_session=own_session,
        )
    return [wt for wt in wts.values() if os.path.exists(wt)]


def fragment_dir(ver, group, repo=None):
    """The directory one group's fragment is written to, and cleared from.

    The clear at the start of a run and the write at its end both come from
    here, so they cannot name different directories. It sits under the run
    root, so ``make ci-run`` writes and reads it under ``build-ci``
    (#3709).

    Parameters
    ----------
    ver : str
        The release the run measures.
    group : str
        The group whose fragment this is.
    repo : str, optional
        The checkout the run root is taken under; the module's ``REPO``
        when None.

    Examples
    --------
    >>> _saved = os.environ.pop("DOPPLER_BENCH_RUN_DIR", None)
    >>> fragment_dir("v1.2.3", "box-b", repo="/w") == os.path.normpath(
    ...     os.path.join("/w", "build", "bench-runs", "v1.2.3", "box-b")
    ... )
    True
    >>> if _saved is not None:
    ...     os.environ["DOPPLER_BENCH_RUN_DIR"] = _saved
    """
    return os.path.join(run_root(repo or REPO), ver, group)


# The directory a worktree builds into, relative to the worktree. It is
# `just-makeit bench`'s own directory (jm hard-codes <cwd>/build), the default
# BUILD_DIR, and the one the worktree's pyext build configures. The three must
# agree: a native build configured in another directory is measured as a
# portable one (#3709). The checkout's build dir (build-ci in ci-run) is not
# used here.
WORKTREE_BUILD_DIR = "build"


def worktree_build_info(wt):
    """(compiler, flags) of the build a worktree measured, from its own dir.

    The compile database is read from ``<wt>/build`` (``WORKTREE_BUILD_DIR``),
    not from the make run's BUILD_DIR: inside ``make ci-run`` that is
    ``build-ci``, the checkout's own build, and the record would describe a
    tree the benchmarks did not run from (#3709).

    Examples
    --------
    >>> import tempfile
    >>> worktree_build_info(tempfile.mkdtemp())
    ('', '')
    """
    return build_info(wt, build_dir=WORKTREE_BUILD_DIR)


def worktree_env(wt, base=None):
    """The environment a worktree's own build and measurement run in.

    ``make ci-run`` sets ``UV_PROJECT_ENVIRONMENT`` to the checkout's one
    venv (CONTAINER_CHECKOUT). Both worktrees then built into, and imported
    from, that venv, so ``python_identity`` read whichever built last and a
    portable pass could import the native build (#3709). Each worktree gets
    its own ``.venv``, the path ``bench_interleaved`` reads.

    Examples
    --------
    >>> import os
    >>> env = worktree_env(
    ...     "/tmp/wt", base={"UV_PROJECT_ENVIRONMENT": "/w/build-ci/.venv"}
    ... )
    >>> env["UV_PROJECT_ENVIRONMENT"] == os.path.join("/tmp/wt", ".venv")
    True
    """
    # The environment copy, for tools that read BUILD_DIR themselves. A make
    # is also given BUILD_DIR on its command line, which is what wins under
    # MAKEFLAGS (see setup_worktree). Behaviour change: a BUILD_DIR the
    # caller exported is overridden for the worktree's children (#3709).
    return {
        **(os.environ if base is None else base),
        "UV_PROJECT_ENVIRONMENT": os.path.join(wt, ".venv"),
        "BUILD_DIR": WORKTREE_BUILD_DIR,
    }


def setup_worktree(build, commit, wt=None, cmake_args=None, own_session=False):
    """Check `commit` out into a throwaway worktree and build it.

    `build` names the flags (`BUILD_ARGS`) unless `cmake_args` gives them,
    and the worktree is `/tmp/doppler-bench-<build>` unless `wt` names
    another -- bench_ab.py builds two commits at one set of flags, so it
    passes both. Returns the worktree path.

    ``own_session`` runs the build in its own session and, if anything
    interrupts the wait (bench-ab's `StopSignalError`), kills that whole
    session before re-raising: `make` and every compiler below it, not
    the direct child alone, which is all `subprocess.run` kills.
    """
    wt = wt or f"/tmp/doppler-bench-{build}"
    args = BUILD_ARGS[build] if cmake_args is None else cmake_args
    _run(
        ["git", "worktree", "remove", "--force", wt], REPO, capture_output=True
    )
    _run(
        ["git", "worktree", "add", "-f", "--detach", wt, commit],
        REPO,
        check=True,
        capture_output=True,
    )
    print(f"[{build}] building in {wt} ...", flush=True)
    # BUILD_DIR is a COMMAND-LINE variable. A make started under ci-run
    # inherits BUILD_DIR=build-ci through MAKEFLAGS, and MAKEFLAGS outranks an
    # environment BUILD_DIR, so an env-only override configured build-ci. The
    # probe and the real-make test are pinned in test_bench_ci_run.py (#3709).
    cmd = [
        "make",
        "pyext",
        f"BUILD_DIR={WORKTREE_BUILD_DIR}",
        "CMAKE_ARGS=" + " ".join(args),
    ]
    if own_session:
        r = _run_own_session(cmd, wt, worktree_env(wt))
    else:
        r = _run(
            cmd,
            wt,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            env=worktree_env(wt),
        )
    if r.returncode != 0:
        # The worktree is this call's to remove: a caller that never got
        # its path back cannot (#2771), and the build's stderr is the one
        # place that says why it failed.
        sys.stderr.write(r.stderr[-4000:])
        _run(
            ["git", "worktree", "remove", "--force", wt],
            REPO,
            capture_output=True,
        )
        raise SystemExit(
            f"bench: `make pyext` failed for {commit} in {wt} "
            f"(exit {r.returncode}); its stderr tail is above"
        )
    # The native/portable proof: the build the run measures must be the
    # flavour it claims. The value is read from the cache of the tree the
    # benchmarks run from, and a mismatch refuses before any pass. A missing
    # value refuses too: CMake writes every option into its cache (#3709).
    got = cmake_cache_value(
        os.path.join(wt, WORKTREE_BUILD_DIR), "DOPPLER_NATIVE"
    )
    want = "ON" if "-DDOPPLER_NATIVE=ON" in args else "OFF"
    print(
        f"[{build}] {WORKTREE_BUILD_DIR}/CMakeCache.txt: DOPPLER_NATIVE="
        f"{got or 'unset'} (want {want})",
        flush=True,
    )
    if got != want:
        _run(
            ["git", "worktree", "remove", "--force", wt],
            REPO,
            capture_output=True,
        )
        raise SystemExit(
            f"bench: the {build} build in {wt} is not the flavour it claims: "
            f"DOPPLER_NATIVE={got or 'unset'}, want {want}; refusing before "
            "any measurement (#3709)"
        )
    return wt


#: The step lines jm prints as it runs, one per step, flushed as it starts:
#: ``  build      project``, ``  run        bench_<comp>_core``, and
#: ``  run        pytest --benchmark-only <targets>``, one per Python file.
#: They are the only timing the runner's output carries, so a pass's phases
#: are the gaps between their arrival times (`phase_times`).
_JM_STEP = re.compile(r"^\s+(build|run)\s+(\S.*?)\s*$")


def phase_times(stamps, started, ended):
    """Where one ``make bench`` pass's time went, from jm's step lines.

    ``stamps`` is ``[(monotonic seconds, line)]`` in the order jm printed
    them; ``started`` and ``ended`` bound the whole run. Each step runs
    from its own line to the next step's line, and the last one to
    ``ended``. jm prints no durations, so this is all that can be derived
    without a second implementation of the runner or a re-run.

    Two bounds are inherent to that. The C phase ends at the first Python
    step line, which jm prints after it has listed the Python benchmark
    files, so that listing is charged to the last C binary's phase. The
    last Python file runs to ``ended``, so jm's own snapshot writing is
    charged to it.

    >>> phase_times(
    ...     [
    ...         (0.5, "  build      project"),
    ...         (1.0, "  run        bench_a_core"),
    ...         (3.0, "  run        bench_b_core"),
    ...         (6.0, "  run        pytest --benchmark-only x.py"),
    ...     ],
    ...     0.0,
    ...     10.0,
    ... )["c_binaries_s"]
    {'bench_a_core': 2.0, 'bench_b_core': 3.0}
    """
    steps = []
    for t, line in stamps:
        m = _JM_STEP.match(line)
        if not m:
            continue
        verb, rest = m.groups()
        if verb == "build":
            kind = "build"
        elif rest.startswith("pytest"):
            kind = "py"
        else:
            kind = "c"
        steps.append((t, kind, rest))
    ends = [t for t, _, _ in steps[1:]] + [ended]
    timed = [
        (kind, name, end - t) for (t, kind, name), end in zip(steps, ends)
    ]
    c_start = next((t for t, k, _ in steps if k == "c"), None)
    py_start = next((t for t, k, _ in steps if k == "py"), None)
    return {
        "wall_s": round(ended - started, 3),
        "jm_build_s": round(sum(d for k, _, d in timed if k == "build"), 3),
        "c_phase_s": round(
            (py_start if py_start is not None else ended) - c_start, 3
        )
        if c_start is not None
        else 0.0,
        "py_phase_s": round(ended - py_start, 3)
        if py_start is not None
        else 0.0,
        "c_binaries_s": {
            name: round(d, 3) for k, name, d in timed if k == "c"
        },
        "py_files_s": {name: round(d, 3) for k, name, d in timed if k == "py"},
    }


def timing_path(name: str) -> str:
    """Where a run's per-pass timing record goes: beside its log and exit
    code, in the run root (``run_root``): ``build/bench-runs`` on a host,
    ``build-ci/bench-runs`` in ``make ci-run``."""
    return os.path.join(run_root(REPO), f"{name}-timing.json")


def write_timing(path: str, record: dict) -> None:
    """Write a JSON record, newline-terminated, creating its directory.

    The timing record is rewritten after every pass, so an interrupted run
    still leaves what it measured; bench-ab writes its run record here too.
    A bare file name (``JSON=run.json``) has no directory to make.
    """
    if os.path.dirname(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as fh:
        json.dump(record, fh, indent=1)
        fh.write("\n")


def build_worktrees(commit):
    """Build every flavour of ``commit`` in its own worktree, or none.

    Returns ``(wts, seconds)``: the worktree of each flavour in
    ``BUILD_ARGS``, and how long each build took. If any build stops the run
    with an exception (a failed ``make pyext``, a refused flavour, a Ctrl-C
    that lands between two builds), every worktree already built is removed
    before the exception goes on, so a refused run leaves no finished tree
    behind (#3709).

    What is NOT removed: the worktree of a build still running when an
    interrupt arrives. It is not in ``wts`` yet, and ``setup_worktree`` cleans
    up only when its ``make pyext`` exits non-zero, not when it is
    interrupted. That one worktree stays on disk; remove it with
    ``git worktree remove --force <path>``.

    Examples
    --------
    >>> callable(build_worktrees)
    True
    """
    wts, seconds = {}, {}
    try:
        for b in BUILD_ARGS:
            t0 = time.monotonic()
            wts[b] = setup_worktree(b, commit)
            seconds[b] = round(time.monotonic() - t0, 3)
    except BaseException:
        _remove_worktrees(wts)
        raise
    return wts, seconds


def _timed_make_bench(argv, wt, cpus, on_start=None):
    """Run ``argv``, a ``make bench`` line, in ``wt``.

    Returns (returncode, stderr, stamps).

    ``on_start(pid)``, when given, is called as soon as the child exists, so
    a caller that runs passes side by side can stop one by its pid: the
    child then leads its own session (``start_new_session``), so killing
    that group takes its ``make`` and every benchmark below it.

    stdout is read line by line as jm prints it, each line stamped with
    the moment it arrived, and the stamps are what `phase_times` reads.
    Nothing is wrapped: the process is the same ``make bench`` as before,
    only its stdout is read instead of discarded. stderr goes to a file,
    not a pipe, so reading stdout cannot deadlock against it.
    """
    stamps = []
    # BUILD_DIR on the command line, for the reason setup_worktree gives: the
    # make under ci-run inherits build-ci through MAKEFLAGS (#3709).
    argv = [*argv, f"BUILD_DIR={WORKTREE_BUILD_DIR}"]
    with tempfile.TemporaryFile("w+") as err:
        proc = subprocess.Popen(
            argv,
            cwd=wt,
            env=worktree_env(wt),
            text=True,
            stdout=subprocess.PIPE,
            stderr=err,
            start_new_session=on_start is not None,
            preexec_fn=(lambda: os.sched_setaffinity(0, cpus))
            if cpus
            else None,
        )
        if on_start is not None:
            on_start(proc.pid)
        for line in proc.stdout:
            stamps.append((time.monotonic(), line.rstrip("\n")))
        rc = proc.wait()
        err.seek(0)
        return rc, err.read(), stamps


def _published_dirs(root=PUBLISHED):
    """The published version directories, oldest first."""
    dirs = [
        d
        for d in glob.glob(os.path.join(root, "v*"))
        if _version_key(os.path.basename(d)) is not None
    ]
    return sorted(dirs, key=lambda d: _version_key(os.path.basename(d)))


def _precedes(version: str, ver: str) -> bool:
    """Whether published `version` is an earlier release than `ver`.

    A `ver` that is not X.Y.Z (a scratch set, `vgroups-record-scratch`) has no
    place in the release order, so every release precedes it; the newest
    release is then the previous set. Comparing the version key of such a
    name with a tuple would raise a TypeError, so the key is checked first.

    >>> _precedes("v0.89.0", "v0.100.0")
    True
    >>> _precedes("v0.100.0", "v0.89.0")
    False
    >>> _precedes("v0.89.0", "vgroups-record-scratch")
    True
    """
    key = _version_key(ver)
    return key is None or _version_key(version) < key


def previous_numbers(build, ver, root=PUBLISHED, renames=None):
    """The previous number of every row of one build (#3685).

    Returns ``(version, meta, {row id: seconds per unit})`` for the last
    published set that holds ``build``, whoever measured it; ``ver`` itself
    is skipped. The number is `seconds_per_unit`, the page's own quantity,
    and the row id is `canon`'d, so a renamed row finds its old number.
    ``meta`` is that set's ``doppler_meta``: a grouped set names each
    group's machine there, a single-box set names none. With no such set,
    the version is None and the values are empty.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> previous_numbers("portable", "v9.9.9", root=d)
    (None, {}, {})
    """
    for dirname in reversed(_published_dirs(root)):
        version = os.path.basename(dirname)
        if not _precedes(version, ver):
            continue
        main_path = os.path.join(dirname, f"{build}.json")
        if not os.path.exists(main_path):
            continue
        with open(main_path) as fh:
            meta = json.load(fh).get("doppler_meta") or {}
        values = {}
        for suite, path in (
            ("python", main_path),
            ("c", os.path.join(dirname, f"{build}-c.json")),
        ):
            if not os.path.exists(path):
                continue
            with open(path) as fh:
                doc = json.load(fh)
            values.update(rows_values(doc, suite, renames or {}, version))
        return version, meta, values
    return None, {}, {}


def rows_values(snap, suite, renames, release=None):
    """{row id: seconds per unit} of one snapshot's rows, renamed by
    ``renames``; a row with no usable number is left out. ``release`` is the
    release that published the snapshot, None for one just measured.

    >>> rows_values(
    ...     {"benchmarks": [{"name": "bench_a::t", "stats": {"mean": 2.0}}]},
    ...     "python",
    ...     {},
    ... )
    {'py:a::t': 2.0}
    """
    out = {}
    for b in snap.get("benchmarks", []):
        got = seconds_per_unit(suite, b)
        if got is not None:
            out[canon(row_id(suite, b), renames, release)] = got[0]
    return out


def slower(value: float, previous: float) -> bool:
    """Whether a row is more than ``GAP`` slower than its previous number:
    ``value > previous * (1 + GAP)``, strictly. The 5% is of the previous
    number, so the threshold is ``previous * 1.05``.

    >>> slower(1.06, 1.0), slower(1.05, 1.0), slower(1.04, 1.0)
    (True, False, False)
    """
    return value > previous * (1 + GAP)


def faster(value: float, previous: float) -> bool:
    """Whether a row is more than ``GAP`` faster than its previous number:
    ``value < previous * (1 - GAP)``, strictly. The 5% is of the previous
    number, so the threshold is ``previous * 0.95``; a row exactly at it is
    not faster.

    >>> faster(0.94, 1.0), faster(0.95, 1.0), faster(0.96, 1.0)
    (True, False, False)
    """
    return value < previous * (1 - GAP)


def moved(value: float, previous) -> bool:
    """Whether a row needs another pass (#3685, #3708): it is more than
    ``GAP`` slower or more than ``GAP`` faster than its previous number, or
    it has none. Two-sided, so a row far faster than its previous number is
    re-run too: a slow launch of it could otherwise be the one published.
    The kept value is still the fastest launch.

    >>> moved(1.06, 1.0), moved(1.04, 1.0), moved(0.94, 1.0), moved(0.96, 1.0)
    (True, False, True, False)
    >>> moved(1.0, None)
    True
    """
    return (
        previous is None or slower(value, previous) or faster(value, previous)
    )


def triggered_units(merged, previous, renames, c, py) -> set:
    """The units that own a row which ``moved``, from one build's merged
    passes so far; ``merged`` is ``{"python": snap, "c": snap}``.

    A row no unit owns is not re-runnable, so it triggers nothing.
    """
    units = set()
    for suite, snap in merged.items():
        for rid, value in rows_values(snap, suite, renames).items():
            if moved(value, previous.get(rid)):
                unit = bg.row_owner(rid, c, py)
                if unit:
                    units.add(unit)
    return units


def split_units(units, c, py):
    """(component names, Python file paths) of a unit set, each sorted.

    >>> split_units({"nco", "src/x/bench_y.py"}, {"nco"}, {"src/x/bench_y.py"})
    (['nco'], ['src/x/bench_y.py'])
    """
    return (
        sorted(u for u in units if u in c),
        sorted(u for u in units if u in py),
    )


def previous_group_of(meta, root=REPO):
    """{unit: [groups]} from the groups.toml a grouped previous set was
    measured under, read at that set's own commit: a rebalance may have moved
    a unit since, and today's file is not the record. {} for a single-box set.
    None when a grouped set's groups.toml cannot be read at its commit, or its
    groups do not carry one commit between them (a blank commit would make git
    read the index).

    >>> previous_group_of({})
    {}
    """
    if "groups" not in meta:
        return {}
    # The assembler keeps the set's commit at the top level and under each
    # group (bench_assemble.assemble, #3693), so the group's own commit is
    # read here. A blank commit would make `git show :path` read the index,
    # not a commit.
    commits = {g.get("commit") for g in meta["groups"].values()} - {None, ""}
    if len(commits) != 1:
        return None
    raw = _committed_at(root, commits.pop(), "benchmarks/groups.toml")
    if raw is None:
        return None
    return bg.membership(bg.tomllib.loads(raw))


def source_label(version, meta, group) -> str:
    """Which machine measured a previous number, for a regression line.

    A grouped set (its meta has ``groups``) names the machine of the group
    that owns the row; a single-box set names none, so the label says so
    with its version. A difference between machines reads as one, not as
    a regression.

    >>> source_label("v0.89.0", {}, None)
    'single-box set v0.89.0'
    >>> groups = {"groups": {"box-b": {"machine": "box-b"}}}
    >>> source_label("v0.90.0", groups, "box-b")
    'box-b (v0.90.0)'
    """
    if "groups" not in meta:
        return f"single-box set {version}"
    machine = (meta["groups"].get(group) or {}).get("machine")
    return f"{machine or 'unknown machine'} ({version})"


def bench_once(
    wt, cpus=None, tag=None, on_start=None, timing=None, group="", units=None
):
    """Run the suite once in the worktree; return (python_json, c_json).

    ``timing``, when a dict, is filled with `phase_times` for this pass,
    so a caller can record where the pass's time went (#3649).

    `cpus`, when given, is the affinity the MEASUREMENT runs under -- the
    fastest core class (`bench_report.fastest_cpus`). Only this call is
    pinned: the builds in `setup_worktree` keep every core, because a build is
    not being measured. The affinity is set in the child before exec, so
    `make`, pytest and every benchmark binary below it inherit it.

    A failed run stops the whole measurement, and its stderr is replayed
    first (#2062). That is where a benchmark says why it refused -- a
    jm_bench.h row it could not hold, a direct twin that differs from its
    push -- and `jm bench` fails the run on any binary that exits non-zero
    or writes no JSON (just-makeit#2189). Thrown away, a release run died
    on a bare CalledProcessError naming `make bench` and nothing else.

    ``units``, when given, is the set of units to re-run (#3685): component
    names and Python file paths. The pass then runs only those, as jm's own
    positional filters (`bench_select.jm_args`), with no GROUP= (a subset of
    a group fails its row count). Its snapshots are read the same way, and a
    subset with no unit the tree has is refused, never run as the whole suite.
    """
    # An untagged pass takes its snapshots by mtime: every one it writes is
    # newer than this, one second of slack for a filesystem with whole-second
    # mtimes. Only bench_ab's sequential path is untagged; every pass of
    # bench-interleaved is tagged, so it never relies on this.
    since = time.time() - 1.0
    # A tagged pass names its own snapshot (`jm bench --tag`), so passes that
    # share one worktree cannot find each other's files by mtime (#2771).
    # ROW= is cleared: bench-ab's own ROW reaches this make as a command-line
    # variable, and would route the worktree's `make bench` through
    # bench_select's row path, which refuses a binary that runs several rows.
    # GROUP is the one this run measures (`--group`), or empty for the whole
    # suite. bench-ab's GROUP is cleared by the default `group=""`, because
    # bench-ab never passes one through here. Every pass goes through here,
    # tagged or not.
    subset = None
    if units is not None:
        c_run, py_run = split_units(
            units, set(bg.c_units()), set(bg.python_units())
        )
        subset = jm_args(c_run, py_run)
        if not subset:
            raise SystemExit(
                "bench-interleaved: a re-run names no unit the tree has; "
                "refusing to run the whole suite in its place"
            )
    # A subset names its units, not its group: a GROUP run of a subset would
    # fail the group's row count (bench_select.rows_problem).
    argv = ["make", "bench", "GROUP=" if subset else f"GROUP={group}", "ROW="]
    if subset is not None:
        args = " ".join(subset + (["--tag", tag] if tag else []))
        argv.append(f"BENCH_ARGS={args}")
    elif tag is not None:
        args = " ".join(x for x in (bench_args_set(), f"--tag {tag}") if x)
        argv.append(f"BENCH_ARGS={args}")
    started = time.monotonic()
    rc, stderr, stamps = _timed_make_bench(argv, wt, cpus, on_start)
    ended = time.monotonic()
    if timing is not None:
        timing.update(phase_times(stamps, started, ended))
    if rc != 0:
        # jm reports a refusal on stdout, which the pass above read into
        # `stamps`; stderr alone left a failure with no reason in it (#3665).
        # The tail is what a failing run printed last, so that is what is
        # replayed.
        sys.stderr.write(stderr)
        sys.stderr.write("bench-interleaved: the last lines of its stdout:\n")
        for _, line in stamps[-60:]:
            sys.stderr.write(line + "\n")
        raise SystemExit(
            f"bench-interleaved: `make bench` failed in {wt} "
            f"(exit {rc}); its stderr and the tail of its stdout are above"
        )
    hist = os.path.join(wt, "benchmarks", "history")
    if subset is not None:
        # A re-run is a subset of the group's units; its own args say whether
        # it has a C side (a Python-only subset writes no C snapshot).
        python_only = is_python_only(subset)
    else:
        python_only = is_python_only(bench_args_set().split())
    if group and subset is None:
        # A group with no C components runs no C side: the group's Python
        # files alone, so no C snapshot is expected beside them.
        python_only = not bg.load()["group"][group].get("c")
    if tag is None:
        py, c = fresh_snapshots(hist, since, python_only=python_only)
    else:
        py, c = snapshots_for_tag(hist, tag, python_only=python_only)
    empty = {"benchmarks": []}
    return (
        json.load(open(py)) if py else empty,
        json.load(open(c)) if c else empty,
    )


def snapshots_for_tag(hist: str, tag: str, python_only: bool = False):
    """(python_path or None, c_path or None) of the pass tagged `tag`.

    jm writes a tagged pass to ``<tag>.json`` (Python) and ``<tag>-c.json``
    (C) under `hist`, so the pass is found by NAME: no mtime, so no other
    pass in the same worktree can be taken for it. A snapshot the tag names
    but that is missing is refused, never guessed at; a pass that wrote no
    C snapshot is refused unless `python_only`.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> _ = open(os.path.join(d, "pass00-c.json"), "w").close()
    >>> snapshots_for_tag(d, "pass00")[0] is None
    True
    """
    py = os.path.join(hist, f"{tag}.json")
    cj = os.path.join(hist, f"{tag}-c.json")
    py = py if os.path.exists(py) else None
    cj = cj if os.path.exists(cj) else None
    if py is None and cj is None:
        raise SystemExit(f"bench-interleaved: tag {tag} wrote no snapshot")
    if cj is None and not python_only:
        raise SystemExit(
            f"bench-interleaved: tag {tag} wrote no C snapshot under {hist}"
        )
    return py, cj


def fresh_snapshots(hist: str, since: float, python_only: bool = False):
    """(python_path or None, c_path or None) this pass wrote under `hist`.

    Only a snapshot newer than `since` counts. An older one is a previous
    pass's: counted again, it would shrink a row's band, and the pass would
    look measured when it was not (#2771). A pass with no new C snapshot is
    refused by name; a pass with no new Python one is a C-only run
    (``BENCH_ARGS=--c-only ...``, as make bench-ab passes), and gets None.
    A new Python snapshot is paired with its own C one, by tag.

    ``python_only`` is the one exception: ``jm bench --python-only``, or a
    file-only selection (``bench_select.is_python_only``), saves no C
    snapshot at all, so a Python snapshot alone is the whole pass and
    its C path is None. That is what lets one box take the Python side of
    a ``bench-ab`` run while another takes the C side. Without the flag, a
    Python snapshot with no C twin is still refused.
    """

    def new(paths):
        return [f for f in paths if os.path.getmtime(f) >= since]

    py = new(
        f for f in glob.glob(hist + "/*.json") if not f.endswith("-c.json")
    )
    if py:
        pj = max(py, key=os.path.getmtime)
        cj = pj[: -len(".json")] + "-c.json"
        if python_only:
            return pj, None
        if not os.path.exists(cj) or os.path.getmtime(cj) < since:
            raise SystemExit(
                f"bench-interleaved: {pj} has no C snapshot beside it"
            )
        return pj, cj
    c = new(glob.glob(hist + "/*-c.json"))
    if not c:
        raise SystemExit(
            f"bench-interleaved: `make bench` exited 0 but wrote no new "
            f"snapshot under {hist}; refusing to count an old one"
        )
    return None, max(c, key=os.path.getmtime)


def _merge_best(snaps):
    """Per benchmark across the passes, keep the entry with the lowest
    stats.mean (its MSa_s is already from that mean). Returns a snapshot.

    ``snaps[0]`` is the full first pass (#3685): its top-level fields
    (machine_info, datetime) describe the run, since a later pass may name
    only some rows. A row in a later pass only is still kept.

    >>> a = {
    ...     "machine_info": {"cpu": "x"},
    ...     "benchmarks": [{"name": "r", "stats": {"mean": 2.0}}],
    ... }
    >>> b = {
    ...     "machine_info": {"cpu": "y"},
    ...     "benchmarks": [{"name": "r", "stats": {"mean": 1.0}}],
    ... }
    >>> m = _merge_best([a, b])
    >>> m["machine_info"], m["benchmarks"][0]["stats"]["mean"]
    ({'cpu': 'x'}, 1.0)
    """
    best = {}
    for s in snaps:
        for b in s.get("benchmarks", []):
            key = b.get("fullname") or b["name"]
            m = b.get("stats", {}).get("mean")
            if not isinstance(m, (int, float)) or m <= 0:
                continue
            if key not in best or m < best[key]["stats"]["mean"]:
                best[key] = b
    merged = dict(snaps[0])  # machine_info, datetime, etc. from the full pass
    merged["benchmarks"] = list(best.values())
    return merged


def _provenance(commit: str, base: str) -> str:
    """Which commit is measured, and whether ``base`` has it (#1322).

    `doppler_meta.commit` is the provenance a reader checks out, and
    `make bench-commits-check` refuses one main cannot reach. Said before
    the measurement and again after it, because the usual way to
    miss it is to measure a local commit (section 2's gallery plots,
    committed but not landed) and find out at the publishing PR.
    """
    why = verdict(Path(REPO), commit, base)
    if why is None:
        return f"measuring doppler {commit}, which {base} has"
    return (
        f"!! measuring doppler {commit}, which is {why}.\n"
        "!! bench-commits-check will refuse this set. bench-restamp can\n"
        "!! fix it after the merge ONLY if this exact tree lands on main\n"
        "!! unchanged (a rebase-merge of it, never a squash). To measure\n"
        "!! what main has instead:\n"
        f"!!   git fetch origin && git checkout --detach {base}"
    )


def fragment_toolchain(info: dict, identities: dict) -> tuple:
    """The compiler and interpreter a group fragment names, or a refusal.

    ``info`` is ``build_info`` per build and ``identities`` is
    ``python_identity`` per build. The four files of one fragment share one
    toolchain, so a build that differs from the other is refused here, before
    any measuring, rather than written and refused later by the assembler.

    >>> fragment_toolchain(
    ...     {"portable": ("gcc 16.2.1", ""), "native": ("gcc 16.2.1", "")},
    ...     {
    ...         "portable": {"python_version": "3.13.13"},
    ...         "native": {"python_version": "3.13.13"},
    ...     },
    ... )
    ({'compiler': 'gcc 16.2.1', 'python': '3.13.13'}, None)
    """
    compilers = {info[b][0] for b in BUILD_ARGS}
    pys = {identities[b]["python_version"] for b in BUILD_ARGS}
    if len(compilers) > 1:
        return None, (
            "the portable and native builds used different compilers "
            f"({', '.join(sorted(compilers))}): a fragment names one compiler"
        )
    if len(pys) > 1:
        return None, (
            "the portable and native passes ran different interpreters "
            f"({', '.join(sorted(pys))}): a fragment names one interpreter"
        )
    first = next(iter(BUILD_ARGS))
    return {
        "compiler": info[first][0],
        "python": identities[first]["python_version"],
    }, None


def keep_pass_raw(wt: str, tag: str, dst: str) -> list:
    """Copy one tagged pass's raw snapshots out of a build worktree.

    A pass writes ``<tag>.json`` (Python) and ``<tag>-c.json`` (C) into the
    worktree's ``benchmarks/history``. The worktrees are removed at the end
    of the run, so each pass is copied out as it finishes, into ``dst``. A
    pass that wrote no C side has no ``-c`` file, and none is copied.

    >>> import tempfile
    >>> wt, dst = tempfile.mkdtemp(), tempfile.mkdtemp()
    >>> hist = os.path.join(wt, "benchmarks", "history")
    >>> os.makedirs(hist)
    >>> open(os.path.join(hist, "pass1.json"), "w").close()
    >>> keep_pass_raw(wt, "pass1", dst)
    ['pass1.json']
    """
    hist = os.path.join(wt, "benchmarks", "history")
    kept = []
    for name in (f"{tag}.json", f"{tag}-c.json"):
        src = os.path.join(hist, name)
        if os.path.exists(src):
            os.makedirs(dst, exist_ok=True)
            shutil.copy2(src, os.path.join(dst, name))
            kept.append(name)
    return kept


def raw_dir(ver: str, group: str) -> str:
    """Where one run keeps each pass's raw snapshots, by ``<build>`` below it.

    A grouped run's raw sits under its group, beside the group's fragment, so
    one group's run cannot clear or overwrite another group's raw under the
    same VERSION. An ungrouped run has no group directory, so its raw is a
    sibling of the version directory instead, and nothing reads it as one.

    >>> join = os.path.join
    >>> raw_dir("v1.2.3", "box-b").endswith(join("v1.2.3", "box-b", "raw"))
    True
    >>> raw_dir("v1.2.3", "").endswith(join("bench-runs", "v1.2.3-raw"))
    True
    """
    runs = run_root(REPO)
    if group:
        return os.path.join(runs, ver, group, "raw")
    return os.path.join(runs, f"{ver}-raw")


def clear_fragment(dst: str) -> None:
    """Remove the JSON files a previous run left in ``dst``, if any.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> open(os.path.join(d, "portable.json"), "w").close()
    >>> clear_fragment(d)
    >>> os.listdir(d)
    []
    """
    for old in glob.glob(os.path.join(dst, "*.json")):
        os.remove(old)


def write_fragment(
    dst: str, files: dict, group: str, commit: str, toolchain, rerun=None
) -> None:
    """Write one group's merged snapshots as a fragment's four files (#3668).

    ``files`` maps each file name (``portable.json`` ...) to its merged
    snapshot, whose ``doppler_meta`` is the ``collect_meta`` record. Each
    file gets the fragment keys from `bench_report.fragment_meta`: its group,
    its machine label (the group's own name, since a box measures one group),
    commit and toolchain, the keys the assembler reads. Then it goes through
    `publishable`, so ``machine_info.node`` -- the hostname -- never reaches a
    fragment. The assembler refuses a fragment that names no
    interpreter, so the toolchain is written whole. ``rerun``, when given,
    maps each file name to its re-run record (`rerun_record`), written as
    ``doppler_meta.rerun``.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> write_fragment(d, {}, "box-a", "abc", {"python": "3.13.13"})
    >>> sorted(os.listdir(d))
    []
    """
    os.makedirs(dst, exist_ok=True)
    for name, merged in files.items():
        out = dict(merged)
        out["doppler_meta"] = fragment_meta(
            merged.get("doppler_meta", {}), group, group, commit, toolchain
        )
        if rerun is not None:
            out["doppler_meta"]["rerun"] = rerun[name]
        with open(os.path.join(dst, name), "w") as fh:
            json.dump(publishable(out), fh, indent=1)
            fh.write("\n")


def rerun_record(snaps, suite, renames, cap, reference) -> dict:
    """A fragment file's re-run record (#3685): the rule it was measured
    under, and the number of passes each row that got more than one holds.

    >>> rerun_record(
    ...     [
    ...         {"benchmarks": [{"name": "a::t", "stats": {"mean": 1.0}}]},
    ...         {"benchmarks": [{"name": "a::t", "stats": {"mean": 1.0}}]},
    ...         {"benchmarks": []},
    ...     ],
    ...     "c",
    ...     {},
    ...     3,
    ...     "v0.89.0",
    ... )["passes"]
    {'c:a::t': 2}
    """
    counts: dict[str, int] = {}
    for snap in snaps:
        for rid in rows_values(snap, suite, renames):
            counts[rid] = counts.get(rid, 0) + 1
    return {
        "rule": {
            "cap": cap,
            "threshold": GAP,
            "one_sided": False,
            "reference": reference,
        },
        "passes": {r: n for r, n in sorted(counts.items()) if n > 1},
    }


def regression_candidates(merged, previous, renames, c, py) -> list:
    """Rows still more than ``GAP`` slower than their previous number, from
    one build's merged passes: ``(row id, now, previous, owning unit)``.

    >>> regression_candidates(
    ...     {"c": {"benchmarks": [{"name": "a::t", "stats": {"mean": 2.0}}]}},
    ...     {"c:a::t": 1.0},
    ...     {},
    ...     {"a"},
    ...     set(),
    ... )
    [('c:a::t', 2.0, 1.0, 'a')]
    """
    out = []
    for suite, snap in merged.items():
        for rid, value in rows_values(snap, suite, renames).items():
            old = previous.get(rid)
            if old is not None and slower(value, old):
                out.append((rid, value, old, bg.row_owner(rid, c, py)))
    return sorted(out)


def print_summary(
    timing, merged_of, prev, renames, c, py, prev_groups
) -> None:
    """The run's summary, printed at the end so it is in the log: how many
    units each pass re-ran, the run's wall time, and the regression
    candidates after the last pass. Each candidate names the machine that
    measured its previous number, read from the previous set's own
    groups.toml (`previous_group_of`). The candidates are written into the
    timing record too.
    """
    print("bench-interleaved: run summary")
    for t in timing["passes"]:
        ran = "all units" if t["units"] is None else f"{len(t['units'])} units"
        print(f"  pass {t['pass']} [{t['build']}]: {ran}")
    print(f"  run wall {timing['run_wall_s']:.0f} s")
    timing["candidates"] = {}
    for b in BUILD_ARGS:
        found = regression_candidates(merged_of(b), prev[b][2], renames, c, py)
        groups_of = prev_groups[b] or {}
        rows = []
        for rid, now, old, unit in found:
            group = (groups_of.get(unit) or [None])[0]
            src = source_label(prev[b][0], prev[b][1], group)
            rows.append(
                {
                    "row": rid,
                    "now_s": now,
                    "previous_s": old,
                    "unit": unit,
                    "previous_source": src,
                }
            )
        timing["candidates"][b] = rows
        print(
            f"  {b}: {len(rows)} rows more than {GAP:.0%} slower than "
            "their previous number:"
        )
        for row in rows:
            print(
                f"    {row['row']}  now {fmt_time(row['now_s'])}  previous "
                f"{fmt_time(row['previous_s'])}  [{row['previous_source']}]"
            )


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("version", nargs="?")
    # The cap on passes per build. Pass 1 is the whole group; later passes
    # re-run only what moved (#3685); a row that keeps moving runs every pass
    # up to this cap, which is what bounds the run.
    ap.add_argument("-k", "--passes", type=int, default=3)
    # The ref bench-commits-check holds a stamp to (BENCH_COMMIT_BASE).
    ap.add_argument("--base", default="origin/main")
    ap.add_argument(
        "--python-change",
        action="store_true",
        help=f"measure on an interpreter other than the last published "
        f"set's, on purpose ({PYTHON_CHANGE_ENV}=1 on make); recorded in "
        "doppler_meta.interpreter_changed",
    )
    ap.add_argument(
        "--preflight",
        action="store_true",
        help="only clear the bench outputs --base already has (make "
        "bench-preflight, run before checking out the next commit)",
    )
    ap.add_argument(
        "--group",
        default="",
        help="measure only this groups.toml group's rows and write a fragment "
        "under build/bench-runs/v<ver>/<group>/ (#3668), not a published set",
    )
    a = ap.parse_args()
    if a.preflight:
        return clear_published_copies(a.base)
    if not a.version:
        ap.error("a version is required unless --preflight is given")
    ver = "v" + a.version.lstrip("v")
    if a.group:
        # Refused here, before any build. bench_select.run would refuse an
        # empty group too, but only inside the first pass, after both builds.
        doc = bg.load()
        if a.group not in doc["group"]:
            groups = ", ".join(sorted(doc["group"])) or "(none; regenerate)"
            print(
                f"bench-interleaved: no group '{a.group}' in groups.toml. "
                f"Groups: {groups}"
            )
            return 2
        sel = selection(a.group, "", doc)
        if not (sel[0] or sel[1]):
            print(
                f"bench-interleaved: group '{a.group}' selects no rows; "
                "nothing to measure"
            )
            return 2

    # A release is measured over the WHOLE suite: refuse a filter before any
    # building, rather than publish a partial set as if it were complete.
    leaked = bench_args_set()
    if leaked:
        print(
            f"bench-interleaved: BENCH_ARGS={leaked} is set and every inner "
            "`make bench` would inherit it; a release is measured over the "
            "whole suite. Run it without BENCH_ARGS."
        )
        return 2

    # The last release's outputs, before this one writes its own beside
    # them: a copy main has goes, an unpublished one stops the run.
    # A fragment is not a published set: it writes under build/bench-runs/,
    # so the release's outputs are not its to clear.
    if not a.group and clear_published_copies(a.base) != 0:
        return 2

    # Refuse BEFORE the build and measurement, not after: a snapshot
    # taken in the wrong state publishes numbers no later release can be
    # compared against, and the page would not say so.
    problems = machine_not_ready() + bench_media.problems()
    if problems:
        print("bench-interleaved: this machine is not ready to measure:")
        for p in problems:
            print(f"  - {p}")
        return 2

    # Read once, before building: the worktrees are made from this HEAD,
    # so the stamp must name it even if HEAD moves during the run.
    commit = _run(
        ["git", "rev-parse", "--short", "HEAD"], REPO, capture_output=True
    ).stdout.strip()
    print(_provenance(commit, a.base), flush=True)

    # Read before any build, so a read that can refuse (a renames file, the
    # published sets, the Python units) stops the run before it has measured
    # anything (#3685).
    renames = read_renames(REPO)
    prev = {
        b: previous_numbers(b, ver, root=PUBLISHED, renames=renames)
        for b in BUILD_ARGS
    }
    prev_groups = {
        b: previous_group_of(prev[b][1], root=REPO) for b in BUILD_ARGS
    }
    c_set, py_set = set(bg.c_units()), set(bg.python_units())
    wts, builds_s = build_worktrees(commit)
    # The interpreter each pass will run: `make bench` in a worktree goes
    # through that build's own .venv, which `make pyext` just synced from
    # this commit's pins. Both are checked now, after the builds and before
    # any pass, so a different interpreter is refused before any pass runs.
    identities = {
        b: python_identity(os.path.join(wts[b], ".venv", "bin", "python"))
        for b in BUILD_ARGS
    }
    interpreter_changed, refusal = check_interpreters(
        identities, ver, a.python_change
    )
    if refusal:
        print(f"bench-interleaved: {refusal}")
        _remove_worktrees(wts)
        return 2
    info = {b: worktree_build_info(wts[b]) for b in BUILD_ARGS}
    refusal = compiler_refusal(info, build_dir=WORKTREE_BUILD_DIR)
    if refusal:
        print(f"bench-interleaved: {refusal}")
        _remove_worktrees(wts)
        return 2
    toolchain = None
    if a.group:
        # Checked before the measurement: a fragment names one compiler
        # and one interpreter for its four files, or it names neither.
        toolchain, refusal = fragment_toolchain(info, identities)
        if refusal:
            print(f"bench-interleaved: {refusal}")
            _remove_worktrees(wts)
            return 2
    # A fragment left by an earlier run is stale once this run commits to
    # measuring. It is cleared here, after the launch refusals and the checks
    # made after both builds, so a refused launch leaves the earlier fragment
    # in place. A run that then fails writes nothing, so the old files must
    # not stand in for it.
    if a.group:
        clear_fragment(fragment_dir(ver, a.group))
    # Each pass's raw snapshots are copied out as the pass finishes
    # (keep_pass_raw). A copy left by an earlier run of this group is stale, so
    # it is cleared here with the fragment. Only a missing directory is not an
    # error; a failed removal stops the run before any pass.
    raw_root = raw_dir(ver, a.group)
    if os.path.lexists(raw_root):
        shutil.rmtree(raw_root)
    samples = {b: {"py": [], "c": []} for b in BUILD_ARGS}
    cpus = fastest_cpus()
    print(
        f"measuring on cpus {cpus} (the fastest core class)"
        if cpus
        else "measuring unpinned (one core class, or no cpufreq to read)",
        flush=True,
    )
    order = list(BUILD_ARGS)
    # Where each pass's time went (#3649): the run log says only that a pass
    # ran. Rewritten after every pass, so a run stopped midway keeps them.
    timing = {
        "version": ver,
        "commit": commit,
        "pinned_cpus": cpus,
        "build_s": builds_s,
        "passes": [],
    }
    # Pass 1 is the whole group. Each later pass re-runs only the units that
    # own a row which moved past the threshold on the merged minimum so far,
    # per build, up to the cap (#3685). A pass with nothing to re-run ends it.
    wall0 = time.monotonic()

    def merged_of(b):
        return {
            "python": _merge_best(samples[b]["py"]),
            "c": _merge_best(samples[b]["c"]),
        }

    for i in range(a.passes):
        todo = {}
        if i > 0:
            for b in BUILD_ARGS:
                units = triggered_units(
                    merged_of(b), prev[b][2], renames, c_set, py_set
                )
                if units:
                    todo[b] = units
            if not todo:
                print(f"no row moved past {GAP:.0%}; stopping", flush=True)
                break
        for b in order if i % 2 == 0 else order[::-1]:
            if i > 0 and b not in todo:
                continue
            units = todo.get(b)
            label = "all units" if units is None else f"{len(units)} units"
            print(f"pass {i + 1}/{a.passes} [{b}] ({label}) ...", flush=True)
            t = {
                "pass": i + 1,
                "build": b,
                "units": None if units is None else sorted(units),
            }
            # Every pass is tagged, so each reads its own snapshot by name:
            # an untagged re-run would take an earlier pass's file (#3685).
            py, c = bench_once(
                wts[b],
                cpus,
                tag=f"pass{i + 1}",
                timing=t,
                group=a.group,
                units=units,
            )
            timing["passes"].append(t)
            write_timing(timing_path(ver), timing)
            # Copied before any worktree is removed: each pass's files exist
            # only in its worktree until this copy, and the worktrees are
            # removed at the end of the run, after every pass.
            keep_pass_raw(wts[b], f"pass{i + 1}", os.path.join(raw_root, b))
            samples[b]["py"].append(py)
            samples[b]["c"].append(c)
    timing["run_wall_s"] = round(time.monotonic() - wall0, 3)

    # Every C benchmark the tree has must be in each build's merged set. jm
    # now fails a run whose binary exits non-zero or writes no JSON
    # (just-makeit#2189), and bench_once stops on that; this is the backstop
    # for a set short of the tree any other way, which would otherwise
    # publish short without saying so.
    short = {
        b: missing_components(_merge_best(samples[b]["c"]), BENCH_SRC)
        for b in BUILD_ARGS
    }
    if a.group:
        # A group run measures its own components, so the shortfall it can
        # owe is the group's: the tree's other components are not its to hold.
        owned = set(bg.load()["group"][a.group].get("c", []))
        short = {b: [x for x in m if x in owned] for b, m in short.items()}
    short = {b: m for b, m in short.items() if m}
    if short:
        for b, m in short.items():
            print(
                f"bench-interleaved: refusing to publish -- the {b} passes "
                f"never recorded {len(m)} of the tree's C benchmarks: "
                f"{', '.join(m)}"
            )
        _remove_worktrees(wts)
        return 1

    dst = (
        fragment_dir(ver, a.group) if a.group else os.path.join(PUBLISHED, ver)
    )
    os.makedirs(dst, exist_ok=True)
    # The re-run record goes into every file this run writes: a group's
    # fragment and a whole-suite set alike (#3685).
    rerun = {}
    for b in BUILD_ARGS:
        for suite, key, name in (
            ("python", "py", f"{b}.json"),
            ("c", "c", f"{b}-c.json"),
        ):
            rerun[name] = rerun_record(
                samples[b][key], suite, renames, a.passes, prev[b][0]
            )
    written = {}
    for b in BUILD_ARGS:
        compiler, flags = info[b]
        for suite, name in (("py", f"{b}.json"), ("c", f"{b}-c.json")):
            merged = _merge_best(samples[b][suite])
            merged["doppler_meta"] = collect_meta(
                merged.get("machine_info", {}),
                compiler,
                flags,
                commit,
                merged.get("datetime", ""),
                pinned_cpus=cpus,
                interpreter_changed=interpreter_changed,
            )
            written[name] = merged
        verb = "measured" if a.group else "published"
        print(f"{verb} {ver}/{b}  [{compiler}; {flags}]")
    if a.group:
        write_fragment(dst, written, a.group, commit, toolchain, rerun=rerun)
        print(f"fragment {ver}/{a.group} -> {dst}")
    else:
        for name, merged in written.items():
            merged["doppler_meta"]["rerun"] = rerun[name]
            with open(os.path.join(dst, name), "w") as fh:
                json.dump(publishable(merged), fh, indent=1)
                fh.write("\n")

    print_summary(timing, merged_of, prev, renames, c_set, py_set, prev_groups)
    write_timing(timing_path(ver), timing)
    _remove_worktrees(wts)
    print(
        f"done — cap {a.passes}; {len(timing['passes'])} build passes ran "
        "(pass x build)"
    )
    print(_provenance(commit, a.base))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
