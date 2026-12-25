"""`scripts/rename_prefix.py`, over a small tree (doppler#4099).

The script writes some 800 files, so each rule it states is held on a line
where the wrong rule would give another answer.
"""

from __future__ import annotations

import os
import runpy
import shlex
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._docs_snippet_common import DOCS, iter_fences
from doppler.tests._platform import WINDOWS
from doppler.tests._repo import repo_root
from doppler.tests.test_c_doc_snippets import _compile_and_run

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "rename_prefix.py"
TABLE = """\
CF32 DP_CF32
foo_t dp_foo_t
RC_A DP_RC_A
CIC_N DP_CIC_N
hit_a dp_hit_a
hit_b dp_result_b
wfm_plan dp_wfm_plan
"""


def _run(
    tmp_path: Path, files: dict[str, str], *extra: str, table: str = TABLE
) -> tuple[subprocess.CompletedProcess[str], dict[str, str]]:
    root = tmp_path / "tree"
    # RC_A is in the tree's code, so RC_ is a family's start.
    for name, text in {"code/rc.c": "int RC_A;\n", **files}.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    listing = tmp_path / "table"
    listing.write_text(table, encoding="utf-8")
    cmd = [sys.executable, str(SCRIPT), str(root), "--table", str(listing)]
    r = subprocess.run(
        [*cmd, *extra], capture_output=True, text=True, check=False
    )
    return r, {n: (root / n).read_text(encoding="utf-8") for n in files}


@pytest.mark.parametrize(
    ("name", "before", "after"),
    [
        ("a.c", "foo_t x = CF32;\n", "dp_foo_t x = DP_CF32;\n"),
        ("a.c", "my_foo_t foo_tx;\n", "my_foo_t foo_tx;\n"),
        ("a.h", "/* a foo_t of CF32 */\n", "/* a dp_foo_t of CF32 */\n"),
        (
            "a.c",
            'f ("foo_t", \'"\', RC_A);\n',
            'f ("foo_t", \'"\', DP_RC_A);\n',
        ),
        ("a.c", 'g ("/*"); foo_t y;\n', 'g ("/*"); dp_foo_t y;\n'),
        ("a.h.in", "foo_t x;\n", "dp_foo_t x;\n"),
        # No file is renamed, so no path is.
        (
            "a.c",
            "#include <d/wfm_plan.h>\nstruct wfm_plan *p;\n",
            "#include <d/wfm_plan.h>\nstruct dp_wfm_plan *p;\n",
        ),
        (
            "a.c",
            '# include "foo_t"\nfoo_t x;\n',
            '# include "foo_t"\ndp_foo_t x;\n',
        ),
        ("a.md", "see d/wfm_plan.h\n", "see d/wfm_plan.h\n"),
        ("a.py", 'RC_A = "RC_A"  # RC_A\n', 'RC_A = "DP_RC_A"  # DP_RC_A\n'),
        (
            "a.rs",
            '/// foo_t\nfoo_t "foo_t"\n',
            '/// dp_foo_t\nfoo_t "foo_t"\n',
        ),
        ("a.toml", 'type = "foo_t"\n', 'type = "dp_foo_t"\n'),
        (
            "a.md",
            "CF32 `foo_t`\n\n```c\nint a = CF32;\n```\n\nCF32\n",
            "CF32 `dp_foo_t`\n\n```c\nint a = DP_CF32;\n```\n\nCF32\n",
        ),
        # An escape is not the start of a name, and a family is one.
        ("a.py", 'r"\\bfoo_t\\b"\n', 'r"\\bdp_foo_t\\b"\n'),
        ("a.py", 'r"RC_([A-Z])"\n', 'r"DP_RC_([A-Z])"\n'),
        ("a.py", 'x = f"RC_{y}"\n', 'x = f"DP_RC_{y}"\n'),
        ("a.h", "/* any RC_* */\n", "/* any DP_RC_* */\n"),
        ("a.py", 'RC_B = "RC_*"\n', 'RC_B = "RC_*"\n'),
        # One of the family gets more than letters in front: no start.
        (
            "a.h",
            "/* hit_* */ hit_a, hit_b;\n",
            "/* hit_* */ dp_hit_a, dp_result_b;\n",
        ),
        ("a.c", "CIC_N; /* CIC_N */\n", "DP_CIC_N; /* DP_CIC_N */\n"),
        ("a.md", "CIC_N\n", "CIC_N\n"),
        # What this repository keeps as a record is code in a caller's.
        ("benchmarks/a.c", "foo_t x;\n", "dp_foo_t x;\n"),
        ("vendor/a.c", "foo_t x;\n", "foo_t x;\n"),
    ],
)
def test_each_rule(tmp_path: Path, name: str, before: str, after: str) -> None:
    r, got = _run(tmp_path, {name: before}, "--write")
    assert r.returncode == 0, r.stdout + r.stderr
    assert got[name] == after
    # And again: a renamed tree is left as it is.
    done = {"code/rc.c": "int DP_RC_A;\n", name: after}
    r, got = _run(tmp_path, done, "--write")
    assert r.returncode == 0, r.stdout + r.stderr
    assert got[name] == after


