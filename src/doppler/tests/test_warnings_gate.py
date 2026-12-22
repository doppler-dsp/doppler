"""The -Wall -Wextra gate, exercised over a seeded tree and seeded logs.

`scripts/check_warnings.py` exists because this tree compiled with no warning
flag at all (doppler#1658): 0 of 691 compile lines carried `-Wall`, so an
unused result, a sign compare or an unhandled enum was invisible to every gate
we had. Its own failure modes are the ones that make such a gate decorative,
so the cases below are about those rather than about any one warning:

- a build made WITHOUT the flags finds no warnings and would pass;
- a stale or empty log finds none either;
- one compiler passes what the other rejects;
- an exemption list that can be appended to is an allowlist;
- a list entry that outlives the file's warnings is a waiver with no reason.

Each case seeds a fake repo and fake compiler logs, because a gate that can
only be tested against the real tree cannot be sabotaged -- you would have to
break doppler to check it, and nobody does that twice. (The real tree was
sabotaged once, by hand, in a copy: see the PR that introduced the gate.)
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_warnings.py"

OWN = "native/src/x/x_core.c"
FRAGMENT = "native/src/x/x_ext_obj.c"
VENDOR = "vendor/pffft/pffft.c"
POCKETFFT = "vendor/pocketfft/pocketfft_c99.c"
FLAG = "-Wunused-parameter"


def _touch(root: Path, *rels: str) -> None:
    for rel in rels:
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("/* seeded */\n", encoding="utf-8")


def _build(
    root: Path,
    name: str,
    warnings: list[tuple[str, int, str]] | None = None,
    *,
    flags: str = "-Wall -Wextra",
    units: tuple[str, ...] = (OWN,),
    compiled: int | None = None,
    extra_lines: tuple[str, ...] = (),
) -> tuple[Path, Path]:
    """One compiler's seeded build: a log and a compilation database.

    `units` are the in-tree translation units; `compiled` is how many of them
    the LOG shows being built (default: all), so a test can seed the stale-log
    case; `flags` is what the database says each was compiled with.
    """
    _touch(root, *units)
    build = root / f"build-warnings-{name}"
    build.mkdir(exist_ok=True)
    (build / "compile_commands.json").write_text(
        json.dumps(
            [
                {
                    "directory": str(build),
                    "file": str(root / u),
                    "command": f"{name} {flags} -c {root / u}",
                }
                for u in units
            ]
        )
    )
    n = len(units) if compiled is None else compiled
    lines = [f"[ 50%] Building C object {i}.o" for i in range(n)]
    # Paths go in as given: a tree-relative one is resolved against the tree
    # by the gate, and a POSIX-absolute one stands for a header outside it.
    # Never `str(root / rel)`: on Windows that is `C:\\...`, and a drive
    # letter's colon is not the gate's to parse -- it reads gcc and clang logs
    # from the Linux image -- so these tests must not need it to.
    for rel, line, flag in warnings or []:
        lines.append(f"{rel}:{line}:5: warning: seeded [{flag}]")
    lines += extra_lines
    log = root / f"build-warnings-{name}.log"
    log.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return log, build


def _run(root: Path, exempt: str, *builds: tuple[str, Path, Path]):
    """Run the gate over `builds` -- (compiler name, log, build dir)."""
    lst = root / "scripts" / ".warnings-exempt"
    lst.parent.mkdir(parents=True, exist_ok=True)
    lst.write_text(exempt, encoding="utf-8")
    args: list[str] = []
    for name, log, build in builds:
        args += ["--compiler", name, str(log), str(build)]
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--root",
            str(root),
            "--exempt",
            str(lst),
            *args,
        ],
        capture_output=True,
        text=True,
    )


def _both(root: Path, warnings: list[tuple[str, int, str]], **kw):
    """The same warnings seen by gcc and by clang."""
    g = _build(root, "gcc", warnings, **kw)
    c = _build(root, "clang", warnings, **kw)
    return ("gcc", *g), ("clang", *c)


def test_a_clean_build_passes(tmp_path: Path) -> None:
    """The state the gate steers towards: nothing warns anywhere."""
    r = _run(tmp_path, "", *_both(tmp_path, []))
    assert r.returncode == 0, r.stdout
    assert "0 own" in r.stdout


def test_a_warning_in_own_code_fails(tmp_path: Path) -> None:
    """The defect the gate exists for, in a file nothing has exempted."""
    r = _run(tmp_path, "", *_both(tmp_path, [(OWN, 12, FLAG)]))
    assert r.returncode == 1
    # the message names the line and the flag, or the gate reports a problem
    # the reader then has to go and find
    assert f"{OWN}:12" in r.stdout
    assert FLAG in r.stdout
    assert "Do NOT add the file" in r.stdout


@pytest.mark.skipif(
    sys.platform == "win32",
    reason="the gate reads gcc/clang logs from the Linux image; a drive "
    "letter's colon is not a path separator it parses",
)
def test_an_absolute_path_in_the_tree_is_made_relative(
    tmp_path: Path,
) -> None:
    """A real gcc/clang log names the file absolutely, and the gate must key
    it by repo-relative path or no exemption would ever match."""
    absolute = f"{tmp_path / FRAGMENT}:40:5: warning: seeded [{FLAG}]"
    g = _build(tmp_path, "gcc", [], units=(OWN, FRAGMENT))
    c = _build(
        tmp_path, "clang", [], units=(OWN, FRAGMENT), extra_lines=(absolute,)
    )
    exempt = _run(tmp_path, f"{FRAGMENT}\n", ("gcc", *g), ("clang", *c))
    assert exempt.returncode == 0, exempt.stdout
    assert "1 in exempt files" in exempt.stdout
    # and the same absolute line, with no exemption, is the failure it names
    bare = _run(tmp_path, "", ("gcc", *g), ("clang", *c))
    assert bare.returncode == 1
    assert f"{FRAGMENT}:40" in bare.stdout


def test_one_compiler_is_enough_to_fail(tmp_path: Path) -> None:
    """gcc passes what clang rejects -- the reason there are two builds.

    The gcc-only findings in this tree were all -Wmaybe-uninitialized and the
    clang-only ones -Wmissing-field-initializers: a gate over either alone
    would have been green on the other's defects.
    """
    clang_only = [(OWN, 7, "-Wmissing-field-initializers")]
    gcc = _build(tmp_path, "gcc", [])
    clang = _build(tmp_path, "clang", clang_only)
    r = _run(tmp_path, "", ("gcc", *gcc), ("clang", *clang))
    assert r.returncode == 1
    assert "-Wmissing-field-initializers" in r.stdout
    assert "(clang)" in r.stdout


def test_a_warning_in_an_exempt_file_is_tolerated(tmp_path: Path) -> None:
    """The fragments warn until they migrate, and that is the carve-out."""
    r = _run(
        tmp_path,
        f"{FRAGMENT}\n",
        *_both(tmp_path, [(FRAGMENT, 40, FLAG)], units=(OWN, FRAGMENT)),
    )
    assert r.returncode == 0, r.stdout
    assert "1 in exempt files" in r.stdout


def test_exempting_one_file_does_not_exempt_its_neighbour(
    tmp_path: Path,
) -> None:
    """An exemption is per FILE: the fragment's sibling is still judged."""
    other = "native/src/x/x_ext_other.c"
    r = _run(
        tmp_path,
        f"{FRAGMENT}\n",
        *_both(
            tmp_path,
            [(FRAGMENT, 1, FLAG), (other, 2, FLAG)],
            units=(OWN, FRAGMENT, other),
        ),
    )
    assert r.returncode == 1
    assert f"{other}:2" in r.stdout
    assert f"{FRAGMENT}:1" not in r.stdout


