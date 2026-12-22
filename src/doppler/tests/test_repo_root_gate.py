"""The repo-root gate: what it refuses, what it lets through.

``scripts/check_repo_root.py`` holds that no code in the package counts
directories up to the repo root (#2711). Each case is one file of a scratch
tree at ``src/doppler/tests/``, from which the package is 2 levels up, the
directory holding it 3 and the repo root 4.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_repo_root.py"


def _gate(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), str(root)],
        capture_output=True,
        text=True,
        encoding="utf-8",
    )


def _tree(root: Path, body: str) -> Path:
    f = root / "src" / "doppler" / "tests" / "test_x.py"
    f.parent.mkdir(parents=True)
    f.write_text(body, encoding="utf-8")
    return root


def test_the_tree_is_clean() -> None:
    r = _gate(REPO)
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize(
    ("body", "where"),
    [
        ("R = Path(__file__).resolve().parents[3]\n", "1: Path("),
        ("R = pathlib.Path(__file__).parents[3]\n", "1: pathlib."),
        ("R = Path(__file__).parent.parent.parent.parent\n", "1: Path("),
        ("H = Path(__file__).parent\nD = H.parents[2] / 'docs'\n", "2: H.p"),
        ("P = Path(__file__).parents[2]\ndef f():\n    P.parent\n", "3: P."),
        ("R = Path(__file__).parent / '../../..'\n", "1: Path("),
        ("R = Path(__file__).parent.joinpath('..', '..', '..')\n", "1: Path("),
        (
            "R = os.path.join(os.path.dirname(__file__), '..', '..', '..')\n",
            "1: os.path.join",
        ),
        (
            "R = os.path.dirname(os.path.dirname(os.path.dirname("
            "os.path.dirname(os.path.abspath(__file__)))))\n",
            "1: os.path.dirname",
        ),
        ("R = Path(__file__).parents[-1]\n", "1: Path("),
        (
            "D = os.path.dirname(__file__)\n"
            "R = os.path.join(D, '..', '..', '..', 'docs')\n",
            "2: os.path.join",
        ),
        ("H = Path(__file__).parent\nD = H / '../../../docs'\n", "2: H / "),
        (
            "H = Path(__file__).parent\n"
            "D = H.joinpath('..', '..', '..', 'native')\n",
            "2: H.joinpath",
        ),
        (
            "H = Path(__file__).parent\n"
            "D = Path(H, '..', '..', '..', 'native')\n",
            "2: Path(H",
        ),
        (
            "D = os.path.dirname(__file__)\n"
            "R = os.path.join(D, os.pardir, os.pardir, "
            "os.pardir, 'docs')\n",
            "2: os.path.join",
        ),
        ("R = Path(__file__).with_name('a').parents[3]\n", "1: Path("),
        (
            "from pathlib import Path as P\nR = P(__file__).parents[3]\n",
            "2: P(",
        ),
    ],
    ids=[
        "parents",
        "module",
        "parent-chain",
        "alias",
        "alias-in-function",
        "dotdot",
        "joinpath",
        "os-join",
        "os-dirname",
        "negative",
        "os-join-and-down",
        "dotdot-and-down",
        "joinpath-and-down",
        "path-and-down",
        "pardir",
        "with-name",
        "imported-as",
    ],
)
def test_a_count_out_of_the_package(
    tmp_path: Path, body: str, where: str
) -> None:
    r = _gate(_tree(tmp_path, body))
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"  src/doppler/tests/test_x.py:{where}" in r.stdout
    assert r.stdout.count("test_x.py:") == 1, r.stdout


@pytest.mark.parametrize(
    "body",
    [
        "PKG = Path(__file__).resolve().parents[1]\n",
        "SRC = Path(__file__).parent.parent.parent\n",
        "F = Path(__file__).parent / 'a' / 'b'\nU = F.parents[2]\n",
        "D = Path(__file__).parent / '../../x.py'\n",
        "S = repo_root(__file__) / 'scripts' / 'x.py'\nR = S.parents[1]\n",
        "import m\nR = Path(m.__file__).parents[9]\n",
        "for p in Path(__file__).parents:\n    print(p)\n",
        "# Path(__file__).parents[3]\nX = __file__\n",
    ],
    ids=[
        "package",
        "holder",
        "down-up",
        "up-down",
        "helper",
        "other",
        "walk",
        "prose",
    ],
)
def test_what_is_right_in_both_trees_passes(tmp_path: Path, body: str) -> None:
    r = _gate(_tree(tmp_path, body))
    assert r.returncode == 0, r.stdout + r.stderr


def test_the_package_deeper_down_may_go_further_up(tmp_path: Path) -> None:
    """The limit is each file's own depth, not one number."""
    deep = tmp_path / "src/doppler/a/tests/validation/b/validate.py"
    deep.parent.mkdir(parents=True)
    deep.write_text("S = Path(__file__).parents[5]\n", encoding="utf-8")
    assert _gate(tmp_path).returncode == 0
    deep.write_text("S = Path(__file__).parents[6]\n", encoding="utf-8")
    assert _gate(tmp_path).returncode == 1


def test_a_tree_with_nothing_to_read_fails(tmp_path: Path) -> None:
    r = _gate(tmp_path)
    assert r.returncode == 1
    assert "the discovery is broken" in r.stdout
