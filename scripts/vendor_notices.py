#!/usr/bin/env python3
"""The vendor gate and the generator for ``THIRD_PARTY_NOTICES``.

Every vendored third-party component is declared once in
``vendor/components.toml``. This script is the only reader of that file
that enforces it: it refuses a tree whose declaration and its directories,
license texts, headers or build files disagree, and it writes the
``THIRD_PARTY_NOTICES`` file that the declaration derives.

Why one declaration
-------------------
A notice that lists a component the tree no longer carries, or a tree
directory that no notice mentions, is a license obligation silently
dropped. Each fact is stated in exactly one place (the declaration) and
every other form is derived from it, so there is no second copy to drift.

What is checked
---------------
For each ``[[component]]``:

* ``spdx`` is accepted by
  :func:`packaging.licenses.canonicalize_license_expression`, the same
  canonicalizer that PEP 639 metadata parsing uses. ``LicenseRef-``
  identifiers are accepted; any other misspelling is refused.
* ``license_file`` exists, or ``license_source`` names a file and a line
  range inside that file.
* The sources in ``header_glob`` each carry the declared ``family`` marker
  in their first 60 lines, and no other family's marker. This is the check
  that catches a header that disagrees with the declared id.
* Every ``compiled_by`` file exists and names the component (case-insensitive
  basename), so a component cannot be declared as built by a file that does
  not build it.
* Every ``local_changes`` entry names a file and a line range inside it.

And the reverse: every directory under ``vendor/`` has an entry, and every
entry's ``dir`` exists.

Examples
--------
Run the gate on the repository::

    python3 scripts/vendor_notices.py --check

Regenerate the notices after editing the declaration::

    python3 scripts/vendor_notices.py --write

A component whose license file is missing fails with its name and the path,
so the gate output says what to restore.
"""

from __future__ import annotations

import argparse
import re
import sys

if sys.version_info >= (3, 11):
    import tomllib
else:  # 3.9 and 3.10: the dev group pins tomli for these
    import tomli as tomllib
from pathlib import Path

from packaging.licenses import (
    InvalidLicenseExpression,
    canonicalize_license_expression,
)

# A header marker per license family. The gate reads only the first lines
# of each source: a license header is at the top, and a marker deep in a
# file is code, not notice.
HEADER_LINES = 60
FAMILY_MARKERS = {
    "MIT": re.compile(r"Permission is hereby granted"),
    "Apache": re.compile(r"Apache License"),
    # A bare "BSD" also matches "FreeBSD" in platform #if guards, so the
    # marker is the license phrasing only.
    "BSD": re.compile(r"Redistribution and use|3-clause BSD|BSD[- ]style"),
}

NOTICES_FILE = "THIRD_PARTY_NOTICES"
DECLARATION = "vendor/components.toml"


class GateError(Exception):
    """A tree that contradicts its own declaration."""


def load_components(root: Path) -> list[dict]:
    """Return the declared components, or raise if the file is missing.

    Parameters
    ----------
    root : pathlib.Path
        The repository root that holds ``vendor/components.toml``.

    Returns
    -------
    list of dict
        One dict per ``[[component]]``, in declaration order.
    """
    path = root / DECLARATION
    if not path.is_file():
        raise GateError(f"{DECLARATION} is missing")
    with path.open("rb") as fh:
        return tomllib.load(fh)["component"]


def _line_count(path: Path) -> int:
    return len(path.read_text(encoding="utf-8").splitlines())


def _parse_range(spec: str) -> tuple[int, int]:
    lo, _, hi = spec.partition("-")
    return int(lo), int(hi or lo)


EMBEDDED_KEYS = (
    "name",
    "upstream",
    "revision",
    "spdx",
    "where",
    "license_file",
)