def test_vendored_code_is_counted_not_judged(tmp_path: Path) -> None:
    """vendor/ is upstream's, kept pristine; its warnings are not ours."""
    _touch(tmp_path, VENDOR)
    r = _run(tmp_path, "", *_both(tmp_path, [(VENDOR, 9, "-Wc11-extensions")]))
    assert r.returncode == 0, r.stdout
    assert "1 vendored" in r.stdout


def test_a_warning_raised_in_a_foreign_header_is_ours(tmp_path: Path) -> None:
    """A Python or system header the compiler flags is judged like our code.

    It can never match vendor/ or the exempt list, so it fails -- a warning
    raised from a header BY our code is ours to fix.
    """
    r = _run(
        tmp_path,
        "",
        *_both(tmp_path, [("/usr/include/python3/x.h", 3, "-Wcpp")]),
    )
    assert r.returncode == 1
    assert "/usr/include/python3/x.h:3" in r.stdout


def test_an_exempt_entry_whose_file_is_gone_fails(tmp_path: Path) -> None:
    """A rename or deletion must take the entry with it."""
    r = _run(tmp_path, "native/src/x/gone.c\n", *_both(tmp_path, []))
    assert r.returncode == 1
    assert "file is gone" in r.stdout or "whose file is gone" in r.stdout
    assert "native/src/x/gone.c" in r.stdout


