#!/usr/bin/env python3
"""Check the ``[tools.*]`` sources of doppler's two ``bootstrap.toml`` files.

just-runit's ``install`` command fetches the ``source`` of every
``[tools.*]`` table in a ``bootstrap.toml`` and exits 1 if any one fails.
Both of doppler's files named ``just-runit:just-makeit``, which the runner's
site does not serve (a 404), so that command failed on both (#3869). No
tracked file runs it, so nothing noticed. Two rules keep that from coming
back, one for each file:

1. **The root file gives a source only to ``install-deps``.** That is the
   table ``make install-deps`` and every CI image build read, so its source
   is exercised on every image build. The root's ``[tools.just-makeit]`` is
   gone, and not pointed at a working URL. The working URL is jm's own
   installer, and run in a project root that installer puts jm into the
   project's ``./.venv`` without reading ``jm_version``. In doppler that
   would install an unpinned jm into the same venv as the dev group's
   pinned one, a second source for jm. jm comes from the dev group alone.

2. **The example's sources are what the pinned jm writes.**
   ``examples/downstream-jm`` is the project ``jm new`` makes, so each
   ``[tools.*]`` source in its ``bootstrap.toml`` must equal the one in the
   pinned jm's own template (``just_makeit/templates/toml/bootstrap.toml``,
   read from the installed package, whose version the dev group pins). jm
   is the source of truth for what ``jm new`` writes, and it tests its
   template's sources over the network upstream (just-makeit gh-1897).

   Where upstream's template is itself out of date, :data:`ALLOWED` names the
   difference: the table, doppler's value, and the upstream issue. The table
   may only shrink. An entry is an error once the pinned template writes
   doppler's value, so it is deleted on the jm bump that makes it true, and
   an entry whose value the example no longer carries is an error too.

Whether a URL resolves is not checked here: ``make lint`` runs offline.

Usage
-----
::

    python scripts/check_bootstrap_tools.py
    python scripts/check_bootstrap_tools.py --root F --example F --template F
"""

from __future__ import annotations

import argparse
import importlib.metadata
import importlib.resources
import pathlib
import sys

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - Python 3.10 and older
    import tomli as tomllib

REPO = pathlib.Path(__file__).resolve().parent.parent
ROOT_FILE = REPO / "bootstrap.toml"
EXAMPLE_FILE = REPO / "examples" / "downstream-jm" / "bootstrap.toml"

#: The only ``[tools.*]`` tables the root file may give a ``source``.
ROOT_SOURCES = frozenset({"install-deps"})

#: Where the example may differ from the pinned jm template, until upstream
#: agrees: table -> (doppler's source, the upstream issue). Shrink only.
ALLOWED: dict[str, tuple[str, str]] = {
    # jm 0.142.0 still writes the just-bashit prefix the runner renamed
    # (doppler#3842); the example follows the runner. jm 0.143.3 writes
    # ours, so this entry goes red, and goes, on the pin bump to it.
    "install-deps": (
        "just-runit:install-deps",
        "just-buildit/just-makeit#3104",
    ),
}


def sources(doc: dict) -> dict[str, str]:
    """Each ``[tools.NAME]`` table's ``source``, by NAME; tables without one
    are left out, since the runner fetches nothing for them."""
    tools = doc.get("tools", {})
    return {k: v["source"] for k, v in tools.items() if "source" in v}


def check_root(name: str, doc: dict) -> list[str]:
    """Rule 1: the root's sourced tables are exactly :data:`ROOT_SOURCES`."""
    have = set(sources(doc))
    out = [
        f"{name}: [tools.{k}] has a source; only "
        f"{', '.join(sorted(ROOT_SOURCES))} may (jm comes from the dev "
        "group, and a runner-fetched copy would be a second source)"
        for k in sorted(have - ROOT_SOURCES)
    ]
    out += [
        f"{name}: [tools.{k}] has no source, and make install-deps needs it"
        for k in sorted(ROOT_SOURCES - have)
    ]
    return out


def check_example(
    name: str, ex: dict[str, str], tpl: dict[str, str], jm: str
) -> list[str]:
    """Rule 2: each source equals the pinned template's, or is in ALLOWED."""
    out = []
    for k in sorted(set(ex) | set(tpl)):
        if k not in ex:
            out.append(
                f"{name}: no [tools.{k}] source, and jm {jm} writes `{tpl[k]}`"
            )
        elif k not in tpl:
            out.append(
                f"{name}: [tools.{k}] has source `{ex[k]}`, and jm {jm} "
                "writes no such table"
            )
        elif ex[k] == tpl[k]:
            if k in ALLOWED:
                out.append(
                    f"ALLOWED[{k!r}] is stale: jm {jm} now writes "
                    f"`{tpl[k]}` itself ({ALLOWED[k][1]}): delete the entry"
                )
        elif k not in ALLOWED:
            out.append(
                f"{name}: [tools.{k}] source is `{ex[k]}`, and jm {jm} "
                f"writes `{tpl[k]}`: use jm's, or add an ALLOWED entry "
                "naming the upstream issue"
            )
        elif ALLOWED[k][0] != ex[k]:
            out.append(
                f"{name}: [tools.{k}] source is `{ex[k]}`, and ALLOWED "
                f"allows `{ALLOWED[k][0]}` ({ALLOWED[k][1]})"
            )
    for k in sorted(set(ALLOWED) - (set(ex) & set(tpl))):
        out.append(
            f"ALLOWED[{k!r}] is stale: the example and jm {jm} do not both "
            "have that table: delete the entry"
        )
    return out


def _template() -> tuple[str, str]:
    """The pinned jm's bootstrap.toml template, and jm's version."""
    t = importlib.resources.files("just_makeit").joinpath(
        "templates/toml/bootstrap.toml"
    )
    return t.read_text(encoding="utf-8"), importlib.metadata.version(
        "just-makeit"
    )


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=ROOT_FILE)
    ap.add_argument("--example", type=pathlib.Path, default=EXAMPLE_FILE)
    ap.add_argument(
        "--template",
        type=pathlib.Path,
        help="a template file instead of the installed jm's (for tests)",
    )
    a = ap.parse_args(argv)
    if a.template:
        text, jm = a.template.read_text(encoding="utf-8"), "(--template)"
    else:
        text, jm = _template()
    load = lambda p: tomllib.loads(p.read_text(encoding="utf-8"))  # noqa: E731
    problems = check_root("bootstrap.toml", load(a.root))
    problems += check_example(
        "examples/downstream-jm/bootstrap.toml",
        sources(load(a.example)),
        sources(tomllib.loads(text)),
        jm,
    )
    for p in problems:
        print(f"  {p}")
    if problems:
        print(f"bootstrap-tools-check: {len(problems)} problem(s)")
        return 1
    print(
        f"bootstrap-tools-check: OK (root sources: "
        f"{', '.join(sorted(ROOT_SOURCES))}; example matches jm {jm}, "
        f"{len(ALLOWED)} allowed difference(s))"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
