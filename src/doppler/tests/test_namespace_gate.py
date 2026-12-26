"""The namespace gate, over seeded header trees.

`make namespace-check` reads every installed header with clang and refuses a
name a C program would see without the `dp_` / `DP_` prefix (doppler#4099).
Each kind of name gets a header that has only that fault, so a kind the
reader stopped seeing turns one case red.
"""

from __future__ import annotations

import doctest
import importlib.util
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

SCRIPTS = repo_root(__file__) / "scripts"

needs_clang = pytest.mark.skipif(
    shutil.which("clang") is None,
    reason="the gate reads headers with clang; CI's C job has it",
)

_GOOD = "#define DP_A 1\ntypedef struct dp_s { int field; } dp_t;\n"


def _tree(tmp_path: Path, headers: dict[str, str], listed: str = "") -> Path:
    """A repository with the gate, ``headers`` under native/inc, the list.

    Its own copy of the scripts, so KEPT can be emptied: the entries name
    what the real tree's headers define, which a seeded tree does not.
    """
    scripts = tmp_path / "scripts"
    scripts.mkdir()
    for name in ("_gitbase", "_c_source", "check_installed_headers"):
        shutil.copy(SCRIPTS / f"{name}.py", scripts)
    text = (SCRIPTS / "check_namespace.py").read_text(encoding="utf-8")
    call = "    args = ap.parse_args(argv)\n"
    assert text.count(call) == 1
    (scripts / "check_namespace.py").write_text(
        text.replace(call, call + "    KEPT.clear()\n"), encoding="utf-8"
    )
    (scripts / ".unprefixed-names").write_text(listed, encoding="utf-8")
    for name, body in headers.items():
        path = tmp_path / "native" / "inc" / "doppler" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body, encoding="utf-8")
    return tmp_path


def _run(root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(root / "scripts" / "check_namespace.py"), *extra],
        capture_output=True,
        text=True,
        check=False,
    )


@needs_clang
def test_passes_a_prefixed_tree(tmp_path: Path) -> None:
    """Fields, parameters, locals and comments are nobody's name space."""
    body = (
        _GOOD + "/* #define OLD 1 */\n"
        "static inline int dp_f (int arg) { int local = arg; return local; }\n"
    )
    r = _run(_tree(tmp_path, {"a/a.h": body}))
    assert r.returncode == 0, r.stdout
    assert "0 without it" in r.stdout


@needs_clang
@pytest.mark.parametrize(
    ("body", "said"),
    [
        ("#define BAD 1\n", "macro `BAD`"),
        ("#ifndef BAD\n#define BAD\n#endif\n", "macro `BAD`"),
        ("#ifdef _WIN32\n#define BAD(x) x\n#endif\n", "macro `BAD`"),
        ("enum { BAD = 1 };\n", "enum value `BAD`"),
        ("struct dp_q { enum { BAD } f; };\n", "enum value `BAD`"),
        ("enum bad { DP_Q };\n", "enum tag `bad`"),
        ("typedef struct bad dp_q;\n", "struct tag `bad`"),
        ("struct dp_q { struct bad { int x; } f; };\n", "struct tag `bad`"),
        ("typedef union bad { int x; } dp_q;\n", "union tag `bad`"),
        ("typedef int (*bad) (void);\n", "type `bad`"),
        ("static inline int bad (void) { return 0; }\n", "function `bad`"),
        ("int bad (void);\n", "function `bad`"),
        ("static const int bad = 1;\n", "variable `bad`"),
        (
            "#ifdef _WIN32\nstatic int bad (void) { return 0; }\n#endif\n",
            "function `bad`",
        ),
        (
            "#define DP_MK(n) static inline int n##_run (void) { return 0; }\n"
            "DP_MK (bad)\n",
            "function `bad_run`",
        ),
    ],
)
def test_names_each_kind(tmp_path: Path, body: str, said: str) -> None:
    """One fault a tree, in the second of three headers: named, and placed."""
    r = _run(
        _tree(
            tmp_path,
            {"a/a.h": _GOOD, "b/b.h": body, "c/c.h": "typedef int dp_c;\n"},
        )
    )
    assert r.returncode == 1, r.stdout
    assert f"FAIL (1)\n  doppler/b/b.h: {said} has no" in r.stdout


