#!/usr/bin/env python3
"""Publish and render doppler's representative benchmark numbers.

Numbers are measured **by hand on a representative machine** and committed
under ``benchmarks/published/v<version>/`` — they are deliberately not pulled
from CI, whose shared runners are non-deterministic. Each release is measured
in two
builds so users can see the from-source upside:

* **portable** — the shipped baseline (``-march=x86-64-v2 -ffast-math``), i.e.
  what a PyPI wheel delivers;
* **native** — ``-DDOPPLER_NATIVE=ON`` (``-march=native``), peak on the exact
  CPU, what a from-source build gets.

Layout (committed)::

    benchmarks/published/v0.10.1/
        portable.json  portable-c.json     # pytest-benchmark + jm_bench
        native.json    native-c.json

Each snapshot carries an injected ``doppler_meta`` (when, commit, compiler +
flags, CPU state, library versions) so the page is self-describing and a
regression is diagnosable.

The page converts every release to one quantity, seconds per unit
(`seconds_per_unit`), and reads each row as a rate in its domain -- input
samples per second for a stream -- or as time per call (`rate_of`).

Workflow
--------
A release's numbers are published by the steps in docs/dev/release.md §2b,
their one home (`make bench-interleaved`, `make bench-labels-fix`, `make
bench-docs`). The entry points here are those targets' and:

    make bench-publish VERSION=X.Y.Z BUILD=portable   # stamp one build by hand
    make bench-report      # portable trend across releases, to stdout
"""

from __future__ import annotations

import argparse
import ast
import functools
import glob
import ipaddress
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

PUBLISHED = "benchmarks/published"
LOCAL = "benchmarks/history"
#: Where the C benchmarks live: each ``bench_<x>_core.c`` is component ``x``.
BENCH_SRC = "native/benchmarks"
BUILDS = ("portable", "native")
SUITES = ("python", "c")
SUITE_LABEL = {"c": "C (jm_bench)", "python": "Python (pytest-benchmark)"}
VER_RE = re.compile(r"^v(\d+)\.(\d+)\.(\d+)$")
# Flags worth quoting on the page (the ones that actually move benchmark
# numbers)
FLAG_RE = re.compile(
    r"-O\S+|-march=\S+|-mtune=\S+|-mprefer-vector-width=\S+"
    r"|-ffast-math|-funsafe-math\S*"
)


def _version_key(v: str):
    m = VER_RE.match(v)
    return tuple(int(x) for x in m.groups()) if m else None


def _display_name(suite: str, bench: dict) -> str:
    """Short, unique label. Python `name`s collide across modules, so derive a
    ``module::case`` label from ``fullname``; C names are already unique."""
    name = bench.get("name", "?")
    full = bench.get("fullname") or name
    if suite == "python" and "::" in full:
        mod = full.rsplit("::", 1)[0].rsplit("/", 1)[-1]
        mod = mod.removesuffix(".py").removeprefix("bench_")
        case = name.removeprefix("test_bench_").removeprefix("test_")
        return f"{mod}::{case}" if mod else case
    return name


def _parse(data, suite):
    """{fullname: {disp, msas}} for one snapshot's benchmarks: what
    `cmd_compare` reads. The page converts rows with `seconds_per_unit`.
    """
    out = {}
    for b in data.get("benchmarks", []):
        mean = b.get("stats", {}).get("mean")
        if not (isinstance(mean, (int, float)) and mean > 0):
            continue
        msas = b.get("extra_info", {}).get("MSa_s")
        out[b.get("fullname") or b["name"]] = {
            "disp": _display_name(suite, b),
            "msas": float(msas) if isinstance(msas, (int, float)) else None,
        }
    return out


def fmt_time(seconds: float) -> str:
    for scale, unit in ((1e-9, "ns"), (1e-6, "µs"), (1e-3, "ms"), (1.0, "s")):
        if seconds < scale * 1000:
            return f"{seconds / scale:.2f} {unit}"
    return f"{seconds:.2f} s"


def fmt_tput(msas: float) -> str:
    return f"{msas / 1000:.2f} GSa/s" if msas >= 1000 else f"{msas:.1f} MSa/s"


# ── loading ────────────────────────────────────────────────────────────────


def _load_build(version_dir, build):
    """One build of one release → {machine, doppler_build, suites} or None."""
    pj = os.path.join(version_dir, f"{build}.json")
    if not os.path.exists(pj):
        return None
    with open(pj) as fh:
        pdata = json.load(fh)
    suites = {"python": _parse(pdata, "python"), "c": {}}
    cj = os.path.join(version_dir, f"{build}-c.json")
    if os.path.exists(cj):
        with open(cj) as fh:
            suites["c"] = _parse(json.load(fh), "c")
    return {
        "machine": pdata.get("machine_info", {}),
        "meta": pdata.get("doppler_meta") or pdata.get("doppler_build", {}),
        "datetime": pdata.get("datetime", ""),
        "suites": suites,
    }


def load_published(root=PUBLISHED):
    """{version: {build: {...}}} for every committed release, sorted."""
    out = {}
    for d in sorted(glob.glob(os.path.join(root, "v*"))):
        version = os.path.basename(d)
        if _version_key(version) is None:
            continue
        builds = {b: _load_build(d, b) for b in BUILDS}
        builds = {b: v for b, v in builds.items() if v}
        if builds:
            out[version] = builds
    return dict(sorted(out.items(), key=lambda kv: _version_key(kv[0])))


# ── publish (stamp a release) ────────────────────────────────────────────────


def build_dir_name() -> str:
    """The build directory the make run builds into, as make names it.

    ``make ci-run`` passes ``BUILD_DIR=build-ci`` on the command line, and
    make hands that to every recipe's environment, so the compile database
    is under ``build-ci``. A host run has no ``BUILD_DIR`` and gets the
    Makefile's default, ``build``. One reader for both (#3709).

    Examples
    --------
    >>> build_dir_name() == (os.environ.get("BUILD_DIR") or "build")
    True
    """
    return os.environ.get("BUILD_DIR") or "build"


def run_root(repo=".", env=None) -> str:
    """Where a bench run's timing, raw and fragment files go.

    Every bench script takes its run root from here, and the Makefile hands
    the same value to them as ``DOPPLER_BENCH_RUN_DIR`` (``BENCH_RUN_DIR``, so
    the Python and the recipe write one place). Inside ``make ci-run`` it is
    ``build-ci/bench-runs``; unset, it is ``build/bench-runs``.

    Parameters
    ----------
    repo : str
        The directory a relative run root is taken under.
    env : str, optional
        The run-root value; read from ``DOPPLER_BENCH_RUN_DIR`` when None.

    Examples
    --------
    >>> import os
    >>> run_root("/w", "") == os.path.normpath(
    ...     os.path.join("/w", "build", "bench-runs")
    ... )
    True
    >>> run_root("/w", "build-ci/bench-runs") == os.path.normpath(
    ...     os.path.join("/w", "build-ci", "bench-runs")
    ... )
    True
    """
    rel = (
        env if env is not None else os.environ.get("DOPPLER_BENCH_RUN_DIR", "")
    )
    # normpath, once: a path written with "/" in the env (build-ci/bench-runs)
    # would otherwise come out mixed on Windows, and every caller joins under
    # this one (#3709).
    return os.path.normpath(
        os.path.join(repo, rel or os.path.join("build", "bench-runs"))
    )


def compiler_refusal(info: dict, build_dir=None) -> str | None:
    """The refusal for builds whose compiler was not recorded, or None.

    A build whose compile database is missing or empty yields ``("", "")``
    from ``build_info``. Writing that as the compiler is how a measurement
    reached the published set with no compiler on it (#3709), so every
    caller that records a compiler asks this first and refuses on the
    message it returns.

    Parameters
    ----------
    info : dict
        ``{build: (compiler, flags)}`` for every build the run records.
    build_dir : str, optional
        The directory the compile databases were read from, named in the
        refusal. ``build_dir_name()`` when None. The interleaver passes the
        worktree's ``build``, which is the one it reads (#3709).

    Returns
    -------
    str or None
        ``REFUSED: no compiler recorded for ...`` naming the builds, or None
        when every build has a compiler. The caller prefixes its own name.

    Examples
    --------
    >>> compiler_refusal({"portable": ("cc 1.0", "-O2")}) is None
    True
    >>> "native" in compiler_refusal({"native": ("", "")})
    True
    """
    empty = [b for b, (compiler, _) in info.items() if not compiler]
    if not empty:
        return None
    return (
        "REFUSED: no compiler recorded for "
        f"{', '.join(empty)}: compile_commands.json is missing or empty "
        f"under {build_dir or build_dir_name()}/. An empty compiler is "
        "refused, not "
        "recorded (#3709)."
    )


def build_info(tree=".", build_dir=None):
    """(compiler, flags) from ``<tree>/<build_dir>/compile_commands.json``.

    The database is read from the build directory the make run used, not
    from a hard-coded ``build`` or the working directory: in ``make ci-run``
    it is under ``build-ci``, and both lookups missed it, returned ``""`` for
    the compiler, and recorded that as the measurement's compiler (#3709).
    The caller refuses an empty compiler; this function does not decide that.

    Parameters
    ----------
    tree : str
        The source tree (a worktree, or the checkout).
    build_dir : str, optional
        The build directory name; ``build_dir_name()`` when None.

    Returns
    -------
    tuple of (str, str)
        ``(compiler, flags)``; ``("", "")`` when the database is missing,
        empty, or names no core source.

    Examples
    --------
    >>> import tempfile
    >>> build_info(tempfile.mkdtemp())
    ('', '')
    """
    db = os.path.join(
        tree, build_dir or build_dir_name(), "compile_commands.json"
    )
    if not os.path.exists(db):
        return "", ""
    with open(db) as fh:
        entries = json.load(fh)
    core = next(
        (
            e
            for e in entries
            if e["file"].endswith("_core.c") and "vendor" not in e["file"]
        ),
        entries[0] if entries else None,
    )
    if not core:
        return "", ""
    cmd = core.get("command") or " ".join(core.get("arguments", []))
    cc = cmd.split()[0]
    ver = subprocess.run([cc, "--version"], capture_output=True, text=True)
    compiler = (
        ver.stdout.splitlines()[0].strip() if ver.returncode == 0 else cc
    )
    flags = " ".join(dict.fromkeys(FLAG_RE.findall(cmd)))  # de-dup, keep order
    return compiler, flags


def _readfile(path):
    try:
        with open(path) as fh:
            return fh.read().strip()
    except OSError:
        return ""


#: ``machine_info`` keys a published snapshot leaves out (#3545). Both the
#: pytest-benchmark and the jm_bench.h writers record the measuring
#: machine's hostname as ``node``; the page needs the CPU, compiler, flags
#: and kernel, which the set keeps, and a hostname is a machine's name in a
#: public file.
UNPUBLISHED_MACHINE_KEYS = ("node",)
#: The last published set that still carries one. Sets are never edited
#: after they are published, so the ones up to this version keep theirs;
#: every later set is held to having none. The tracked-names gate exempts
#: the earlier sets by this same cutoff (:func:`keeps_node`, #3776).
LAST_SET_WITH_NODE = (0, 88, 0)


def publishable(snapshot: dict) -> dict:
    """``snapshot`` without the ``machine_info`` keys a published set
    leaves out; both publish paths write what this returns.

    >>> publishable({"machine_info": {"node": "box", "cpu": "x"}})
    {'machine_info': {'cpu': 'x'}}
    >>> publishable({"benchmarks": []})
    {'benchmarks': []}
    """
    mi = snapshot.get("machine_info")
    if isinstance(mi, dict):
        snapshot["machine_info"] = {
            k: v for k, v in mi.items() if k not in UNPUBLISHED_MACHINE_KEYS
        }
    return snapshot


#: `doppler_meta` keys a group's fragment adds to the published shape (#3668).
#: `group` names the rows, `machine` is the box's declared label, `commit`
#: and `toolchain` are what the assembler compares across groups.
FRAGMENT_META_KEYS = ("group", "machine", "commit", "toolchain")


#: Shortest name the derived set keeps. A ``Host`` alias such as ``dev`` or a
#: short tailnet node occurs in ordinary text, so a name this short cannot be
#: flagged by value without refusing words that are not machines.
MIN_NAME_LEN = 5

#: Public services an ssh config names as hosts. They are not this machine's
#: neighbours, so their names never enter the set.
PUBLIC_SSH_HOSTS = (
    "github.com",
    "gitlab.com",
    "bitbucket.org",
    "codeberg.org",
    "git.sr.ht",
    "ssh.dev.azure.com",
)


#: ``HostName`` values that name the machine itself, not a neighbour. Every
#: ssh config on every machine has them, so flagging them would flag every
#: file that says "localhost".
LOOPBACK_NAMES = ("localhost", "127.0.0.1", "::1")


def _is_address(value: str) -> bool:
    """Whether *value* is a loopback name or a raw IPv4/IPv6 literal.

    A literal names a route, not a machine, and one ssh config can give the
    same address to many aliases, so it identifies nothing a file could name.

    >>> _is_address("10.0.0.9"), _is_address("::1"), _is_address("box-7")
    (True, True, False)
    """
    if value.lower() in LOOPBACK_NAMES:
        return True
    try:
        ipaddress.ip_address(value)
    except ValueError:
        return False
    return True


def _ssh_config_names(path) -> set[str]:
    """The ``Host`` aliases and ``HostName`` values in one ssh config file.

    Wildcard patterns (``*``, ``?``, ``!``) name no machine, and a public
    forge is not a neighbour; both are dropped. A ``HostName`` that is a
    loopback name or an IP literal is dropped too (see :func:`_is_address`):
    it is an address, not a machine name. An absent or unreadable file
    contributes nothing, silently: the set is derived, not required.
    """
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return set()
    out: set[str] = set()
    for raw in text.splitlines():
        parts = raw.split("#", 1)[0].split()
        if len(parts) < 2:
            continue
        key = parts[0].lower()
        if key == "host":
            out.update(parts[1:])
        elif key == "hostname":
            out.update(v for v in parts[1:] if not _is_address(v))
    keep = set()
    for v in out:
        if any(c in v for c in "*?!"):
            continue
        if v.lower() in PUBLIC_SSH_HOSTS:
            continue
        keep.add(v)
    return keep


def _tailscale_names(cmd: str = "tailscale") -> set[str]:
    """This node's and its peers' short tailnet names, if tailscale answers.

    *cmd* is the tailscale command, injected so a test can name a binary that
    does not exist and the source is then absent on any platform, without a
    fake executable on PATH (which Windows cannot run).

    A missing binary, a stopped daemon, or output that is not JSON all mean
    the same thing here: the source contributes nothing.
    """
    import json
    import subprocess

    try:
        run = subprocess.run(
            [cmd, "status", "--json"],
            capture_output=True,
            text=True,
            timeout=5,
            check=False,
        )
        doc = json.loads(run.stdout) if run.returncode == 0 else {}
    except (OSError, subprocess.SubprocessError, ValueError):
        return set()
    out: set[str] = set()
    nodes = [doc.get("Self") or {}, *((doc.get("Peer") or {}).values())]
    for node in nodes:
        if not isinstance(node, dict):
            continue
        host = node.get("HostName")
        if isinstance(host, str) and host:
            out.add(host)
        dns = node.get("DNSName")
        if isinstance(dns, str) and dns:
            out.add(dns.rstrip(".").split(".", 1)[0])
    return out