def test_the_list_may_not_go_slack(tmp_path: Path) -> None:
    """A listed file that warns under NEITHER compiler is a stale waiver.

    This is the half of a ratchet that shipped broken elsewhere in this repo:
    without it the entry outlives the migration that made it unnecessary, and
    the next warning added to that file would pass.
    """
    r = _run(
        tmp_path,
        f"{FRAGMENT}\n",
        *_both(tmp_path, [], units=(OWN, FRAGMENT)),
    )
    assert r.returncode == 1
    assert "gone slack" in r.stdout
    assert FRAGMENT in r.stdout


def test_slack_is_judged_over_both_compilers(tmp_path: Path) -> None:
    """Clean under gcc, dirty under clang: still needed, so not slack.

    Judged per compiler it would call a clang-only file stale and push the
    entry off the list while clang still warns -- so with one compiler the
    gate says it did not judge, rather than guess.
    """
    gcc = _build(tmp_path, "gcc", [], units=(OWN, FRAGMENT))
    clang = _build(
        tmp_path,
        "clang",
        [(FRAGMENT, 4, "-Wmissing-field-initializers")],
        units=(OWN, FRAGMENT),
    )
    both = _run(tmp_path, f"{FRAGMENT}\n", ("gcc", *gcc), ("clang", *clang))
    assert both.returncode == 0, both.stdout
    one = _run(tmp_path, f"{FRAGMENT}\n", ("gcc", *gcc))
    assert one.returncode == 0, one.stdout
    assert "judged only over both" in one.stdout


def test_a_build_without_the_flags_is_not_a_pass(tmp_path: Path) -> None:
    """No flags, no warnings, and no evidence of anything -- the vacuous pass.

    This is exactly how the tree looked before the gate: it compiled, and it
    said nothing, because nobody had asked it to.
    """
    r = _run(
        tmp_path,
        "",
        *_both(tmp_path, [], flags="-O2"),
    )
    assert r.returncode == 1
    assert "WITHOUT -Wall -Wextra" in r.stdout


def test_one_missing_flag_is_enough(tmp_path: Path) -> None:
    """-Wall alone is not the contract: -Wextra carries unused-parameter."""
    r = _run(tmp_path, "", *_both(tmp_path, [], flags="-Wall"))
    assert r.returncode == 1
    assert "WITHOUT" in r.stdout


def test_a_log_that_shows_too_few_compiles_is_not_a_pass(
    tmp_path: Path,
) -> None:
    """A stale or partial log measured nothing about its paired tree."""
    units = (OWN, "native/src/y/y_core.c", "native/src/z/z_core.c")
    r = _run(tmp_path, "", *_both(tmp_path, [], units=units, compiled=1))
    assert r.returncode == 1
    assert "stale or partial log" in r.stdout