@pytest.mark.parametrize("mark", [b"", b"\xef\xbb\xbf"], ids=["", "marked"])
@pytest.mark.parametrize("end", [b"\n", b"\r\n"], ids=["lf", "crlf"])
@pytest.mark.parametrize(
    ("name", "before", "after"),
    [
        (
            "a.md",
            b"CF32\n\n```c\nCF32 a;\n```\n\nCF32 `foo_t`\n",
            b"CF32\n\n```c\nDP_CF32 a;\n```\n\nCF32 `dp_foo_t`\n",
        ),
        # A path on the first line, behind the mark.
        (
            "a.c",
            b"#include <d/wfm_plan.h>\nfoo_t x;\n",
            b"#include <d/wfm_plan.h>\ndp_foo_t x;\n",
        ),
        # A comment, and a string, that go on after a backslash.
        (
            "a.c",
            b"// a \\\n CF32\nfoo_t x;\n",
            b"// a \\\n CF32\ndp_foo_t x;\n",
        ),
        (
            "a.c",
            b'f ("a \\\n foo_t");\nfoo_t x;\n',
            b'f ("a \\\n foo_t");\ndp_foo_t x;\n',
        ),
        # A form feed ends no line for the tokenizer.
        (
            "a.py",
            b'x = 1\n\x0c\ny = """a\nfoo_t"""\n# foo_t\n',
            b'x = 1\n\x0c\ny = """a\ndp_foo_t"""\n# dp_foo_t\n',
        ),
        ("a.rs", b"// foo_t\nfoo_t\n", b"// dp_foo_t\nfoo_t\n"),
        ("a.toml", b'a = "foo_t"\n', b'a = "dp_foo_t"\n'),
    ],
)
def test_a_file_keeps_its_line_endings(
    tmp_path: Path,
    name: str,
    before: bytes,
    after: bytes,
    end: bytes,
    mark: bytes,
) -> None:
    """In bytes, so that the machine's own endings decide nothing."""
    path = tmp_path / "tree" / name
    path.parent.mkdir()
    path.write_bytes(mark + before.replace(b"\n", end))
    r, _ = _run(tmp_path, {}, "--write")
    assert r.returncode == 0, r.stdout + r.stderr
    assert path.read_bytes() == mark + after.replace(b"\n", end)


def test_says_which_text_it_could_not_read(tmp_path: Path) -> None:
    """A source in an old Windows encoding is not passed over in silence."""
    tree = tmp_path / "tree"
    tree.mkdir()
    old = b"/* \xa9 */ foo_t x;\n"
    (tree / "a.c").write_bytes(old)
    (tree / "a.png").write_bytes(old)
    r, _ = _run(tmp_path, {}, "--write")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "a.c: not UTF-8" in r.stdout
    assert "a.png" not in r.stdout
    assert (tree / "a.c").read_bytes() == old