def _check_embedded(root: Path, c: dict, fail) -> None:
    """Check the third-party code a component carries that is not its own.

    An ``embedded`` entry is a license that covers code inside the component
    but is not the component's own: a file the component copies from a
    project under another license. It must name where that code sits, and
    carry the text of its license, which is rendered with the component.

    Parameters
    ----------
    root : pathlib.Path
        The repository root.
    c : dict
        The component's declaration.
    fail : callable
        Records one problem for the component, given its message.
    """
    for e in c.get("embedded", []):
        ename = e.get("name", "?")
        absent = [k for k in EMBEDDED_KEYS if k not in e]
        if absent:
            fail(f"embedded {ename} is missing {absent}")
            continue
        try:
            canonicalize_license_expression(e["spdx"])
        except InvalidLicenseExpression as exc:
            fail(f"embedded {ename} spdx {e['spdx']!r} is refused: {exc}")
        lf = root / e["license_file"]
        if not lf.is_file() or not lf.read_text(encoding="utf-8").strip():
            fail(
                f"embedded {ename} has no license text at {e['license_file']}"
            )
        path = e["where"].split(":", 1)[0]
        if not (root / path).is_file():
            fail(f"embedded {ename} where {e['where']!r} names no file")


def _check_component(root: Path, c: dict, problems: list[str]) -> None:
    name = c.get("name", "?")

    def fail(msg: str) -> None:
        problems.append(f"{name}: {msg}")

    required = (
        "dir",
        "name",
        "upstream",
        "revision",
        "spdx",
        "family",
        "header_glob",
        "compiled_by",
        "gated_by",
    )
    absent = [k for k in required if k not in c]
    if absent:
        fail(f"missing {absent}")
        return

    try:
        canonicalize_license_expression(c["spdx"])
    except InvalidLicenseExpression as exc:
        fail(
            f"spdx {c['spdx']!r} is not an accepted license expression: {exc}"
        )

    family = c["family"]
    if family not in FAMILY_MARKERS:
        fail(f"family {family!r} must be one of {sorted(FAMILY_MARKERS)}")

    if "license_file" in c:
        lf = root / c["license_file"]
        if not lf.is_file():
            fail(f"license_file {c['license_file']} does not exist")
    elif "license_source" in c:
        src = c["license_source"]
        sp = root / src["path"]
        if not sp.is_file():
            fail(f"license_source path {src['path']} does not exist")
        else:
            lo, hi = _parse_range(src["lines"])
            if not (1 <= lo <= hi <= _line_count(sp)):
                fail(
                    f"license_source lines {src['lines']} are outside "
                    f"{src['path']}"
                )
    else:
        fail("declares neither license_file nor license_source")
    _check_embedded(root, c, fail)

    exceptions = {
        e["path"]: e["reason"] for e in c.get("header_exceptions", [])
    }
    for path, reason in exceptions.items():
        if not (root / path).is_file():
            fail(f"header_exceptions names {path}, which does not exist")
        elif not reason.strip():
            fail(f"header_exceptions {path} has no reason")
    headers = sorted({p for g in c["header_glob"] for p in root.glob(g)})
    if not headers:
        fail(f"header_glob {c['header_glob']} matches no file")
    for hp in headers:
        rel_path = hp.relative_to(root).as_posix()
        if rel_path in exceptions:
            head = "\n".join(
                hp.read_text(encoding="utf-8", errors="replace").splitlines()[
                    :HEADER_LINES
                ]
            )
            if family in {
                f for f, rx in FAMILY_MARKERS.items() if rx.search(head)
            }:
                fail(
                    f"{rel_path} is in header_exceptions but now carries "
                    f"a {family} header: remove the exception"
                )
            continue
        head = "\n".join(
            hp.read_text(encoding="utf-8", errors="replace").splitlines()[
                :HEADER_LINES
            ]
        )
        found = {fam for fam, rx in FAMILY_MARKERS.items() if rx.search(head)}
        rel = hp.relative_to(root)
        if family not in found:
            fail(
                f"{rel} has no {family} license header in its first "
                f"{HEADER_LINES} lines"
            )
        elif found - {family}:
            fail(
                f"{rel} carries {sorted(found - {family})} markers beside "
                f"the declared {family}"
            )

    basename = Path(c["dir"]).name.lower()
    for cm in c["compiled_by"]:
        cmp_path = root / cm
        if not cmp_path.is_file():
            fail(f"compiled_by {cm} does not exist")
        elif basename not in cmp_path.read_text(encoding="utf-8").lower():
            fail(f"compiled_by {cm} does not name {basename!r}")

    for ch in c.get("local_changes", []):
        cp = root / ch["path"]
        if not cp.is_file():
            fail(f"local change path {ch['path']} does not exist")
            continue
        lo, hi = _parse_range(ch["lines"])
        if not (1 <= lo <= hi <= _line_count(cp)):
            fail(f"local change lines {ch['lines']} are outside {ch['path']}")