def test_an_empty_database_is_not_a_pass(tmp_path: Path) -> None:
    """A configure that produced no in-tree unit has measured nothing."""
    r = _run(tmp_path, "", *_both(tmp_path, [], units=()))
    assert r.returncode == 1
    assert "nothing was measured" in r.stdout


def test_a_driver_warning_fails(tmp_path: Path) -> None:
    """`clang: warning: overriding '-ffast-math'` has no line to point at.

    It is about how a target was configured, so there is no file to exempt
    and it fails: it used to be reported and let through (doppler#1839),
    which left three always-expected warnings in every clang run, the kind
    that teaches people to read past warnings.
    """
    note = "clang: warning: overriding '-ffast-math' [-Woverriding-option]"
    g = _build(tmp_path, "gcc", [])
    c = _build(tmp_path, "clang", [], extra_lines=(note,))
    r = _run(tmp_path, "", ("gcc", *g), ("clang", *c))
    assert r.returncode == 1
    assert "driver warning" in r.stdout
    assert "no file to exempt" in r.stdout
    assert "-Woverriding-option" in r.stdout


def test_make_noise_is_not_a_driver_warning(tmp_path: Path) -> None:
    """`make[4]: warning: -j0 forced in submake` is not the compiler's."""
    note = "make[4]: warning: -j0 forced in submake: resetting jobserver mode."
    g = _build(tmp_path, "gcc", [], extra_lines=(note,))
    c = _build(tmp_path, "clang", [])
    r = _run(tmp_path, "", ("gcc", *g), ("clang", *c))
    assert r.returncode == 0, r.stdout


# ---------------------------------------------------------------------------
# The exempt list's own ratchet: read from git, never from a number in a file.
# ---------------------------------------------------------------------------


def _git(root: Path, *args: str) -> None:
    subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=root,
        check=True,
        capture_output=True,
    )


def _exempt_only(root: Path, base: str = "HEAD"):
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--root",
            str(root),
            "--exempt",
            str(root / "scripts" / ".warnings-exempt"),
            "--exempt-only",
            "--base",
            base,
        ],
        capture_output=True,
        text=True,
    )


def _repo_with_list(root: Path, entries: list[str]) -> Path:
    """A git repo whose HEAD carries the exempt list and its files."""
    _touch(root, *entries)
    lst = root / "scripts" / ".warnings-exempt"
    lst.parent.mkdir(parents=True, exist_ok=True)
    lst.write_text("".join(f"{e}\n" for e in entries), encoding="utf-8")
    _git(root, "init", "-q")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "base")
    return lst


def test_the_list_may_only_shrink(tmp_path: Path) -> None:
    """The ratchet's whole point: a new warning cannot be forgiven by a line.

    Without this, `scripts/.warnings-exempt` is an allowlist, and an
    allowlist is where the next warning goes to be forgiven.
    """
    a, b = "native/src/x/x_ext_a.c", "native/src/x/x_ext_b.c"
    lst = _repo_with_list(tmp_path, [a])
    _touch(tmp_path, b)
    lst.write_text(f"{a}\n{b}\n", encoding="utf-8")
    r = _exempt_only(tmp_path)
    assert r.returncode == 1
    assert "ADDED" in r.stdout
    assert b in r.stdout


def test_removing_an_entry_is_the_intended_motion(tmp_path: Path) -> None:
    """Shrinking is what the list is for, and it must pass."""
    a, b = "native/src/x/x_ext_a.c", "native/src/x/x_ext_b.c"
    lst = _repo_with_list(tmp_path, [a, b])
    lst.write_text(f"{a}\n", encoding="utf-8")
    r = _exempt_only(tmp_path)
    assert r.returncode == 0, r.stdout


def test_an_unchanged_list_passes(tmp_path: Path) -> None:
    _repo_with_list(tmp_path, ["native/src/x/x_ext_a.c"])
    r = _exempt_only(tmp_path)
    assert r.returncode == 0, r.stdout
    assert "none added" in r.stdout


