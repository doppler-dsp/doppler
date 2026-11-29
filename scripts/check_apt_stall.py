#!/usr/bin/env python3
"""Gate: every apt-get in a Dockerfile fails a stalled mirror fast and retries.

The Makefile's APT_STALL_CONFIG is how doppler survives a mirror that
stalls or goes away. ``Acquire::*::Timeout`` 30 s fails a stalled
connection fast. ``Acquire::Retries``, with apt's backoff of min(2^k, 30) s
before retry k, rides out an outage, and the count is derived from the
outage it must cover (the Makefile says how). ``APT::Update::Error-Mode=any``
makes a failed index fetch fail the update. ``make apt-stall-config``
writes it on the CI HOST, but a ``docker build`` never reads the host's
apt.conf.

On 2026-11-29 train #3434's ``Docker`` job (job 141279958291,
Dockerfile.examples' ``dev-base`` stage) failed this way:
archive.ubuntu.com timed out, then security.ubuntu.com failed. apt
retried each index 3 times, its default since 2.3.2, over 104 s, then
``apt-get update`` exited 0 with a ``W:`` line, and the install behind it
failed on "Unable to locate package".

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
4. A container started with ``docker run`` never reads the host's apt.conf
   either (#3437 review: package-linux-smoke runs apt in stock distros).
   A shell script a container run launches (``docker``/``podman``/
   ``$CONTAINER`` ``run``, directly or through a shell function that wraps
   one) and that runs a network apt-get sources tests/install/apt-stall.sh
   before its first one, which writes the Makefile's APT_STALL_CONFIG as a
   drop-in; and the launch, or the wrapper's definition, passes
   ``APT_STALL_CONFIG``. A script only a walk replays (build-apt-deps.sh)
   runs under that walk's drop-in and is not held itself.
5. The declaration itself: APT_OPTS names Acquire::Retries,
   Acquire::Retries::Delay::Maximum and APT::Update::Error-Mode=any; the
   host drop-in (``--conf``, APT_STALL_CONFIG) holds exactly the same
   pairs; and Acquire::Retries is the fewest retries whose backoff,
   sum of min(2^k, Delay::Maximum), covers ``--floor`` seconds.
6. bootstrap.toml's ``o='...'`` literal, which a ``cmd`` carries because
   it runs verbatim, holds exactly APT_OPTS's values.
7. A Dockerfile stage on an apt older than 2.3 (stretch, buster, bullseye,
   bionic, focal) has no retry backoff and exits 0 on a failed fetch, and
   ignores Error-Mode. Its ``apt-get update`` runs in an ``until`` loop
   that reads Acquire::Retries and Delay::Maximum out of $APT_OPTS, sleeps
   min(2^k, max) and fails on a ``W:``/``E:`` line.
8. No RUN in a Dockerfile holds ``<<``: BuildKit reads it as a heredoc
   opener (an arithmetic shift in the buster loop failed the image build).

Usage:  python3 scripts/check_apt_stall.py --opts "$(APT_OPTS)"
            --conf "$$APT_STALL_CONFIG" --floor N [--root DIR]
Exit 0 when every rule holds.
"""

from __future__ import annotations

import argparse
import re
import subprocess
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
_OPT = re.compile(r"-o\s*((?:Acquire|APT)::[\w:-]+)=([^\s']+)")
_CONF = re.compile(r'^\s*((?:Acquire|APT)::[\w:-]+)\s+"([^"]*)";\s*$', re.M)
#: The keys the declaration must name (rule 5).
REQUIRED = ("Acquire::Retries", "Acquire::Retries::Delay::Maximum")
ERROR_MODE = "APT::Update::Error-Mode"


def parse_opts(opts: str) -> dict[str, str]:
    """APT_OPTS's ``-o Key=Value`` pairs, which must name Acquire::Retries."""
    want = dict(_OPT.findall(opts))
    if "Acquire::Retries" not in want:
        raise SystemExit(
            f"check_apt_stall: --opts names no Acquire::Retries: {opts!r}"
        )
    return want


def retries_for(floor_s: float, delay_max_s: int) -> int:
    """Fewest apt retries whose backoff covers @p floor_s seconds.

    apt >= 2.3 waits ``min(2**k, delay_max_s)`` seconds before retry k
    (apt 2.8.3, apt-pkg/acquire-worker.cc:644-651). The time the failed
    attempts themselves take is not counted, so the covered window is at
    least the sum.

    >>> retries_for(104, 30)  # 1+2+4+8+16+30+30+30 = 121
    8
    >>> retries_for(7, 30)  # apt's default of 3: 1+2+4
    3
    """
    n, total = 0, 0
    while total < floor_s:
        total += min(1 << n, delay_max_s)
        n += 1
    return n