#: The two places a name hides from the parse: a branch this host skips, and
#: the other arm of one it takes.
_SKIPPED = [
    "#ifdef DP_NO_SUCH_HOST\n%s#endif\n",
    "#ifndef DP_NO_SUCH_HOST\nstatic inline int dp_f (void) {\n#else\n%s"
    "static inline int dp_f (void) {\n#endif\nreturn 0; }\n",
]


@needs_clang
@pytest.mark.parametrize("branch", _SKIPPED)
@pytest.mark.parametrize(
    ("body", "said"),
    [
        ("typedef HANDLE bad;\n", "type `bad`"),
        ("typedef struct { HANDLE h; } bad;\n", "type `bad`"),
        ("typedef DWORD (WINAPI *bad) (LPVOID arg);\n", "type `bad`"),
        ("struct bad { HANDLE h; };\n", "struct tag `bad`"),
        ("struct dp_q { struct bad { int x; } f; };\n", "struct tag `bad`"),
        ("union bad { LONG x; DWORD y; };\n", "union tag `bad`"),
        ("enum bad { DP_Q };\n", "enum tag `bad`"),
        ("enum { DP_Q = (1 << 2), BAD };\n", "enum value `BAD`"),
        ("struct dp_q { enum { BAD } f; };\n", "enum value `BAD`"),
        ("static const DWORD bad = 1;\n", "variable `bad`"),
        ("extern HANDLE bad;\n", "variable `bad`"),
        ("static const int dp_q = 2, bad[2] = { 1, 2 };\n", "variable `bad`"),
        (
            "__declspec(align(64)) static LONG bad;\n",
            "variable `bad`",
        ),
    ],
)
def test_names_each_kind_in_a_branch_the_host_skips(
    tmp_path: Path, branch: str, body: str, said: str
) -> None:
    """Text a parse here never reaches, some of it no C without the SDK."""
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD, "b/b.h": branch % body}))
    assert r.returncode == 1, r.stdout
    assert f"FAIL (1)\n  doppler/b/b.h: {said} has no" in r.stdout


@needs_clang
@pytest.mark.parametrize("branch", _SKIPPED)
def test_a_skipped_branch_names_only_what_it_declares(
    tmp_path: Path, branch: str
) -> None:
    """Members, parameters, locals, uses of a system's tag: no finding."""
    body = (
        "typedef struct { HANDLE h; int (*fn) (void *ctx); } dp_w_t;\n"
        "struct timespec dp_now (struct tm *t, int n);\n"
        "static inline int dp_g (LPVOID arg)\n"
        "{ static int once = 0; HANDLE h = arg; return h ? once : 1; }\n"
        'static const char *const dp_s[] = { "int bad;", "}" };\n'
        "typedef char dp_check[sizeof (HANDLE) == 8 ? 1 : -1];\n"
    )
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD, "b/b.h": branch % body}))
    assert r.returncode == 0, r.stdout


#: A host that skips an arm behind DP_HOST, and one that compiles it. Not
#: _WIN32: that arm is the live one where the suite runs on Windows, so the
#: same sample would ask another question there.
_HOSTS = {
    "skipped": "",
    "live": "#define DP_HOST 1\n#define DP_CPU 1\n",
}
on_both_hosts = pytest.mark.parametrize("host", _HOSTS.values(), ids=_HOSTS)