def test_a_list_new_on_this_branch_has_nothing_to_grow_from(
    tmp_path: Path,
) -> None:
    """The PR that introduces the list cannot be told it ADDED every entry."""
    _touch(tmp_path, "README")
    _git(tmp_path, "init", "-q")
    _git(tmp_path, "add", "-A")
    _git(tmp_path, "commit", "-q", "-m", "base")
    a = "native/src/x/x_ext_a.c"
    _touch(tmp_path, a)
    lst = tmp_path / "scripts" / ".warnings-exempt"
    lst.parent.mkdir(parents=True, exist_ok=True)
    lst.write_text(f"{a}\n", encoding="utf-8")
    r = _exempt_only(tmp_path)
    assert r.returncode == 0, r.stdout


def test_an_unresolvable_base_fails_closed(tmp_path: Path) -> None:
    """A shallow clone that never fetched origin/main has not been checked."""
    _repo_with_list(tmp_path, ["native/src/x/x_ext_a.c"])
    r = _exempt_only(tmp_path, base="origin/does-not-exist")
    assert r.returncode == 1
    assert "has not passed" in r.stdout


def test_a_duplicate_entry_is_refused(tmp_path: Path) -> None:
    a = "native/src/x/x_ext_a.c"
    lst = _repo_with_list(tmp_path, [a])
    lst.write_text(f"{a}\n{a}\n", encoding="utf-8")
    r = _exempt_only(tmp_path)
    assert r.returncode == 1
    assert "more than once" in r.stdout


# The exact-float units (#3806). A file that includes the shared complex
# product must end its float flags with -fno-fast-math and -ffp-contract=off,
# or its bytes stop matching dp_cmul_cf32()'s; the header cannot check that
# itself, so the gate reads it from each unit's compile command.

EXACT = "native/src/fft/fft_wgather.c"
EXACT_FLAGS = "-Wall -Wextra -ffast-math -fno-fast-math -ffp-contract=off"


def _exact_tree(tmp_path: Path, flags: str, *, listed: bool = True):
    """A tree whose one includer is compiled with `flags`."""
    units = (OWN, EXACT) if listed else (OWN,)
    g = _build(tmp_path, "gcc", [], flags=flags, units=units)
    c = _build(tmp_path, "clang", [], flags=flags, units=units)
    p = tmp_path / EXACT
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text('#include "../arith/cmul_elem.h"\n', encoding="utf-8")
    return ("gcc", *g), ("clang", *c)


def test_an_exact_unit_with_its_flags_last_passes(tmp_path: Path) -> None:
    """The flags after the build's -ffast-math are the contract."""
    r = _run(tmp_path, "", *_exact_tree(tmp_path, EXACT_FLAGS))
    assert r.returncode == 0, r.stdout


def test_an_exact_unit_without_its_flags_fails(tmp_path: Path) -> None:
    """The sabotage: fft_wgather.c's source options dropped."""
    r = _run(tmp_path, "", *_exact_tree(tmp_path, "-Wall -Wextra -ffast-math"))
    assert r.returncode == 1
    want = f"{EXACT} [?]: includes cmul_elem.h, but no -fno-fast-math"
    assert want in r.stdout


def test_an_exact_flag_overridden_later_fails(tmp_path: Path) -> None:
    """Present is not enough: a later -ffast-math puts fast math back."""
    flags = "-Wall -Wextra -fno-fast-math -ffp-contract=off -ffast-math"
    r = _run(tmp_path, "", *_exact_tree(tmp_path, flags))
    assert r.returncode == 1
    assert "-ffast-math after -fno-fast-math" in r.stdout


def test_an_exact_unit_the_build_never_compiled_fails(tmp_path: Path) -> None:
    """An includer missing from the database was not measured."""
    r = _run(tmp_path, "", *_exact_tree(tmp_path, EXACT_FLAGS, listed=False))
    assert r.returncode == 1
    assert f"{EXACT}: includes cmul_elem.h, not compiled" in r.stdout