def tracked_components(repo) -> set[str]:
    """Every path component of a file tracked in *repo*, lower-cased.

    ``git ls-files`` names what the repository itself uses as a directory or
    file name: ``example-projects/uno-q/main.c`` contributes
    ``example-projects``, ``uno-q`` and ``main.c``. Empty when git cannot
    answer, so a failure keeps every candidate name rather than dropping one.

    >>> isinstance(tracked_components("/nonexistent"), set)
    True
    """
    try:
        run = subprocess.run(
            ["git", "-C", str(repo), "ls-files", "-z"],
            capture_output=True,
            text=True,
            timeout=30,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return set()
    if run.returncode != 0:
        return set()
    out: set[str] = set()
    for path in run.stdout.split("\0"):
        out.update(part.lower() for part in path.split("/") if part)
    return out


def machine_names(
    home=None, repo=None, tailscale_cmd="tailscale"
) -> frozenset:
    """Every name this machine knows for itself and its neighbours.

    The set is derived at run time and never written to the repo, because a
    list of machine names committed here would be the leak it guards
    against. It is the union of three optional sources:

    * ``socket.gethostname()``, this machine's own name;
    * the ``Host`` aliases and ``HostName`` values in ``~/.ssh/config``, minus
      wildcards and public forges (:data:`PUBLIC_SSH_HOSTS`);
    * the node names of ``tailscale status --json``, when tailscale answers.

    Every source is optional. Names are lower-cased and kept only when they
    are at least :data:`MIN_NAME_LEN` characters, so an alias like ``dev``
    cannot flag ordinary words. ``home`` exists so a test can point the
    ssh config at a temporary HOME.

    A candidate that equals a path component of a file tracked in *repo*
    (default: the repository this module lives in) is dropped. The repository
    already publishes that name as a directory or file name, so it is public
    and is not what the gate protects. The product-name case is the reason:
    an ssh alias that is also the example project's name would flag every
    file that names the example. The rule has a consequence, stated plainly:
    a machine named after something the tree contains is not caught.

    In CI the set is the runner's own name and nothing else, so a check
    built on it passes there. That is the intent: CI cannot know the names a
    developer's machine knows, and the local run is the one that matters.

    >>> isinstance(machine_names(home="/nonexistent"), frozenset)
    True
    """
    import socket

    # A platform can have no home to find: on Windows Path.home() needs
    # USERPROFILE, and a stripped environment has neither that nor HOME. An
    # undeterminable home is an absent ssh config, not a crash: the own-host
    # leg and tailscale still run, so the gate keeps working there.
    try:
        base = Path(home) if home is not None else Path.home()
    except RuntimeError:
        base = None
    root = (
        Path(repo) if repo is not None else Path(__file__).resolve().parents[1]
    )
    raw: set[str] = {socket.gethostname()}
    if base is not None:
        raw |= _ssh_config_names(base / ".ssh" / "config")
    raw |= _tailscale_names(tailscale_cmd)
    public = tracked_components(root)
    return frozenset(
        n.lower()
        for n in raw
        if len(n) >= MIN_NAME_LEN and n.lower() not in public
    )


@functools.lru_cache(maxsize=16)
def _name_alternation(lowered: frozenset) -> re.Pattern:
    """One compiled pattern that finds every name of a names set in a text.

    The alternation is built and compiled once per set, not once per name
    per file. Each name is wrapped in the whole-name lookarounds, and the
    whole thing is a zero-width lookahead, so ``finditer`` reports every
    start position, including overlapping names: ``a.b`` and ``b`` both
    occur in ``a.b``, and a consuming match would report only the first.
    Longer names come first, so the longest alternative wins at a position.

    >>> _name_alternation(frozenset({"box-7"})).search("x box-7 y") is not None
    True
    """
    alt = "|".join(
        re.escape(n) for n in sorted(lowered, key=len, reverse=True)
    )
    return re.compile(rf"(?=(?<![a-z0-9])({alt})(?![a-z0-9]))")


def name_hits(text: str, names) -> list[str]:
    """The names in *names* that occur in *text* as WHOLE names.

    Matching is case-insensitive and whole-name: a letter or digit on either
    side means the name is only part of a longer word, so ``box-7`` does not
    match ``box-70`` or ``mybox-7``. Anything else is a boundary, a dot and a
    hyphen included: ``box-7.local`` and ``box-7-two`` both name ``box-7``.
    A hyphen must not hide a name: a second system on a machine may be
    called the machine's name plus a suffix.

    >>> name_hits("Linux Box-7 6.18 x86_64", {"box-7"})
    ['box-7']
    >>> name_hits("box-70 and mybox-7", {"box-7"})
    []
    >>> name_hits("measured on box-7-two", {"box-7"})
    ['box-7']
    """
    if not names:
        return []
    pattern = _name_alternation(frozenset(n.lower() for n in names))
    seen = {m.group(1) for m in pattern.finditer(text.lower())}
    return sorted(n for n in names if n.lower() in seen)


def hostname_problems(doc, hostname=None, path="$") -> list:
    """Paths in ``doc`` that name a machine this checkout knows, at any depth.

    ``hostname`` is the set :func:`machine_names` returns, or one name as a
    string, or None to derive the set now. A key ``UNPUBLISHED_MACHINE_KEYS``
    names is a hostname wherever it sits, and so is a string that holds one
    of the names as a whole name (see :func:`name_hits`): a ``uname -a`` line
    or a path holds it inside a longer value. The value test catches a
    hostname stored under a key nobody named, which is how one reached a
    public file before (#3545). The value and key tests do not depend on how
    the name was learned, so a name that came from the ssh config is refused
    in the same way as the machine's own.

    The report prints the first characters of a matched name, never the
    name, so the output of a failing check does not itself leak the set.

    >>> hostname_problems({"a": [{"x": "box-7"}]}, hostname={"box-7"})
    ["$.a[0].x: names a machine this checkout knows (begins 'box')"]
    >>> hostname_problems({"u": "Linux box-7 6.18 x86_64"}, hostname={"box-7"})
    ["$.u: names a machine this checkout knows (begins 'box')"]
    >>> hostname_problems({"machine_info": {"node": "h"}}, hostname={"zz"})
    ['$.machine_info.node: key "node" records a hostname']
    >>> hostname_problems({"group": "box-a", "commit": "8a72c5f92"}, {"box-7"})
    []
    """
    if hostname is None:
        names = machine_names()
    elif isinstance(hostname, str):
        names = frozenset([hostname])
    else:
        names = frozenset(hostname)
    names = frozenset(n.lower() for n in names if len(n) >= 3)
    return _walk(doc, names, path)


def _walk(doc, names, path) -> list:
    out = []
    if isinstance(doc, dict):
        for k, v in doc.items():
            where = f"{path}.{k}"
            if k in UNPUBLISHED_MACHINE_KEYS or k == "hostname":
                out.append(f'{where}: key "{k}" records a hostname')
            out.extend(_walk(v, names, where))
    elif isinstance(doc, list):
        for i, v in enumerate(doc):
            out.extend(_walk(v, names, f"{path}[{i}]"))
    elif isinstance(doc, str):
        for hit in name_hits(doc, names):
            out.append(
                f"{path}: names a machine this checkout knows "
                f"(begins {hit[:3]!r})"
            )
    return out


def fragment_meta(
    meta: dict, group: str, machine: str, commit: str, toolchain: dict
) -> dict:
    """``meta`` (a ``collect_meta`` record) with the fragment keys set.

    The toolchain is the record the assembler compares across groups; a
    difference in it is refused unless `benchmarks/machines.toml` declares
    it (#3668). A key the record already holds is replaced, not doubled.

    >>> m = fragment_meta(
    ...     {"commit": "8a72c5f92"},
    ...     "box-a",
    ...     "box-a",
    ...     "8a72c5f92",
    ...     {"compiler": "gcc 16.2.1"},
    ... )
    >>> sorted(m)
    ['commit', 'group', 'machine', 'toolchain']
    >>> m["toolchain"]["compiler"]
    'gcc 16.2.1'
    """
    out = dict(meta)
    out.update(
        {
            "group": group,
            "machine": machine,
            "commit": commit,
            "toolchain": dict(toolchain),
        }
    )
    return out


def set_version(name: str) -> tuple | None:
    """A published set's directory name as ``(major, minor, patch)``, or
    None when it is not ``vX.Y.Z``.

    >>> set_version("v0.88.0"), set_version("v0.89.0rc1")
    ((0, 88, 0), None)
    """
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", name)
    return tuple(int(x) for x in m.groups()) if m else None


def keeps_node(path: str) -> bool:
    """Whether a tracked file is a snapshot of a published set that keeps the
    ``node`` it was published with: a ``.json`` directly in
    ``benchmarks/published/vX.Y.Z/`` with the version at most
    ``LAST_SET_WITH_NODE``. The tracked-names gate exempts these by this
    rule rather than by listing them (#3776); every later set is held to
    having no node by :func:`published_machine_problems`.

    >>> keeps_node("benchmarks/published/v0.88.0/native.json")
    True
    >>> keeps_node("benchmarks/published/v0.89.0/native.json")
    False
    >>> keeps_node("benchmarks/published/v0.88.0/notes.md")
    False
    >>> keeps_node("benchmarks/published/v0.88.0/sub/native.json")
    False
    """
    parts = path.split("/")
    if len(parts) != 4 or "/".join(parts[:2]) != PUBLISHED:
        return False
    ver = set_version(parts[2])
    return (
        ver is not None
        and ver <= LAST_SET_WITH_NODE
        and parts[3].endswith(".json")
    )


def published_machine_problems(root: str = ".") -> list:
    """Every published set after ``LAST_SET_WITH_NODE`` whose snapshot
    still records a key ``UNPUBLISHED_MACHINE_KEYS`` names (#3545).

    >>> import tempfile, pathlib as pl
    >>> r = pl.Path(tempfile.mkdtemp())
    >>> for v, mi in (("v0.88.0", {"node": "a"}), ("v0.89.0", {})):
    ...     d = r / PUBLISHED / v
    ...     d.mkdir(parents=True)
    ...     snap = json.dumps({"machine_info": mi})
    ...     _ = (d / "native.json").write_text(snap)
    >>> published_machine_problems(str(r))
    []
    >>> _ = (r / PUBLISHED / "v0.89.0" / "native.json").write_text(
    ...     json.dumps({"machine_info": {"node": "a"}})
    ... )
    >>> [p.split(": ", 1)[1] for p in published_machine_problems(str(r))]
    ['machine_info records node, which a published set leaves out']
    >>> (r / PUBLISHED / "v0.89.0rc1").mkdir()
    >>> [p.split(": ", 1)[1] for p in published_machine_problems(str(r))]
    ... # doctest: +NORMALIZE_WHITESPACE
    ['machine_info records node, which a published set leaves out',
     'not a vX.Y.Z set, so it cannot be held to the hostname rule']
    """
    bad = []
    for d in sorted(Path(root, PUBLISHED).glob("v*")):
        ver = set_version(d.name)
        if ver is None:
            # A set the ratchet cannot place is refused, not skipped: a
            # skip would let ``v0.89.0rc1`` carry a hostname unseen.
            bad.append(
                f"{d.relative_to(root)}: not a vX.Y.Z set, so it cannot "
                "be held to the hostname rule"
            )
            continue
        if ver <= LAST_SET_WITH_NODE:
            continue
        for f in sorted(d.glob("*.json")):
            mi = json.loads(f.read_text(encoding="utf-8")).get("machine_info")
            for k in UNPUBLISHED_MACHINE_KEYS:
                if isinstance(mi, dict) and k in mi:
                    bad.append(
                        f"{f.relative_to(root)}: machine_info records {k}, "
                        "which a published set leaves out"
                    )
    return bad


PROFILE_PATH = "/sys/firmware/acpi/platform_profile"


def platform_profile(path=None, environ=None):
    """The ACPI platform profile this run is measured under, or None.

    The one reader for both the gate (`machine_not_ready`) and the record
    (`collect_meta`), so the two cannot disagree. A profile file that exists
    is read; a file that cannot be read gives ``""``, which the gate refuses.
    A container cannot see ``/sys/firmware``, so the host sends what it read
    as ``BENCH_PLATFORM_PROFILE`` (``make ci-bench-*``), and ``absent`` when
    it has no file. ``absent``, and no value at all, both mean the machine has
    no profile knob, and come back as None (#3709).

    Parameters
    ----------
    path : str, optional
        The profile file; ``PROFILE_PATH`` when None.
    environ : mapping, optional
        The environment to read ``BENCH_PLATFORM_PROFILE`` from; ``os.environ``
        when None.

    Examples
    --------
    >>> import os, tempfile
    >>> d = tempfile.mkdtemp()
    >>> f = os.path.join(d, "profile")
    >>> _ = open(f, "w", encoding="utf-8").write("performance\\n")
    >>> platform_profile(f, environ={})
    'performance'
    >>> gone = os.path.join(d, "no-file")
    >>> platform_profile(gone, environ={"BENCH_PLATFORM_PROFILE": "powersave"})
    'powersave'
    >>> platform_profile(gone, environ={"BENCH_PLATFORM_PROFILE": "absent"})
    >>> platform_profile(gone, environ={}) is None
    True
    """
    path = PROFILE_PATH if path is None else path
    env = os.environ if environ is None else environ
    if os.path.exists(path):
        return _readfile(path)
    value = env.get("BENCH_PLATFORM_PROFILE")
    return None if value in (None, "absent") else value


def cmake_cache_value(build_dir, key):
    """The value of ``key`` in ``<build_dir>/CMakeCache.txt``, or None.

    CMake writes a cache entry as ``KEY:TYPE=VALUE``. This is the one reader:
    the interleaver reads a worktree's build with it, and `build_variant` reads
    a build's flavour with it, so they cannot disagree on what the cache says.

    Examples
    --------
    >>> import os, tempfile
    >>> d = tempfile.mkdtemp()
    >>> cache = os.path.join(d, "CMakeCache.txt")
    >>> with open(cache, "w", encoding="utf-8") as fh:
    ...     _ = fh.write("DOPPLER_NATIVE:BOOL=ON\\n")
    >>> cmake_cache_value(d, "DOPPLER_NATIVE")
    'ON'
    >>> cmake_cache_value(d, "DOPPLER_MISSING") is None
    True
    >>> cmake_cache_value(os.path.join(d, "absent"), "DOPPLER_NATIVE") is None
    True
    """
    try:
        with open(
            os.path.join(build_dir, "CMakeCache.txt"), encoding="utf-8"
        ) as fh:
            for line in fh:
                name, _, rest = line.partition(":")
                if name == key and "=" in rest:
                    return rest.partition("=")[2].strip()
    except OSError:
        return None
    return None


def collect_meta(
    machine,
    compiler,
    flags,
    commit,
    measured_at,
    pinned_cpus=None,
    interpreter_changed=None,
):
    """Reproducibility metadata for a published snapshot — what you want when a
    regression appears: when it ran, which commit, the compiler + flags, the
    CPU's *state* (governor/boost decide whether numbers are even repeatable),
    and the library versions that move DSP numbers (NumPy; glibc, whose libmvec
    owns vectorised sincos/exp)."""
    import platform

    cpu = machine.get("cpu")
    cpu = cpu.get("brand_raw") if isinstance(cpu, dict) else cpu
    try:
        import numpy

        numpy_v = numpy.__version__
    except Exception:
        numpy_v = ""
    cv = subprocess.run(["cmake", "--version"], capture_output=True, text=True)
    cmake_v = cv.stdout.split()[2] if cv.returncode == 0 else ""
    boost = _readfile("/sys/devices/system/cpu/cpufreq/boost")
    return {
        "measured_at": measured_at,
        "commit": commit,
        "compiler": compiler,
        "flags": flags,
        "cpu": cpu,
        "cores": os.cpu_count(),
        "cpu_governor": _readfile(
            "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"
        )
        or None,
        "cpu_boost": {"1": "on", "0": "off"}.get(boost),
        # The ACPI platform profile sets the package power limit; it is NOT the
        # governor. v0.56.0's first measurement ran at governor `performance`
        # under profile `balanced`, and nothing here recorded it.
        "platform_profile": platform_profile() or None,
        # The affinity the MEASUREMENT ran under, when it was narrowed: a
        # published number is not comparable without knowing which core class
        # produced it. None means unpinned (see `fastest_cpus`).
        "pinned_cpus": pinned_cpus,
        "kernel": machine.get("release") or platform.release(),
        "python": machine.get("python_version") or platform.python_version(),
        "numpy": numpy_v,
        "glibc": " ".join(platform.libc_ver()).strip(),
        "cmake": cmake_v,
        # Set when this release was deliberately measured on another
        # interpreter than the last published set (BENCH_PYTHON_CHANGE=1):
        # {"from": {...}, "to": {...}, "since": "v0.88.0"}, the two
        # interpreters as machine_info names them. None otherwise, and
        # absent from sets published before this key existed.
        "interpreter_changed": interpreter_changed,
    }


#: The make spelling of the override: `make bench-interleaved VERSION=X
#: BENCH_PYTHON_CHANGE=1`, or the same on `make bench-publish`.
PYTHON_CHANGE_ENV = "BENCH_PYTHON_CHANGE"


def python_identity(python: str) -> dict:
    """The interpreter at ``python``, as machine_info names it.

    pytest-benchmark writes ``platform.python_version()`` and
    ``platform.python_compiler()`` into every snapshot's machine_info, so
    asking the interpreter directly gives the same two strings with no
    second source of them. ``python_compiler`` carries a trailing space
    (``'Clang 22.1.3 '``); it is compared exactly, as recorded.

    >>> import sys
    >>> identity = python_identity(sys.executable)
    >>> identity["python_version"] == __import__("platform").python_version()
    True
    """
    r = subprocess.run(
        [
            python,
            "-c",
            "import json, platform; print(json.dumps({"
            "'python_version': platform.python_version(),"
            "'python_compiler': platform.python_compiler()}))",
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    return json.loads(r.stdout)


def last_published_interpreter(exclude: str, root: str = PUBLISHED):
    """The interpreter the newest published set was measured with.

    ``exclude`` is the version being measured or published, so a set's own
    earlier copy is not its own baseline. The newest other version wins,
    whatever its number relative to ``exclude``: the question is what the
    page's most recent numbers came from. Returns None when there is no
    other set, or none of its snapshots records an interpreter -- the first
    set ever has nothing to change from.

    >>> last_published_interpreter("v9.9.9", root="/nonexistent") is None
    True
    """
    if not os.path.isdir(root):
        return None
    versions = [
        v
        for v in os.listdir(root)
        if v != exclude and _version_key(v) is not None
    ]
    if not versions:
        return None
    newest = max(versions, key=_version_key)
    for name in ("native.json", "portable.json"):
        path = os.path.join(root, newest, name)
        if not os.path.exists(path):
            continue
        with open(path) as fh:
            machine = json.load(fh).get("machine_info", {})
        found = {
            "python_version": machine.get("python_version"),
            "python_compiler": machine.get("python_compiler"),
        }
        if any(found.values()):
            return {**found, "since": newest}
    return None


def check_interpreters(
    identities: dict, version: str, override: bool, root=None
):
    """Decide whether every build may be measured as ``version``.

    ``identities`` maps each build (``portable``, ``native``) to the
    interpreter its own ``.venv`` runs, so each build is checked against the
    last published set, and a refusal names the build. The builds must also
    agree with each other: a set whose two halves were made on different
    interpreters is not one comparison, and it refuses even under the
    override. Returns ``(interpreter_changed, refusal)`` as
    :func:`check_interpreter` does.

    >>> same = {"python_version": "3.13.13", "python_compiler": "Clang 22"}
    >>> check_interpreters(
    ...     {"portable": same, "native": same},
    ...     "v1.0.0",
    ...     False,
    ...     root="/nonexistent",
    ... )
    (None, None)
    """
    change = None
    for build, identity in identities.items():
        record, refusal = check_interpreter(identity, version, override, root)
        if refusal:
            return None, f"the {build} build's .venv: {refusal}"
        change = change or record
    seen = {
        build: f"{i['python_version']} ({i['python_compiler']})"
        for build, i in identities.items()
    }
    if len(set(seen.values())) > 1:
        pairs = "; ".join(f"{b} is {v}" for b, v in seen.items())
        return None, (
            f"the builds were made with different interpreters ({pairs}), "
            "so they are not one comparison and the set refuses; both builds "
            "must use one interpreter."
        )
    return change, None


def check_interpreter(current: dict, version: str, override: bool, root=None):
    """Decide whether ``current`` may be measured or stamped as ``version``.

    The one gate both release call sites use: bench_interleaved.py before
    its passes, and bench_report.py's publish before it stamps a set. A set
    measured on one interpreter and compared with numbers from another is
    not a comparison, so a difference refuses -- unless ``override`` says
    the change is intended, and then it is recorded in doppler_meta.

    Returns ``(interpreter_changed, refusal)``: the record to write (None
    when nothing changed or there is nothing to change from) and the one
    sentence that refuses (None when it may proceed).

    >>> same = {"python_version": "3.13.13", "python_compiler": "Clang 22"}
    >>> check_interpreter(same, "v1.0.0", False, root="/nonexistent")
    (None, None)
    """
    last = last_published_interpreter(version, root or PUBLISHED)
    if last is None:
        return None, None
    before = (last["python_version"], last["python_compiler"])
    after = (current["python_version"], current["python_compiler"])
    if before == after:
        return None, None
    since = last.pop("since")
    change = {"from": last, "to": dict(current), "since": since}
    if override:
        return change, None
    return None, (
        f"{version} would be measured on Python {after[0]} ({after[1]}) "
        f"but {since} was measured on Python {before[0]} ({before[1]}), so "
        "its numbers are not comparable; to publish the interpreter change "
        f"on purpose, run again with {PYTHON_CHANGE_ENV}=1."
    )


def _cpu_ranges(cpus):
    """`[0, 1, 2, 3, 10, 11]` -> `"0-3,10-11"`, the spelling taskset takes.

    Examples
    --------
    >>> _cpu_ranges([0, 1, 2, 3, 10, 11, 12, 13])
    '0-3,10-13'
    >>> _cpu_ranges([5])
    '5'
    """
    out, run = [], []
    for n in [*sorted(cpus), None]:
        if run and n is not None and n == run[-1] + 1:
            run.append(n)
            continue
        if run:
            out.append(str(run[0]) if len(run) == 1 else f"{run[0]}-{run[-1]}")
        run = [n]
    return ",".join(out)


def machine_not_ready(
    cpu_sysfs="/sys/devices/system/cpu",
    profile_path=PROFILE_PATH,
    loadavg_path="/proc/loadavg",
    max_load=1.0,
):
    r"""Why this machine must not measure a release, or [] if it may.

    A published number is only comparable if it was measured in the same
    peak, quiet state every release. Three things decide that, and a snapshot
    that recorded only the first was taken with the other two wrong (v0.56.0,
    first attempt): every core's governor `performance`; the ACPI platform
    profile `performance` where the machine has one (it sets the package
    power limit a sustained run is held to, independently of the governor);
    and nothing else running -- a 1-minute load average under ``max_load``
    (a docker stream stack had been up for nine days).

    Parameters
    ----------
    cpu_sysfs, profile_path, loadavg_path : str
        Where to read them; the defaults are the live machine.
    max_load : float
        The 1-minute load average above which the machine is not quiet.

    Returns
    -------
    list of str
        One line per problem, each naming the fix.

    Examples
    --------
    >>> import os, tempfile
    >>> d = tempfile.mkdtemp()
    >>> for c in ("cpu0", "cpu1"):
    ...     os.makedirs(f"{d}/{c}/cpufreq")
    ...     gov = f"{d}/{c}/cpufreq/scaling_governor"
    ...     _ = open(gov, "w").write("performance\n")
    >>> _ = open(f"{d}/profile", "w").write("balanced\n")
    >>> _ = open(f"{d}/loadavg", "w").write("0.20 0.30 0.40 1/500 1\n")
    >>> machine_not_ready(d, f"{d}/profile", f"{d}/loadavg")
    ['platform profile is balanced: powerprofilesctl set performance']
    """
    problems = []
    govs = {
        _readfile(g)
        for g in glob.glob(
            os.path.join(cpu_sysfs, "cpu[0-9]*/cpufreq/scaling_governor")
        )
    }
    if govs and govs != {"performance"}:
        problems.append(
            f"governor is {'/'.join(sorted(govs))}: "
            "sudo cpupower frequency-set -g performance"
        )
    # The same reader the record uses (platform_profile). A profile that reads
    # empty is a refusal: the machine cannot say what it is set to (#3709).
    profile = platform_profile(profile_path)
    if profile == "":
        problems.append(
            "platform profile reads empty: the machine cannot say what it is "
            "set to"
        )
    elif profile not in (None, "performance"):
        problems.append(
            f"platform profile is {profile}: powerprofilesctl set performance"
        )
    load = _readfile(loadavg_path).split()
    if load and float(load[0]) >= max_load:
        problems.append(
            f"1-minute load is {load[0]} (>= {max_load}): stop what is "
            "running (docker ps) and wait for the machine to settle"
        )
    return problems


# How many times with-deadline.sh runs a pull that fails for any reason
# other than its deadline expiring (rc 124). A deadline expiry is not retried:
# the wrapper stops, because a killed package manager keeps its lock. Both
# facts are stated in the refusal, so the message matches what ran.
PULL_TRIES = 2


def bench_ready(
    uv_bin,
    uv_version,
    image,
    pull_deadline=1200,
    *,
    which=shutil.which,
    run=subprocess.run,
    out=print,
):
    r"""Prove the uv a benchmark run will run, and the bench image, and say so.

    This is the one check ``make bench-ready`` runs. A bench target puts the
    pinned uv's directory first on PATH for the whole run (the ``export PATH``
    on the measuring targets in the Makefile), so every ``uv`` a recipe runs,
    and every nested ``make``, ``uv run`` and child process, resolves the
    same file. The check proves that: the uv ``which`` finds on PATH is
    ``uv_bin``, and ``uv_bin`` reports the pin. Both must hold, because a uv
    at the pin that is not the one PATH resolves is not the one measured.

    The image is pulled by digest under ``scripts/with-deadline.sh``, the
    wrapper every network pull here uses. A pull that succeeds has the
    digest's bytes locally; that is the image proof, because a digest cannot
    name other bytes.

    Each check prints one line: ``ok`` when it passes, or ``REFUSED`` with
    what was found and what is wanted, so the reader sees which check failed
    and why, without a traceback.

    Parameters
    ----------
    uv_bin : str
        The absolute path of the uv the bench environment puts first:
        ``BENCH_UV_BIN/uv``.
    uv_version : str
        The pin: ``pyproject.toml``'s ``[tool.uv] required-version``. Empty
        is refused, because an empty pin would accept any uv that fails to
        report a version.
    image : str
        The bench image reference, ``CI_IMAGE_2610`` from
        ``.github/ci-images.env``. Empty when that pin is missing.
    pull_deadline : int, optional
        Seconds one pull attempt may take before ``with-deadline.sh`` ends
        it.
    which, run, out
        The PATH lookup, the subprocess runner and the printer. The tests
        inject stubs for all three; the make target uses the defaults.

    Returns
    -------
    list of str
        One ``REFUSED`` entry per failed check. An empty list means the box
        may run a benchmark.

    Examples
    --------
    A uv at the pin that PATH resolves, but no pinned image: the uv line
    passes, the image line refuses, and nothing is pulled.

    >>> def run(cmd, **kw):
    ...     if cmd[-1] == "--version":
    ...         return subprocess.CompletedProcess(cmd, 0, "uv 9.9.9\n", "")
    ...     raise AssertionError("nothing else may run without a pin")
    >>> problems = bench_ready(  # doctest: +ELLIPSIS
    ...     "/no/uv", "9.9.9", "", run=run, which=lambda n: "/no/uv", out=print
    ... )
    bench-ready: ok uv 9.9.9 at /no/uv, the uv PATH resolves to
    bench-ready: REFUSED image: found no pin, wanted CI_IMAGE_2610 ...
    >>> problems  # doctest: +ELLIPSIS
    ['REFUSED image: found no pin, wanted CI_IMAGE_2610 ...']
    """
    problems = []
    if not uv_version:
        problems.append(
            "REFUSED uv: found no pin version, wanted the one in "
            "pyproject.toml's [tool.uv] required-version"
        )
    resolved = which("uv")
    on_path = resolved is not None and os.path.realpath(
        resolved
    ) == os.path.realpath(uv_bin)
    if not on_path:
        problems.append(
            f"REFUSED uv: found {resolved or 'none'} on PATH, wanted {uv_bin}"
        )
    try:
        got = run(
            [uv_bin, "--version"],
            capture_output=True,
            text=True,
            check=True,
            timeout=30,
        ).stdout.split()[1]
    except (
        OSError,
        subprocess.CalledProcessError,
        subprocess.TimeoutExpired,
        IndexError,
    ):
        got = ""
    if uv_version and got == uv_version:
        if on_path:
            out(
                f"bench-ready: ok uv {got} at {uv_bin}, the uv PATH "
                "resolves to"
            )
    else:
        problems.append(
            f"REFUSED uv: found {got or 'none'} at {uv_bin}, "
            f"wanted {uv_version or 'a pin'}"
        )
    if not image:
        problems.append(
            "REFUSED image: found no pin, wanted CI_IMAGE_2610 in "
            ".github/ci-images.env"
        )
    elif which("docker") is None:
        problems.append(
            "REFUSED docker: found none on PATH, wanted docker to pull "
            f"{image}"
        )
    else:
        wrapper = Path(__file__).resolve().parent / "with-deadline.sh"
        pulled = run(
            [
                "sh",
                str(wrapper),
                str(pull_deadline),
                str(PULL_TRIES),
                "docker",
                "pull",
                image,
            ]
        )
        if pulled.returncode == 0:
            out(f"bench-ready: ok image {image}")
        elif pulled.returncode == 124:
            problems.append(
                f"REFUSED image: pull of {image} exceeded the "
                f"{pull_deadline}s deadline; with-deadline.sh does not "
                "retry a deadline expiry"
            )
        else:
            problems.append(
                f"REFUSED image: pull of {image} failed (rc "
                f"{pulled.returncode}); retried up to {PULL_TRIES} attempts"
            )
    for line in problems:
        out(f"bench-ready: {line}")
    return problems


def fastest_cpus(sysfs="/sys/devices/system/cpu"):
    """Logical CPUs of the fastest core class; None if there is only one.

    A heterogeneous CPU schedules a benchmark onto whichever core is free, and
    the classes are not close: on the Ryzen AI 9 465 the published numbers come
    from (4 Zen 5 at 5.09 GHz, 6 Zen 5c at 3.35 GHz) the same binary measured
    3.5 us/call pinned to a Zen 5 core and 5.6 us/call pinned to a Zen 5c one.
    Unpinned, a benchmark is therefore BIMODAL, and min-of-K only usually finds
    the fast mode: across 465 benchmarks a handful lose the coin toss K times
    running and publish a 1.6x "regression" with no source change behind it
    (measured on the v0.53.0 snapshot -- `awgn` read slower native than
    portable, and re-ran identical in both builds).

    The class is read from ``cpuinfo_max_freq``, which the kernel reports per
    logical CPU and which does not move with load or governor. Some kernels
    report one ceiling for both classes, though: Debian's 6.12 gives every CPU
    of the same Ryzen AI 9 465 4310000 kHz (#2987), which pinned nothing and
    left that box's benchmarks bimodal. Then the class comes from
    ``amd_pstate_prefcore_ranking``, which still separates them (Zen 5 at
    196-208, Zen 5c at 129). Ranks differ a few percent WITHIN a class (each
    core's boost is binned), so a class is the run of ranks each within
    `RANK_CLASS_RATIO` of the one above it, and the fast class is the top run,
    not just the single best-ranked core.

    Returns None when neither file splits the CPUs, or none report one, so a
    uniform machine and a container without cpufreq are both left alone.

    Parameters
    ----------
    sysfs : str
        Root of the per-CPU sysfs tree; a parameter so the test can point it
        at a fake one.

    Returns
    -------
    list[int] | None
        Sorted logical CPU numbers of the fastest class, or None.

    Examples
    --------
    >>> import os, tempfile
    >>> root = tempfile.mkdtemp()
    >>> for n, khz in enumerate([5090000, 3350000, 5090000]):
    ...     d = os.path.join(root, f"cpu{n}", "cpufreq")
    ...     os.makedirs(d)
    ...     _ = open(os.path.join(d, "cpuinfo_max_freq"), "w").write(str(khz))
    >>> fastest_cpus(root)
    [0, 2]
    >>> os.remove(os.path.join(root, "cpu1", "cpufreq", "cpuinfo_max_freq"))
    >>> fastest_cpus(root) is None  # one class left: nothing to choose
    True

    One ceiling everywhere, but ranks split into two classes (#2987):

    >>> root = tempfile.mkdtemp()
    >>> for n, rank in enumerate([202, 208, 129, 196, 129]):
    ...     d = os.path.join(root, f"cpu{n}", "cpufreq")
    ...     os.makedirs(d)
    ...     _ = open(os.path.join(d, "cpuinfo_max_freq"), "w").write("4310000")
    ...     f = os.path.join(d, "amd_pstate_prefcore_ranking")
    ...     _ = open(f, "w").write(str(rank))
    >>> fastest_cpus(root)
    [0, 1, 3]
    """
    classes = cpu_classes(sysfs)
    return classes[0] if len(classes) >= 2 else None


def cpu_classes(sysfs="/sys/devices/system/cpu") -> list:
    """Every core class of the machine, fastest first: ``[[cpu, ...], ...]``.

    The split `fastest_cpus` takes, for all of its classes rather than the
    top one: a ceiling per CPU first (classes are the distinct ceilings,
    highest first), else the prefcore ranking, cut wherever two adjacent
    ranks fall below `RANK_CLASS_RATIO`. A machine that splits nowhere is one
    class of every CPU that reads, and a machine that reads nothing has no
    classes. `fastest_cpus` is the first class when there are two or more.

    >>> import os, tempfile
    >>> root = tempfile.mkdtemp()
    >>> for n, rank in enumerate([202, 208, 129, 196, 129]):
    ...     d = os.path.join(root, f"cpu{n}", "cpufreq")
    ...     os.makedirs(d)
    ...     _ = open(os.path.join(d, "cpuinfo_max_freq"), "w").write("4310000")
    ...     f = os.path.join(d, "amd_pstate_prefcore_ranking")
    ...     _ = open(f, "w").write(str(rank))
    >>> cpu_classes(root)
    [[0, 1, 3], [2, 4]]
    >>> root = tempfile.mkdtemp()
    >>> for n in range(3):
    ...     d = os.path.join(root, f"cpu{n}", "cpufreq")
    ...     os.makedirs(d)
    ...     _ = open(os.path.join(d, "cpuinfo_max_freq"), "w").write("4310000")
    >>> cpu_classes(root)  # uniform: one class of all of them
    [[0, 1, 2]]
    """
    ceilings = _per_cpu(sysfs, "cpuinfo_max_freq")
    if len(set(ceilings.values())) >= 2:
        groups: dict = {}
        for n, khz in ceilings.items():
            groups.setdefault(khz, []).append(n)
        return [sorted(groups[khz]) for khz in sorted(groups, reverse=True)]
    ranks = _per_cpu(sysfs, "amd_pstate_prefcore_ranking")
    if not ranks:
        return [sorted(ceilings)] if ceilings else []
    levels = sorted(set(ranks.values()), reverse=True)
    cuts = [[levels[0]]]
    for above, below in zip(levels, levels[1:]):
        if below < RANK_CLASS_RATIO * above:
            cuts.append([below])
        else:
            cuts[-1].append(below)
    return [sorted(n for n, r in ranks.items() if r in lv) for lv in cuts]


#: Two adjacent prefcore ranks are one core class when the lower is at least
#: this fraction of the higher. Measured on the Ryzen AI 9 465 (#2987): the
#: binning inside the Zen 5 class spans 196-208 (each step 0.97), while the
#: step down to Zen 5c is 196 -> 129 (0.66).
RANK_CLASS_RATIO = 0.9


def _per_cpu(sysfs, name):
    """``{cpu: int}`` from each ``cpu<N>/cpufreq/<name>`` that reads as one."""
    values = {}
    for path in glob.glob(os.path.join(sysfs, "cpu[0-9]*")):
        text = _readfile(os.path.join(path, "cpufreq", name))
        if text and text.isdigit():
            values[int(os.path.basename(path)[3:])] = int(text)
    return values


def _git_short_sha():
    r = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], capture_output=True, text=True
    )
    return r.stdout.strip() if r.returncode == 0 else ""


def missing_components(c_report: dict, bench_dir: str = BENCH_SRC) -> list:
    """The tree's C benchmarks a C snapshot did not record, sorted.

    The full set is derived, never written down: every
    ``native/benchmarks/**/bench_<x>_core.c`` is component ``x`` (recursive:
    jm's mirrored layout files each under ``native/benchmarks/<x>/``, and a
    flat glob there saw five of a hundred and passed), and jm names
    each row it records ``x::<entry>``. (v0.65.0's published C snapshot held
    every one of them, so nothing in the tree is legitimately absent.) A
    snapshot short of that set came from a filtered or broken run -- ``make
    bench BENCH_ARGS="..."`` filters the C side, and a benchmark that
    crashed records nothing -- and publishing it would ship a release's
    numbers with components silently gone.

    >>> import os, tempfile
    >>> d = tempfile.mkdtemp()
    >>> open(os.path.join(d, "bench_fir_core.c"), "w").close()
    >>> os.mkdir(os.path.join(d, "rs"))
    >>> open(os.path.join(d, "rs", "bench_rs_core.c"), "w").close()
    >>> missing_components({"benchmarks": [{"name": "fir::step"}]}, d)
    ['rs']
    >>> rows = [{"name": "fir::step"}, {"name": "rs::decode"}]
    >>> missing_components({"benchmarks": rows}, d)
    []
    """
    want = {
        os.path.basename(p)[len("bench_") : -len("_core.c")]
        for p in glob.glob(
            os.path.join(bench_dir, "**", "bench_*_core.c"), recursive=True
        )
    }
    have = {b["name"].split("::")[0] for b in c_report.get("benchmarks", [])}
    return sorted(want - have)


def cmd_publish(version, build, python_change=False) -> int:
    """Stamp this machine's ``make bench`` output into published/v<ver>/.

    Refuses, publishing nothing, unless the run is whole: the newest snapshot
    must have its C half, and that half must hold every component the tree
    benchmarks (see :func:`missing_components`).
    """
    if build not in BUILDS:
        print(f"--build must be one of {BUILDS}")
        return 1
    ver = f"v{version.lstrip('v')}"
    py = sorted(
        (
            f
            for f in glob.glob(os.path.join(LOCAL, "*.json"))
            if not f.endswith("-c.json")
        ),
        key=os.path.getmtime,
    )
    if not py:
        print(f"No local snapshot in {LOCAL}/ — run `make bench` first.")
        return 1
    latest = py[-1]
    tag = os.path.basename(latest)[: -len(".json")]
    c_src = os.path.join(LOCAL, f"{tag}-c.json")
    if not os.path.exists(c_src):
        print(
            f"refusing to publish: snapshot {tag} has no C half"
            f" ({tag}-c.json). A Python-only run (--python-only,"
            " `make bench-save`) is half a release; run a full `make bench`."
        )
        return 1
    with open(c_src) as fh:
        missing = missing_components(json.load(fh))
    if missing:
        print(
            f"refusing to publish: {tag}-c.json is missing {len(missing)} of"
            f" the tree's C benchmarks: {', '.join(missing)}. A `make bench"
            ' BENCH_ARGS="..."` run, or a benchmark that failed, records only'
            " part of the set; publish a full `make bench`."
        )
        return 1
    compiler, flags = build_info()
    refusal = compiler_refusal({build: (compiler, flags)})
    if refusal:
        print(f"publish: {refusal}")
        return 1
    # The interpreter the snapshot itself recorded, checked against the last
    # published set before anything is written (#3648): a set measured
    # another way cannot be stamped.
    with open(latest) as fh:
        recorded = json.load(fh).get("machine_info", {})
    change, refusal = check_interpreter(
        {
            "python_version": recorded.get("python_version"),
            "python_compiler": recorded.get("python_compiler"),
        },
        ver,
        python_change,
    )
    if refusal:
        print(f"refusing to publish: {refusal}")
        return 1
    dst = os.path.join(PUBLISHED, ver)
    os.makedirs(dst, exist_ok=True)
    for src_name, out_name in (
        (f"{tag}.json", f"{build}.json"),
        (f"{tag}-c.json", f"{build}-c.json"),
    ):
        src = os.path.join(LOCAL, src_name)
        if not os.path.exists(src):
            continue
        with open(src) as fh:
            data = json.load(fh)
        data["doppler_meta"] = collect_meta(
            data.get("machine_info", {}),
            compiler,
            flags,
            _git_short_sha(),
            data.get("datetime", ""),
            interpreter_changed=change,
        )
        with open(os.path.join(dst, out_name), "w") as fh:
            json.dump(publishable(data), fh, indent=1)
            fh.write("\n")
    print(f"published {ver}/{build}  [{compiler}; {flags}]")
    return 0


# ── render the page ──────────────────────────────────────────────────────────


# ── the benchmarks page (#2372) ──────────────────────────────────────────────
#
# The page is generated from the committed snapshots alone: one row per
# benchmark that the NEWEST release still measures (a retired row is dropped),
# with its value in every release converted to ONE quantity -- seconds per
# unit -- so a trend is continuous across the releases that recorded it
# differently. docs/javascripts/benchmarks.js draws the cards, the family
# tables and the charts from the JSON this embeds; everything a reader needs
# without JavaScript (the headline numbers, the definitions) is plain
# markdown. `--check` re-renders and compares, so the page cannot drift from
# the data or from the label table.

#: The global the page's data lands in, which benchmarks.js reads. The data
#: is a script that ASSIGNS it, never an inert ``<script type=...
#: id=...>`` block found by id: the site's instant navigation re-creates
#: each inline script in a page it swaps in with its text alone, so an
#: attribute does not survive a click from another page (#2391).
PAGE_DATA = "dpBenchData"

#: Plain name, unit and one-sentence definition per row: the label table.
LABELS = "benchmarks/labels.toml"
#: Live rows that have no label yet. A RATCHET: it only shrinks.
LABELS_EXEMPT = "benchmarks/.labels-exempt"
#: C units for releases that never recorded one (#2314); it only empties.
LEGACY_UNITS = "benchmarks/legacy-units.toml"
#: Row families renamed between releases (#2900): the one declaration the
#: page, the label gate and `make bench-ab` all read a row's ID through.
RENAMES = "benchmarks/renames.toml"
#: The jm manifest: which module each object belongs to.
MANIFEST = "just-makeit.toml"

# The coverage gate's plausibility ceiling, in MSa/s: one definition of
# "too fast to be a real kernel" for both. A sibling module; this file may
# be loaded by path, not run.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from _gitbase import (  # noqa: E402
    BaseUnreadableError,
    added_since_base,
    in_git_repo,
    resolve_base,
    show_at,
)
from check_bench_coverage import CEILING_MSA_S  # noqa: E402