def check_declaration(
    want: dict[str, str], conf: str, floor_s: float
) -> list[str]:
    """Rule 5: the declaration names its keys, both lists agree, N derives."""
    bad = [f"APT_OPTS names no {k}" for k in REQUIRED if k not in want]
    if want.get(ERROR_MODE) != "any":
        bad.append(f"APT_OPTS does not set {ERROR_MODE}=any")
    have = dict(_CONF.findall(conf))
    if have != want:
        only = sorted(set(have.items()) ^ set(want.items()))
        bad.append(
            "APT_STALL_CONFIG and APT_OPTS differ: "
            + ", ".join(f"{k}={v}" for k, v in only)
        )
    if bad:
        return bad
    n = int(want["Acquire::Retries"])
    cap = int(want["Acquire::Retries::Delay::Maximum"])
    need = retries_for(floor_s, cap)
    if n != need:
        bad.append(
            f"Acquire::Retries={n}, but the fewest retries whose backoff "
            f"covers the {floor_s:g} s floor at a {cap} s cap is {need}"
        )
    return bad


_BOOT_O = re.compile(r"\bo='([^']*)'")


def check_bootstrap(root: Path, want: dict[str, str]) -> list[str]:
    """Rule 6: bootstrap.toml's literal apt options equal APT_OPTS's."""
    f = root / "bootstrap.toml"
    if not f.is_file():
        return []
    bad = []
    for n, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
        if "apt-get" not in line:
            continue
        for m in _BOOT_O.finditer(line):
            have = dict(_OPT.findall(m.group(1)))
            if have != want:
                only = sorted(set(have.items()) ^ set(want.items()))
                bad.append(
                    f"bootstrap.toml:{n}: literal apt options differ from "
                    "APT_OPTS: " + ", ".join(f"{k}={v}" for k, v in only)
                )
    return bad


#: Releases whose apt predates 2.3: no retry backoff, no Error-Mode.
OLD_APT = re.compile(
    r"\b(?:stretch|buster|bullseye|bionic|focal)\b"
    r"|\bdebian:(?:9|10|11)\b|\bubuntu:(?:18|20)\.04\b"
)
_FROM = re.compile(r"^\s*FROM\s+(\S+)", re.M | re.I)
_LOOP = (
    re.compile(r"\buntil\s+apt-get\s+\$\{?APT_OPTS\b[^\n]*\bupdate\b"),
    re.compile(r"Acquire::Retries="),
    re.compile(r"Acquire::Retries::Delay::Maximum="),
    re.compile(r"grep\s+-q\s+'\^\[WE\]:'"),
    re.compile(r"\bsleep\b"),
)


def check_old_apt(f: Path, root: Path) -> list[str]:
    """Rule 7: an old-apt stage's update runs in the bounded loop."""
    rel = f.relative_to(root).as_posix()
    text = f.read_text(encoding="utf-8")
    starts = list(_FROM.finditer(text))
    bad = []
    for i, m in enumerate(starts):
        if not OLD_APT.search(m.group(1)):
            continue
        end = starts[i + 1].start() if i + 1 < len(starts) else len(text)
        stage = text[m.start() : end]
        if not re.search(r"apt-get[^\n]*\bupdate\b", stage):
            continue
        joined = re.sub(r"\\\n", " ", stage)
        missing = [p.pattern for p in _LOOP if not p.search(joined)]
        if missing:
            n = text[: m.start()].count("\n") + 1
            bad.append(
                f"{rel}:{n}: FROM {m.group(1)} runs an apt older than 2.3 "
                "(no retry backoff; update exits 0 on a failed fetch), and "
                "its update is not in the bounded loop: missing "
                + ", ".join(missing)
            )
    return bad