def test_clang_cl_spelling_counts(tmp_path: Path) -> None:
    """clang-cl takes the GNU flags behind /clang:, as dp_gnu_flags writes."""
    flags = (
        "-Wall -Wextra /clang:-ffast-math /clang:-fno-fast-math "
        "/clang:-ffp-contract=off"
    )
    r = _run(tmp_path, "", *_exact_tree(tmp_path, flags))
    assert r.returncode == 0, r.stdout


def _db(tmp_path: Path, rel: str, commands: list[tuple[str, str]]):
    """Both compilers' databases with one entry per (target, flags) for
    `rel`, the way CMake writes a file built into two targets."""
    out = []
    for name in ("gcc", "clang"):
        log, build = _build(tmp_path, name, [], units=(OWN,))
        db = json.loads(
            (build / "compile_commands.json").read_text(encoding="utf-8")
        )
        for target, flags in commands:
            obj = f"CMakeFiles/{target}.dir/{rel}.o"
            db.append(
                {
                    "directory": str(build),
                    "file": str(tmp_path / rel),
                    "command": f"{name} -Wall -Wextra {flags} -o {obj} -c "
                    f"{tmp_path / rel}",
                    "output": obj,
                }
            )
        (build / "compile_commands.json").write_text(json.dumps(db))
        # The log counts one compile per database entry.
        n = len(db)
        log.write_text(
            "\n".join(f"[ 50%] Building C object {i}.o" for i in range(n))
            + "\n",
            encoding="utf-8",
        )
        out.append((name, log, build))
    return out


def _includer(tmp_path: Path, rel: str, text: str) -> None:
    p = tmp_path / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding="utf-8")


GOOD = "-ffast-math -fno-fast-math -ffp-contract=off"


def test_every_entry_of_an_exact_unit_is_checked(tmp_path: Path) -> None:
    """Two targets, two entries: the first one bad is red, by its target.

    fft_wgather.c is built into fft_core and into the no-vector objects;
    reading only the last entry checked the copy and never the one that
    ships.
    """
    _includer(tmp_path, EXACT, '#include "../arith/cmul_elem.h"\n')
    builds = _db(
        tmp_path,
        EXACT,
        [("fft_core", "-ffast-math"), ("fft_novec_objs", GOOD)],
    )
    r = _run(tmp_path, "", *builds)
    assert r.returncode == 1
    assert f"{EXACT} [fft_core]: includes cmul_elem.h" in r.stdout
    assert "[fft_novec_objs]" not in r.stdout


def test_an_angle_bracket_include_counts(tmp_path: Path) -> None:
    """`#include <cmul_elem.h>` is the same header."""
    _includer(tmp_path, EXACT, "#include <cmul_elem.h>\n")
    r = _run(tmp_path, "", *_db(tmp_path, EXACT, [("t", "-ffast-math")]))
    assert r.returncode == 1
    assert "includes cmul_elem.h, but no -fno-fast-math" in r.stdout


@pytest.mark.parametrize(
    "late",
    [
        "-Ofast",
        "-funsafe-math-optimizations",
        "-fassociative-math",
        "-freciprocal-math",
        "-fno-signed-zeros",
        "/clang:-Ofast",
    ],
)
def test_a_fast_math_flag_after_the_exact_ones_fails(
    tmp_path: Path, late: str
) -> None:
    """Each member of the fast-math family undoes -fno-fast-math."""
    _includer(tmp_path, EXACT, '#include "cmul_elem.h"\n')
    r = _run(tmp_path, "", *_db(tmp_path, EXACT, [("t", f"{GOOD} {late}")]))
    assert r.returncode == 1
    assert f"{late.removeprefix('/clang:')} after -fno-fast-math" in r.stdout


