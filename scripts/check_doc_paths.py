#!/usr/bin/env python3
"""Gate: a repo path named in prose is a repo path that exists.

`check_site_links.py` holds every LINK in the built site. It cannot see a
path written as a code span -- ``docs/gallery/foo.md`` in backticks is
text, not a link, so a page can cite a file that has never existed and
every docs gate stays green. Three did, and they were found by hand rather
than by anything that runs:

- ``native/inc/doppler/dsss_receiver/dsss_receiver_core.h`` cited
  ``docs/gallery/dsss-acq-async-data.md`` and
  ``docs/gallery/dsss-despread-async-data.md``. Neither was ever committed
  under those names -- git records ``async-dsss-receiver.md`` and
  ``dsss-despread.md``, both since deleted -- so the reader was sent to two
  pages that did not exist, and mkdoxy copied the citation faithfully into
  ``docs/c-api/dsss__receiver__core_8h.md``.
- ``docs/dev/archive/nats-jetstream-transport-migration.md`` closed its
  "this is history, read X for the current state" note with
  ``docs/dev/streaming-roadmap.md``. That file has never existed in this
  repo's history at all.

**Headers are scanned, not just docs.** The first of those lives in a C
header and reached the site only because mkdoxy renders it; fixing the
generated page would have been fixing the copy. Scanning the header is what
makes the finding land where the text is written.

Cross-repo citations are excluded, because they are correct and common
here: ``just-makeit``'s ``docs/developers/docstring-derivation.md`` and
``just-runit``'s ``src/just_runit/datetime.sh`` both exist, in those
repos. A path is treated as another repo's when a sibling project is named
in the same paragraph or inside the path itself -- so the exclusion is
derived from the text, not from a list of blessed paths that would go stale
the same way the citations do.

Nothing is registered: the file set is globbed and the path set comes out
of the prose, so a new page or a new citation is covered by existing.

Usage:  python3 scripts/check_doc_paths.py
Exit 0 when every repo-local path named in prose exists.
"""

from __future__ import annotations

import re
import sys
from collections import Counter
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parent.parent

#: Root pages outside the docs site, so check_site_links (which reads only
#: the built site) never sees their LINKS either: those are checked here as
#: well as their code-span paths. CONTRIBUTING.md walks through a real object
#: by path ("every path below exists"), a claim nothing ran until it was
#: listed here (PR #2448's review); CLAUDE.md names the layout a
#: contributor (or an agent) is told to follow, so a stale path there
#: misleads the same way.
ROOT_PAGES = ("CONTRIBUTING.md", "CLAUDE.md")

#: Changelog text, whose LINKS are judged from the repository root -- where
#: `CHANGELOG.md` lives, and so where a `changelog.d/` fragment's text ends
#: up: `changelog-assemble` moves it there verbatim. A link spelled from the
#: fragment's own directory (`../../docs/...`) is right in the fragment's PR
#: and points outside the repository once assembled, so it is refused at the
#: fragment (#2571, found cutting v0.74.0). Code-span paths are NOT checked
#: here: a released entry names files that have since been deleted, and that
#: is history, not a defect.
CHANGELOG_PAGES = ("CHANGELOG.md", "changelog.d/*/*.md")

#: `CHANGELOG.md` links that already pointed nowhere when this check was
#: added, one target per line. Released entries are a record and are not
#: rewritten, so the list may only SHRINK: a listed target that no longer
#: occurs is itself a failure, and a new broken link is not on it.
CHANGELOG_EXEMPT = Path("scripts") / ".changelog-link-exempt"

#: Where prose lives. Headers are included deliberately -- see above.
SOURCES = (
    "docs/**/*.md",
    "native/inc/**/*.h",
    # The examples too, and for the same reason the headers are here: their
    # docstrings are read as documentation. Adding them found 46 references
    # to `examples/python/`, a directory that had not existed since the
    # Python examples moved under src/doppler/ -- stale in 34 files, in the
    # "Usage:" block a reader copies first, and invisible because nothing
    # looked. A path in an example is now checked like a path in a page.
    "src/doppler/examples/*.py",
    "native/examples/*.c",
    *ROOT_PAGES,
)

#: Directories that are unmistakably this repo's, so a code span starting with
#: one is a claim about THIS tree. Derived from the top level rather than
#: listed by hand would be nice, but a bare `src/` also prefixes just-runit's
#: paths, which is exactly the collision the sibling check below resolves.
REPO_PREFIX = (
    "native/",
    "src/",
    "scripts/",
    "docs/",
    "objects/",
    "examples/",
    "tests/",
    "ffi/",
    ".github/",
)

#: Sibling projects whose paths legitimately appear here.
SIBLINGS = (
    "just-makeit",
    "just_makeit",
    "just-runit",
    "just_runit",
    "just-buildit",
    "just_buildit",
)

#: A backticked path with a file extension. Directories are not checked: a
#: bare `stream/` is usually shorthand for a subtree, not a literal path.
_PATH = re.compile(
    r"`([A-Za-z0-9_./-]+\.(?:c|h|py|pyi|toml|md|txt|sh|yml|yaml|json|in))`"
)

#: The same path, NOT backticked. Only applied to the example sources
#: (EXAMPLE_SOURCES below), where a path most often appears bare in a
#: "Usage:" line rather than in a code span -- which is exactly how 46
#: references to a directory that no longer existed survived in the block a
#: reader copies first. Left off the markdown pages deliberately: prose
#: there says "under docs/design" and similar far more loosely, and a rule
#: that fires on those is a rule that gets switched off.
_BARE_PATH = re.compile(
    r"(?<![`\w/])([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)+"
    r"\.(?:c|h|py|pyi|toml|md|txt|sh|yml|yaml|json|in))"
)

