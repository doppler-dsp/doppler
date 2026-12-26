"""The gate that keeps a docs page readable on GitHub, on a seeded tree.

`scripts/check_github_view.py` holds two rules (doppler#4163): a callout has
GitHub's form, and a page that includes code opens with a link to itself on
the site. Each case below is a page that breaks one of them, or a page that
shows the refused syntax on purpose and must pass.

The last tests are about the readers of the pages: a callout is a quote, and
a gate that reads fences must still see the ones inside it.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._docs_snippet_common import iter_fences, read_page
from doppler.tests._platform import skip_without_posix_shell
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
sys.path.insert(0, str(REPO / "scripts"))

import check_github_view as gate  # noqa: E402

GOOD = "# T\n\n> [!NOTE]\n> **Read this.**\n>\n> ```sh\n> make\n> ```\n"
INCLUDE = '```c\n--8<-- "a.c:part"\n```\n'


def _run(root: Path, page: str, *args: str) -> tuple[int, str]:
    (root / "docs" / "guide").mkdir(parents=True, exist_ok=True)
    (root / "mkdocs.yml").write_text("site_url: https://x.org/d/\n")
    p = root / "docs" / "guide" / "p.md"
    p.write_text(page, encoding="utf-8")
    rc = gate.main(["--root", str(root), *args])
    return rc, p.read_text(encoding="utf-8")


def test_the_form_github_renders_passes(tmp_path: Path) -> None:
    assert _run(tmp_path, GOOD)[0] == 0


@pytest.mark.parametrize(
    "page",
    [
        '# T\n\n!!! note "Read this"\n\n    text\n',
        "# T\n\n??? tip\n\n    text\n",
        "# T\n\n???+ tip\n\n    text\n",
        "# T\n\n- item\n\n    !!! note\n\n        text\n",
        "# T\n\n> [!DANGER]\n> text\n",
        "# T\n\n> [!NOTE] text on the marker's line\n",
        '# T\n\n> [!NOTE]\n> ```c\n> --8<-- "a.c"\n> ```\n',
        "# T\n\n- item\n\n    > [!NOTE]\n    > text\n",
        "# T\n\n>[!NOTE]\n> text\n",
        "# T\n\n> [!NOTE]\n>```python\n>x\n>```\n",
    ],
    ids=[
        "bang",
        "closed",
        "open",
        "nested",
        "kind",
        "same-line",
        "include",
        "in-a-list",
        "tight-marker",
        "tight-fence",
    ],
)
def test_a_form_one_of_the_two_shows_raw_is_refused(
    tmp_path: Path, page: str, capsys: pytest.CaptureFixture[str]
) -> None:
    rc, _ = _run(tmp_path, page, "--fix")
    assert rc == 1
    assert "docs/guide/p.md:" in capsys.readouterr().err


@pytest.mark.parametrize(
    "page",
    [
        "# T\n\n```markdown\n!!! note\n\n    text\n```\n",
        "# T\n\n```markdown\n> [!DANGER]\n```\n",
        "# T\n\nThe form `!!! note` is refused.\n",
        '# T\n\n```c\n;--8<-- "a.c"\n```\n',
    ],
    ids=["fence", "fenced-kind", "span", "escaped-include"],
)
def test_a_page_may_show_the_syntax(tmp_path: Path, page: str) -> None:
    assert _run(tmp_path, page)[0] == 0


def test_a_page_with_an_include_needs_its_link(tmp_path: Path) -> None:
    page = f"---\ndescription: d\n---\n\n# T\n\ntext\n\n{INCLUDE}"
    assert _run(tmp_path, page)[0] == 1
    rc, fixed = _run(tmp_path, page, "--fix")
    assert rc == 0
    top = fixed.split("text\n")[0]
    assert top.index("# T") < top.index('href="https://x.org/d/guide/p/"')
    # Written once, and accepted without --fix.
    assert _run(tmp_path, fixed) == (0, fixed)
    # A stale address is a missing link, and the link goes with the include.
    assert _run(tmp_path, fixed.replace("guide/p/", "old/"))[0] == 1
    assert "github-only" not in gate.with_link(
        fixed.replace(INCLUDE, ""), "https://x.org/d/guide/p/"
    )


def test_no_page_is_not_a_pass(tmp_path: Path) -> None:
    (tmp_path / "docs").mkdir()
    assert gate.main(["--root", str(tmp_path)]) == 1


def test_a_fence_in_a_callout_is_read(tmp_path: Path) -> None:
    p = tmp_path / "p.md"
    p.write_text(GOOD + "\n```console\n$ cat <<E\n> kept\n```\n")
    assert [c for _, c in iter_fences(read_page(p), "sh|console")] == [
        "make",
        "$ cat <<E\n> kept",
    ]


def test_the_walk_reads_a_fence_in_a_callout(tmp_path: Path) -> None:
    skip_without_posix_shell("tests/install/fence.sh")
    p = tmp_path / "p.md"
    p.write_text(GOOD)
    out = subprocess.run(
        ["bash", str(REPO / "tests/install/fence.sh"), str(p), "^# T", "make"],
        capture_output=True,
        text=True,
        check=True,
    )
    assert out.stdout == "make\n"