#: The families the page groups rows into, in tab order.
FAMILIES = (
    ("spectral", "Spectra & measurement"),
    ("filter", "Filters & rate change"),
    ("track", "Tracking & sync"),
    ("acq", "Acquisition & DSSS"),
    ("wfm", "Waveforms & coding"),
    ("data", "Conversion, buffers & streams"),
)

#: Every jm module's family. A module missing here fails the label gate, so
#: a new module is filed the day it lands. Objects reach a module through
#: the manifest's `[module.*].objects`, not through a second list here.
MODULE_FAMILY = {
    "spectral": "spectral",
    # The matrix DFT: a direct evaluation of FFT-adjacent bins, read with the
    # spectral rows it is compared against.
    "dft": "spectral",
    # The Correlator (#2752 step 4): its component's rows were spectral's
    # before the class left that module, and they stay on that tab.
    "correlation": "spectral",
    "measure": "spectral",
    "analyzer": "spectral",
    "ber": "spectral",
    "snr": "spectral",
    "filter": "filter",
    "resample": "filter",
    "ddc": "filter",
    "delay": "filter",
    "interp": "filter",
    "agc": "filter",
    "track": "track",
    "detection": "track",
    "acquire": "acq",
    "dsss": "acq",
    # The feedforward estimators: the phase estimator's rows were dsss's
    # before it left that module, and they stay on that tab; the timing
    # estimate is the acquisition half of symbol timing.
    "estimation": "acq",
    "wfm": "wfm",
    "wfm_compose": "wfm",
    "wfm_plan": "wfm",
    "wfm_sink": "wfm",
    "source": "wfm",
    "coding": "wfm",
    "ccsds": "wfm",
    "mpsk": "wfm",
    "ofdm": "wfm",
    "wlan": "wfm",
    "cellular": "wfm",
    "impairment": "wfm",
    "cvt": "data",
    "accumulator": "data",
    "arith": "data",
    "buffer": "data",
    "stream": "data",
    "wfm_reader": "data",
    "wfm_writer": "data",
    "telemetry": "data",
    "interrupt": "data",
    "sample_clock": "data",
    "util": "data",
}