#: Headers a C program gets no name of ours from, whole.
_NOT_OURS = {
    "a system's tag": "#include <time.h>\ntypedef struct timespec dp_ts_t;\n",
    "a system's tag, one host's": (
        "#ifdef DP_HOST\n#include <time.h>\n"
        "typedef struct timespec dp_ts_t;\n#endif\n"
    ),
    "_Pragma": (
        '_Pragma("pack(push, 1)")\ntypedef struct { int x; } dp_p_t;\n'
        '_Pragma("pack(pop)")\n'
    ),
    "__pragma": (
        "#ifdef _MSC_VER\n__pragma(pack(push, 1))\n"
        "typedef struct { int x; } dp_p_t;\n__pragma(pack(pop))\n#endif\n"
    ),
    "a template": (
        "#ifdef __cplusplus\n"
        "template <typename T, typename U> struct dp_x { T t; U u; };\n"
        "#endif\n"
    ),
    "using": "#if defined(__cplusplus)\nusing std::complex;\n#endif\n",
    "the else of C": (
        "#ifndef __cplusplus\ntypedef int dp_i_t;\n#else\n"
        "using std::complex;\n#endif\n"
    ),
    "a newer C++": (
        "#if defined __cplusplus && __cplusplus >= 201103L\n"
        "using std::complex;\n#endif\n"
    ),
    "a split brace": (
        "static inline int dp_h (int x)\n{\n"
        "#ifndef DP_HOST\n  x += 1;\n#else\n  if (x) {\n#endif\n"
        "  x += 2;\n#ifndef DP_HOST\n  x += 3;\n#else\n  }\n#endif\n"
        "  int y = x;\n  return y;\n}\n"
    ),
    "a split brace, asked both ways": (
        "static inline int dp_h (int x)\n{\n"
        "#if !defined(DP_HOST)\n  x += 1;\n#else\n  if (x) {\n#endif\n"
        "  x += 2;\n#ifdef DP_HOST\n  }\n#endif\n"
        "  int y = x;\n  return y;\n}\n"
    ),
}


@needs_clang
@on_both_hosts
@pytest.mark.parametrize("body", _NOT_OURS.values(), ids=_NOT_OURS)
def test_what_is_not_ours_is_not_named(
    tmp_path: Path, body: str, host: str
) -> None:
    """Ordinary headers a reader of text could take a name from."""
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD, "b/b.h": host + body}))
    assert r.returncode == 0, r.stdout


@needs_clang
@pytest.mark.parametrize(("host", "code"), [("skipped", 0), ("live", 1)])
def test_a_tag_only_a_typedef_names(
    tmp_path: Path, host: str, code: int
) -> None:
    """The one answer that depends on the host.

    With no include to give it, the tag is the header's own, and clang says
    so. In a skipped arm the text cannot tell it from a system's, and a
    system's must pass.
    """
    body = "#ifdef DP_HOST\ntypedef struct bad dp_q;\n#endif\n"
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD, "b/b.h": _HOSTS[host] + body}))
    assert r.returncode == code, r.stdout
    assert ("struct tag `bad` has no" in r.stdout) == bool(code)


@needs_clang
@on_both_hosts
@pytest.mark.parametrize(
    "body",
    [
        "#ifdef DP_HOST\n#ifdef __cplusplus\nusing std::x;\n#else\n"
        "typedef int bad;\n#endif\n#endif\n",
        "#ifdef DP_HOST\n#if defined(__cplusplus) || defined(DP_CPU)\n"
        "typedef int bad;\n#endif\n#endif\n",
        "#ifndef DP_HOST\nint dp_i;\n#endif\n#ifdef DP_HOST\n"
        "typedef int bad;\n#endif\n",
        "#if defined(DP_HOST) && defined(DP_CPU)\nint dp_i;\n"
        "#elif defined(DP_HOST)\nint dp_j;\n#else\n#ifdef DP_NO_SUCH\n"
        "typedef int bad;\n#endif\n#endif\n",
    ],
    ids=["C's else", "C or C++", "asked again", "nested"],
)
def test_an_arm_c_can_take_is_read(
    tmp_path: Path, body: str, host: str
) -> None:
    """Leaving C++ out and answering a condition once hide no arm of C's."""
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD, "b/b.h": host + body}))
    assert "type `bad` has no" in r.stdout, r.stdout


@needs_clang
def test_a_listed_name_passes_and_must_come_off(tmp_path: Path) -> None:
    line = "OLD  # macro, doppler/a/a.h\n"
    root = _tree(tmp_path, {"a/a.h": "#define OLD 1\n"}, line)
    r = _run(root)
    assert r.returncode == 0, r.stdout
    assert "1 without it" in r.stdout

    header = root / "native" / "inc" / "doppler" / "a" / "a.h"
    header.write_text("#define DP_OLD 1\n#define NEW 1\n", encoding="utf-8")
    r = _run(root)
    assert "`OLD` is no longer an unprefixed name" in r.stdout
    # --write takes OLD off and does not forgive NEW.
    r = _run(root, "--write")
    assert r.returncode == 1, r.stdout
    assert "macro `NEW` has no" in r.stdout
    left = (root / "scripts" / ".unprefixed-names").read_text(encoding="utf-8")
    assert "OLD" not in left
    assert "NEW" not in left