#: Where a bare path is checked as strictly as a backticked one.
EXAMPLE_SOURCES = ("src/doppler/examples/", "examples/", "native/examples/")

#: A relative markdown link target, minus any #anchor: `[text](path#a)`.
_LINK = re.compile(r"\]\(([^)#\s:]+)(?:#[^)\s]*)?\)")

#: A placeholder rather than a real path -- `<obj>_core.c`, `bench_*.c`.
_PLACEHOLDER = re.compile(r"[*<>{}]")


def _paragraph_around(text: str, pos: int) -> str:
    """The blank-line-delimited block containing `pos`.

    The unit a sibling is named in: "``just-makeit``'s ``docs/...``" puts
    the qualifier one or two lines from the path, and a whole-file search
    would excuse every path in any file that mentions a sibling once.
    """
    start = text.rfind("\n\n", 0, pos) + 1
    end = text.find("\n\n", pos)
    return text[start : end if end != -1 else len(text)]


class _SiteLoader(yaml.SafeLoader):
    """`mkdocs.yml` as data: its ``!!python/name:`` tags name functions, and
    are read as nothing rather than imported."""


_SiteLoader.add_multi_constructor(
    "tag:yaml.org,2002:python/", lambda loader, suffix, node: None
)


def _moved_pages(root: Path) -> set[str]:
    """Pages `mkdocs.yml` redirects to a page that exists, from the root.

    Read from the site's own ``redirect_maps``, whose paths are relative to
    ``docs/``. An entry whose target is missing is left out: it leads a
    reader nowhere, so it excuses no link.
    """
    site = root / "mkdocs.yml"
    if not site.exists():
        return set()
    config = yaml.load(site.read_text(encoding="utf-8"), _SiteLoader)
    moved: set[str] = set()
    for plugin in (config or {}).get("plugins") or []:
        if isinstance(plugin, dict) and "redirects" in plugin:
            maps = (plugin["redirects"] or {}).get("redirect_maps") or {}
            moved |= {
                f"docs/{old}"
                for old, new in maps.items()
                if (root / "docs" / new.split("#")[0]).is_file()
            }
    return moved


def _changelog_links(failures: list[str], root: Path = ROOT) -> int:
    """Check changelog links from the root; return how many were read.

    `CHANGELOG.md`'s pre-existing broken links are matched against
    CHANGELOG_EXEMPT as a multiset, so a second copy of an exempt target is
    still a finding, and a listed target that is gone is a stale entry.

    `CHANGELOG.md` may also link a page that has since moved, when the site
    redirects its old address (`_moved_pages`). A released entry keeps the
    name of its day. A fragment is not released yet, so it links the new one.
    """
    moved = _moved_pages(root)
    exempt = Counter(
        line.strip()
        for line in (root / CHANGELOG_EXEMPT)
        .read_text(encoding="utf-8")
        .splitlines()
        if line.strip() and not line.startswith("#")
    )
    broken: Counter[str] = Counter()
    checked = 0
    for pat in CHANGELOG_PAGES:
        for src in sorted(root.glob(pat)):
            rel = src.relative_to(root).as_posix()
            if rel == "changelog.d/README.md":
                continue
            text = src.read_text(encoding="utf-8")
            for m in _LINK.finditer(text):
                checked += 1
                target = m.group(1)
                if (root / target).exists():
                    continue
                if rel == "CHANGELOG.md":
                    if target in moved:
                        continue
                    broken[target] += 1
                    continue
                failures.append(
                    f"{rel}: links to `{target}`, which does not exist from "
                    "the repository root. The fragment is assembled into "
                    "CHANGELOG.md there, so spell the link from the root "
                    "(`docs/...`), not from changelog.d/."
                )
    for target, n in sorted((broken - exempt).items()):
        failures.append(
            f"CHANGELOG.md: links to `{target}` ({n}x), which does not exist "
            "from the repository root."
        )
    for target in sorted(exempt - broken):
        failures.append(
            f"{CHANGELOG_EXEMPT.as_posix()}: `{target}` no longer "
            "occurs as a broken link; delete the line (the list only "
            "shrinks)."
        )
    return checked


def main() -> int:
    failures: list[str] = []
    checked = 0

    files = sorted({p for pat in SOURCES for p in ROOT.glob(pat)})
    for src in files:
        text = src.read_text(encoding="utf-8", errors="replace")
        rel = src.relative_to(ROOT).as_posix()
        patterns = [_PATH]
        if rel.startswith(EXAMPLE_SOURCES):
            patterns.append(_BARE_PATH)
        for m in (m for pat in patterns for m in pat.finditer(text)):
            path = m.group(1)
            if not path.startswith(REPO_PREFIX) or _PLACEHOLDER.search(path):
                continue
            para = _paragraph_around(text, m.start())
            if any(s in path or s in para for s in SIBLINGS):
                continue
            checked += 1
            if (ROOT / path).exists():
                continue
            failures.append(
                f"{src.relative_to(ROOT)}: cites `{path}`, which does not "
                "exist. Fix the path, or if it belongs to a sibling project "
                "name that project in the same paragraph."
            )
        if rel not in ROOT_PAGES:
            continue
        for m in _LINK.finditer(text):
            checked += 1
            if (src.parent / m.group(1)).exists():
                continue
            failures.append(
                f"{rel}: links to `{m.group(1)}`, which does not exist."
            )

    checked += _changelog_links(failures)

    if failures:
        print("check_doc_paths: FAIL\n", file=sys.stderr)
        for f in sorted(set(failures)):
            print(f"  - {f}\n", file=sys.stderr)
        return 1

    print(
        f"check_doc_paths: OK — {checked} repo path(s) named in prose across "
        f"{len(files)} file(s) all exist"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