#: C bench components that are neither a manifest object nor a module name:
#: c_deps and helpers benchmarked on their own. Exact names only -- a
#: substring rule filed `loop_filter` under filters and `carrier_acq` under
#: whatever matched first.
COMPONENT_MODULE = {
    "ccsds_tm": "ccsds",
    "ccsds_tc": "ccsds",
    "conv": "coding",
    # The worker pool the threaded objects run on: plumbing, as buffers are.
    "dp_parallel": "buffer",
    # A running program's state for a screen: observability, as telemetry is.
    "dp_live": "telemetry",
    "console": "telemetry",
    # Its rows are the matrix DFT's dot-rows kernel.
    "dp_simd": "dft",
    "resamp": "resample",
    "rs": "coding",
    "bch": "coding",
    "timing": "sample_clock",
    # Deleted with the old pool; its rows remain in the published runs.
    "async_dsss_pool": "dsss",
}

#: How many INPUT SAMPLES one recorded unit consumes (#2372): the page
#: reads every stream row in samples per second, because a real-time chain
#: has to eat its input faster than the sample rate brings it. An FFT bin is
#: one input sample (an n-point transform eats n); an input pair is two. A
#: frame consumes its `nfft`, read from the row's name.
UNIT_SAMPLES = {
    "sample": 1,
    "in_sample": 1,
    "bin": 1,
    "elem": 1,
    "in_pair": 2,
}
#: Units whose input is not samples read in their own rate.
UNIT_DOMAIN = {
    "symbol": "sym",
    "sym": "sym",
    "bit": "bit",
    "codeword": "codeword",
    "chip": "chip",
    "event": "event",
    "eval": "eval",
    "tap": "tap",
    "boundary": "boundary",
    "record": "record",
}
#: Units that are setup, not a stream: read as time per call.
CONTROL_UNITS = ("create", "arm")
#: Every unit word the page knows how to read; a recorded unit outside
#: it fails the label gate. `call` and `frame` are read by rule, not table.
KNOWN_UNITS = {
    *UNIT_SAMPLES,
    *UNIT_DOMAIN,
    *CONTROL_UNITS,
    "call",
    "frame",
}
#: Operation names that are setup, control or per-call bookkeeping -- they
#: leave the throughput view whatever unit they recorded as `call`.
CONTROL_OP = re.compile(
    r"(^|[^a-z])(create|destroy|reset|retune|configure|reseed|set_|"
    r"get_state|set_state|state_bytes|dump|get$|get\[|value|baseline|init|"
    r"open|close|alloc|clear|plan)",
    re.I,
)
#: A stream verb, for a row whose unit nothing records yet.
STREAM_OP = re.compile(
    r"steps?|execute|generate|push|accumulate|decimate|interp|filter|"
    r"convert|madd|add2d|search|process|run|demod|despread|rotate|prod|"
    r"fold|correlate|mix|write|read|analy[sz]e|encode|decode|map|find",
    re.I,
)


def rate_of(rid: str, unit, label=None):
    """``(count, domain, inferred)`` for one row.

    ``count`` units of ``domain`` per recorded unit: ``(1, "Sa", False)``
    for a sample row, ``(2040, "bit", False)`` for an RS codeword read in
    coded bits. ``domain`` None is setup, control or a read-out, which reads
    as time per call, and ``count`` is then how many recorded units one call
    is (a read-out of 4,096 bins recorded per bin is 4,096).

    A label's ``samples`` or ``domain``/``count`` decides; else the recorded
    unit; else the operation's name. A count read from the NAME -- a
    frame's ``nfft``, a Python call's ``64k``, a one-sample ``step`` -- is
    ``inferred``, because nothing the snapshot records states it.

    >>> rate_of("c:fft::execute_cf32[n=4096]", "bin")
    (1, 'Sa', False)
    >>> rate_of("c:psd::fft[nfft=256]", "frame")
    (256, 'Sa', True)
    >>> rs = {"domain": "bit", "count": 2040}
    >>> rate_of("c:rs::decode[e=8]", "codeword", rs)
    (2040, 'bit', False)
    >>> rate_of("c:acc_f32::get", "call")
    (1, None, False)
    >>> rate_of("c:psd::power_onesided[nfft=1024]", "call")
    (1, None, False)
    >>> rate_of("c:acc_trace::value", "bin", {"domain": "call", "count": 4096})
    (4096, None, False)
    >>> rate_of("c:acc_f32::step", None)
    (1, 'Sa', True)
    >>> rate_of("py:i16_to_f32::test_bench_steps_64k", "call")
    (65536, 'Sa', True)
    """
    label = label or {}
    if label.get("domain") == "call":
        return int(label.get("count", 1)), None, False
    if "samples" in label:
        return int(label["samples"]), "Sa", False
    if label.get("domain"):
        return int(label.get("count", 1)), label["domain"], False
    op = rid.split("::", 1)[1] if "::" in rid else rid
    if unit in UNIT_SAMPLES:
        return UNIT_SAMPLES[unit], "Sa", False
    if unit in UNIT_DOMAIN:
        return 1, UNIT_DOMAIN[unit], False
    if unit in CONTROL_UNITS or CONTROL_OP.search(op):
        return 1, None, False
    # Past here the count comes from the row's name, never from the
    # snapshot, so every result says so.
    if unit == "frame":
        nfft = re.search(r"nfft\s*=\s*(\d+)", op)
        return (
            (int(nfft.group(1)), "Sa", True) if nfft else (1, "frame", False)
        )
    blk = re.search(r"(\d+)k(?![a-z])", op, re.I)
    if rid.startswith("py:") and blk and STREAM_OP.search(op):
        return int(blk.group(1)) * 1024, "Sa", True
    if re.search(r"(^|_)step(_|$|\[)", op) or (
        unit is None and re.search(r"(^|_)steps(_|$|\[)", op)
    ):
        return 1, "Sa", True
    if unit is None and STREAM_OP.search(op):
        return 1, "Sa", True
    return 1, None, False


def label_count_problem(rid: str, label: dict, unit):
    """Why a label's count contradicts the row's recorded unit, or None."""
    if "samples" not in label and not label.get("domain"):
        return (
            f"{rid}: label declares no count -- `samples = N`, or a "
            "`domain` and `count`"
        )
    if unit is None:
        return None
    want = UNIT_SAMPLES.get(unit)
    if (
        "samples" in label
        and want is not None
        and int(label["samples"]) != want
    ):
        return (
            f"{rid}: label counts {label['samples']} samples per unit, but "
            f"the snapshot's unit `{unit}` is {want}"
        )
    if label.get("domain") not in (None, "call") and want is not None:
        return (
            f"{rid}: label reads in `{label['domain']}`, but the snapshot's "
            f"unit `{unit}` is samples"
        )
    if unit in CONTROL_UNITS and (
        "samples" in label or label.get("domain") not in (None, "call")
    ):
        return f"{rid}: label gives a rate, but `{unit}` is setup"
    return None


def row_unit_problems(
    rid: str, label, known, where: str = "the snapshot records"
) -> list:
    """What the label gate refuses about one row's unit, as messages.

    ``known`` is the unit the measurement itself records (None when it
    records none), and ``where`` says where it was read, for the
    message: the snapshot by default, or a Python bench's source in a
    pull request run. Three refusals, each of a row the page would otherwise
    read wrong without a word: a label whose unit contradicts the
    recording, a label whose count contradicts it (`label_count_problem`),
    and a unit word the page has no reading for and no label count
    overrides. The one definition both gates read: `page_data` for a
    published row, `pr_row_problems` for a row a pull request measures.

    >>> lab = {"unit": "sample", "samples": 1}
    >>> row_unit_problems("c:x::steps", lab, "sample")
    []
    >>> row_unit_problems("c:x::steps", {**lab, "unit": "bin"}, "sample")
    ['c:x::steps: labelled unit `bin` but the snapshot records `sample`']
    >>> len(row_unit_problems("c:x::steps", None, "widget"))
    1
    """
    bad = []
    if label and known and label.get("unit") != known:
        bad.append(
            f"{rid}: labelled unit `{label.get('unit')}` but {where} `{known}`"
        )
    if label:
        why = label_count_problem(rid, label, known)
        if why:
            bad.append(why)
    reads = label and ("samples" in label or label.get("domain"))
    if known and known not in KNOWN_UNITS and not reads:
        # jm_bench takes any unit word; one the page has no reading for
        # would otherwise fall through to "time per call" unannounced.
        # A label with a count reads the row whatever the word is.
        bad.append(
            f"{rid}: {where} unit `{known}`, which the page "
            f"cannot read -- give the row a label in {LABELS} with "
            "`samples`, or `domain` and `count`; or, for a unit every "
            "bench should share, add it to UNIT_SAMPLES or UNIT_DOMAIN "
            "in scripts/bench_report.py"
        )
    return bad


try:  # 3.11+; tomli is the same parser, marker-gated in the dev group
    import tomllib as _toml
except ImportError:  # pragma: no cover - the floor Python
    import tomli as _toml  # type: ignore[no-redef]


