"""What a user meets first: each rule is seen red once, on a planted case.

``scripts/check_user_first.py`` reads constructors, the numbers in examples,
the example projects CI builds and the length of the examples (doppler#4255).
These cases run the real script on a small tree that is right, and break one
thing at a time.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "check_user_first.py"
EXEMPT = "scripts/.user-first-exempt"
LONG = "x = 1\n" * 271

CI = "      run: make test-examples\n      run: tests/install/three.ps1\n"

#: A tree every rule holds in.
GOOD = {
    "native/inc/doppler/ccsds/ccsds_415.h": (
        "#define DP_CCSDS_415_SF 1023u\n"
        "#define DP_CCSDS_415_GOLD_TAPS_A 934u\n"
        "#define DP_CCSDS_415_SPAN 25.51 /* ppm */\n"
    ),
    "native/inc/doppler/ccsds/ccsds_415_frame.h": (
        "#define DP_CCSDS_415_ACQ_BITS 128u\n"
    ),
    "src/doppler/sig/sig.pyi": (
        "class Short:\n"
        "    def __init__(self, a: int, b: int, c: int = ...) -> None: ...\n"
    ),
    "src/doppler/examples/a_demo.py": '# 934\ntext = "934"\nn = 128\n'
    # An f-string in another: text on every version of Python.
    "s = f\"934 {f'{n}'} {f'{n} 934'} 934\"\n",
    "docs/guide/a.md": "It is 934.\n\n```python\nn = 1023\n```\n",
    "example-projects/README.md": "all\n",
    "example-projects/one/README.md": "make\n",
    "example-projects/three/README.md": "make\n",
    "tests/install/three.ps1": "$p = 'example-projects/three' # why\n",
    ".github/workflows/ci.yml": CI,
    "standard.mk": "test-examples:\n\t$(TEST_EXAMPLES_CMD)\n",
    "Makefile": (
        "TEST_EXAMPLES_CMD = $(MAKE) -s built\n"
        "built: ## Build it\n\t$(MAKE) -C example-projects/one\n"
        "unused:\n\t$(MAKE) -C example-projects/two\n"
    ),
}


def _write(root: Path, files: dict[str, str]) -> None:
    for rel, text in files.items():
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")


def _run(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root), *args],
        capture_output=True,
        text=True,
        check=False,
    )


def test_a_tree_that_holds_passes(tmp_path: Path) -> None:
    _write(tmp_path, GOOD)
    r = _run(tmp_path)
    assert r.returncode == 0, r.stderr


@pytest.mark.parametrize(
    ("files", "says"),
    [
        (
            {
                "src/doppler/sig/sig.pyi": "class Long:\n"
                "    def __init__(self, a, b, c, d=...) -> None: ...\n"
            },
            "call doppler.sig.Long: needs 3 arguments",
        ),
        (
            {"native/examples/a.c": "int a;\nint taps = 934;\n"},
            "number native/examples/a.c:934: line 2: this is "
            "DP_CCSDS_415_GOLD_TAPS_A",
        ),
        (
            {"docs/guide/a.md": "x\n\n```python\nspan = 25.51\n```\n"},
            "number docs/guide/a.md:25.51: line 4",
        ),
        (
            {"docs/guide/a.md": "```pycon\n>>> f(0x3A6)\n934\n```\n"},
            "number docs/guide/a.md:0x3A6: line 2",
        ),
        (
            {"example-projects/two/README.md": "make\n"},
            "project example-projects/two: no CI job builds it",
        ),
        (
            {
                "example-projects/two/README.md": "make\n",
                ".github/workflows/ci.yml": CI
                + "# example-projects/two is not built here\n",
            },
            "project example-projects/two: no CI job builds it",
        ),
        (
            {
                "example-projects/two/README.md": "make\n",
                ".github/workflows/ci.yml": "on:\n  push:\n    paths:\n"
                "      - docs/a.md\n\n      - example-projects/two/a.c\n" + CI,
            },
            "project example-projects/two: no CI job builds it",
        ),
        (
            {
                "example-projects/two/README.md": "make\n",
                "standard.mk": "test-examples:\n"
                "\t# example-projects/two is not built here\n"
                "\t$(TEST_EXAMPLES_CMD)\n",
            },
            "project example-projects/two: no CI job builds it",
        ),
        (
            {
                "example-projects/two/README.md": "make\n",
                "tests/install/three.ps1": "<# not\nexample-projects/two #>\n"
                "$p = 'example-projects/three'\n",
            },
            "project example-projects/two: no CI job builds it",
        ),
        (
            {"example-projects/one/child/README.md": "make\n"},
            "project example-projects/one/child: no CI job builds it",
        ),
        (
            {
                "example-projects/three/child/README.md": "make\n",
                "tests/install/three.ps1": "example-projects/three/child\n",
            },
            "project example-projects/three: no CI job builds it",
        ),
        (
            {
                "src/doppler/sig/__init__.py": '__all__ = ["Bank"]\n',
                "src/doppler/sig/bank.py": "class Bank:\n"
                "    def __init__(self, a, *, b, c, d=1): ...\n"
                "class Hidden:\n    def __init__(self, a, b, c): ...\n",
            },
            "call doppler.sig.Bank: needs 3 arguments",
        ),
        (
            {"src/doppler/examples/b_demo.py": LONG},
            "length src/doppler/examples/b_demo.py: 271 lines of code",
        ),
    ],
)
def test_a_planted_case_is_named(
    tmp_path: Path, files: dict[str, str], says: str
) -> None:
    _write(tmp_path, {**GOOD, **files})
    r = _run(tmp_path)
    assert r.returncode == 1
    assert says in r.stderr
    assert r.stderr.count("\n  ") == 1, r.stderr


def test_a_length_counts_code_only(tmp_path: Path) -> None:
    text = '"""Long\n' + "text\n" * 300 + '"""\n' + "# why\n\n" * 300
    _write(tmp_path, {**GOOD, "src/doppler/examples/b_demo.py": text})
    assert _run(tmp_path).returncode == 0


def test_a_copied_file_is_judged_once(tmp_path: Path) -> None:
    """A file shared by two projects counts where it is edited, only there."""
    a, b = "example-projects/a/run.cpp", "example-projects/b/run.cpp"
    long = "int x;\n" * 271
    _write(tmp_path, {**GOOD, a: long, b: long})
    r = _run(tmp_path)
    assert f"length {a}:" in r.stderr
    assert f"length {b}:" in r.stderr
    _write(
        tmp_path,
        {"example-projects/b/shared-files.txt": "from ../a\nrun.cpp\n"},
    )
    r = _run(tmp_path)
    assert f"length {a}:" in r.stderr
    assert f"length {b}:" not in r.stderr


def test_the_list_only_shrinks(tmp_path: Path) -> None:
    """An exception is held, is stale once it is over, and is never added."""
    long = "src/doppler/examples/b_demo.py"

    def git(*args: str) -> None:
        subprocess.run(
            ["git", "-c", "user.name=t", "-c", "user.email=t@t", *args],
            cwd=tmp_path,
            check=True,
            capture_output=True,
        )

    _write(tmp_path, {**GOOD, long: LONG, EXEMPT: f"length {long} 271: old\n"})
    _write(tmp_path, {"scripts/check_user_first.py": "the gate\n"})
    git("init", "-q", "-b", "main")
    git("add", "-A")
    git("commit", "-q", "-m", "base")
    r = _run(tmp_path, "--base", "main")
    assert r.returncode == 0, r.stderr
    assert "1 exception(s)" in r.stdout

    _write(tmp_path, {long: LONG + "y = 1\n"})
    r = _run(tmp_path, "--base", "main")
    assert f"length {long}: 272 lines of code" in r.stderr

    _write(tmp_path, {EXEMPT: f"length {long} 272: old\n"})
    r = _run(tmp_path, "--base", "main")
    assert "was added or grew; the list only shrinks" in r.stderr

    _write(tmp_path, {long: "x = 1\n"})
    r = _run(tmp_path, "--base", "main")
    assert "is no longer needed; delete the line" in r.stderr

    _write(tmp_path, {EXEMPT: f"length {long}: no number\n"})
    r = _run(tmp_path, "--base", "main")
    assert "cannot read this line" in r.stderr