@needs_clang
def test_a_private_header_is_not_read(tmp_path: Path) -> None:
    tree = {"a/a.h": _GOOD, "a/a_private.h": "#define BAD 1\n"}
    r = _run(_tree(tmp_path, tree))
    assert r.returncode == 0, r.stdout


@needs_clang
@pytest.mark.parametrize(
    "body", ["int dp_f (dp_missing_t x);\n", '#include "a_private.h"\n']
)
def test_a_tree_that_does_not_parse_is_not_a_pass(
    tmp_path: Path, body: str
) -> None:
    r = _run(_tree(tmp_path, {"a/a.h": body}))
    assert r.returncode == 1, r.stdout
    assert "do not parse" in r.stdout


@pytest.fixture
def gate(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    """The gate as a module, for what takes no compiler to ask."""
    monkeypatch.syspath_prepend(str(SCRIPTS))
    spec = importlib.util.spec_from_file_location(
        "check_namespace", SCRIPTS / "check_namespace.py"
    )
    assert spec is not None
    assert spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_the_doctests(gate: ModuleType) -> None:
    result = doctest.testmod(gate)
    assert result.attempted > 0
    assert result.failed == 0


def test_a_windows_path_is_placed(gate: ModuleType) -> None:
    """The spelling clang gave on Windows, where no name was matched."""
    root = r"C:\Users\a\Temp\tmp1\inc"
    seen = [
        ("bad", "type", root + "/doppler/b/b.h"),
        ("size_t", "type", r"C:\Program Files\MSVC\include\vcruntime.h"),
    ]
    got = gate.placed(seen, root, ["typedef int bad;\n"])
    assert got == {("bad", "type", "doppler/b/b.h")}


def test_no_declaration_matched_is_not_a_pass(gate: ModuleType) -> None:
    seen = [("bad", "type", "/elsewhere/doppler/b/b.h")]
    with pytest.raises(RuntimeError, match="declared no name"):
        gate.placed(seen, "/t/inc", ["#define DP_A 1\n", "typedef int bad;\n"])
    # Headers of macros alone declare nothing, and that is no fault.
    assert gate.placed(seen, "/t/inc", ["#define DP_A 1\n"]) == set()


def test_no_clang_is_not_a_pass(tmp_path: Path) -> None:
    r = _run(_tree(tmp_path, {"a/a.h": _GOOD}), "--clang", "no-such-clang")
    assert r.returncode == 1, r.stdout
    assert "has not run, so it has not passed" in r.stdout


def test_the_list_may_not_grow(tmp_path: Path) -> None:
    """Asked of git, with no compiler: this half runs on `make lint`."""
    old = "OLD  # macro, doppler/a/a.h\nGONE  # macro, doppler/a/a.h\n"
    root = _tree(tmp_path, {"a/a.h": _GOOD}, old)

    def git(*args: str) -> None:
        who = ["-c", "user.name=t", "-c", "user.email=t@example.invalid"]
        subprocess.run(["git", *who, *args], cwd=root, check=True)

    git("init", "-q", "-b", "base")
    git("add", "-A")
    git("commit", "-q", "-m", "base")
    git("switch", "-q", "-c", "work")
    listing = root / "scripts" / ".unprefixed-names"

    listing.write_text("OLD  # macro, doppler/moved.h\n", encoding="utf-8")
    r = _run(root, "--list-only", "--base", "base")
    assert r.returncode == 0, r.stdout

    listing.write_text(old + "NEW  # macro, doppler/a/a.h\n", encoding="utf-8")
    r = _run(root, "--list-only", "--base", "base")
    assert r.returncode == 1, r.stdout
    assert "`NEW` was ADDED" in r.stdout

    r = _run(root, "--list-only", "--base", "no-such-ref")
    assert r.returncode == 1, r.stdout
    assert "has not been checked" in r.stdout
