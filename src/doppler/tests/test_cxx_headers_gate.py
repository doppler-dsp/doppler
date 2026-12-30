"""The C++-includable-headers gate, exercised over seeded include trees.

`scripts/check_cxx_headers.py` exists because no C++ compiler reads a
doppler header anywhere in the build (it is `LANGUAGES C` on purpose), so a
header that could not be included from C++ was reported by a downstream
instead (doppler#3108). Each case seeds an include tree and an exempt list
and points the script at them, because a gate that can only be run against
the real tree cannot be sabotaged.

The compilers are the ones the gate itself defaults to. A box without one
skips here; `make cxx-headers-check` on the same box fails, which is the
behavior the last case pins.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_cxx_headers.py"

#: Parses in both languages: the complex TYPE crosses into C++.
_GOOD = """\
#ifdef __cplusplus
extern "C" {
#endif
float _Complex dp_good_get (const float _Complex *in);
#ifdef __cplusplus
}
#endif
"""

#: The #3108 shape: an inline body that calls the C99 complex library.
_BAD = """\
#include <complex.h>
static inline float dp_bad_re (float _Complex z) { return crealf (z); }
"""

needs_cxx = pytest.mark.skipif(
    not (shutil.which("g++") and shutil.which("clang++")),
    reason="the gate's default compilers, g++ and clang++, are not both here",
)

#: For a case whose header includes the C++ library, or that puts a shell
#: script in a compiler's place. The gate runs on Linux only. A Windows
#: runner's clang++ can be older than its Visual Studio's headers accept,
#: which says nothing about the gate; the Windows example project compiles
#: dp_own.hpp there.
linux_gate = posix_only("the C++ library, or a script as the compiler")


def _run(
    tmp_path: Path,
    headers: dict[str, str],
    exempt: str = "",
    *extra: str,
    not_cxx: str = "",
) -> subprocess.CompletedProcess[str]:
    """Run the gate over ``headers`` (name -> text) and the two lists."""
    inc = tmp_path / "inc"
    for name, text in headers.items():
        path = inc / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    listing = tmp_path / ".cxx-headers-exempt"
    listing.write_text(exempt, encoding="utf-8")
    second = tmp_path / ".cxx-headers-not-cxx"
    second.write_text(not_cxx, encoding="utf-8")
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--inc",
            str(inc),
            "--exempt",
            str(listing),
            "--not-cxx",
            str(second),
            *extra,
        ],
        capture_output=True,
        text=True,
        check=False,
    )


@needs_cxx
def test_passes_a_tree_that_parses(tmp_path: Path) -> None:
    r = _run(tmp_path, {"doppler/good.h": _GOOD})
    assert r.returncode == 0, r.stdout
    assert "1 of 1 installed headers parse" in r.stdout


@needs_cxx
def test_names_a_header_that_stops_parsing(tmp_path: Path) -> None:
    """The regression itself: a new C99-complex inline body, not exempt."""
    r = _run(tmp_path, {"doppler/good.h": _GOOD, "doppler/bad.h": _BAD})
    assert r.returncode == 1, r.stdout
    assert "doppler/bad.h does not parse as C++" in r.stdout
    assert "crealf" in r.stdout
    assert "good.h" not in r.stdout


@needs_cxx
@linux_gate
def test_a_cxx_header_is_read_too(tmp_path: Path) -> None:
    """A `.hpp` is installed like the rest, and must parse at the same std."""
    # <memory> declares operator new, which is nobody's missing C function.
    own = "#include <memory>\nusing dp_i = std::unique_ptr<int>;\n"
    good = {"doppler/good.h": _GOOD, "doppler/own.hpp": own}
    r = _run(tmp_path, good)
    assert r.returncode == 0, r.stdout
    assert "2 of 2 installed headers parse" in r.stdout
    r = _run(tmp_path, {**good, "doppler/own.hpp": "using dp_i = ;\n"})
    assert r.returncode == 1, r.stdout
    assert "doppler/own.hpp does not parse as C++" in r.stdout
    r = _run(tmp_path, {**good, "doppler/own.hpp": own + "int dp_f (int);\n"})
    assert r.returncode == 1, r.stdout
    assert "`dp_f` is declared outside" in r.stdout


@needs_cxx
@linux_gate
@pytest.mark.parametrize(
    ("edit", "says"),
    [
        # clang 23 ends the line of a function with its linkage.
        ("/FunctionDecl/s/$/ external-linkage/", "`dp_f` is declared outside"),
        # A dump nobody has seen yet must not read as "nothing found".
        ("s/FunctionDecl/FuncDecl/", "cannot read"),
    ],
)
def test_the_linkage_read_reads_this_clang_or_fails(
    tmp_path: Path, edit: str, says: str
) -> None:
    """clang++'s dump is not a stable format (doppler#4261)."""
    clang = tmp_path / "bin" / "clang++"
    clang.parent.mkdir()
    clang.write_text(
        "#!/bin/bash\nset -o pipefail\n"
        f"{shutil.which('clang++')} \"$@\" | sed '{edit}'\n",
        encoding="utf-8",
    )
    clang.chmod(0o755)
    both = ("--cxx", "g++", "--cxx", str(clang))
    bad = {"doppler/good.h": _GOOD, "doppler/f.h": "int dp_f (int);\n"}
    r = _run(tmp_path, bad, "", *both)
    assert r.returncode == 1, r.stdout
    assert says in r.stdout