def tracked(root: Path) -> list[Path]:
    """The files git tracks under @p root, never the working tree.

    A walk of the filesystem also finds what git does not hold: a nested
    worktree's copies (``.claude/worktrees/*/deploy/docker/...``), a build
    tree, a virtualenv. A stale copy there turned the gate red on a branch
    whose tracked tree was clean, so the gate reads ``git ls-files``.
    """
    out = subprocess.run(
        ["git", "-C", str(root), "ls-files", "-z"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    return sorted(root / p for p in out.split("\0") if p)


def dockerfiles(root: Path) -> list[Path]:
    """Tracked Dockerfiles: ``Dockerfile*`` or ``*.Dockerfile``."""
    return [
        f
        for f in tracked(root)
        if f.is_file()
        and (f.name.startswith("Dockerfile") or f.name.endswith(".Dockerfile"))
    ]


def _tracked_sh(root: Path) -> list[Path]:
    """Tracked shell scripts under scripts/ and tests/."""
    return [
        f
        for f in tracked(root)
        if f.suffix == ".sh"
        and f.relative_to(root).parts[0] in ("scripts", "tests")
        and f.is_file()
    ]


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
    # BuildKit's Dockerfile frontend reads a `<<` in a RUN as a heredoc
    # opener: `d=$((1 << k))` in the buster loop made `make glibc-image`
    # fail with "unterminated heredoc" while the same text ran fine as
    # shell (train #3460). No Dockerfile here uses a heredoc.
    for n, line in logical_lines(text):
        if re.match(r"\s*RUN\b", line, re.I) and "<<" in line:
            bad.append(
                f"{rel}:{n}: `<<` in a RUN, which BuildKit reads as a "
                "heredoc opener; write the shift as a running product"
            )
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


_RUN = re.compile(
    r"""(?:\bdocker|\bpodman|"\$CONTAINER"|\$CONTAINER\b|\$\(CONTAINER\))"""
    r"\s+run\b"
)
_SCRIPT = re.compile(r"([\w./$()-]*?([\w.-]+\.sh))\b")
_SOURCES = re.compile(r"^\s*(?:\.|source)\s+\S*apt-stall\.sh\b", re.M)
_FUNC = re.compile(r"^\s*([A-Za-z_]\w*)\s*\(\)\s*\{(.*)$")


def _first_network_apt(text: str) -> int | None:
    """Line of a shell script's first network apt-get, or None."""
    for n, line in logical_lines(text):
        for seg in _SPLIT.split(line):
            for m in _APT.finditer(seg):
                # want={"Acquire::Retries": ""} so any network call reports
                if _apt_problem(m.group(1), {"Acquire::Retries": ""}):
                    return n
    return None


def _launch_files(root: Path) -> list[Path]:
    """The Makefile and tracked shell scripts: where a container is run."""
    out = [root / "Makefile"] if (root / "Makefile").is_file() else []
    return out + _tracked_sh(root)


def check_runs(root: Path) -> tuple[list[str], int]:
    """Rule 4 (problems, launches checked): container-run apt scripts."""
    by_name: dict[str, Path] = {}
    for f in _tracked_sh(root):
        by_name.setdefault(f.name, f)
    bad, seen = [], set()
    launches = 0
    for lf in _launch_files(root):
        rel = lf.relative_to(root).as_posix()
        text = lf.read_text(encoding="utf-8")
        lines = logical_lines(text)
        # shell functions that wrap a container run, and whether they pass it
        wraps = {}
        for _, line in lines:
            fm = _FUNC.match(line)
            if fm and _RUN.search(fm.group(2)):
                wraps[fm.group(1)] = "APT_STALL_CONFIG" in fm.group(2)
        for n, line in lines:
            if _FUNC.match(line):
                continue
            # a wrapper called at any command position: `run ...`, but also
            # `if ! run ...; then`, docs-walk-host.sh's form
            called = [w for w in wraps if command_at(w).search(line)]
            direct = bool(_RUN.search(line))
            if not direct and not called:
                continue
            passes = "APT_STALL_CONFIG" in line or any(
                wraps[w] for w in called
            )
            for sm in _SCRIPT.finditer(line.split(" run", 1)[-1]):
                script = by_name.get(sm.group(2))
                if script is None or script == lf:
                    continue
                stext = script.read_text(encoding="utf-8")
                apt_at = _first_network_apt(stext)
                if apt_at is None:
                    continue
                srel = script.relative_to(root).as_posix()
                launches += 1
                if not passes:
                    bad.append(
                        f"{rel}:{n}: runs {srel} (apt-get at :{apt_at}) "
                        "and passes no -e APT_STALL_CONFIG"
                    )
                if srel in seen:
                    continue
                seen.add(srel)
                src = _SOURCES.search(stext)
                src_at = stext[: src.start()].count("\n") + 1 if src else None
                if src_at is None or src_at > apt_at:
                    bad.append(
                        f"{srel}: apt-get at :{apt_at} before it sources "
                        "tests/install/apt-stall.sh"
                    )
    return bad, launches


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--opts", required=True, help="the Makefile's APT_OPTS")
    ap.add_argument(
        "--conf", required=True, help="the Makefile's APT_STALL_CONFIG"
    )
    ap.add_argument(
        "--floor",
        type=float,
        required=True,
        help="seconds of outage the retries must cover",
    )
    ap.add_argument("--root", type=Path, default=ROOT)
    a = ap.parse_args()
    root = a.root.resolve()
    want = parse_opts(a.opts)
    files = dockerfiles(root)
    if not files:
        print("check_apt_stall: no Dockerfiles found -- nothing was checked")
        return 1
    bad: list[str] = check_declaration(want, a.conf, a.floor)
    bad += check_bootstrap(root, want)
    users: set[str] = set()
    for f in files:
        bad += check_dockerfile(f, root, want)
        bad += check_old_apt(f, root)
        if _USES.search(f.read_text(encoding="utf-8")):
            users.add(f.relative_to(root).as_posix())
    bad += check_builds(root, users)
    run_bad, launches = check_runs(root)
    bad += run_bad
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
        f" retries; {len(users)} take APT_OPTS, and every build passes it;"
        f" {launches} container launch(es) of an apt script pass"
        " APT_STALL_CONFIG"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
