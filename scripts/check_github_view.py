#!/usr/bin/env python3
"""Gate: a docs page reads on GitHub as well as on the site.

The pages under `docs/` are read in both places, and two things the site
builder understands GitHub shows as raw text (doppler#4163):

1. **A callout** written `!!! note` or `??? note`. The form both render is
   GitHub's own, a quote whose first line is `> [!NOTE]`, with one of five
   kinds. A misspelled kind, or text after it on the same line, is a plain
   quote in both places, so it is refused too. So is a callout that is
   indented, or a quote with no space after `>`: the gates that run a page's
   code do not read those (`unquoted()` in `_docs_pages.py`).
2. **An include**, `--8<-- "path:section"`. GitHub cannot fill one in, so a
   page that has any starts with a line that links to itself on the site.
   The line is written HERE, by `--fix`, and nowhere else; the site hides it
   (`.github-only` in `docs/stylesheets/extra.css`). An include inside a
   quote is refused: the site does not fill that one in either.

Usage
-----
    python scripts/check_github_view.py          # report, exit 1 on a break
    python scripts/check_github_view.py --fix    # write the link lines first
    python scripts/check_github_view.py --root DIR
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from _docs_pages import FENCE, blank, pages, unquoted

ROOT = Path(__file__).resolve().parent.parent

#: The five kinds GitHub renders.
KINDS = ("NOTE", "TIP", "IMPORTANT", "WARNING", "CAUTION")

_OLD = re.compile(r"^[ \t]*(?:!!!|\?\?\?\+?)[ \t]*\w.*$", re.M)
_ALERT = re.compile(r"^[ \t]*>[ \t]*\[!(\w+)\](.*)$", re.M)
#: A quote line whose text touches the mark.
_TIGHT = re.compile(r"^[ \t]*>[^\s>].*$", re.M)
#: As pymdownx.snippets reads one: alone on its line, quoted, not escaped
#: with a leading `;`.
_INCLUDE = re.compile(r"""^[ \t]*-+8<-+[ \t]+["']""", re.M)
_QUOTED_INCLUDE = re.compile(r"""^[ \t]*>[> \t]*-+8<-+[ \t]+["'].*$""", re.M)
_H1 = re.compile(r"^# .*\n", re.M)
_FRONT = re.compile(r"\A---\n.*?^---\n", re.S | re.M)
_NOTE = re.compile(r'^<p class="github-only">\n.*?^</p>\n\n?', re.S | re.M)


def site_url(root: Path, rel: str) -> str:
    """The page's address on the site: `docs/a/b.md` is `<site>/a/b/`."""
    cfg = (root / "mkdocs.yml").read_text(encoding="utf-8")
    m = re.search(r"^site_url: *(\S+)$", cfg, re.M)
    if not m:
        raise SystemExit("check_github_view: mkdocs.yml has no site_url")
    path = rel.removeprefix("docs/").removesuffix(".md")
    path = re.sub(r"(^|/)index$", r"\1", path)
    return f"{m[1].rstrip('/')}/{path}".rstrip("/") + "/"


def with_link(text: str, url: str) -> str:
    """`text` with its link line: one under the title if the page includes
    anything, none if it does not. Applying it twice changes nothing.

    >>> page = '# T\\n\\n--8<-- "a.py"\\n'
    >>> once = with_link(page, "https://x/t/")
    >>> print(once.split("--8")[0])
    # T
    <BLANKLINE>
    <p class="github-only">
    GitHub shows this page without the code it includes.
    <a href="https://x/t/">Read it on the documentation site</a>.
    </p>
    <BLANKLINE>
    <BLANKLINE>
    >>> with_link(once, "https://x/t/") == once
    True
    >>> with_link("# T\\n\\ntext\\n", "https://x/t/")
    '# T\\n\\ntext\\n'
    """
    text = _NOTE.sub("", text)
    if not _INCLUDE.search(text):
        return text
    note = (
        '<p class="github-only">\n'
        "GitHub shows this page without the code it includes.\n"
        f'<a href="{url}">Read it on the documentation site</a>.\n'
        "</p>\n"
    )
    # The title is looked for with the fences blanked: `# ` starts a shell
    # comment too.
    at = _H1.search(FENCE.sub(blank, text)) or _FRONT.match(text)
    cut = at.end() if at else 0
    head, rest = text[:cut], text[cut:].lstrip("\n")
    return f"{head}\n{note}\n{rest}" if head else f"{note}\n{rest}"


def problems(text: str) -> list[tuple[int, str]]:
    """`(line, what is wrong)` for each callout or include GitHub or the site
    would show as raw text."""
    # A page may SHOW any of these in a fence or a code span.
    prose = FENCE.sub(blank, unquoted(text))
    fenced = {
        i
        for i, line in enumerate(prose.split("\n"), start=1)
        if not line.strip()
    }
    out = [
        (
            prose.count("\n", 0, m.start()) + 1,
            f"`{m[0].strip()}`: write the callout as `> [!NOTE]`, one of "
            + ", ".join(KINDS),
        )
        for m in _OLD.finditer(prose)
    ]
    for m in _ALERT.finditer(text):
        n = text.count("\n", 0, m.start()) + 1
        if n in fenced:
            continue
        if m[1] not in KINDS:
            out.append((n, f"`[!{m[1]}]`: the kinds are " + ", ".join(KINDS)))
        elif m[2].strip():
            out.append((n, f"`[!{m[1]}]` must stand alone on its line"))
        elif not m[0].startswith("> ["):
            out.append(
                (
                    n,
                    f"write `> [!{m[1]}]` at the start of the line, not in a "
                    "list: code in this one would never be tested",
                )
            )
    out += [
        (
            prose.count("\n", 0, m.start()) + 1,
            "a quote line needs a space after `>`: code in this one would "
            "never be tested",
        )
        for m in _TIGHT.finditer(prose)
        if not _ALERT.match(m[0])
    ]
    out += [
        (
            text.count("\n", 0, m.start()) + 1,
            "an include inside a quote is not filled in, on the site either:"
            " move it out of the callout",
        )
        for m in _QUOTED_INCLUDE.finditer(text)
    ]
    return sorted(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--fix", action="store_true", help="write the link lines")
    args = ap.parse_args(argv)
    root = args.root.resolve()

    bad: list[str] = []
    seen = linked = 0
    for page in pages(root, archive=True):
        seen += 1
        rel = page.relative_to(root).as_posix()
        text = page.read_text(encoding="utf-8")
        want = with_link(text, site_url(root, rel))
        linked += '<p class="github-only">' in want
        if want != text:
            if args.fix:
                page.write_text(want, encoding="utf-8")
                print(f"check_github_view: wrote the link line of {rel}")
            else:
                bad.append(
                    f"{rel}: its link line to the site is missing or stale; "
                    "run `make format`"
                )
        bad += [f"{rel}:{n}: {what}" for n, what in problems(want)]
    if not seen:
        bad.append("no page found under docs/: nothing was checked")
    if bad:
        print("\n".join(bad), file=sys.stderr)
        print(f"check_github_view: {len(bad)} problem(s) -- FAIL")
        return 1
    print(f"check_github_view: {seen} pages, {linked} with a link line -- OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