@needs_cxx
@linux_gate
def test_every_object_with_a_destroy_can_be_owned(tmp_path: Path) -> None:
    """An object `dp_own.hpp` does not fit is named, with its function."""
    own = (REPO / "native/inc/doppler/dp_own.hpp").read_text(encoding="utf-8")
    obj = """\
#ifdef __cplusplus
extern "C" {
#endif
typedef struct dp_x dp_x;
dp_x *dp_x_create (int n);
/* dp_gone_destroy () is only talked about. */
#ifndef __cplusplus
int dp_hidden_destroy (double x);
#endif
%s dp_x_destroy (dp_x *x);
#ifdef __cplusplus
}
#endif
"""
    for result in ("void", "int"):
        tree = {"doppler/dp_own.hpp": own, "doppler/x.h": obj % result}
        r = _run(tmp_path, tree)
        assert r.returncode == 0, r.stdout
        assert "owns all 1 objects" in r.stdout
    # The first version of the header: it took void alone.
    old = own.replace(
        "template <class Object, class Result, Result (*destroy) (Object *)>",
        "template <class Object, void (*destroy) (Object *)>",
    ).replace(
        "struct Destroy<Result (Object *)", "struct Destroy<void (Object *)"
    )
    assert old != own
    r = _run(tmp_path, {"doppler/dp_own.hpp": old, "doppler/x.h": obj % "int"})
    assert r.returncode == 1, r.stdout
    assert "g++: doppler/dp_own.hpp does not fit DP_OWNED (x)" in r.stdout
    assert "clang++: doppler/dp_own.hpp does not fit DP_OWNED (x)" in r.stdout


@needs_cxx
def test_an_exempt_header_may_fail(tmp_path: Path) -> None:
    r = _run(
        tmp_path,
        {"doppler/good.h": _GOOD, "doppler/bad.h": _BAD},
        "doppler/bad.h  # an inline body uses crealf\n",
    )
    assert r.returncode == 0, r.stdout
    assert "1 exempt" in r.stdout


@needs_cxx
def test_the_list_only_shrinks(tmp_path: Path) -> None:
    """A listed header that parses must come off the list."""
    r = _run(
        tmp_path,
        {"doppler/good.h": _GOOD},
        "doppler/good.h  # was broken once\n",
    )
    assert r.returncode == 1, r.stdout
    assert "doppler/good.h parses as C++ now: delete its line" in r.stdout


@needs_cxx
@pytest.mark.parametrize(
    ("line", "fault"),
    [
        ("doppler/bad.h\n", "has no reason"),
        ("doppler/gone.h  # deleted long ago\n", "is not an installed header"),
    ],
)
def test_refuses_a_malformed_list(
    tmp_path: Path, line: str, fault: str
) -> None:
    r = _run(tmp_path, {"doppler/bad.h": _BAD}, line)
    assert r.returncode == 1, r.stdout
    assert fault in r.stdout


@needs_cxx
def test_one_compiler_passing_is_not_enough(tmp_path: Path) -> None:
    """`__builtin_complex` exists in clang++ and not in g++."""
    text = (
        "static inline float _Complex dp_mk (float r)\n"
        "{ return __builtin_complex (r, 0.0f); }\n"
    )
    only_clang = _run(tmp_path, {"doppler/mk.h": text}, "", "--cxx", "clang++")
    assert only_clang.returncode == 0, only_clang.stdout
    both = _run(tmp_path, {"doppler/mk.h": text})
    assert both.returncode == 1, both.stdout
    assert "g++: " in both.stdout