def row_id(suite: str, bench: dict) -> str:
    """The page's stable key for one benchmark row.

    ``c:<component>::<row>`` for a C row (jm_bench already names it
    ``component::row``) and ``py:<module>::<test>`` for a Python one, the
    bench file's stem without its ``bench_`` prefix.

    >>> row_id("c", {"name": "costas::steps"})
    'c:costas::steps'
    >>> row_id("python", {"name": "bench_i16_to_f32::test_bench_steps_64k"})
    'py:i16_to_f32::test_bench_steps_64k'
    """
    if suite == "c":
        return "c:" + bench["name"]
    return "py:" + bench["name"].removeprefix("bench_")


#: The rate a Python bench records, by ``extra_info`` key, and the unit it
#: counts -- in precedence order, because a row may record two. A generator
#: of bits or chips that ALSO wrote ``MSa_s`` (pn, gold) produces no samples,
#: so its own key wins; a receiver that records ``Msym_s`` beside ``MSa_s``
#: (carrier_mpsk) eats samples, so ``MSa_s`` wins over symbols out.
PY_RATE_KEYS = (
    ("Mbit_s", "bit"),
    ("Mchip_s", "chip"),
    ("MSa_s", "sample"),
    ("Msym_s", "symbol"),
    ("Mevent_s", "event"),
    ("Mframe_s", "frame"),
    ("Mrecord_s", "record"),
)


def _py_rate(bench: dict):
    """``(per second in millions, unit)`` a Python row records, or None.

    >>> _py_rate({"extra_info": {"MSa_s": 2.0, "Mbit_s": 2.0}})
    (2.0, 'bit')
    >>> _py_rate({"extra_info": {"MSa_s": 4.0, "Msym_s": 1.0}})
    (4.0, 'sample')
    >>> _py_rate({"extra_info": {}}) is None
    True
    """
    extra = bench.get("extra_info") or {}
    for key, unit in PY_RATE_KEYS:
        v = extra.get(key)
        if isinstance(v, (int, float)) and v > 0:
            return float(v), unit
    return None


#: A key shaped like a rate: anything per second (#3540).
_RATE_SHAPED = re.compile(r"(?:_|/|per_)s$")


def _extra_info_keys(tree: ast.AST):
    """``(line, key or None)`` for every key a module writes into a
    pytest-benchmark ``extra_info``: a subscript, ``update(...)`` (a dict
    literal or keywords) and ``setdefault(...)``. ``None`` is a key that is
    not a string literal."""

    def is_extra(n):
        return (isinstance(n, ast.Attribute) and n.attr == "extra_info") or (
            isinstance(n, ast.Name) and n.id == "extra_info"
        )

    def lit(n):
        if isinstance(n, ast.Constant) and isinstance(n.value, str):
            return n.value
        return None

    for n in ast.walk(tree):
        if isinstance(n, ast.Subscript) and is_extra(n.value):
            yield n.lineno, lit(n.slice)
        elif (
            isinstance(n, ast.Call)
            and isinstance(n.func, ast.Attribute)
            and is_extra(n.func.value)
        ):
            if n.func.attr == "setdefault" and n.args:
                yield n.lineno, lit(n.args[0])
            elif n.func.attr == "update":
                for a in n.args:
                    if isinstance(a, ast.Dict):
                        for k in a.keys:
                            yield n.lineno, None if k is None else lit(k)
                    else:
                        yield n.lineno, None
                for kw in n.keywords:
                    yield n.lineno, kw.arg


def rate_key_problems(src: str = "src") -> list:
    r"""Every key a Python benchmark writes into ``extra_info`` that names
    a rate ``_py_rate`` cannot read (#3540).

    A Python row's unit comes from the ``extra_info`` key its benchmark
    writes, looked up in ``PY_RATE_KEYS``. A key that is not in the table
    reads as no rate at all, so the row falls back to time per call and is
    found only when a release's ``make bench-docs`` holds the row to its
    label: v0.88.0's ``bench_timing_est.py`` wrote ``"MSa/s"`` and its
    two-hour measurement had to be redone. This reads the sources instead,
    so a pull request that adds such a key fails ``make lint`` without
    measuring anything.

    Every ``.py`` under a ``benchmarks/`` directory is parsed, helpers
    included, and every key it writes is found by walking the syntax tree:
    a subscript (on any line layout), ``update`` with a dict literal or
    keywords, and ``setdefault``. A key is refused when it is shaped like a
    rate (it ends ``_s``, ``/s`` or ``per_s``) and is not in
    ``PY_RATE_KEYS``, and when it is not a string literal, because then no
    reader can check it. Keys that are not rates (``us_per_frame``, ``N``,
    ``grid``) are left alone.

    >>> import tempfile, pathlib as pl
    >>> d = pl.Path(tempfile.mkdtemp()) / "benchmarks"
    >>> d.mkdir()
    >>> _ = (d / "bench_x.py").write_text(
    ...     'benchmark.extra_info["MSa_s"] = 1\n'
    ...     'benchmark.extra_info["us_per_frame"] = 2\n'
    ... )
    >>> rate_key_problems(str(d.parent))
    []
    >>> _ = (d / "helper.py").write_text(
    ...     'b.extra_info[\n    "MSa/s"\n] = 1\n'
    ...     'b.extra_info.update({"sym_s": 1}, Gbit_s=2)\n'
    ...     "b.extra_info.setdefault(k, 1)\n"
    ... )
    >>> for p in rate_key_problems(str(d.parent)):
    ...     print(p.split("helper.py:", 1)[1])
    1: extra_info["MSa/s"] is not a rate bench_report reads (PY_RATE_KEYS)
    4: extra_info["sym_s"] is not a rate bench_report reads (PY_RATE_KEYS)
    4: extra_info["Gbit_s"] is not a rate bench_report reads (PY_RATE_KEYS)
    5: an extra_info key that is not a string literal cannot be checked
    """
    known = {k for k, _ in PY_RATE_KEYS}
    bad = []
    files = sorted(
        f for f in Path(src).rglob("*.py") if "benchmarks" in f.parts
    )
    for f in files:
        tree = ast.parse(f.read_text(encoding="utf-8"), filename=str(f))
        for n, key in _extra_info_keys(tree):
            where = f"{f}:{n}"
            if key is None:
                bad.append(
                    f"{where}: an extra_info key that is not a string "
                    "literal cannot be checked"
                )
            elif _RATE_SHAPED.search(key) and key not in known:
                bad.append(
                    f'{where}: extra_info["{key}"] is not a rate '
                    "bench_report reads (PY_RATE_KEYS)"
                )
    return bad


def seconds_per_unit(suite: str, bench: dict):
    """(seconds per unit, basis) for one row, or None.

    The one quantity every release is converted to (#2372). ``MSa_s``, where
    a C row carries it, is samples per second, so a unit is a sample. A C
    row without it is ``stats.mean`` over ``stats.iterations`` -- what
    jm_bench's ``mean_per_unit`` is, and what no release before v0.73.0
    wrote. A Python row is per unit of the rate it records (`_py_rate`),
    else per call: pytest-benchmark's mean is already per call, whatever
    its ``iterations`` says. ``basis`` is what the value is per; `breaks`
    says which change of it, and of the recorded unit, breaks a trend.

    >>> rnd = {"mean": 4e-5, "iterations": 8}
    >>> seconds_per_unit("c", {"stats": rnd, "extra_info": {}})
    (5e-06, ('it', 8))
    >>> seconds_per_unit("c", {"stats": rnd, "extra_info": {"MSa_s": 0.2}})
    (5e-06, ('it', 8))
    >>> seconds_per_unit("python", {"stats": {"mean": 2e-6}, "extra_info": {}})
    (2e-06, ('call',))
    >>> py = {"stats": {"mean": 2.288e-8, "iterations": 220}}
    >>> seconds_per_unit("python", {**py, "extra_info": {}})
    (2.288e-08, ('call',))
    >>> seconds_per_unit("python", {**py, "extra_info": {"Mbit_s": 500.0}})
    (2e-09, ('bit',))
    """
    stats = bench.get("stats", {})
    mean = stats.get("mean")
    if not (isinstance(mean, (int, float)) and mean > 0):
        return None
    msas = (bench.get("extra_info") or {}).get("MSa_s")
    if suite == "c":
        iters = stats.get("iterations") or 1
        basis = ("it", iters)
        if isinstance(msas, (int, float)) and msas > 0:
            return 1.0 / (msas * 1e6), basis
        return mean / iters, basis
    rate = _py_rate(bench)
    if rate:
        return 1.0 / (rate[0] * 1e6), (rate[1],)
    return float(mean), ("call",)


def _recorded_unit(suite: str, bench: dict):
    """The unit the snapshot itself states, or None (#2314)."""
    if suite == "c":
        return (bench.get("extra_info") or {}).get("unit")
    rate = _py_rate(bench)
    return rate[1] if rate else "call"


def _component(suite: str, bench: dict) -> str:
    if suite == "c":
        return bench["name"].split("::", 1)[0]
    m = re.search(r"src/doppler/([^/]+)/", bench.get("fullname", ""))
    return m.group(1) if m else ""


def module_of(suite: str, component: str, obj2mod: dict, modules) -> str:
    """The jm module a row belongs to, or '' when nothing claims it.

    A Python row's component IS its module (the bench file's package). A C
    component is a manifest object, a module name, or an exact
    COMPONENT_MODULE entry, in that order.
    """
    if suite != "c":
        return component if component in modules else ""
    if component in obj2mod:
        return obj2mod[component]
    if component in modules:
        return component
    return COMPONENT_MODULE.get(component, "")


def family_of(
    who: str, suite: str, component: str, obj2mod: dict, modules
) -> tuple[str, str, str | None]:
    """``(module, family, problem)`` for one row or unit, as the page files it.

    The page draws a row under its module's family (`module_of`, then
    MODULE_FAMILY). A row with no family has nowhere to go, and the page
    refuses it. ``problem`` says why, naming *who*; it is None when the
    family is found. The one reading both the page (`page_data`) and the
    bench-unit gate (`unit_family_problems`) use.

    >>> family_of("c:x::r", "c", "nope", {}, [])[2].split(" --")[0]
    'c:x::r: no family'
    """
    mod = module_of(suite, component, obj2mod, modules)
    fam = MODULE_FAMILY.get(mod, "")
    if fam:
        return mod, fam, None
    if not mod:
        return (
            mod,
            "",
            (
                f"{who}: no family -- component `{component}` is no manifest "
                "object or module and not in COMPONENT_MODULE "
                "(scripts/bench_report.py)"
            ),
        )
    return (
        mod,
        "",
        (
            f"{who}: module `{mod}` is not in MODULE_FAMILY "
            "(scripts/bench_report.py): file it under a page family"
        ),
    )