def test_an_includer_through_a_second_header_counts(tmp_path: Path) -> None:
    """A .c that includes a local header that includes cmul_elem.h."""
    _includer(tmp_path, "native/src/x/wrap.h", '#include "cmul_elem.h"\n')
    _includer(tmp_path, EXACT, '#include "wrap.h"\n')
    r = _run(tmp_path, "", *_db(tmp_path, EXACT, [("t", "-ffast-math")]))
    assert r.returncode == 1
    assert f"{EXACT} [t]: includes cmul_elem.h" in r.stdout


def test_two_good_entries_pass(tmp_path: Path) -> None:
    """The negative control for the cases above: exact in both targets."""
    _includer(tmp_path, EXACT, '#include "../arith/cmul_elem.h"\n')
    builds = _db(tmp_path, EXACT, [("a", GOOD), ("b", GOOD)])
    r = _run(tmp_path, "", *builds)
    assert r.returncode == 0, r.stdout


LANES = ("pass_all_4", "passg_4", "pass_all_2d", "passg_2d")
COPIED = [f"{fn}.constprop.{k}" for fn in LANES for k in (0, 1)]

needs_cc = pytest.mark.skipif(
    sys.platform == "win32" or not (shutil.which("cc") and shutil.which("nm")),
    reason="needs cc, nm and a shell script to seed an object",
)

GNU = ("__GNUC__ 15",)
CLANG = ("__GNUC__ 4", "__clang__ 1")


def _lanes(
    tmp_path: Path,
    symbols: list[str],
    flags: str = "-O3",
    *,
    first: str = "gcc",
    macros: tuple[str, ...] = GNU,
    param: str = "ipa-cp-unit-growth",
    refusal: str = "invalid --param name",
):
    """Both builds with a pocketfft object that defines `symbols`.

    The first compiler is called `first`, answers with `macros` and knows
    the growth parameter as `param`, answering any other with `refusal`;
    the second is a Clang. Both are scripts, because what `gcc` is depends
    on the box: on macOS it is Clang.
    """
    _touch(tmp_path, POCKETFFT)
    builds = _db(tmp_path, POCKETFFT, [("fft_core", flags)])
    builds[0] = (first, *builds[0][1:])
    for (name, _, build), said in zip(builds, (macros, CLANG)):
        cc = tmp_path / "bin" / name
        cc.parent.mkdir(exist_ok=True)
        cc.write_text(
            "#!/bin/sh\n"
            f'case "$1" in --param={param}=*) exit 0;; '
            f"--param=*) echo '{refusal}' >&2; exit 1;; esac\n"
            + "".join(f"echo '#define {m}'\n" for m in said),
            encoding="utf-8",
        )
        cc.chmod(0o755)
        path = build / "compile_commands.json"
        db = json.loads(path.read_text(encoding="utf-8"))
        db[-1]["command"] = f"{cc} " + db[-1]["command"].split(" ", 1)[1]
        path.write_text(json.dumps(db), encoding="utf-8")
    src = tmp_path / "seed.c"
    src.write_text(
        "".join(
            f'void f{i} (void) __asm__ ("{s}");\nvoid f{i} (void) {{}}\n'
            for i, s in enumerate(symbols)
        )
        + "int seeded;\n",
        encoding="utf-8",
    )
    for _, _, build in builds:
        obj = build / f"CMakeFiles/fft_core.dir/{POCKETFFT}.o"
        obj.parent.mkdir(parents=True)
        subprocess.run(["cc", "-c", str(src), "-o", str(obj)], check=True)
    return builds


@needs_cc
def test_lane_functions_copied_per_direction_pass(tmp_path: Path) -> None:
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED))
    assert r.returncode == 0, r.stdout


@needs_cc
@pytest.mark.parametrize("lost", LANES)
def test_a_lane_function_left_general_fails(tmp_path: Path, lost: str) -> None:
    """What GCC 15 leaves when its growth budget runs out: one body."""
    symbols = [s for s in COPIED if not s.startswith(lost + ".")]
    r = _run(tmp_path, "", *_lanes(tmp_path, [*symbols, f"{lost}.isra.0"]))
    assert r.returncode == 1
    assert f"{lost} is not compiled once per direction" in r.stdout
    assert "built without the growth parameter" in r.stdout