def test_refuses_a_folder_that_is_not_there(tmp_path: Path) -> None:
    r = subprocess.run(
        [sys.executable, str(SCRIPT), str(tmp_path / "no-such")],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 1, r.stdout + r.stderr
    assert "no such folder" in r.stdout


def test_a_name_that_is_also_a_folder(tmp_path: Path) -> None:
    """The struct tag changes; the module of that name does not."""
    files = {
        "src/plan/plan_core.c": "struct plan p; /* the plan */\n",
        "a.toml": '[module.plan]\ntype = "foo_t"\n',
    }
    r, got = _run(tmp_path, files, "--write", table=TABLE + "plan dp_plan\n")
    assert got == {
        "src/plan/plan_core.c": "struct dp_plan p; /* the plan */\n",
        "a.toml": '[module.plan]\ntype = "dp_foo_t"\n',
    }
    assert "a.toml:1: may be the C name: plan" in r.stdout


def test_a_second_run_with_a_string_left(tmp_path: Path) -> None:
    """A C string keeps the old name; that is no clash with the new one."""
    files = {"a.c": 'puts ("foo_t"); foo_t x;\n'}
    _run(tmp_path, files, "--write")
    r, got = _run(
        tmp_path, {"a.c": 'puts ("foo_t"); dp_foo_t x;\n'}, "--write"
    )
    assert r.returncode == 0, r.stdout
    assert got["a.c"] == 'puts ("foo_t"); dp_foo_t x;\n'


def test_a_dry_run_writes_nothing(tmp_path: Path) -> None:
    r, got = _run(tmp_path, {"a.c": "foo_t x;\n"})
    assert "would change 2 place(s) in 2 file(s)" in r.stdout
    assert got["a.c"] == "foo_t x;\n"


def test_names_what_a_person_has_to_read(tmp_path: Path) -> None:
    files = {
        "a.c": '#define M(x) RC_##x\nputs ("RC_A");\n',
        "a.py": "\nRC_A = 1\n",
        "a.toml": 'doc = "CF32"\n',
        "a.rs": 'let x = "foo_t";\n',
        "b.c": 'puts ("any RC_* or\\tRC_%s");\n',
    }
    r, _ = _run(tmp_path, files)
    assert "a.c:1: pasted name: RC_##x may build RC_A" in r.stdout
    assert "a.c:2: C string: RC_A" in r.stdout
    assert "a.py:2: Python code: RC_A" in r.stdout
    assert "a.rs:1: Rust string: foo_t" in r.stdout
    assert "b.c:1: C string: RC_*" in r.stdout
    assert "b.c:1: C string: RC_%" in r.stdout
    assert "a.toml:1: may be the C name: CF32" in r.stdout


def test_refuses_a_name_in_use(tmp_path: Path) -> None:
    """Two different things would become one; nothing is written."""
    files = {"a.c": "foo_t x;\n", "b.c": "typedef int dp_foo_t;\n"}
    r, got = _run(tmp_path, files, "--write")
    assert r.returncode == 1, r.stdout
    assert "`dp_foo_t` is in use already: b.c" in r.stdout
    assert got == files
    r, got = _run(tmp_path, files, "--write", "--except", "foo_t")
    assert r.returncode == 0, r.stdout
    assert got == files


def test_refuses_an_empty_table(tmp_path: Path) -> None:
    r, _ = _run(tmp_path, {"a.c": "foo_t x;\n"}, table="# none\n")
    assert r.returncode == 1, r.stdout


def test_refuses_two_names_that_meet(tmp_path: Path) -> None:
    files = {"a.c": "foo_t x; bar_t y;\n"}
    table = "foo_t dp_t\nbar_t dp_t\n"
    r, got = _run(tmp_path, files, "--write", table=table)
    assert r.returncode == 1, r.stdout
    assert got == files


def test_the_shipped_table_is_the_default(tmp_path: Path) -> None:
    """The two files, copied into a caller's tree, and no option.

    They sit where this repository has them, so the tree could be taken for
    it; and they are full of the old names, which have to stay.
    """
    tool = tmp_path / "scripts" / SCRIPT.name
    tool.parent.mkdir()
    table = SCRIPT.with_name("prefix-names.txt")
    for path in (SCRIPT, table):
        shutil.copy(path, tool.parent)
    (tmp_path / "a.c").write_text(
        "double _Complex *x = CF32;\n", encoding="utf-8"
    )
    r = subprocess.run(
        [sys.executable, str(tool), str(tmp_path), "--write"],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stdout + r.stderr
    got = (tmp_path / "a.c").read_text(encoding="utf-8")
    assert got == "double _Complex *x = DP_CF32;\n"
    assert tool.read_bytes() == SCRIPT.read_bytes()
    assert tool.with_name(table.name).read_bytes() == table.read_bytes()


def test_this_repositorys_records_are_not_read() -> None:
    """The changelog says what a name WAS, and some files are about that."""
    names = set(runpy.run_path(str(SCRIPT))["files"](repo_root(__file__)))
    assert "native/inc/doppler/farrow/farrow_core.h" in names
    records = {
        "CHANGELOG.md",
        "docs/benchmarks.md",
        "docs/dev/issues.md",
        "scripts/prefix-names.txt",
        # Their subject is a name without the prefix.
        "scripts/check_ccsds_isolation.py",
        "scripts/check_symbol_prefix.py",
        "scripts/check_namespace.py",
    }
    assert not records & names
    for name in records:
        assert (repo_root(__file__) / name).is_file(), name


def _guide(tmp_path: Path) -> tuple[str, str]:
    """The guide's program before and after the guide's commands.

    The commands are run as a caller runs them, by Python and not by a
    shell: `bash` on a Windows runner is not one. A `~` is left to the
    script, as cmd and PowerShell leave it. The program has one line more
    than the page: an include whose path holds a name of the table
    (`wfm_plan`), which no longer built when the script changed paths.
    """
    page = (DOCS / "guide" / "c-names.md").read_text(encoding="utf-8")
    (old,) = (code for _, code in iter_fences(page, "c"))
    look, write = (
        code
        for marker, code in iter_fences(page, "sh")
        if "on the program below" in (marker or "")
    )
    shown = [code for _, code in iter_fences(page, "text")]

    old = f"{old}\n#include <doppler/wfm/wfm_plan.h>\n"
    main = tmp_path / "my-program" / "main.c"
    main.parent.mkdir()
    main.write_text(old, encoding="utf-8")
    tool = tmp_path / "doppler-rename"
    tool.mkdir()
    for path in (SCRIPT, SCRIPT.with_name("prefix-names.txt")):
        shutil.copy(path, tool)

    def run(command: str) -> str:
        home = str(tmp_path)
        python, *args = shlex.split(command)
        assert python == "python3"
        r = subprocess.run(
            [sys.executable, *args],
            cwd=tmp_path,
            env={**os.environ, "HOME": home, "USERPROFILE": home},
            capture_output=True,
            text=True,
            check=False,
        )
        assert r.returncode == 0, r.stdout + r.stderr
        return r.stdout

    assert run(look).strip() == shown[0].strip()
    assert main.read_text(encoding="utf-8") == old
    run(write)
    new = main.read_text(encoding="utf-8")

    # And the page shows the lines that changed.
    (diff,) = (code for _, code in iter_fences(page, "diff"))
    for sign, text in (("-", old), ("+", new)):
        lines = [ln[1:] for ln in diff.splitlines() if ln[0] in (sign, " ")]
        assert "\n".join(lines) in text
    return old, new


def test_the_guides_commands(tmp_path: Path) -> None:
    old, new = _guide(tmp_path)
    assert old != new


@pytest.mark.skipif(
    WINDOWS,
    reason="the C page tests link libdoppler.a with cc; CI's Windows job "
    "leaves them all out (docs_snippets)",
)
def test_the_guides_program_builds(tmp_path: Path) -> None:
    """The old names no longer compile, and the new ones build and run."""
    old, new = _guide(tmp_path)
    with pytest.raises(AssertionError, match="failed to compile"):
        _compile_and_run("the old names", old, tmp_path)
    _compile_and_run("the new names", new, tmp_path)