def _check_pyproject(
    root: Path, components: list[dict], problems: list[str]
) -> None:
    """Require pyproject.toml's license to name exactly the shipped licenses.

    The expression is a second copy of the declaration's ids, so it is held
    to them: the doppler license (MIT) and each component's ``spdx``, as a
    set, after canonicalization. A component added without the expression
    changing is refused, and so is an expression that names a license no
    component declares.

    Parameters
    ----------
    root : pathlib.Path
        The repository root.
    components : list of dict
        The declared components.
    problems : list of str
        The list the messages are appended to.
    """
    path = root / "pyproject.toml"
    if not path.is_file():
        problems.append("pyproject.toml is missing")
        return
    with path.open("rb") as fh:
        project = tomllib.load(fh)["project"]
    expr = project.get("license")
    if not isinstance(expr, str):
        problems.append(
            "pyproject.toml [project] license must be an SPDX "
            "expression string (PEP 639)"
        )
        return
    try:
        got = set(canonicalize_license_expression(expr).split(" AND "))
        want = {
            canonicalize_license_expression(c["spdx"]) for c in components
        } | {"MIT"}
        want = set(
            canonicalize_license_expression(" AND ".join(sorted(want))).split(
                " AND "
            )
        )
    except InvalidLicenseExpression as exc:
        problems.append(f"pyproject.toml license is refused: {exc}")
        return
    if got != want:
        problems.append(
            "pyproject.toml license names "
            f"{sorted(got)}, but the declaration needs {sorted(want)}"
        )
    files = set(project.get("license-files", []))
    for need in ("LICENSE", NOTICES_FILE):
        if need not in files:
            problems.append(f"pyproject.toml license-files must name {need}")
    if any(c.startswith("License ::") for c in project.get("classifiers", [])):
        problems.append(
            "pyproject.toml carries a License :: classifier "
            "beside the PEP 639 license expression"
        )


def check(root: Path) -> list[str]:
    """Return every problem with the tree, or an empty list if it passes.

    Parameters
    ----------
    root : pathlib.Path
        The repository root.

    Returns
    -------
    list of str
        One message per problem, each naming the component or directory.
    """
    problems: list[str] = []
    components = load_components(root)

    declared = {c["dir"] for c in components}
    for c in components:
        if not (root / c["dir"]).is_dir():
            problems.append(
                f"{c.get('name', '?')}: dir {c['dir']} does not exist"
            )
        _check_component(root, c, problems)

    _check_pyproject(root, components, problems)

    vendor = root / "vendor"
    for sub in sorted(vendor.iterdir()) if vendor.is_dir() else []:
        if sub.is_dir():
            rel = sub.relative_to(root).as_posix()
            if rel not in declared:
                problems.append(f"{rel} is not declared in {DECLARATION}")
    return problems


def render(root: Path) -> str:
    """Return the text of ``THIRD_PARTY_NOTICES`` derived from the declaration.

    Parameters
    ----------
    root : pathlib.Path
        The repository root.

    Returns
    -------
    str
        The complete notices file: one section per component, each with its
        upstream, revision, SPDX id, notes, local changes and license text.
    """
    out = [
        "THIRD-PARTY NOTICES",
        "",
        "doppler ships the following third-party code. It is generated from",
        f"{DECLARATION}; do not edit this file by hand.",
        "",
    ]
    for c in load_components(root):
        out += [
            "=" * 72,
            f"{c['name']} ({c['spdx']})",
            f"Upstream: {c['upstream']}",
            f"Revision: {c['revision']}",
            f"Vendored at: {c['dir']}",
        ]
        if c.get("notes"):
            out.append(f"Notes: {c['notes']}")
        for ch in c.get("local_changes", []):
            out.append(
                f"Local change: {ch['path']} lines {ch['lines']}: "
                f"{ch['reason']}"
            )
        out += ["", "License text:", ""]
        if "license_file" in c:
            text = (root / c["license_file"]).read_text(encoding="utf-8")
        else:
            src = c["license_source"]
            lo, hi = _parse_range(src["lines"])
            lines = (root / src["path"]).read_text(encoding="utf-8")
            text = "\n".join(lines.splitlines()[lo - 1 : hi]) + "\n"
        out += [text.rstrip("\n"), ""]
        for e in c.get("embedded", []):
            etext = (root / e["license_file"]).read_text(encoding="utf-8")
            out += [
                "-" * 72,
                f"Embedded in {c['name']}: {e['name']} ({e['spdx']})",
                f"Upstream: {e['upstream']}",
                f"Revision: {e['revision']}",
                f"Where: {e['where']}",
                "",
                "License text:",
                "",
                etext.rstrip("\n"),
                "",
            ]
    return "\n".join(out).rstrip("\n") + "\n"


