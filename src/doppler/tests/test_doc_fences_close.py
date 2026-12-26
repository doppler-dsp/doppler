"""Every code fence in the docs closes on a line of its own.

A closing fence with text after it does not close: the block runs on, and
the paragraph after it is shown as code, on the site and on GitHub alike.
The formatter then keeps the mistake, by giving the block a longer fence. The
gates that run the fences did not see it, because they stop at the first
three backticks: in `tracking-loops.md` a paragraph, its links and a second
example sat inside one Python block, and the first example never ran.

So a fence line inside a block is itself the error, unless the block shows
Markdown. Discovered over every page under ``docs/``; no list to forget.
"""

from __future__ import annotations

import re
import sys

from doppler.tests._repo import repo_root

REPO = repo_root(__file__)
sys.path.insert(0, str(REPO / "scripts"))
FENCE = re.compile(r"^[ \t]*(`{3,}|~{3,})(.*)$")

#: Blocks that may show a fence as their content.
SHOWS_FENCES = {"markdown", "md", "text"}


def swallowed(text: str) -> list[int]:
    """Lines where a fence sits inside a block, or a block that never ends.

    A line closes a block when it has the block's own character, as many of
    them, and nothing after. CommonMark also takes more of them, and GitHub
    does; the site's renderer does not, and shows the raw fence.
    """
    out = []
    block = None  # (fence, language, line) of the open one
    for n, line in enumerate(text.splitlines(), 1):
        m = FENCE.match(line)
        if m is None:
            continue
        fence, rest = m[1], m[2].strip()
        if block is None:
            if "`" not in rest:  # else it is a code span, not a fence
                block = (fence, rest.split(" ")[0], n)
        elif fence == block[0] and not rest:
            block = None
        elif block[1] not in SHOWS_FENCES:
            out.append(n)
    if block is not None:
        out.append(block[2])
    return out


def test_text_after_a_closing_fence_is_found() -> None:
    assert swallowed("```python\nx = 1\n``` then text\n\n```\n") == [3]


def test_the_longer_fence_a_formatter_gives_it_is_found() -> None:
    page = "````python\nx\n``` then text\n\n```python\ny\n````\n"
    assert swallowed(page) == [3, 5]


def test_a_block_that_never_ends_is_found() -> None:
    assert swallowed("text\n\n```c\nint x;\n") == [3]


def test_a_longer_closing_fence_is_found() -> None:
    assert swallowed("```python\nx\n````\n\ntext\n") == [3, 1]


def test_good_fences_pass() -> None:
    assert swallowed('```python title="a.py"\nx\n```\n\n~~~\ny\n~~~\n') == []
    assert swallowed("````markdown\n```python\nx\n```\n````\n") == []


def test_a_block_in_a_callout_is_read() -> None:
    from _docs_pages import unquoted

    page = "> [!NOTE]\n> ```python\n> x\n> ``` then text\n>\n> ```\n"
    assert swallowed(unquoted(page)) == [4]


def test_every_fence_in_docs_closes() -> None:
    from _docs_pages import page_text, pages

    bad = [
        f"{p.relative_to(REPO).as_posix()}:{n}"
        for p in pages(REPO)
        for n in swallowed(page_text(p))
    ]
    assert not bad, "a code fence does not close: " + ", ".join(bad)
