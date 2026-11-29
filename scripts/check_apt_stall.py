#!/usr/bin/env python3
"""Gate: every apt-get in a Dockerfile fails a stalled mirror fast and retries.

The Makefile's APT_STALL_CONFIG (``Acquire::*::Timeout`` 30 s,
``Acquire::Retries`` 3) is how doppler survives a mirror that stalls or
refuses: apt itself notices "no bytes for 30 seconds" and retries,
resuming. ``make apt-stall-config`` writes it on the CI HOST, but a
``docker build`` never reads the host's apt.conf. So every apt-get inside
a Dockerfile ran with apt's defaults: no retry, a 120 s timeout. On
2026-11-29 one refused connection to security.ubuntu.com, inside
Dockerfile.examples' ``dev-base`` stage, failed train #3434's ``Docker``
job.

The values are declared ONCE, in the Makefile (APT_TIMEOUT_S, APT_RETRIES),
which derives both the host drop-in and APT_OPTS, the same values as
``apt-get -o`` flags. Dockerfiles take APT_OPTS as a build-arg. The rules,
over every tracked Dockerfile (``Dockerfile*`` or ``*.Dockerfile``):

1. An apt-get that reaches the network (update, install, upgrade,
   dist-upgrade, full-upgrade, build-dep, source, download) carries
   ``$APT_OPTS`` / ``${APT_OPTS}``, or literal ``-o`` options with exactly
   APT_OPTS's values. The literal form is for a pinned-image source
   (docker/ci.Dockerfile), where a change forces an image repin; its values
   are still held to the one declaration, so the two cannot drift.
2. A Dockerfile that uses ``$APT_OPTS`` declares ``ARG APT_OPTS``.
3. Every build of such a Dockerfile passes ``APT_OPTS=``: a Makefile
   ``docker build -f <file>`` (a ``$(VAR)`` resolved from a ``VAR :=``
   line), and a workflow ``docker/build-push-action`` step whose ``file:``
   is it. A release-only build that forgot it would fail at release.

Usage:  python3 scripts/check_apt_stall.py --opts "$(APT_OPTS)" [--root DIR]
Exit 0 when every rule holds.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_curl_fail import command_at, logical_lines

ROOT = Path(__file__).resolve().parent.parent

#: apt-get subcommands that fetch from a mirror.
NETWORK = frozenset(
    [
        "update",
        "install",
        "upgrade",
        "dist-upgrade",
        "full-upgrade",
        "build-dep",
        "source",
        "download",
    ]
)
_APT = command_at("apt-get")
_END = re.compile(r"\s(?:\|\|?|&&|;)\s|\)")
_SPLIT = re.compile(r"&&|\|\|?|;")
_USES = re.compile(r"\$\{?APT_OPTS\b")
_OPT = re.compile(r"-o\s*(Acquire::[\w:]+)=(\S+)")


def parse_opts(opts: str) -> dict[str, str]:
    """APT_OPTS's ``-o Key=Value`` pairs, which must name Acquire::Retries."""
    want = dict(_OPT.findall(opts))
    if "Acquire::Retries" not in want:
        raise SystemExit(
            f"check_apt_stall: --opts names no Acquire::Retries: {opts!r}"
        )
    return want


def dockerfiles(root: Path) -> list[Path]:
    """Tracked-tree Dockerfiles, skipping build trees and virtualenvs."""
    skip = {".git", ".venv", "build", "node_modules"}
    return sorted(
        f
        for f in root.rglob("*")
        if f.is_file()
        and (f.name.startswith("Dockerfile") or f.name.endswith(".Dockerfile"))
        and not any(
            p in skip or p.startswith("build-")
            for p in f.relative_to(root).parts
        )
    )


def _apt_problem(args: str, want: dict[str, str]) -> str | None:
    """Why one apt-get invocation's arguments break rule 1, or None."""
    args = _END.split(args, maxsplit=1)[0]
    # the subcommand is the first word not consumed by an option's value
    toks = args.split()
    sub = None
    i = 0
    while i < len(toks):
        t = toks[i]
        if t == "-o":
            i += 2
            continue
        # an expansion ($APT_OPTS, $FLAGS) is never the subcommand
        if not t.startswith(("-", "$")):
            sub = t
            break
        i += 1
    if sub not in NETWORK:
        return None
    if _USES.search(args):
        return None
    have = dict(_OPT.findall(args))
    if "Acquire::Retries" not in have:
        return "no $APT_OPTS and no Acquire::Retries"
    diff = {k: (have.get(k), v) for k, v in want.items() if have.get(k) != v}
    if diff:
        shown = ", ".join(f"{k}={h} (want {v})" for k, (h, v) in diff.items())
        return f"literal options differ from APT_OPTS: {shown}"
    return None