README_NAME = "VENDORED.md"


def render_readme(c: dict) -> str:
    """Return the ``VENDORED.md`` that a component's declaration derives.

    The file is named ``VENDORED.md`` and not ``README.md`` so it never
    overwrites a component's own upstream README (nats.c ships one).

    Parameters
    ----------
    c : dict
        One ``[[component]]`` from the declaration.

    Returns
    -------
    str
        The Markdown text: the component's facts, its local changes and its
        license pointer, all from the declaration.
    """
    lines = [
        f"# Vendored {c['name']}",
        "",
        "Generated from `vendor/components.toml` by "
        "`scripts/vendor_notices.py`. Do not edit by hand.",
        "",
        f"- **Upstream:** {c['upstream']}",
        f"- **Revision:** {c['revision']}",
        f"- **License:** `{c['spdx']}`",
    ]
    if "license_file" in c:
        lines.append(f"- **License text:** `{c['license_file']}`")
    else:
        src = c["license_source"]
        lines.append(
            f"- **License text:** `{src['path']}` lines "
            f"{src['lines']} (inline notice)"
        )
    lines.append(
        f"- **Built by:** {', '.join(f'`{x}`' for x in c['compiled_by'])}"
        f" ({c['gated_by']})"
    )
    lines += ["", "## Local changes", ""]
    if c.get("local_changes"):
        for ch in c["local_changes"]:
            lines.append(
                f"- `{ch['path']}` lines {ch['lines']}: {ch['reason']}"
            )
    else:
        lines.append(
            "None: the vendored files are byte-identical to the "
            "revision above."
        )
    if c.get("notes"):
        lines += ["", "## Notes", "", c["notes"]]
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    """Run the gate (``--check``) or write the notices (``--write``).

    Parameters
    ----------
    argv : list of str, optional
        Command-line arguments; ``sys.argv[1:]`` when omitted.

    Returns
    -------
    int
        0 when the tree passes, 1 when the gate fails.
    """
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--write", action="store_true")
    ap.add_argument("--root", type=Path, default=Path(__file__).parents[1])
    args = ap.parse_args(argv)
    root = args.root.resolve()

    try:
        problems = check(root)
    except GateError as exc:
        print(f"vendor-notices: {exc}", file=sys.stderr)
        return 1
    if problems:
        for p in problems:
            print(f"vendor-notices: {p}", file=sys.stderr)
        return 1

    text = render(root)
    notices = root / NOTICES_FILE
    readmes = {
        root / c["dir"] / README_NAME: render_readme(c)
        for c in load_components(root)
    }
    if args.write:
        notices.write_text(text, encoding="utf-8")
        for path, body in readmes.items():
            path.write_text(body, encoding="utf-8")
        print(
            f"vendor-notices: wrote {NOTICES_FILE} and {len(readmes)} "
            f"{README_NAME}"
        )
        return 0
    stale = [
        p
        for p, body in readmes.items()
        if not p.is_file() or p.read_text(encoding="utf-8") != body
    ]
    if not notices.is_file() or notices.read_text(encoding="utf-8") != text:
        print(
            f"vendor-notices: {NOTICES_FILE} is stale; run "
            "`make vendor-notices-write`",
            file=sys.stderr,
        )
        return 1
    if stale:
        for p in stale:
            print(
                f"vendor-notices: {p.relative_to(root)} is stale; run "
                "`make vendor-notices-write`",
                file=sys.stderr,
            )
        return 1
    print(f"vendor-notices: {len(load_components(root))} components pass")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