def test_a_missing_compiler_is_not_a_pass(tmp_path: Path) -> None:
    r = _run(
        tmp_path, {"doppler/good.h": _GOOD}, "", "--cxx", "no-such-cxx-xyz"
    )
    assert r.returncode == 1, r.stdout
    assert "has not run, so it has not passed" in r.stdout


def test_an_empty_tree_is_not_a_pass(tmp_path: Path) -> None:
    (tmp_path / "inc").mkdir()
    r = _run(tmp_path, {}, "", "--cxx", sys.executable)
    assert r.returncode == 1, r.stdout
    assert "nothing ran" in r.stdout


# The second list: headers that are not C++ headers at all. What may go on
# it is decided by the gate (Python-only, and reached by no consumer's
# include), so each rule gets a case that breaks only it.

#: A CPython helper: no C++ consumer includes it.
_PY = {"doppler/x/x_py.h": "#include <Python.h>\n" + _BAD}


@needs_cxx
def test_a_private_header_is_not_asked(tmp_path: Path) -> None:
    """It is not installed (doppler#4099), so no consumer can include it."""
    r = _run(
        tmp_path, {"doppler/good.h": _GOOD, "doppler/x/x_private.h": _BAD}
    )
    assert r.returncode == 0, r.stdout
    assert "1 of 1 installed headers parse" in r.stdout


@needs_cxx
def test_a_python_only_header_may_be_declared_not_cxx(tmp_path: Path) -> None:
    r = _run(
        tmp_path,
        {"doppler/good.h": _GOOD, "doppler/py.h": "#include <Python.h>\n"},
        not_cxx="doppler/py.h  # a CPython helper\n",
    )
    assert r.returncode == 0, r.stdout


@needs_cxx
def test_a_public_header_cannot_be_declared_not_cxx(tmp_path: Path) -> None:
    """Judgment is not a criterion: not Python-only."""
    r = _run(
        tmp_path,
        {"doppler/good.h": _GOOD, "doppler/bad.h": _BAD},
        not_cxx="doppler/bad.h  # we would rather not\n",
    )
    assert r.returncode == 1, r.stdout
    assert "`doppler/bad.h` is not Python-only" in r.stdout


@needs_cxx
@pytest.mark.parametrize("spelling", ['"doppler/x/x_py.h"', '"../x/x_py.h"'])
def test_a_listed_header_a_consumer_reaches_must_parse(
    tmp_path: Path, spelling: str
) -> None:
    """Included by a header off the list, it is a consumer's too.

    Both spellings the tree uses resolve: from the include root, and from
    the including header's own directory.
    """
    pub = f"#include {spelling}\n" + _GOOD
    r = _run(
        tmp_path,
        {"doppler/y/y_core.h": pub, **_PY},
        "doppler/y/y_core.h  # via x_py.h\n",
        not_cxx="doppler/x/x_py.h  # internals of x\n",
    )
    assert r.returncode == 1, r.stdout
    assert "`doppler/x/x_py.h` is included by doppler/y/y_core.h" in r.stdout


@needs_cxx
def test_a_listed_header_another_listed_one_reaches_may_stay(
    tmp_path: Path,
) -> None:
    """Only an include from OFF the list makes a header a consumer's."""
    r = _run(
        tmp_path,
        {
            "doppler/good.h": _GOOD,
            "doppler/z/z_py.h": (
                '#include <Python.h>\n#include "doppler/x/x_py.h"\n'
            ),
            **_PY,
        },
        not_cxx=(
            "doppler/x/x_py.h  # internals of x\n"
            "doppler/z/z_py.h  # internals of z\n"
        ),
    )
    assert r.returncode == 0, r.stdout


@needs_cxx
@pytest.mark.parametrize(
    ("exempt", "not_cxx", "fault"),
    [
        (
            "doppler/x/x_py.h  # broken\n",
            "doppler/x/x_py.h  # internals\n",
            "is on both",
        ),
        ("", "doppler/x/x_py.h\n", "has no reason"),
        ("", "doppler/x/gone_py.h  # deleted\n", "not an installed"),
    ],
)
def test_refuses_a_malformed_second_list(
    tmp_path: Path, exempt: str, not_cxx: str, fault: str
) -> None:
    r = _run(
        tmp_path, {"doppler/good.h": _GOOD, **_PY}, exempt, not_cxx=not_cxx
    )
    assert r.returncode == 1, r.stdout
    assert fault in r.stdout
