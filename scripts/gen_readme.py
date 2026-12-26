#!/usr/bin/env python3
"""Generate README.md's body from docs/index.md.

docs/index.md and README.md deliberately show the identical landing
content, but a relative link in one is relative to ``docs/`` and in the
other to the repo root, so the two can never be byte-identical.
Keeping them in sync by hand rotted repeatedly (a live tagline edit, a
missing `git clone` step, a stale quickstart link -- and later a
Performance/Licensing drift in exactly the sections the first,
quickstart-only version of this generator didn't cover). docs/index.md
is the single source of truth: this script extracts everything after
its ``<!-- readme-sync:source-start -->`` marker (tagline, navigation,
Why, Performance, Try it, Docs, Licensing -- through end of
file), rewrites it for GitHub rendering, and writes the result into
README.md between ``<!-- readme-sync:start -->``/``:end`` marker
comments. The badge header is generated too, from the block between
``<!-- badges:start -->`` and ``<!-- badges:end -->`` in docs/index.md:
two hand-kept copies of one badge list drift (the README's Python range
was a literal the docs copy had to repeat). The two faces differ in only
two mechanical ways, both rewritten here -- the site's ``off-glb`` class
(which keeps glightbox from turning a badge into a lightbox) is dropped,
and a site-relative target (``install/docker/``) becomes the absolute site
URL, since on GitHub it would resolve against the repo. Only the wordmark
above stays hand-owned in each file (its sizing genuinely differs).

Rewrite applied:
    - a relative link to another docs page (``quickstart.md``,
      ``install/c.md#anchor``) is rewritten to ``docs/...`` so it
      resolves from the repo root, where README.md lives -- docs/index.md
      itself lives *inside* docs/, so its relative links are one level
      shallower than README.md needs.

Usage
-----
    python scripts/gen_readme.py --write   # regenerate the block
    python scripts/gen_readme.py --check   # exit 1 on any drift
"""

from __future__ import annotations

import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INDEX_MD = os.path.join(ROOT, "docs", "index.md")
README_MD = os.path.join(ROOT, "README.md")

START_MARKER = "<!-- readme-sync:start -->"
END_MARKER = "<!-- readme-sync:end -->"
# Everything in docs/index.md after this marker (which sits right after
# the badge header) is the synced region -- through end of file.
SOURCE_MARKER = "<!-- readme-sync:source-start -->"

BADGE_START = "<!-- badges:start -->"
BADGE_END = "<!-- badges:end -->"
SITE = "https://doppler-dsp.github.io/doppler/"
# A badge's href that is not already absolute: a site-relative page.
BADGE_REL_HREF_RE = re.compile(r'href="(?!https?://|#)([^"]+)"')

# A markdown link whose target isn't a full URL, an in-page anchor, or
# already docs/-prefixed -- e.g. [Quick Start](quickstart.md) or
# [C Library](install/c.md#install-from-a-release-tarball). The
# leading-``!``-exclusion skips image embeds (``![alt](src)``).
LINK_RE = re.compile(r"(?<!!)\[([^\]]+)\]\((?!https?://|#|docs/)([^)]+)\)")


def extract_section() -> str:
    with open(INDEX_MD, encoding="utf-8") as f:
        text = f.read()
    _, sep, section = text.partition(SOURCE_MARKER)
    if not sep:
        raise SystemExit(
            f"gen_readme: docs/index.md has no {SOURCE_MARKER} marker "
            "-- it must sit right after the badge header, before the "
            "tagline paragraph."
        )
    if "## Try it" not in section:
        raise SystemExit(
            "gen_readme: the extracted docs/index.md region has no "
            "'## Try it' heading -- is the source marker misplaced?"
        )
    return section.lstrip("\n")


def rewrite_for_readme(section: str) -> str:
    def link_sub(m: re.Match[str]) -> str:
        return f"[{m.group(1)}](docs/{m.group(2)})"

    return LINK_RE.sub(link_sub, section)


def render_readme_block(section: str) -> str:
    body = rewrite_for_readme(section).rstrip("\n")
    # mdformat (pre-commit) inserts a blank line between an HTML comment
    # and adjacent content -- emit it ourselves so --write and mdformat
    # agree on the same fixed point instead of fighting each other.
    return f"{START_MARKER}\n\n{body}\n\n{END_MARKER}\n"


def _marked(start: str, end: str) -> re.Pattern[str]:
    return re.compile(
        re.escape(start) + r".*?" + re.escape(end) + r"\n?", re.DOTALL
    )


def render_badges() -> str:
    """README's badge block, rendered from docs/index.md's."""
    with open(INDEX_MD, encoding="utf-8") as f:
        m = _marked(BADGE_START, BADGE_END).search(f.read())
    if not m:
        raise SystemExit(
            f"gen_readme: no {BADGE_START} .. {BADGE_END} block in "
            "docs/index.md -- the badge list lives there."
        )
    block = m.group(0).replace(' class="off-glb"', "")
    block = BADGE_REL_HREF_RE.sub(
        lambda h: f'href="{SITE}{h.group(1)}"', block
    )
    return block.rstrip("\n") + "\n"


def _replace(readme: str, start: str, end: str, block: str) -> str:
    pattern = _marked(start, end)
    if not pattern.search(readme):
        raise SystemExit(
            f"gen_readme: no {start} .. {end} block found in README.md "
            "-- add the marker pair once, then re-run."
        )
    # A function replacement, not a string one -- block can contain
    # literal backslash sequences (e.g. a C snippet's "\n"), and
    # re.Pattern.sub() interprets backslash escapes in a string
    # replacement (\n, \1, \g<name>, ...), corrupting them silently.
    return pattern.sub(lambda _: block, readme, count=1)


def apply(write: bool) -> bool:
    """Regenerate README.md's badge header and synced body. Returns True
    if already up to date (no drift)."""
    with open(README_MD, encoding="utf-8") as f:
        readme = f.read()
    updated = _replace(readme, BADGE_START, BADGE_END, render_badges())
    updated = _replace(
        updated,
        START_MARKER,
        END_MARKER,
        render_readme_block(extract_section()),
    )
    if updated == readme:
        return True
    if write:
        with open(README_MD, "w", encoding="utf-8") as f:
            f.write(updated)
    return False


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument(
        "--write", action="store_true", help="regenerate README.md's block"
    )
    group.add_argument(
        "--check",
        action="store_true",
        help="exit 1 on any drift, write nothing",
    )
    args = parser.parse_args()

    up_to_date = apply(write=args.write)
    if not up_to_date:
        if args.check:
            print(
                "README.md's badge header or synced body is out of sync with "
                "docs/index.md -- run: "
                "python scripts/gen_readme.py --write",
                file=sys.stderr,
            )
            return 1
        print("README.md's badges and body regenerated from docs/index.md")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
