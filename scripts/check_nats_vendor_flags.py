#!/usr/bin/env python3
"""Gate: every vendored nats.c source compiles with -Wunused-function OFF.

The vendored nats.c's WIN32 branch adds `/W4` with add_compile_options and,
unlike its UNIX branch, never turns off -Wunused-function. Under clang-cl
the unused static NATS_FREE_STRINGS in `src/mem.h` then warns once per
source that includes it: 78 lines in every Windows build (#3906).

doppler does not edit vendored files. `cmake/nats-vendor-quiet.cmake`,
passed to nats.c's configure as CMAKE_PROJECT_INCLUDE, appends
`-Wno-unused-function` to the `nats_static` target. **Order is the fix**:
clang applies warning flags left to right, and a later /W4 (= -Wall
-Wextra) turns the warning back on. So this gate reads the compile command
for every nats.c source and requires a `-Wno-unused-function` AFTER the
last flag that enables the warning. Presence alone is not enough: put in
CMAKE_C_FLAGS, the flag sits before /W4 and does nothing.

The same include turns off the Clang pass that makes wrong code
(`cmake/dp_clang_dfa_switch.cmake`, #4318): nats.c is configured as a
project of its own, so the option doppler gives its own targets does not
reach it. With ``--db`` the sources of doppler's own build are checked too,
whose database is one directory up: no CI job has a Clang that makes the
wrong code, so losing the include there would turn no test red.

Whether the compiler has the switch is what that include asked it, and the
answer is in the build's CMakeCache.txt. Yes: every source must have it. No:
none may, and the compiler must be a Clang older than 23, which does not run
the pass. No answer: the include is lost, and a Clang's build fails.

Two ways in, both checks:

``--db FILE``
    Check an existing compile database, the one doppler's build writes to
    ``<build>/libnats-vendor/compile_commands.json``. Windows CI runs this
    on the tree it just built.

``--cross-windows DIR``
    Configure (never build) ``vendor/nats.c`` alone into DIR as a Windows
    target, with clang's cl driver, so nats.c takes its real WIN32 branch
    on Linux. Its options are the literal `-D` values of
    `_NATS_CONFIGURE_ARGS` in CMakeLists.txt, read by the same parser
    `make nats-vendor-fresh-check` uses, plus every `-D` valued from
    `${CMAKE_SOURCE_DIR}` (the include) with the checkout substituted. The
    commands must contain /W4, or the WIN32 branch did not run and the gate
    fails as "premise not reproduced". DIR is the gate's own: made, marked
    and removed by it, under the same refusals as the fresh check.

A database with no nats.c source in it fails: nothing checked is not a
pass.

Usage:  python3 scripts/check_nats_vendor_flags.py --db FILE
        python3 scripts/check_nats_vendor_flags.py --cross-windows DIR
            [--protect DIR] [--cmake CMAKE] [--clang CLANG]

>>> quiet("clang-cl /W4 /wd4100 -Wno-unused-function -c a.c".split())
True
>>> quiet("clang-cl -Wno-unused-function /W4 -c a.c".split())
False
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_nats_vendor_fresh import (
    ARGS,
    ROOT,
    VENDOR,
    RefusedError,
    expected_options,
    safe_dir,
)

MARKER = ".nats-vendor-flags"
OFF = "-Wno-unused-function"
# Every spelling that turns -Wunused-function back on, past an optional
# /clang: prefix: the MSVC levels clang-cl maps to -Wall, GCC's -Wall,
# -Wextra and bare -W, and the warning or its -Wunused group by name.
ON = re.compile(r"^(?:/W[34]|/Wall|-Wall|-Wextra|-W|-Wunused(?:-function)?)$")
# Written by cmake/dp_clang_dfa_switch.cmake (#4318).
SWITCH = "-mllvm=-enable-dfa-jump-thread=false"
ANSWER = re.compile(r"^DP_HAVE_DFA_SWITCH:\w+=(.*)$", re.MULTILINE)
# The first Clang that runs the pass without being asked to.
CLANG_WITH_PASS = 23
COMPILER = re.compile(r'^set\(CMAKE_C_COMPILER_(ID|VERSION) "(.*)"\)', re.M)
# A -D whose value is the checkout, e.g. the include this gate is about.
FROM_SOURCE = re.compile(
    r"-D(?P<name>\w+)=\$\{CMAKE_SOURCE_DIR\}(?P<rest>\S*)"
)


def nats_source(path: str) -> bool:
    """True for a nats.c library source, on either path separator."""
    return f"{VENDOR}/src/" in path.replace("\\", "/")


def tokens(entry: dict[str, object]) -> list[str]:
    """The compile command's words, minus a /clang: prefix on each.

    Whitespace split, not shlex: a Windows path's backslashes would be
    eaten by shlex, and no warning flag contains a space.
    """
    args = entry.get("arguments")
    words = (
        [str(w) for w in args]
        if isinstance(args, list)
        else str(entry["command"]).split()
    )
    return [w.removeprefix("/clang:") for w in words]


def quiet(words: list[str]) -> bool:
    """True when a -Wno-unused-function follows every flag enabling it."""
    last_on = max((i for i, w in enumerate(words) if ON.match(w)), default=-1)
    last_off = max((i for i, w in enumerate(words) if w == OFF), default=-1)
    return last_off > last_on


def wants_switch(build: Path) -> bool:
    """Whether the sources of the configured tree `build` need the switch.

    Raises
    ------
    RefusedError
        If the tree does not say, or says no where that gives wrong code.
    """
    made = list(build.glob("CMakeFiles/*/CMakeCCompiler.cmake"))
    if not made:
        raise RefusedError(f"no CMakeCCompiler.cmake in {build}")
    # One per CMake version that configured the tree: the last one counts.
    last = max(made, key=lambda p: p.stat().st_mtime)
    cc = dict(COMPILER.findall(last.read_text(encoding="utf-8")))
    if "Clang" not in cc["ID"]:
        return False
    answer = ANSWER.search(
        (build / "CMakeCache.txt").read_text(encoding="utf-8")
    )
    if answer is None:
        raise RefusedError(
            f"{build} never asked its {cc['ID']} for {SWITCH}: "
            "cmake/dp_clang_dfa_switch.cmake is not included"
        )
    if answer[1]:
        return True
    if int(cc["VERSION"].split(".")[0]) >= CLANG_WITH_PASS:
        raise RefusedError(
            f"{cc['ID']} {cc['VERSION']} in {build} did not take {SWITCH}, "
            "and it runs the pass that makes wrong code"
        )
    return False


def report_switch(db: list[dict[str, object]], build: Path) -> int:
    """Print the verdict on the switch for all of `db`, made in `build`."""
    try:
        wanted = wants_switch(build)
    except RefusedError as e:
        print(f"nats-vendor-flags: FAIL -- {e} (#4318)")
        return 1
    bad = [str(e["file"]) for e in db if (SWITCH in tokens(e)) != wanted]
    have = "have" if wanted else "do without"
    if bad or not db:
        print(
            f"nats-vendor-flags: FAIL -- {len(bad)} of {len(db)} source(s)"
            f" in {build} do not {have} {SWITCH} (#4318):"
        )
        for f in bad[:10]:
            print(f"  {f}")
        return 1
    print(
        f"nats-vendor-flags: OK -- all {len(db)} source(s) in {build} {have}"
        f" {SWITCH}, as this compiler needs"
    )
    return 0


def check(db: list[dict[str, object]]) -> tuple[int, list[str]]:
    """(nats.c sources checked, those still warning) for a database."""
    mine = [e for e in db if nats_source(str(e["file"]))]
    return len(mine), [str(e["file"]) for e in mine if not quiet(tokens(e))]


def report(db: list[dict[str, object]], build: Path, where: str) -> int:
    """Print the verdict for `db`, the nats.c tree `build`; 0 when good."""
    n, bad = check(db)
    if n == 0:
        print(f"nats-vendor-flags: FAIL -- no nats.c source in {where}")
        return 1
    if bad:
        print(
            f"nats-vendor-flags: FAIL -- {len(bad)} of {n} nats.c source(s)"
            f" in {where} lack {OFF} after the last flag enabling it:"
        )
        for f in bad[:10]:
            print(f"  {f}")
        return 1
    print(
        f"nats-vendor-flags: OK -- all {n} nats.c source(s) in {where} have"
        f" {OFF} after the last flag enabling it"
    )
    return report_switch([e for e in db if nats_source(str(e["file"]))], build)


def cross_options(cmakelists: str, root: Path) -> list[str]:
    """`-D` options for the cross configure, from _NATS_CONFIGURE_ARGS."""
    opts = [f"-D{k}={v}" for k, v in expected_options(cmakelists).items()]
    m = ARGS.search(cmakelists)
    assert m is not None  # expected_options raised otherwise
    body = "\n".join(ln.split("#", 1)[0] for ln in m["body"].splitlines())
    found = [
        f"-D{d['name']}={root.as_posix()}{d['rest']}"
        for d in FROM_SOURCE.finditer(body)
    ]
    if not found:
        raise RefusedError(
            "_NATS_CONFIGURE_ARGS passes nothing from ${CMAKE_SOURCE_DIR}, "
            "so there is no include for this gate to check"
        )
    return opts + found


def cross_windows(a: argparse.Namespace) -> int:
    """Configure nats.c for Windows under clang-cl, then check it."""
    try:
        build = safe_dir(ROOT, a.cross_windows, a.protect)
        opts = cross_options(
            (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"), ROOT
        )
        clang = shutil.which(a.clang)
        if clang is None:
            raise RefusedError(f"no {a.clang} on PATH")
    except RefusedError as e:
        print(f"nats-vendor-flags: refused, nothing touched -- {e}")
        return 2
    if build.exists():
        shutil.rmtree(build)  # ours: marked, inside the repo, unprotected
    (build / "bin").mkdir(parents=True)
    (build / MARKER).write_text("made by check_nats_vendor_flags.py\n")
    try:
        # clang picks its driver from argv[0]: a link named clang-cl IS
        # clang-cl, so no distro needs to ship the clang-cl name.
        cl = build / "bin" / "clang-cl"
        cl.symlink_to(Path(clang).resolve())
        tree = build / "nats"
        run = subprocess.run(
            [
                a.cmake,
                "-S",
                str(ROOT / VENDOR),
                "-B",
                str(tree),
                "-DCMAKE_SYSTEM_NAME=Windows",
                f"-DCMAKE_C_COMPILER={cl}",
                "-DCMAKE_C_COMPILER_TARGET=x86_64-pc-windows-msvc",
                # No Windows SDK here: CMake's compiler probe must not link.
                "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
                *opts,
            ],
            capture_output=True,
            text=True,
        )
        if run.returncode != 0:
            print(run.stdout[-3000:] + run.stderr[-3000:])
            print("nats-vendor-flags: FAIL -- the Windows configure failed")
            return 1
        db = json.loads((tree / "compile_commands.json").read_text())
        if not any("/W4" in tokens(e) for e in db):
            print(
                "nats-vendor-flags: FAIL -- premise not reproduced: no /W4 "
                "in any command, so nats.c's WIN32 branch did not run"
            )
            return 1
        return report(db, tree, "a clang-cl configure for Windows")
    finally:
        shutil.rmtree(build, ignore_errors=True)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    way = ap.add_mutually_exclusive_group(required=True)
    way.add_argument("--db", type=Path)
    way.add_argument("--cross-windows", type=Path)
    ap.add_argument("--protect", type=Path, action="append", default=[])
    ap.add_argument("--cmake", default="cmake")
    ap.add_argument("--clang", default="clang")
    a = ap.parse_args()
    if a.db is not None:
        if not a.db.is_file():
            print(f"nats-vendor-flags: FAIL -- no compile database {a.db}")
            return 1
        # <build>/libnats-vendor/compile_commands.json -> doppler's own.
        own = a.db.resolve().parent.parent / a.db.name
        if not own.is_file():
            print(f"nats-vendor-flags: FAIL -- no compile database {own}")
            return 1
        return report(
            json.loads(a.db.read_text(encoding="utf-8")),
            a.db.resolve().parent,
            str(a.db),
        ) or report_switch(
            json.loads(own.read_text(encoding="utf-8")), own.parent
        )
    return cross_windows(a)


if __name__ == "__main__":
    sys.exit(main())