def unit_family_problems(root: str = ".") -> list:
    """Every bench unit in the tree whose rows the page could not file.

    `page_data` finds a row with no family only once a release has
    measured it: v0.91.0's set was refused at `make bench-docs` for 26
    rows of `dp_parallel` and `dp_simd` (#3807). The units are known
    without measuring anything (`bench_groups.c_units`, the declared
    `bench_<component>_core` targets, and `bench_groups.python_units`,
    the files jm launches), and so are their families, so this holds them
    in lint. A unit a full pass does not run (`NOT_IN_FULL_PASS`) has no
    row on the page and is skipped.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        import bench_groups as bg
    finally:
        sys.path.pop(0)
    obj2mod, modules = read_manifest(root)
    bad = []
    for comp in bg.c_units(Path(root)):
        if comp in bg.NOT_IN_FULL_PASS:
            continue
        *_, why = family_of(f"c:{comp}", "c", comp, obj2mod, modules)
        if why:
            bad.append(why)
    for path in bg.python_units(Path(root)):
        comp = _component("python", {"fullname": path})
        *_, why = family_of(path, "python", comp, obj2mod, modules)
        if why:
            bad.append(why)
    return bad


def _py_functions(path: Path, cache: dict) -> dict:
    """``{name: FunctionDef}`` a Python bench file can call by plain name:
    its module-level functions, and those it imports by name from a
    ``doppler.*`` module in the tree (a shared ``_stimulus`` helper)."""
    if path in cache:
        return cache[path]
    cache[path] = {}
    try:
        tree = ast.parse(path.read_text(encoding="utf-8"))
    except (OSError, SyntaxError):
        return cache[path]
    funcs = {}
    root = _src_root(path)
    for n in tree.body:
        if isinstance(n, ast.FunctionDef):
            funcs[n.name] = n
        elif (
            root is not None
            and isinstance(n, ast.ImportFrom)
            and n.module
            and n.module.startswith("doppler.")
        ):
            other = root / (n.module.replace(".", "/") + ".py")
            theirs = _py_functions(other, cache)
            for a in n.names:
                if a.name in theirs:
                    funcs[a.asname or a.name] = theirs[a.name]
    cache[path] = funcs
    return funcs


def _src_root(path: Path) -> Path | None:
    """The ``src`` directory a ``src/doppler/...`` file lives under."""
    for parent in path.parents:
        if parent.name == "src" and (parent / "doppler").is_dir():
            return parent
    return None


def py_source_unit(root: str, fullname: str, cache: dict | None = None):
    """The unit a Python bench row records, read from its source; or None.

    A Python row's unit is the ``extra_info`` rate key its bench writes
    (`_py_rate`, in PY_RATE_KEYS order), or ``call`` when it writes none.
    The bench writes the key only after a timed run (``if
    benchmark.stats:``), so the untimed run a pull request makes records
    none, and #2390's gate left Python units unchecked; v0.91.0 then
    published 38 rows whose label named another unit (#3807). The key is
    in the source, so this reads it there: the test function named by
    *fullname*, and every function it calls by plain name, transitively,
    in its own file or imported from a ``doppler.*`` module. On the
    v0.91.0 set this agrees with the recorded unit on all 334 rows, in the
    portable and the native snapshot.

    A known limit: only a call by plain name (``helper(benchmark)``) is
    followed. One through an attribute (``module.helper(benchmark)``) is
    not, so a rate key written only there reads as ``call`` and the gate
    refuses a correct label. None in the tree calls a helper that way.

    None when the file or a single function of that name cannot be found:
    the caller reports it rather than skip the row.
    """
    cache = {} if cache is None else cache
    file_part, _, node = fullname.partition("::")
    name = node.split("[", 1)[0]
    path = Path(root) / file_part
    funcs = _py_functions(path, cache)
    if name not in funcs:
        return None
    keys: set = set()
    todo, done = [funcs[name]], set()
    while todo:
        f = todo.pop()
        if id(f) in done:
            continue
        done.add(id(f))
        keys |= {k for _, k in _extra_info_keys(f)}
        for n in ast.walk(f):
            if (
                isinstance(n, ast.Call)
                and isinstance(n.func, ast.Name)
                and n.func.id in funcs
            ):
                todo.append(funcs[n.func.id])
    for key, unit in PY_RATE_KEYS:
        if key in keys:
            return unit
    return "call"


def read_manifest(root: str = ".") -> tuple[dict, list]:
    """({object: module}, [modules]) from just-makeit.toml and the
    fragments it includes (jm's public reader, `load_manifest`: a
    `[module.X]` lives in `modules/<name>.toml`)."""
    from just_makeit import load_manifest

    try:
        mods = load_manifest(Path(root)).get("module", {})
    except (OSError, ValueError) as e:
        raise SystemExit(f"bench_report: {root}'s manifest: {e}") from e
    if not mods:
        # every row would read "no family", or none would be checked
        raise SystemExit(
            f"bench_report: {root}'s manifest yields no [module.X] table"
        )
    obj2mod = {
        o: m
        for m, v in mods.items()
        if isinstance(v, dict)
        for o in v.get("objects", [])
    }
    return obj2mod, list(mods)


def read_labels(root: str = ".") -> dict:
    """{row id: {name, unit, definition, headline}} from LABELS, in order."""
    path = os.path.join(root, LABELS)
    if not os.path.exists(path):
        return {}
    with open(path, "rb") as fh:
        return dict(_toml.load(fh))


def read_legacy_units(root: str = ".") -> dict:
    """{row id: unit} from LEGACY_UNITS; absent is empty."""
    path = os.path.join(root, LEGACY_UNITS)
    if not os.path.exists(path):
        return {}
    with open(path, "rb") as fh:
        return dict(_toml.load(fh))


def read_exempt(text: str) -> list:
    """The row ids an exempt list holds; `#` comments and blanks out."""
    return [
        s.strip()
        for s in text.splitlines()
        if s.strip() and not s.lstrip().startswith("#")
    ]


def read_renames(root: str = ".") -> dict:
    """{old family: new family} from RENAMES, each chain followed to its end.

    A family is a row ID's part before ``::``: ``c:<component>`` or
    ``py:<module>``. The file maps one old family to the one it became, so
    ``c:acq = c:correlator`` says every ``c:acq::<row>`` a release published
    is the row ``c:correlator::<row>`` measures now. A rename of a rename
    (``a -> b``, later ``b -> c``) resolves to the last name. Whether each
    entry is sound -- both ends well formed, ``old`` published and no
    longer built, ``new`` built -- is `rename_problems`; a cycle is
    refused here, since no name ends it.

    A row entry may instead be a list of release ranges, for a row whose
    name covered two measurements (#4129): each part has a ``to`` and one or
    both of ``from`` and ``until``, releases it includes. `canon` applies it
    only to a row some release published.

    >>> resolve_renames({"c:a": "c:b", "c:b": "c:c"})
    {'c:a': 'c:c', 'c:b': 'c:c'}
    """
    path = os.path.join(root, RENAMES)
    if not os.path.exists(path):
        return {}
    with open(path, "rb") as fh:
        return resolve_renames(dict(_toml.load(fh)))


def resolve_renames(table: dict) -> dict:
    """``table`` with every chain followed to its last name; a cycle is
    refused (`read_renames`).

    >>> resolve_renames({"c:a": "c:b", "c:b": "c:a"})
    Traceback (most recent call last):
    ...
    SystemExit: benchmarks/renames.toml: `c:a` is renamed in a cycle
    >>> ranged = {"c:a::x": [{"to": "c:a::y", "from": "v0.9.0"}]}
    >>> resolve_renames({**ranged, "c:a::y": "c:a::z"})["c:a::x"]
    [{'to': 'c:a::z', 'from': 'v0.9.0'}]
    """

    def last(new, seen):
        while new in table:
            if new in seen:
                raise SystemExit(f"{RENAMES}: `{old}` is renamed in a cycle")
            seen.add(new)
            if isinstance(table[new], list):
                raise SystemExit(
                    f"{RENAMES}: `{old}` is renamed to `{new}`, which is "
                    "split by release: name its parts instead"
                )
            new = table[new]
        return new

    out = {}
    for old, new in table.items():
        if not isinstance(new, list):
            out[old] = last(new, {old})
            continue
        for part in new:
            ends = [part[k] for k in ("from", "until") if k in part]
            if (
                "::" not in old
                or not part.get("to")
                or not ends
                or set(part) - {"to", "from", "until"}
                or any(_version_key(v) is None for v in ends)
            ):
                raise SystemExit(
                    f"{RENAMES}: `{old}`: a part is one row's `to` with a "
                    f"`from` or an `until` release (vX.Y.Z), not {part}"
                )
        out[old] = [{**p, "to": last(p["to"], {old})} for p in new]
    return out


def _in_range(part: dict, release: str) -> bool:
    """Whether one part of a split row (`read_renames`) covers ``release``."""
    at = _version_key(release)
    return ("from" not in part or _version_key(part["from"]) <= at) and (
        "until" not in part or at <= _version_key(part["until"])
    )


def canon(rid: str, renames: dict, release: str | None = None) -> str:
    """The ID a row has now: its family renamed through ``renames``, then
    the row itself, when the table names it.

    A family entry (``c:acq = c:correlator``) renames every row of the
    family; a row entry (``c:correlator::op5M_U50k_t8_nc254 =
    c:correlator::op5M_U50k_nc254[threads=8]``) renames one row, after its
    family has been resolved, so a row published under an older family name
    reaches its newest name too.

    >>> canon("c:acq::op5M_nc1", {"c:acq": "c:correlator"})
    'c:correlator::op5M_nc1'
    >>> canon("c:fft::x", {"c:acq": "c:correlator"})
    'c:fft::x'
    >>> table = {
    ...     "c:acq": "c:correlator",
    ...     "c:correlator::op_t8": "c:correlator::op[threads=8]",
    ... }
    >>> canon("c:acq::op_t8", table)
    'c:correlator::op[threads=8]'

    An entry split by release needs the ``release`` that PUBLISHED the row.
    Without one the row keeps its name: a row measured now from an older
    commit (bench-ab) wrote wherever that machine's ``/tmp`` was, which no
    table can say.

    >>> split = {
    ...     "c:a::x": [
    ...         {"to": "c:a::x[medium=memory]", "until": "v0.89.0"},
    ...         {"to": "c:a::x[medium=disk]", "from": "v0.90.0"},
    ...     ]
    ... }
    >>> canon("c:a::x", split, "v0.89.0"), canon("c:a::x", split, "v0.93.0")
    ('c:a::x[medium=memory]', 'c:a::x[medium=disk]')
    >>> canon("c:a::x", split)
    'c:a::x'
    """
    fam, sep, row = rid.partition("::")
    now = renames.get(fam, fam) + sep + row
    new = renames.get(now, now)
    if isinstance(new, str):
        return new
    if release is None:
        return now
    return next((p["to"] for p in new if _in_range(p, release)), now)


def rename_problems(root: str, renames: dict, releases: list) -> list:
    """What the rename table may not say (#2900), as messages.

    Each ``old`` and ``new`` is a family (``c:<component>`` or
    ``py:<module>``, one suite on both ends). ``old`` was published by some
    release and is built by no bench now, so an entry never names a family
    that still writes rows. ``new`` is built by a bench now: a C component
    has ``native/benchmarks/<component>/``, a Python module's rows come
    from some ``src/doppler/*/benchmarks/bench_<module>.py``. And no
    release recorded two rows that the table makes one.

    A row entry names one row on each end (``<family>::<row>``, one suite):
    ``old`` was published by some release, under its family's newest name,
    and ``new``'s family is built now. Whether a bench still writes the old
    row is not read from the source, since a row's name is made when the
    bench runs; a row written under both names is caught where the rows
    are read, as a row the table makes one.
    """
    bad = []
    published, published_rows, collide = set(), set(), set()
    unclear: set = set()
    for v, builds, _ in releases:
        for suites in builds.values():
            seen: dict = {}
            for suite, benches in suites.items():
                for bench in benches:
                    rid = row_id(suite, bench)
                    published.add(rid.partition("::")[0])
                    fam, sep, row = rid.partition("::")
                    published_rows.add(renames.get(fam, fam) + sep + row)
                    now = canon(rid, renames, v)
                    was = renames.get(fam, fam) + sep + row
                    parts = renames.get(was)
                    if isinstance(parts, list):
                        n = sum(_in_range(p, v) for p in parts)
                        if n != 1:
                            unclear.add((v, was, n))
                    if seen.setdefault(now, rid) != rid:
                        collide.add((v, now, seen[now], rid))
    for v, now, a, b in sorted(collide):
        bad.append(
            f"{RENAMES}: {v} recorded both `{a}` and `{b}`, which the "
            f"table makes one row, `{now}`"
        )
    for v, was, n in sorted(unclear):
        bad.append(
            f"{RENAMES}: {v} recorded `{was}`, which {n} of its parts "
            "cover: exactly one must"
        )

    def built(fam: str) -> bool:
        kind, _, name = fam.partition(":")
        if kind == "c":
            return os.path.isdir(os.path.join(root, BENCH_SRC, name))
        pat = os.path.join(root, "src", "doppler", "*", "benchmarks")
        return bool(glob.glob(os.path.join(pat, f"bench_{name}.py")))

    for old, new in sorted(renames.items()):
        if "::" in old:
            parts = [p["to"] for p in new] if isinstance(new, list) else [new]
            for to in parts:
                bad += _row_rename_problems(old, to, published_rows, built)
            continue
        ends = (old.partition(":"), new.partition(":"))
        if any(
            k not in ("c", "py") or not n or "::" in n for k, _, n in ends
        ) or (ends[0][0] != ends[1][0]):
            bad.append(
                f"{RENAMES}: `{old}` = `{new}` is not one family renamed "
                "to another in the same suite (`c:<component>` or "
                "`py:<module>`)"
            )
            continue
        if old not in published:
            bad.append(
                f"{RENAMES}: `{old}` was published by no release -- a "
                "rename joins a published history to a new name"
            )
        if built(old):
            bad.append(
                f"{RENAMES}: `{old}` is still built, so its rows would be "
                "read as another family's"
            )
        if not built(new):
            bad.append(f"{RENAMES}: `{new}` is built by no bench")
    return bad


def _row_rename_problems(old, new, published_rows, built) -> list:
    """What a row entry (``<family>::<row>`` on both ends) may not say."""
    of, _, orow = old.partition("::")
    nf, sep, nrow = new.partition("::")
    if (
        not (orow and sep and nrow)
        or of.partition(":")[0] != nf.partition(":")[0]
    ):
        return [
            f"{RENAMES}: `{old}` = `{new}` is not one family renamed to "
            "another, nor one row (`<family>::<row>` on both ends), in the "
            "same suite"
        ]
    bad = []
    if old not in published_rows:
        bad.append(
            f"{RENAMES}: `{old}` was published by no release -- a "
            "rename joins a published history to a new name"
        )
    if not built(nf):
        bad.append(f"{RENAMES}: `{nf}` is built by no bench")
    return bad


def _raw_releases(root: str = PUBLISHED) -> list:
    """[(version, {build: {suite: [bench, ...]}, meta})] oldest first."""
    out = []
    for d in glob.glob(os.path.join(root, "v*")):
        v = os.path.basename(d)
        if _version_key(v) is None:
            continue
        builds, meta = {}, {}
        for b in BUILDS:
            suites = {}
            pj = os.path.join(d, f"{b}.json")
            if os.path.exists(pj):
                with open(pj, encoding="utf-8") as fh:
                    data = json.load(fh)
                suites["python"] = data.get("benchmarks", [])
                if not meta:
                    m = data.get("doppler_meta") or data.get("doppler_build")
                    cpu = data.get("machine_info", {}).get("cpu")
                    meta = dict(m or {})
                    meta["cpu"] = (
                        cpu.get("brand_raw") if isinstance(cpu, dict) else cpu
                    )
            cj = os.path.join(d, f"{b}-c.json")
            if os.path.exists(cj):
                with open(cj, encoding="utf-8") as fh:
                    suites["c"] = json.load(fh).get("benchmarks", [])
            if suites:
                builds[b] = suites
        if builds:
            out.append((v, builds, meta))
    return sorted(out, key=lambda t: _version_key(t[0]))


def _sig(x):
    """Four significant digits: what a chart can show, a third the bytes."""
    return None if x is None else float(f"{x:.4g}")


def breaks(bases: list, units: list) -> list:
    """Indices of the releases where a row's value changed meaning.

    ``bases[i]`` is what release i's value is per (`seconds_per_unit`),
    ``units[i]`` the unit that release recorded, None for a C row from
    before #2314 (every release before v0.73.0). What breaks depends on
    the row:

    - a C row between two releases that both recorded a unit breaks where
      the UNIT changed. A round that only grew, same unit, is the same
      quantity, and a break there would hide a real since-last change;
    - a C row where either release recorded no unit -- any two before
      v0.73.0, or across into the first set with units, v0.73.0 -- has only
      its round to go on, so a change in ``iterations`` breaks. (v0.73.0
      changes no row's ``iterations``, so it breaks nothing there.)
    - a Python row breaks where its rate key changed: per call one release,
      per bit (``Mbit_s``) the next.

    >>> c = [("it", 4096), ("it", 65536), ("it", 65536), ("it", 1)]
    >>> breaks(c, [None, None, "sample", "sample"])
    [1]
    >>> breaks(c[2:], ["sample", "call"])
    [1]
    >>> breaks([("it", 8), ("it", 8)], [None, "call"])
    []
    >>> breaks([("call",), ("bit",)], ["call", "bit"])
    [1]
    """
    out, prev = [], None
    for i, basis in enumerate(bases):
        if basis is None:
            continue
        if prev is not None:
            pb, pu = prev
            if basis[0] == "it" and pu is not None and units[i] is not None:
                changed = pu != units[i]
            else:
                changed = basis != pb
            if changed:
                out.append(i)
        prev = basis, units[i]
    return out


def since_last(p: list, brk: list) -> tuple:
    """``(change, broke)``: the newest value against the release before it.

    ``p`` is seconds per unit per release, None where unmeasured, and
    ``change`` is how much faster the newest is than the previous release
    that measured the row (``prev / newest - 1``, four significant digits).
    A break between the two (``brk``, from `breaks`) makes them different
    quantities, so there is no change to report: ``(None,
    True)``. A row the newest release measures for the first time is
    ``(None, False)``.

    >>> since_last([2e-9, None, 1e-9], [])
    (1.0, False)
    >>> since_last([8e-4, 8e-4, 8e-9], [2])
    (None, True)
    >>> since_last([None, 1e-9], [])
    (None, False)
    """
    last = len(p) - 1
    if last < 0 or p[last] is None:
        return None, False
    prev = next((j for j in range(last - 1, -1, -1) if p[j] is not None), -1)
    if prev < 0:
        return None, False
    if any(prev < b <= last for b in brk):
        return None, True
    return _sig(p[prev] / p[last] - 1), False


def page_data(root: str = ".") -> dict:
    """Everything the page draws, from the committed snapshots.

    ``rows`` holds every row the newest release measures, each with its
    seconds per unit in every release (``p`` portable, ``n`` native; None
    where a release did not measure it), the indices where its value changed
    meaning (``brk``, from `breaks`), its since-last change (``sl``, from
    `since_last`), its family, unit and, when the label table has one, its
    label. ``problems`` lists what the label gate refuses: a row no family
    claims, a label whose unit contradicts the snapshot.
    """
    releases = _raw_releases(os.path.join(root, PUBLISHED))
    versions = [v for v, _, _ in releases]
    obj2mod, modules = read_manifest(root)
    renames = read_renames(root)
    # Labels are keyed by today's IDs already: the gate refuses an old one.
    labels = read_labels(root)
    legacy = read_legacy_units(root)
    if not releases:
        return {"versions": [], "rows": [], "problems": []}
    latest, newest, _ = releases[-1]
    # Every row is keyed by the ID it has NOW (`canon`), so a renamed
    # family's published history and its label follow it (#2900).
    live = {}
    for b in BUILDS:
        for suite, benches in newest.get(b, {}).items():
            for bench in benches:
                rid = canon(row_id(suite, bench), renames, latest)
                live.setdefault(rid, (suite, bench))

    rows, problems, stale_legacy = [], [], []
    for rid in sorted(live):
        suite, bench = live[rid]
        # A C row's component is its family's, renamed: what builds it now.
        comp = rid[2:].split("::", 1)[0] if suite == "c" else None
        comp = comp or _component(suite, bench)
        mod, fam, why = family_of(rid, suite, comp, obj2mod, modules)
        if why:
            problems.append(why)
        series = {b: [None] * len(versions) for b in BUILDS}
        bases = [None] * len(versions)
        units = [None] * len(versions)
        recorded = None
        for i, (v, builds, _) in enumerate(releases):
            for b in BUILDS:
                for x in builds.get(b, {}).get(suite, []):
                    if canon(row_id(suite, x), renames, v) != rid:
                        continue
                    got = seconds_per_unit(suite, x)
                    # A name recorded more than once in one set (acq's
                    # rows, once per Pd point) keeps its FIRST value, as
                    # `live` keeps its first row.
                    if got is None or series[b][i] is not None:
                        continue
                    series[b][i] = _sig(got[0])
                    if b == "portable" or bases[i] is None:
                        bases[i] = got[1]
                        units[i] = _recorded_unit(suite, x)
                    recorded = _recorded_unit(suite, x) or recorded
        label = labels.get(rid)
        if rid in legacy and suite == "c" and recorded:
            stale_legacy.append(rid)
            problems.append(
                f"{LEGACY_UNITS}: `{rid}` records its own unit now {FIXABLE}"
            )
        known = recorded or legacy.get(rid)
        unit = known or (label or {}).get("unit")
        problems += row_unit_problems(rid, label, known)
        rate = rate_of(rid, unit, label)
        if rate[1] == "Sa":
            # A sample rate past the coverage gate's ceiling is a hollow
            # benchmark, not a fast one (#1918): py:corr read 203 GSa/s
            # before v0.65.0. The point is dropped, so the trend neither
            # draws the jump nor measures "since last" against it.
            floor = rate[0] / (CEILING_MSA_S * 1e6)
            for i in range(len(versions)):
                for b in BUILDS:
                    s = series[b][i]
                    if s is not None and s < floor:
                        series[b][i] = None
                if all(series[b][i] is None for b in BUILDS):
                    bases[i] = None
        brk = breaks(bases, units)
        sl, slb = since_last(series["portable"], brk)
        unit = unit or "iter"
        last_basis = next(
            (b for b in reversed(bases) if b is not None), ("call",)
        )
        rows.append(
            {
                "id": rid,
                "k": "c" if suite == "c" else "py",
                "comp": comp,
                "mod": mod,
                "fam": fam,
                "unit": unit,
                # `cnt` of `dom` per unit; dom None = setup/control, and
                # then `cnt` is how many units one call is
                "cnt": rate[0],
                "dom": rate[1],
                "inf": rate[2],
                "it": last_basis[1] if last_basis[0] == "it" else 1,
                "p": series["portable"],
                "n": series["native"],
                "brk": brk,
                # since last: portable speed-up over the previous release
                # that measured the row; None, with `slb`, across a break
                "sl": sl,
                "slb": slb,
            }
        )
    for rid in sorted(set(legacy) - set(live)):
        problems.append(f"{LEGACY_UNITS}: `{rid}` is no live row {FIXABLE}")
    for m in modules:
        if m not in MODULE_FAMILY:
            problems.append(
                f"module `{m}` is not in MODULE_FAMILY "
                "(scripts/bench_report.py): file it under a page family"
            )
    meta = {}
    for v, _, m in releases:
        meta[v] = {
            k: m.get(k)
            for k in ("measured_at", "commit", "compiler", "cpu", "kernel")
        }
    head = [
        rid
        for rid, lab in labels.items()
        if lab.get("headline") and rid in live
    ]
    return {
        "versions": versions,
        "meta": meta,
        "families": [{"id": f, "title": t} for f, t in FAMILIES],
        "labels": {
            rid: {
                "name": lab.get("name", ""),
                "def": lab.get("definition", ""),
            }
            for rid, lab in labels.items()
            if rid in live
        },
        "head": head,
        # the rate suffix per domain, so the script prints what fmt_rate does
        "suffix": DOMAIN_SUFFIX,
        "rows": rows,
        "problems": problems,
        # for fix_labels; never embedded in the page
        "_stale_legacy": stale_legacy,
    }


def label_problems(
    root: str = ".", base: str | None = None, history: bool = True
) -> list:
    """What the label gate refuses (#2372), as messages.

    ``history`` False skips the one check that asks git -- whether a label
    for an unpublished row is pending or dead (`unpublished_labels`) --
    for ``cmd_page --check`` only: the Docs job checks the page out at
    depth 1, where the newest release's commit cannot be read, and the
    gate's home is `make lint` (bench-coverage-check), whose checkout has
    the history. The page draws no unpublished row, so it does not need
    the answer; the writer, `make bench-docs`, asks it.

    Every row the newest release measures has a label in LABELS or a line in
    LABELS_EXEMPT; a label carries a name, a unit, a definition and a
    count, and is for a live row or a pending one (`unpublished_labels`);
    an exempt line names a live, unlabelled row; and, with ``base``, the
    exempt list holds nothing its merge base did not.
    """
    data = page_data(root)
    bad = list(data["problems"])
    live = {r["id"] for r in data["rows"]}
    renames = read_renames(root)
    bad += rename_problems(
        root, renames, _raw_releases(os.path.join(root, PUBLISHED))
    )
    raw = read_labels(root)
    labels: dict = {}
    for rid, lab in raw.items():
        now = canon(rid, renames)
        if now != rid:
            bad.append(
                f"{LABELS}: `{rid}` is a renamed row ({RENAMES}): key its "
                f"label `{now}`"
            )
        if now in labels:
            bad.append(f"{LABELS}: two labels for the one row `{now}`")
        labels[now] = lab
    newest = data["versions"][-1] if data["versions"] else None
    commit = (data.get("meta", {}).get(newest) or {}).get("commit")
    if history:
        _, dead = unpublished_labels(
            root, labels, live, newest, commit, renames
        )
        bad += dead
    for rid, lab in labels.items():
        for key in ("name", "unit", "definition"):
            if not str(lab.get(key, "")).strip():
                bad.append(f"{LABELS}: `{rid}` has no {key}")
    path = os.path.join(root, LABELS_EXEMPT)
    text = ""
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            text = fh.read()
    exempt = []
    for rid in read_exempt(text):
        now = canon(rid, renames)
        if now != rid:
            bad.append(
                f"{LABELS_EXEMPT}: `{rid}` is a renamed row ({RENAMES}): "
                f"write it `{now}`"
            )
        exempt.append(now)
    for rid in exempt:
        if rid in labels:
            bad.append(f"{LABELS_EXEMPT}: `{rid}` is labelled now {FIXABLE}")
        elif rid not in live:
            bad.append(f"{LABELS_EXEMPT}: `{rid}` is no live row {FIXABLE}")
    for rid in sorted(live - set(labels) - set(exempt)):
        bad.append(
            f"`{rid}` has no label: give it a name, unit, definition and "
            f"count (`samples`, or `domain` and `count`) in {LABELS}"
        )
    if base:
        for rid in added_since_base(
            Path(root),
            base,
            LABELS_EXEMPT,
            exempt,
            # The base's lines are read under today's names, so writing a
            # line under its new ID is not adding one.
            lambda s: [canon(r, renames) for r in read_exempt(s)],
            since=LABELS,
        ):
            bad.append(
                f"{LABELS_EXEMPT}: `{rid}` was added -- the list only "
                "shrinks; label the row instead"
            )
    fixable = sum(1 for b in bad if b.endswith(FIXABLE))
    if fixable:
        bad.append(
            f"{fixable} of these only need a line deleted, which `make "
            "bench-labels-fix` does; the rest need a label written"
        )
    return bad


def jm_qualified(suite: str, raw: dict) -> dict:
    """One raw measurement, named as a published snapshot names it.

    A bench writes a bare row name; ``jm bench``, which makes every
    published snapshot, qualifies it before saving: a C row becomes
    ``<component>::<row>`` (just-makeit ``_bench._collect_c``, the
    component read off the ``bench_<component>_core`` binary) and a Python
    row ``<file stem>::<name>`` (``_bench._qualify_python_names``, the stem
    read off ``fullname``). A pull request's rows are read before jm sees
    them (`pr_row_problems`), so this applies the same rule, here and
    nowhere else, before `row_id` keys them.

    >>> raw = {"component": "fir", "name": "execute[n=64]"}
    >>> jm_qualified("c", raw)["name"]
    'fir::execute[n=64]'
    >>> jm_qualified(
    ...     "python",
    ...     {
    ...         "name": "decimate_R4",
    ...         "fullname": "src/doppler/resample/benchmarks/bench_cic.py::"
    ...         "test_bench_decimate_params[4]",
    ...     },
    ... )["name"]
    'bench_cic::decimate_R4'
    """
    out = dict(raw)
    if suite == "c":
        out["name"] = f"{raw['component']}::{raw['name']}"
        return out
    # jm qualifies only when ``fullname`` has a ``::``; a pytest node id
    # always has one, so here it is unconditional. A row name of its own
    # containing ``::`` is kept whole, after the stem, as jm keeps it.
    file_part = raw.get("fullname", "").split("::", 1)[0]
    stem = os.path.splitext(os.path.basename(file_part))[0]
    out["name"] = f"{stem}::{raw['name']}"
    return out


#: The suites a rows file may hold, as `row_id` spells them.
PR_ROW_SUITES = ("c", "python")


def read_pr_rows(path: str) -> tuple:
    """``(suite, [raw measurement, ...])`` from one rows file.

    A rows file is what a pull request's own CI run measured, written by
    the step that ran the benchmarks without timing them:
    ``check_bench_runs.py --rows`` for C, the ``--bench-rows`` pytest
    option for Python. ``{"suite": "c", "benches": [...]}``; each entry is
    the bench's own record before jm qualifies it (`jm_qualified`).
    """
    if not os.path.exists(path):
        raise SystemExit(
            f"bench-labels-pr: {path}: no rows file -- the step that "
            "measures this suite did not run (bench-run-check for C, "
            "`make test-python BENCH_ROWS=1` for Python), and a check of "
            "nothing is not a pass"
        )
    with open(path, encoding="utf-8") as fh:
        data = json.load(fh)
    suite = data.get("suite")
    if suite not in PR_ROW_SUITES:
        raise SystemExit(
            f"bench-labels-pr: {path}: suite `{suite}` is not one of "
            f"{', '.join(PR_ROW_SUITES)}"
        )
    return suite, list(data.get("benches") or [])


def pr_row_problems(root: str, rows_files: list) -> tuple:
    """``(problems, count)`` for the rows a pull request measures (#2390).

    `label_problems` holds every row the newest RELEASE measured, so a row
    a pull request adds is invisible to it until the release after it
    merges: v0.83.0 published five unlabelled HalfbandDecimatorR2C rows
    from #3029, found only at `make bench-docs` on release day. This holds
    the rows the pull request's own CI run measured, against the same
    tables: every row needs a label in ``labels.toml`` or a line in
    ``.labels-exempt`` (which only shrinks, so a new row cannot take one),
    and a C row's recorded unit must agree with its label and be a unit
    the page can read (`row_unit_problems`).

    A Python row's unit is read from its source (`py_source_unit`): a
    Python bench writes its rate key only after a timed run, so the
    untimed run records none, and v0.91.0 published 38 rows whose label
    named another unit (#3807).

    Per suite the run measured, two more checks (#3807, #3766): a label
    in that suite for a row the run did not emit names a row no bench
    has, unless the label is marked ``retired``, and each group's count of
    that suite's rows must equal ``benchmarks/groups.toml``
    (`bench_groups.count_problems`), so a stale count is found in the pull
    request that adds the rows, not after a group run has measured a pass.
    A tree with no groups.toml (a test's synthetic tree) has no counts to
    hold.

    A rows file with no row is a problem, not a pass: a check of nothing
    has checked nothing.
    """
    renames = read_renames(root)
    labels = {canon(k, renames): v for k, v in read_labels(root).items()}
    path = os.path.join(root, LABELS_EXEMPT)
    text = ""
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            text = fh.read()
    exempt = {canon(r, renames) for r in read_exempt(text)}
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        import bench_groups as bg
    finally:
        sys.path.pop(0)
    groups = Path(root) / "benchmarks" / "groups.toml"
    bad, seen, listed = [], {}, {}
    sources: dict = {}
    for f in rows_files:
        suite, benches = read_pr_rows(f)
        listed.setdefault(suite, [])
        if not benches:
            bad.append(
                f"{f}: no {suite} row -- the step that writes it measured "
                "nothing, and a check of nothing is not a pass"
            )
        for raw in benches:
            q = jm_qualified(suite, raw)
            listed[suite].append(row_id(suite, q))
            rid = canon(row_id(suite, q), renames)
            if rid in seen:
                # A row recorded more than once (acq's, once per Pd point)
                # is one row: its first recording speaks for it, as on
                # the page.
                continue
            seen[rid] = (suite, q, raw.get("fullname", ""))
    for rid, (suite, q, fullname) in sorted(seen.items()):
        label = labels.get(rid)
        if label is None and rid not in exempt:
            bad.append(
                f"`{rid}` has no label: this pull request measures it, so "
                f"label it here -- a name, unit, definition and count "
                f"(`samples`, or `domain` and `count`) in {LABELS}"
            )
        where = "this run recorded"
        if suite == "c":
            known = _recorded_unit(suite, q)
        elif label is None:
            # No label, no unit to hold the source to.
            known = None
        else:
            known = py_source_unit(root, fullname, sources)
            where = f"its source ({fullname.partition('::')[0]}) writes"
            if known is None:
                bad.append(
                    f"`{rid}`: its unit cannot be read from `{fullname}` -- "
                    "no function of that name in that file "
                    "(bench_report.py_source_unit)"
                )
        bad += row_unit_problems(rid, label, known, where)
    for suite, rids in sorted(listed.items()):
        # A label in the suite this run measured, for a row it did not
        # emit, names a row no bench has any more (#3807: 29 at v0.91.0).
        # A label marked retired is for such a row: it stays until a release
        # is published without it, and is wrong on a row that was measured.
        prefix = row_id(suite, {"name": ""})
        for rid in sorted(labels):
            if not rid.startswith(prefix):
                continue
            retired = bool(labels[rid].get("retired"))
            if retired and rid in seen:
                bad.append(
                    f"{LABELS}: `{rid}` is marked retired, and this run "
                    "measured it -- remove the mark"
                )
            elif not retired and rid not in seen:
                bad.append(
                    f"{LABELS}: `{rid}` is no row this run measured -- "
                    "remove the label, or correct its ID"
                )
        if groups.exists():
            bad += bg.count_problems(bg.load(groups), suite, rids)
    return bad, len(seen)


#: The tail of every message `fix_labels` clears by itself.
FIXABLE = "-- remove the line"


def unpublished_labels(
    root, labels, live, newest, commit, renames=None
) -> tuple:
    """``(pending, problems)`` for labels whose row the newest release
    does not measure.

    A row is labelled in the PR that adds it, which is before any release
    has published it (#2373 review: v0.73.0 publishes 31 C rows v0.72.0
    never had, and the exempt list may not grow to take them). Such a
    label is PENDING if ``labels.toml`` at the commit the newest release was
    measured at did not hold it: the row was added since. A label that
    release WAS measured with, for a row it did not record, is dead -- a
    retired row or a wrong ID -- and so is every non-live label in a tree
    with no history to ask (a test's synthetic tree).
    """
    waiting = [rid for rid in labels if rid not in live]
    if not waiting:
        return [], []
    then = None
    if commit and in_git_repo(Path(root)):
        try:
            rev = resolve_base(Path(root), commit)
        except BaseUnreadableError:
            return [], [
                f"{LABELS}: {len(waiting)} label(s) for rows no release "
                f"measures, and {newest}'s commit `{commit}` cannot be "
                "read to tell new from dead: fetch the full history"
            ]
        text = show_at(Path(root), rev, LABELS)
        then = {canon(k, renames or {}) for k in _toml.loads(text or "")}
    pending, dead = [], []
    for rid in waiting:
        if then is not None and rid not in then:
            pending.append(rid)
        else:
            dead.append(
                f"{LABELS}: `{rid}` is no live row -- {newest} was measured "
                "with this label and recorded no such row: remove the "
                "label, or correct its ID"
            )
    return pending, dead


def fix_labels(root: str = ".") -> list:
    """Delete every line the label gate only wants deleted; say which.

    A ``legacy-units.toml`` entry whose row now records its own unit, or is
    no longer published, and a ``.labels-exempt`` line whose row is
    labelled or no longer published. The legacy file goes once it holds no
    entry -- the first release measured after #2314 empties it. Labels are
    never touched: a dead one may be a new row's mistyped ID, which needs a
    person.
    """
    data = page_data(root)
    live = {r["id"] for r in data["rows"]}
    renames = read_renames(root)
    labels = read_labels(root)
    done = []
    stale = set(data.get("_stale_legacy", []))
    path = os.path.join(root, LEGACY_UNITS)
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            lines = fh.read().splitlines(keepends=True)
        keep, entries = [], 0
        for ln in lines:
            m = re.match(r'^"([^"]+)"\s*=', ln)
            if m and (m.group(1) in stale or m.group(1) not in live):
                done.append(f"{LEGACY_UNITS}: removed `{m.group(1)}`")
                continue
            entries += bool(m)
            keep.append(ln)
        if not entries:
            os.remove(path)
            done.append(f"{LEGACY_UNITS}: no entry left, deleted the file")
        elif len(keep) != len(lines):
            with open(path, "w", encoding="utf-8") as fh:
                fh.writelines(keep)
    path = os.path.join(root, LABELS_EXEMPT)
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            lines = fh.read().splitlines(keepends=True)
        keep = []
        for ln in lines:
            rid = ln.strip()
            now = canon(rid, renames)
            if (
                rid
                and not rid.startswith("#")
                and (now in labels or now not in live)
            ):
                done.append(f"{LABELS_EXEMPT}: removed `{rid}`")
                continue
            keep.append(ln)
        if len(keep) != len(lines):
            with open(path, "w", encoding="utf-8") as fh:
                fh.writelines(keep)
    return done


#: Rate suffixes per domain, as the page prints them.
DOMAIN_SUFFIX = {
    "Sa": "Sa/s",
    "sym": "sym/s",
    "bit": "bit/s",
    "codeword": "cw/s",
    "frame": "frames/s",
}


def fmt_rate(per_sec: float, dom: str) -> str:
    """``per_sec`` units of ``dom`` per second, SI-prefixed.

    >>> fmt_rate(6.63e8, "Sa")
    '663 MSa/s'
    >>> fmt_rate(9.2e7, "bit")
    '92.0 Mbit/s'
    """
    scale, p = next(
        (sc, px)
        for sc, px in ((1e9, "G"), (1e6, "M"), (1e3, "k"), (1, ""))
        if per_sec >= sc or sc == 1
    )
    v = per_sec / scale
    num = f"{v:.0f}" if v >= 100 else f"{v:.1f}" if v >= 10 else f"{v:.2f}"
    return f"{num} {p}{DOMAIN_SUFFIX.get(dom, dom + '/s')}"


def fmt_pct(x: float) -> str:
    """A change as the page prints it, the same in the static table and in
    benchmarks.js's ``pct``: a true minus sign, one decimal under 10%.

    >>> fmt_pct(-0.003)
    '−0.3%'
    >>> fmt_pct(0.42)
    '+42%'
    >>> fmt_pct(0.0)
    '+0.0%'
    """
    sign = "+" if x >= 0 else "−"
    digits = 1 if abs(x) < 0.1 else 0
    return f"{sign}{abs(x) * 100:.{digits}f}%"


def _fmt_row(row: dict, secs) -> str:
    """One value as the static table shows it: its rate, or time per call.

    ``secs`` is per recorded unit; a setup or read-out row's ``cnt`` is how
    many of those one call is, so its time per call is ``secs * cnt``.

    >>> _fmt_row({"dom": "Sa", "cnt": 1}, 1.5e-9)
    '667 MSa/s'
    >>> _fmt_row({"dom": None, "cnt": 4096}, 1e-10)
    '409.60 ns / call'
    >>> _fmt_row({"dom": None, "cnt": 1}, None)
    '—'
    """
    if secs is None:
        return "—"
    if row["dom"]:
        return fmt_rate(row["cnt"] / secs, row["dom"])
    return f"{fmt_time(secs * row['cnt'])} / call"


def release_notes(root: str, version: str) -> list:
    """A set's own ``notes.md``, as page lines: what the numbers cannot say.

    For the one release whose rows moved for a reason outside the library, a
    new kernel or a changed benchmark program. The page shows the newest
    set's, so a note leaves it with the next release and needs no clearing.
    """
    path = os.path.join(root, PUBLISHED, version, "notes.md")
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as fh:
        return [*fh.read().strip().splitlines(), ""]


def render_page(root: str = ".") -> str:
    """The whole of docs/benchmarks.md, as text."""
    data = page_data(root)
    versions = data["versions"]
    if not versions:
        return "# Benchmarks\n\n_No published numbers yet._\n"
    latest = versions[-1]
    m = data["meta"][latest]
    rows = {r["id"]: r for r in data["rows"]}
    pmeta = _raw_releases(os.path.join(root, PUBLISHED))[-1][2]
    L = [
        "<!-- generated by `make bench-docs`"
        " (scripts/bench_report.py --page); don't hand-edit. The labels"
        " come from benchmarks/labels.toml -->",
        "# Benchmarks",
        "",
        "How fast is doppler, and is it getting faster? These are"
        " single-machine numbers measured by hand for each release, not in"
        " CI. Each release is measured in two builds: **portable** is the"
        " PyPI wheel, and **native** is built from source for this CPU"
        " ([builds](#builds)). The trend under each number covers every"
        " release measured on this machine.",
        "",
        f"**{latest}** — measured"
        f" {(m.get('measured_at') or '?')[:10]} on **{m.get('cpu') or '?'}**,"
        f" doppler `{m.get('commit') or '?'}`, compiled with"
        f" `{m.get('compiler') or '?'}`, host kernel"
        f" `{m.get('kernel') or '?'}`"
        + (
            f"; fastest core class only (cpus"
            f" {_cpu_ranges(pmeta['pinned_cpus'])})"
            if pmeta.get("pinned_cpus")
            else ""
        )
        + ". Releases are compiled and run in a"
        " [container](dev/contributing/benchmarking.md"
        "#measuring-in-the-bench-image-make-ci-bench-interleaved), so the"
        " compiler is the container's and the kernel is the machine's. Two"
        " releases measured in it have the same compiler and libraries, but"
        " the kernel can differ, and rows that use files depend on it most.",
        "",
        *release_notes(root, latest),
        '<div class="dp-bench" id="dp-bench-rate"></div>',
        "",
        "## At a glance",
        "",
        '<div class="dp-bench" id="dp-bench-cards"></div>',
        "",
        "| benchmark | portable | native | %Δ |",
        "| --- | ---: | ---: | ---: |",
    ]
    for i, rid in enumerate(data["head"], 1):
        r, lab = rows[rid], data["labels"][rid]
        p, n = r["p"][-1], r["n"][-1]
        src = fmt_pct(p / n - 1) if p and n else "—"
        L.append(
            f"| [{lab['name']}](#d{i}) | {_fmt_row(r, p)} |"
            f" {_fmt_row(r, n)} | {src} |"
        )
    L += [
        "",
        "## Every benchmark, by family",
        "",
        f"{len(rows)} benchmarks, grouped by family. Click a row for its"
        " chart across releases, its unit and how to reproduce it.",
        "",
        '<div class="dp-bench" id="dp-bench-browser"></div>',
        "",
        "<noscript>The family tables and charts need JavaScript. The numbers"
        " themselves are in <code>benchmarks/published/</code>.</noscript>",
        "",
    ]
    L += _transport_section(latest, root)
    L += [
        "## Notes and definitions",
        "",
        "### Headline kernels",
        "",
    ]
    for i, rid in enumerate(data["head"], 1):
        lab = data["labels"][rid]
        L.append(
            f'{i}. <span id="d{i}"></span>**{lab["name"]}.** {lab["def"]}'
            f" `{rid.split(':', 1)[1]}`"
        )
    L += [
        "",
        "### Terms",
        "",
        '<span id="builds"></span>**Builds.** *portable* is the shipped'
        " wheel; *native* is `-DDOPPLER_NATIVE=ON` (`-march=native`), built"
        " from source for this CPU. The two are measured interleaved,"
        " alternating runs, keeping each benchmark's minimum over the passes"
        " that measured it.",
        "",
        '<span id="pct-delta"></span>**%Δ.** How much faster the native'
        " build is than the wheel on the same benchmark: portable time ÷"
        " native time − 1. Kernels that vectorize gain the most;"
        " call-overhead-bound rows sit near 0%.",
        "",
        '<span id="since-last"></span>**Since last.** Portable speed against'
        " the previous release that measured the row. Changes under 5% are"
        " gray: `make bench-interleaved` measures a row again only when the"
        " row, or another row of its file, is more than 5% slower or more than"
        " 5% faster than its previous published number, or has none, so a"
        " smaller change may rest on one measurement. Across"
        " a [break](#trend) the two are different quantities, and it reads"
        " *break*.",
        "",
        '<span id="trend"></span>**Trend.** One point per release, portable'
        " build, drawn as speed (higher is faster). A gap is a release that"
        " did not measure the row, or measured it faster than"
        f" {CEILING_MSA_S / 1000:.0f} GSa/s: a hollow benchmark, not a fast"
        " kernel. A dashed line is a *break*: a release where the row's value"
        " changed meaning, so the line breaks rather than draw a jump that is"
        " not real. A C row breaks where its recorded unit changed; a release"
        " from before C rows recorded one (before v0.73.0) has only its"
        " round to go on, so there a round that changed size breaks. A"
        " Python row breaks where the rate it records changed, per call one"
        " release and per bit the next.",
        "",
        '<span id="units"></span>**Units.** Every row that processes a'
        " stream reads in **samples per second**: input samples consumed,"
        " whatever the row's own unit. An FFT bin, a one-sample `step()` and"
        " an input sample count 1; an input pair counts 2; a frame counts its"
        " `nfft`; a Python call over a 64k block counts 65,536. Rows whose"
        " input is not samples read in their own rate: symbols, bits or"
        " codewords per second. Setup and control calls (create, reset,"
        " retune, configure) and read-outs (a spectrum read once per display"
        " refresh, a window built once and cached) are not stream rates and"
        " read as time per call. The count comes from the row's label, else"
        " its recorded unit, else its name -- a frame's `nfft`, a `64k`"
        " block, a one-sample `step` -- and a count read from the name says"
        " *inferred*.",
        "",
        '<span id="headroom"></span>**Headroom.** Throughput ÷ your sample'
        " rate, for stream rows. ×1 is exactly real time on this machine,"
        " portable build, on one core unless the row says otherwise (a `_t4`"
        " row fans across 4 threads): green is ×1.5 or more, amber between"
        " ×1 and ×1.5, red falls behind. A receiver is a chain: its headroom"
        " is set by its slowest stage, and the stages share the core.",
        "",
        '<span id="threaded-rows"></span>**Threaded rows.** Like every row,'
        " a threaded one (`_t4`, or `threads=4` in its ID) is the best of its"
        " passes. For work cut into small shares that hides a cost: the best"
        " pass is one where the helpers were quick to wake, and the typical"
        " call can be slower than one thread. The threads guide shows"
        " [a call where it is](guide/threads.md"
        "#two-passes-one-of-them-too-small). Decide a thread count from the"
        " guide and your own machine, not from these rows.",
        "",
        '<span id="files"></span>**Files.** After v0.93.0, a row that writes a'
        " file is measured twice, and its name says which: *in memory*"
        " (`medium=memory`, a tmpfs folder) or *on disk* (`medium=disk`, a"
        " folder on a disk filesystem). *On disk* goes through the system's"
        " cache: nothing forces the data out to the device, so it is what a"
        " program that writes a file sees, not the device's speed. A row that"
        " reads a file takes it from disk and gets its bytes from that same"
        " cache. Until v0.93.0 one row covered both. Its history is split at"
        " v0.90.0, the first release measured in the container, where the"
        " files moved from memory to disk;"
        " [what that rests on](dev/contributing/benchmarking.md"
        "#a-benchmark-that-writes-a-file).",
        "",
    ]
    libm = [
        f"`{rid.split(':', 1)[1]}`" + (" (Python)" if rid[0] == "p" else "")
        for rid, lab in read_labels(root).items()
        if lab.get("libm") and rid in rows
    ]
    if libm:
        L += [
            '<span id="libm"></span>**Math-library rows.** These functions'
            " spend about half their time or more in the system's math"
            " library (`libm`), so they run at a different speed on another"
            f" system with the same doppler: {', '.join(libm)}.",
            "",
        ]
    L += [
        '<span id="row-ids"></span>**Row IDs.** The small monospace line'
        " under each name is the benchmark's own ID: what"
        ' `make bench BENCH_ARGS="--c-only <component>"` (C) or'
        " `make bench-python` (Python) reports it as.",
        "",
    ]
    blob = {
        k: v
        for k, v in data.items()
        if k != "problems" and not k.startswith("_")
    }
    # ASCII-only JSON is a JavaScript expression (U+2028 and U+2029 arrive
    # as \u escapes), so the assignment needs no attribute; see PAGE_DATA.
    payload = json.dumps(blob, separators=(",", ":"), sort_keys=True)
    # `</` cannot appear inside a <script> element, and JSON allows `\/`.
    payload = payload.replace("</", "<\\/")
    L.append(f"<script>window.{PAGE_DATA} = {payload};</script>")
    return "\n".join(L).rstrip("\n") + "\n"


def cmd_page(out_path, check=False, root=".") -> int:
    """Write docs/benchmarks.md, or with ``check`` compare against it.

    Writing (`make bench-docs`, at a release) runs the whole label gate,
    so a dead label -- a retired row, a renamed one -- shows there. The
    ``check`` path (`docs-check`, the Docs job's depth-1 checkout) skips
    the one question that needs history; `make lint` asks it.
    """
    bad = label_problems(root, history=not check)
    if bad:
        for b in bad:
            print(f"bench-labels: {b}")
        return 1
    text = render_page(root)
    if check:
        target = out_path or "docs/benchmarks.md"
        try:
            with open(os.path.join(root, target), encoding="utf-8") as fh:
                have = fh.read()
        except OSError:
            have = None
        if have == text:
            print(f"bench-docs: {target} matches the published snapshots")
            return 0
        print(
            f"bench-docs: {target} is stale against benchmarks/published "
            "or benchmarks/labels.toml -- run `make bench-docs`"
        )
        return 1
    if out_path:
        with open(os.path.join(root, out_path), "w", encoding="utf-8") as fh:
            fh.write(text)
        print(f"wrote {out_path}")
    else:
        print(text, end="")
    return 0


def _transport_section(version, root="."):
    """Render the wire-transport benchmark (scripts/bench_stream.py) if a
    ``stream.json`` was captured for this release. Absent on releases predating
    the transport bench — silently skipped.

    Releases through v0.27.0 measured ZMQ alongside NATS ("zmq" key present);
    ZMQ was subsequently removed, so newer snapshots carry only "nats". Both
    shapes render here — the table's columns follow whatever transports are
    actually present in the snapshot."""
    path = os.path.join(root, PUBLISHED, version, "stream.json")
    if not os.path.exists(path):
        return []
    with open(path) as fh:
        snap = json.load(fh)
    t = snap.get("transports", {})
    if not t:
        return []
    cfg = snap.get("config", {})

    def cell(transport, sec, key):
        v = t.get(transport, {}).get(sec, {}).get(key)
        if v is None:
            return "—"
        return f"{v:,.1f}" if v < 1000 else f"{v:,.0f}"

    has_zmq = "zmq" in t
    has_nats = "nats" in t
    rows = [
        ("firehose throughput — MSa/s", "firehose", "tput_msa_s"),
        ("firehose throughput — MB/s", "firehose", "tput_mb_s"),
        ("status-plane RTT mean — µs", "reqrep", "rtt_mean_us"),
        ("status-plane RTT p99 — µs", "reqrep", "rtt_p99_us"),
    ]
    L = [
        "## Transport (P0)",
        "",
        "Wire throughput and control-plane latency, measured by the "
        "`bench_stream` C harness "
        f"(block = {cfg.get('block_size', '?')} CF32 samples, "
        f"{cfg.get('num_blocks', '?')} frames, best of "
        f"{cfg.get('passes', '?')} passes).",
        "",
    ]
    if has_zmq:
        L.append(
            "- **ZMQ** — brokerless PUSH/PULL over TCP loopback (removed "
            "after v0.27.0; retained here only for releases that measured "
            "it)."
        )
    L.append(
        "- **NATS** — the durable JetStream work-queue tier (server-acked "
        "publish + explicit-ack pull). Its throughput reflects the cost of "
        "exactly-once durability, not overhead."
    )
    L.append("")
    if has_zmq:
        L.append(
            f"| metric | ZMQ | {'NATS (JetStream)' if has_nats else 'NATS'} |"
        )
        L.append("| --- | ---: | ---: |")
        for label, sec, key in rows:
            nats = cell("nats", sec, key) if has_nats else "—"
            L.append(f"| {label} | {cell('zmq', sec, key)} | {nats} |")
    else:
        L.append("| metric | NATS (JetStream) |")
        L.append("| --- | ---: |")
        for label, sec, key in rows:
            L.append(f"| {label} | {cell('nats', sec, key)} |")
    L += [
        "",
        "> JetStream is store-and-forward, so the harness one-way *firehose* "
        "latency degenerates to queue residency there and is omitted; the "
        "status-plane REQ/REP RTT is the comparable latency figure. Captured "
        "with `make bench-stream` (a broker is started and torn down "
        "automatically).",
        "",
    ]
    return L


# ── stdout comparison (portable trend, quick check) ──────────────────────────


def cmd_compare(published) -> int:
    versions = list(published)
    if len(versions) < 2:
        print(
            "Need ≥2 published releases to compare. "
            f"Have: {versions or 'none'}."
        )
        return 1
    prev, cur = versions[-2], versions[-1]
    for suite in SUITES:
        pcur = (
            published[cur].get("portable", {}).get("suites", {}).get(suite, {})
        )
        pprev = (
            published[prev]
            .get("portable", {})
            .get("suites", {})
            .get(suite, {})
        )
        rows = []
        for k, e in pcur.items():
            if e["msas"] and k in pprev and pprev[k]["msas"]:
                a, b = pprev[k]["msas"], e["msas"]
                rows.append((e["disp"], a, b, (b - a) / a * 100))
        if not rows:
            continue
        rows.sort(key=lambda r: -abs(r[3]))
        print(
            f"\n=== {SUITE_LABEL[suite]} portable: {cur} vs {prev} (MSa/s) ==="
        )
        for disp, a, b, pct in rows[:25]:
            flag = " ⚠" if pct < -10 else (" ✓" if pct > 10 else "")
            print(
                f"{disp:42}  {fmt_tput(a):>11}  {fmt_tput(b):>11}  "
                f"{pct:>+6.1f}%{flag}"
            )
    return 0


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument(
        "--bench-ready",
        nargs=3,
        metavar=("UV", "VERSION", "IMAGE"),
        help="prove the uv at UV (the absolute path) is VERSION and pull "
        "IMAGE by digest: bench_ready(), what make bench-ready runs",
    )
    p.add_argument(
        "--pull-deadline",
        type=int,
        default=1200,
        help="with --bench-ready: seconds per image pull attempt",
    )
    p.add_argument(
        "--page",
        action="store_true",
        help="render the docs page from benchmarks/published/",
    )
    p.add_argument("--out", default=None, help="write --page here")
    p.add_argument(
        "--check",
        action="store_true",
        help="with --page: fail unless --out already holds the page",
    )
    p.add_argument(
        "--check-labels",
        action="store_true",
        help="fail unless every published row is labelled or exempt",
    )
    p.add_argument(
        "--base",
        default=None,
        help="with --check-labels: the exempt list may not grow past "
        "this ref's merge base",
    )
    p.add_argument(
        "--publish",
        metavar="VERSION",
        help="stamp THIS machine's latest run into published/",
    )
    p.add_argument("--build", choices=BUILDS, default="portable")
    p.add_argument(
        "--python-change",
        action="store_true",
        help=f"with --publish: the interpreter differs from the last "
        f"published set on purpose ({PYTHON_CHANGE_ENV}=1 on make); it is "
        "recorded in doppler_meta.interpreter_changed",
    )
    p.add_argument(
        "--fix-labels",
        action="store_true",
        help="delete the legacy-unit and exempt lines the label gate "
        "only wants deleted",
    )
    p.add_argument(
        "--check-pr-rows",
        nargs="+",
        metavar="ROWS",
        help="fail unless every row these rows files hold (what a pull "
        "request's CI measured) is labelled or exempt, with a unit its "
        "label agrees with",
    )
    p.add_argument(
        "--check-publish",
        action="store_true",
        help="fail on a Python bench rate key bench_report cannot read "
        "(#3540), or a published set that records the machine's "
        "hostname (#3545)",
    )
    a = p.parse_args()
    if a.check_publish:
        bad = rate_key_problems("src") + published_machine_problems(".")
        for b in bad:
            print(f"bench-publish: {b}")
        if not bad:
            print(
                "bench-publish: every Python rate key is one the report "
                "reads, and no set after "
                f"v{'.'.join(map(str, LAST_SET_WITH_NODE))} names its machine"
            )
        return 1 if bad else 0
    if a.check_pr_rows:
        bad, n = pr_row_problems(".", a.check_pr_rows)
        for b in bad:
            print(f"bench-labels-pr: {b}")
        if not bad:
            print(
                f"bench-labels-pr: all {n} row(s) this run measured are "
                "labelled or exempt"
            )
        return 1 if bad else 0
    if a.fix_labels:
        for line in fix_labels(".") or ["nothing to delete"]:
            print(f"bench-labels-fix: {line}")
        return 0
    if a.publish:
        return cmd_publish(a.publish, a.build, a.python_change)
    if a.check_labels:
        bad = label_problems(".", a.base) + unit_family_problems(".")
        for b in bad:
            print(f"bench-labels: {b}")
        if not bad:
            data = page_data(".")
            v = data["versions"][-1] if data["versions"] else None
            pending, _ = unpublished_labels(
                ".",
                read_labels("."),
                {r["id"] for r in data["rows"]},
                v,
                (data["meta"].get(v) or {}).get("commit"),
            )
            print(
                "bench-labels: every published row is labelled or exempt"
                + (
                    f"; {len(pending)} label(s) wait for the first release"
                    " that measures their row"
                    if pending
                    else ""
                )
            )
        return 1 if bad else 0
    if a.bench_ready:
        uv, version, image = a.bench_ready
        return 1 if bench_ready(uv, version, image, a.pull_deadline) else 0
    if a.page:
        return cmd_page(a.out, check=a.check)
    return cmd_compare(load_published())


if __name__ == "__main__":
    raise SystemExit(main())