def check_dockerfile(f: Path, root: Path, want: dict[str, str]) -> list[str]:
    """Rules 1 and 2 over one Dockerfile."""
    rel = f.relative_to(root).as_posix()
    text = f.read_text(encoding="utf-8")
    bad = []
    for n, line in logical_lines(text):
        # one command at a time: the pattern's group runs to the end of the
        # line, so `apt-get update && apt-get install` would otherwise be
        # judged by its first command alone
        for seg in _SPLIT.split(line):
            for m in _APT.finditer(seg):
                why = _apt_problem(m.group(1), want)
                if why:
                    cmd = " ".join(("apt-get" + m.group(1)).split())[:80]
                    bad.append(f"{rel}:{n}: {why}: {cmd}")
    if _USES.search(text) and not re.search(
        r"^\s*ARG\s+APT_OPTS\b", text, re.M
    ):
        bad.append(f"{rel}: uses $APT_OPTS but declares no ARG APT_OPTS")
    return bad


def _make_vars(text: str) -> dict[str, str]:
    """Simple ``VAR := value`` / ``VAR = value`` assignments."""
    return {
        m.group(1): m.group(2).strip()
        for m in re.finditer(
            r"^([A-Z_][A-Z0-9_]*)\s*:?=\s*(\S.*)$", text, re.M
        )
    }


def check_builds(root: Path, users: set[str]) -> list[str]:
    """Rule 3: every build of a Dockerfile in ``users`` passes APT_OPTS."""
    bad = []
    mk = root / "Makefile"
    if mk.is_file():
        text = mk.read_text(encoding="utf-8")
        mvars = _make_vars(text)
        for n, line in logical_lines(text):
            for m in re.finditer(r"docker build\s+-f\s+(\S+)", line):
                path = re.sub(
                    r"\$\((\w+)\)",
                    lambda v: mvars.get(v.group(1), v.group(0)),
                    m.group(1),
                )
                if path in users and "APT_OPTS=" not in line:
                    bad.append(
                        f"Makefile:{n}: docker build -f {path} "
                        "passes no APT_OPTS"
                    )
    for w in sorted((root / ".github" / "workflows").glob("*.y*ml")):
        doc = yaml.safe_load(w.read_text(encoding="utf-8")) or {}
        for jname, job in (doc.get("jobs") or {}).items():
            for step in job.get("steps") or []:
                if not str(step.get("uses", "")).startswith(
                    "docker/build-push-action"
                ):
                    continue
                with_ = step.get("with") or {}
                path = str(with_.get("file", "")).lstrip("./")
                if path in users and "APT_OPTS=" not in str(
                    with_.get("build-args", "")
                ):
                    bad.append(
                        f"{w.relative_to(root).as_posix()}: job {jname}: "
                        f"build-push-action of {path} passes no APT_OPTS"
                    )
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--opts", required=True, help="the Makefile's APT_OPTS")
    ap.add_argument("--root", type=Path, default=ROOT)
    a = ap.parse_args()
    root = a.root.resolve()
    want = parse_opts(a.opts)
    files = dockerfiles(root)
    if not files:
        print("check_apt_stall: no Dockerfiles found -- nothing was checked")
        return 1
    bad: list[str] = []
    users: set[str] = set()
    for f in files:
        bad += check_dockerfile(f, root, want)
        if _USES.search(f.read_text(encoding="utf-8")):
            users.add(f.relative_to(root).as_posix())
    bad += check_builds(root, users)
    for b in bad:
        print(f"check_apt_stall: {b}")
    if bad:
        print(
            "\n  A docker build never reads the host's apt.conf, so an apt-get"
            " there\n  runs with no retry. Pass the Makefile's APT_OPTS:"
            " `ARG APT_OPTS`, then\n  `apt-get $APT_OPTS update`, and"
            ' `--build-arg "APT_OPTS=$(APT_OPTS)"` at\n  every build of it.'
        )
        return 1
    print(
        f"check_apt_stall: OK -- {len(files)} Dockerfile(s), every apt-get"
        f" retries; {len(users)} take APT_OPTS, and every build passes it"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
