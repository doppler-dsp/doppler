"""The limits-test gate, exercised over a seeded tree.

`scripts/check_limits_tests.py` (`make limits-tests-check`) requires every
validation report to have its limits asserted by the
`test_validation_limits.py` beside it (#3798). Each case here starts from a
small tree the gate passes and breaks one rule, so every refusal is seen to
fire and is seen to be the only one.
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from pathlib import Path, PurePath, PureWindowsPath
from typing import Any

import pytest

from doppler.tests._repo import repo_root

SCRIPT = repo_root(__file__) / "scripts" / "check_limits_tests.py"

_LISTED = "src/doppler/x/tests/test_validation_limits.py"
_FOUND = "src/doppler/tests/test_validation_limits.py"

_BODY = """
@pytest.fixture(scope="module", params=sorted(OBJECTS))
def report(request):
    return OBJECTS[request.param].build(write=False)


def test_every_limit_holds(report):
    failed = list(report.failures())
    assert not failed, "limits FAILED"
"""

#: One module that lists its two reports, one that discovers its own.
_CLEAN = {
    "src/doppler/x/tests/validation/a/validate.py": "",
    "src/doppler/x/tests/validation/b/validate.py": "",
    _LISTED: (
        "import pytest\n"
        "from doppler.x.tests.validation.a import validate as a_validate\n"
        "from doppler.x.tests.validation.b import validate as b_validate\n"
        'OBJECTS = {"a": a_validate, "b": b_validate}\n' + _BODY
    ),
    "src/doppler/tests/validation/c/validate.py": "",
    _FOUND: (
        "import pytest\n"
        "def _discover():\n"
        '    return {d.name: d for d in HERE.glob("validation/*/")}\n'
        "OBJECTS = _discover()\n" + _BODY
    ),
}


def _run(tmp_path: Path, files: dict[str, str]) -> tuple[int, list[str]]:
    """The gate's exit code, and the gaps it lists, over `files`."""
    (tmp_path / "src").mkdir()
    for rel, text in files.items():
        p = tmp_path / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
    out = subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(tmp_path)],
        capture_output=True,
        text=True,
    )
    assert not out.stderr, out.stderr
    lines = out.stdout.splitlines()
    if out.returncode == 0:
        assert "OK -- 3 report(s)" in lines[0]
        assert "2 limits test(s)" in lines[0]
    return out.returncode, [s.strip() for s in lines[1:-1]]


def test_the_clean_tree_passes(tmp_path: Path) -> None:
    assert _run(tmp_path, _CLEAN) == (0, [])


def test_a_missing_test_names_every_report(tmp_path: Path) -> None:
    files = {k: v for k, v in _CLEAN.items() if k != _LISTED}
    rc, gaps = _run(tmp_path, files)
    assert rc == 1
    assert len(gaps) == 2
    assert all(g.endswith(f"write {_LISTED}") for g in gaps)


def test_no_report_at_all_is_a_failure(tmp_path: Path) -> None:
    files = {k: v for k, v in _CLEAN.items() if "/validation/" not in k}
    assert _run(tmp_path, files)[0] == 1


@pytest.mark.parametrize(
    ("rel", "old", "new", "says"),
    [
        (_LISTED, ', "b": b_validate', "", "b/validate.py: not in"),
        # The name is there; the module behind it is another report's.
        (_LISTED, "validation.b import", "validation.a import", "b/validate"),
        (_LISTED, "OBJECTS = {", "THINGS = {", "assigns no OBJECTS"),
        (_LISTED, "sorted(OBJECTS)", '["a"]', "no fixture"),
        (_LISTED, "sorted(OBJECTS)", "sorted(OBJECTS)[:1]", "no fixture"),
        (_LISTED, "write=False", "write=True", "no fixture"),
        (_LISTED, "write=False", "", "no fixture"),
        (_LISTED, "assert not failed", "print(failed)  #", "no test asserts"),
        (_LISTED, "report.failures()", "[]", "no test asserts"),
        (_LISTED, "def test_every", "def every", "no test asserts"),
        (_LISTED, "import pytest", "import (", "cannot be parsed"),
        (_FOUND, "validation/*/", "validation/d*/", "c/validate.py: not in"),
        (_FOUND, "report.failures()", "[]", "no test asserts"),
    ],
)
def test_one_broken_rule_is_the_one_gap(
    tmp_path: Path, rel: str, old: str, new: str, says: str
) -> None:
    assert _CLEAN[rel].count(old) == 1
    rc, gaps = _run(tmp_path, {**_CLEAN, rel: _CLEAN[rel].replace(old, new)})
    assert rc == 1
    assert len(gaps) == 1, gaps
    assert says in gaps[0]


class _WindowsRelative(type(Path())):  # type: ignore[misc]
    """A real path whose relative form prints as it does on Windows.

    The same stand-in as test_double_draw_gate.py's: the gate walks the
    seeded tree with this class, so every `relative_to` it takes comes
    back backslash-separated, and a finding that skips `as_posix()`
    shows it on Linux too.
    """

    def relative_to(self, *other: Any, **kw: Any) -> PurePath:
        """The relative path, separated by a backslash."""
        return PureWindowsPath(Path(self).relative_to(*other, **kw))


_A = "src/doppler/x/tests/validation/a/validate.py"
_B = "src/doppler/x/tests/validation/b/validate.py"


@pytest.mark.parametrize(
    ("drop", "edit", "want"),
    [
        (
            _LISTED,
            None,
            [
                f"{v}: no test asserts its limits; write {_LISTED}"
                for v in (_A, _B)
            ],
        ),
        (
            None,
            ('"b": b_validate', ""),
            [f"{_B}: not in the OBJECTS of {_LISTED}"],
        ),
    ],
    ids=["missing-test", "unlisted-report"],
)
def test_a_finding_names_its_file_with_a_slash(
    tmp_path: Path,
    drop: str | None,
    edit: tuple[str, str] | None,
    want: list[str],
) -> None:
    """Every path in a finding uses `/`, whatever the OS separator is.

    Windows CI printed `src\\doppler\\x\\...` here before (#3798). One
    case per finding that names a file. Run in-process, since a
    subprocess cannot be handed the stand-in.
    """
    files = {k: v for k, v in _CLEAN.items() if k != drop}
    if edit:
        files[_LISTED] = files[_LISTED].replace(*edit)
    for rel, text in files.items():
        f = tmp_path / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text, encoding="utf-8")
    spec = importlib.util.spec_from_file_location("_limits_gate", SCRIPT)
    assert spec and spec.loader
    gate = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gate)
    bad, _, _ = gate.check(_WindowsRelative(tmp_path))
    assert bad == want, bad