@needs_cc
def test_a_lost_copy_names_the_parameter_it_was_built_with(
    tmp_path: Path,
) -> None:
    flag = "--param=ipa-cp-unit-growth=30"
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED[1:], f"-O3 {flag}"))
    assert r.returncode == 1
    assert f"built with {flag}" in r.stdout


@needs_cc
def test_one_copy_of_a_lane_function_is_not_both(tmp_path: Path) -> None:
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED[1:]))
    assert r.returncode == 1
    assert "pass_all_4 is not compiled once per direction" in r.stdout


@needs_cc
def test_a_missing_lane_object_is_not_a_pass(tmp_path: Path) -> None:
    builds = _lanes(tmp_path, COPIED)
    (builds[0][2] / f"CMakeFiles/fft_core.dir/{POCKETFFT}.o").unlink()
    r = _run(tmp_path, "", *builds)
    assert r.returncode == 1
    assert "gcc: nm " in r.stdout


@needs_cc
def test_only_a_no_vector_build_is_not_a_pass(tmp_path: Path) -> None:
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED, "-DPOCKETFFT_NO_VECTORS"))
    assert r.returncode == 1
    assert "no build of it with lanes" in r.stdout


@needs_cc
def test_gcc_by_another_name_is_still_checked(tmp_path: Path) -> None:
    """`make warnings-check WARN_CCS=gcc-other`, a symlink to GCC."""
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED[2:], first="gcc-other"))
    assert r.returncode == 1
    assert "gcc-other: " in r.stdout
    assert "pass_all_4 is not compiled once per direction" in r.stdout


@needs_cc
def test_clang_called_gcc_is_not_asked_for_copies(tmp_path: Path) -> None:
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED[2:], macros=CLANG))
    assert r.returncode == 0, r.stdout


@needs_cc
def test_a_compiler_that_does_not_answer_is_not_a_pass(
    tmp_path: Path,
) -> None:
    r = _run(tmp_path, "", *_lanes(tmp_path, COPIED, macros=()))
    assert r.returncode == 1
    assert "did not answer a macro dump" in r.stdout
    assert "unit-growth" not in r.stdout


OLD = ("__GNUC__ 8",)


@needs_cc
@pytest.mark.parametrize("actions", ["", "true"])
def test_an_old_gcc_is_excused_and_said(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, actions: str
) -> None:
    """GCC 9 and older. Passed, but never silently: annotated on a PR."""
    monkeypatch.setenv("GITHUB_ACTIONS", actions)
    builds = _lanes(tmp_path, COPIED[2:], macros=OLD, param="ipcp-unit-growth")
    r = _run(tmp_path, "", *builds)
    assert r.returncode == 0, r.stdout
    said = [ln for ln in r.stdout.splitlines() if "is GCC 8, older" in ln]
    assert len(said) == 1 and "copies are not checked" in said[0], r.stdout
    assert said[0].startswith("::warning::") == bool(actions), said


@needs_cc
@pytest.mark.parametrize(
    ("major", "param", "refusal"),
    [
        (10, "renamed-again", "invalid --param name"),
        (15, "none", "wrapper: cannot read stdin"),
    ],
)
def test_a_present_gcc_that_refuses_the_parameter_fails(
    tmp_path: Path, major: int, param: str, refusal: str
) -> None:
    """Only the version excuses: a later rename and a wrapper that will not
    compile look the same from here, and neither was checked. The copies are
    all there, so the refusal alone must turn it red."""
    builds = _lanes(
        tmp_path,
        COPIED,
        macros=(f"__GNUC__ {major}",),
        param=param,
        refusal=refusal,
    )
    r = _run(tmp_path, "", *builds)
    assert r.returncode == 1, r.stdout
    assert f"is GCC {major} and does not compile" in r.stdout
    assert "not checked" not in r.stdout  # that is what an old GCC is told
    assert refusal in r.stdout
