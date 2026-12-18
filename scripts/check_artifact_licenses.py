#!/usr/bin/env python3
"""Refuse a built wheel or sdist whose license metadata disagrees with it.

What is checked, on the artifact itself and not on the source tree:

* ``License-Expression`` is present and accepted by
  :func:`packaging.licenses.canonicalize_license_expression`, the
  canonicalizer PEP 639 metadata parsing uses. A misspelled id is refused
  here before an upload would refuse it.
* The legacy ``License`` field is absent and no ``License ::`` classifier
  is present, since PEP 639 makes those mutually exclusive with the
  expression.
* Every ``License-File`` the metadata names is shipped inside the artifact:
  in ``<name>.dist-info/licenses/`` for a wheel, at the sdist's root for an
  sdist.
* ``THIRD_PARTY_NOTICES`` is among the license files, because the artifact
  carries vendored code (``vendor/components.toml``), whose notices must
  travel with it.

Why the artifact and not the source
-----------------------------------
A ``pyproject.toml`` that says the right thing can still build a wheel that
does not, if the backend drops a file or the metadata writer changes a
field. The gate reads what was built, the same way ``check-wheel-tags``
reads the wheel's filename.

Examples
--------
Check a built wheel and sdist::

    python3 scripts/check_artifact_licenses.py dist/*.whl dist/*.tar.gz

A wheel whose metadata names a license file it does not ship is refused::

    >>> import io, zipfile
    >>> buf = io.BytesIO()
    >>> with zipfile.ZipFile(buf, "w") as z:
    ...     z.writestr("p-1.dist-info/METADATA",
    ...                "License-Expression: MIT\\nLicense-File: LICENSE\\n")
    >>> problems = artifact_problems("p-1-py3-none-any.whl", buf.getvalue())
    >>> print(problems[0])
    p-1-py3-none-any.whl: License-File LICENSE is not shipped
"""

from __future__ import annotations

import argparse
import io
import sys
import tarfile
import zipfile
from email.parser import Parser
from pathlib import Path, PurePosixPath

from packaging.licenses import (
    InvalidLicenseExpression,
    canonicalize_license_expression,
)

REQUIRED_NOTICE = "THIRD_PARTY_NOTICES"


def _metadata_and_files(name: str, data: bytes) -> tuple[str, dict[str, str]]:
    """Return the METADATA text and the license files the artifact ships.

    Parameters
    ----------
    name : str
        The artifact's file name; its suffix selects wheel or sdist.
    data : bytes
        The artifact's bytes.

    Returns
    -------
    tuple of (str, dict)
        The metadata text, and ``{path: text}`` keyed by the path a
        ``License-File`` names it by: relative to
        ``<name>.dist-info/licenses/`` for a wheel, relative to the project
        root for an sdist.
    """
    if name.endswith(".whl"):
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            metas = [
                n for n in z.namelist() if n.endswith(".dist-info/METADATA")
            ]
            if len(metas) != 1:
                raise ValueError(f"expected one METADATA, found {metas}")
            prefix = metas[0].rsplit("/", 1)[0] + "/licenses/"
            files = {
                n[len(prefix) :]: z.read(n).decode("utf-8", "replace")
                for n in z.namelist()
                if n.startswith(prefix)
            }
            return z.read(metas[0]).decode("utf-8"), files
    with tarfile.open(fileobj=io.BytesIO(data)) as t:
        pkg = [
            m
            for m in t.getmembers()
            if m.name.count("/") == 1 and m.name.endswith("/PKG-INFO")
        ]
        if len(pkg) != 1:
            raise ValueError(
                "expected one top-level PKG-INFO, found "
                f"{[m.name for m in pkg]}"
            )
        root = pkg[0].name.rsplit("/", 1)[0] + "/"
        meta = t.extractfile(pkg[0]).read().decode("utf-8")
        files = {
            m.name[len(root) :]: t.extractfile(m)
            .read()
            .decode("utf-8", "replace")
            for m in t.getmembers()
            if m.isfile() and m.name.startswith(root)
        }
        return meta, files


def artifact_problems(
    name: str, data: bytes, expected_notices: str | None = None
) -> list[str]:
    """Return every license-metadata problem in one built artifact.

    Parameters
    ----------
    name : str
        The artifact's file name, used in messages and to pick the format.
    data : bytes
        The artifact's bytes.

    expected_notices : str, optional
        The checkout's THIRD_PARTY_NOTICES text. When given, the shipped
        copy must equal it byte for byte, which catches a wheel built
        before a re-vendor. Omitted, only the names are checked.

    Returns
    -------
    list of str
        One message per problem, each naming the artifact; empty when the
        artifact passes.
    """
    try:
        meta_text, shipped = _metadata_and_files(name, data)
    except (ValueError, zipfile.BadZipFile, tarfile.TarError) as exc:
        return [f"{name}: cannot read the artifact: {exc}"]

    msg = Parser().parsestr(meta_text)
    problems: list[str] = []

    expr = msg.get("License-Expression")
    if not expr:
        problems.append(f"{name}: no License-Expression in METADATA")
    else:
        try:
            canonicalize_license_expression(expr)
        except InvalidLicenseExpression as exc:
            problems.append(
                f"{name}: License-Expression {expr!r} is refused: {exc}"
            )

    if msg.get("License") is not None:
        problems.append(
            f"{name}: legacy License field beside "
            "License-Expression (PEP 639 forbids both)"
        )
    if any(c.startswith("License ::") for c in msg.get_all("Classifier", [])):
        problems.append(
            f"{name}: License :: classifier beside "
            "License-Expression (PEP 639 deprecates it)"
        )

    files = msg.get_all("License-File", [])
    for f in files:
        if f not in shipped:
            problems.append(f"{name}: License-File {f} is not shipped")
    if REQUIRED_NOTICE not in files:
        problems.append(
            f"{name}: License-File {REQUIRED_NOTICE} is not "
            "named, but the artifact carries vendored code"
        )
    if (
        expected_notices is not None
        and REQUIRED_NOTICE in shipped
        and shipped[REQUIRED_NOTICE] != expected_notices
    ):
        problems.append(
            f"{name}: shipped {REQUIRED_NOTICE} differs from the "
            "checkout's (built before a re-vendor, or from another tree)"
        )
    return problems


def main(argv: list[str] | None = None) -> int:
    """Check each artifact named on the command line.

    Parameters
    ----------
    argv : list of str, optional
        Artifact paths; ``sys.argv[1:]`` when omitted.

    Returns
    -------
    int
        0 when every artifact passes, 1 when any does not, 2 with no input.
    """
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("artifacts", nargs="+")
    ap.add_argument(
        "--notices",
        type=Path,
        default=None,
        help="the checkout's THIRD_PARTY_NOTICES; the shipped "
        "copy must equal it",
    )
    args = ap.parse_args(argv)
    # Bytes, not text: read_text would turn a CRLF checkout into LF and
    # refuse an identical notices file, while the shipped copy is raw bytes.
    expected = (
        args.notices.read_bytes().decode("utf-8", "replace")
        if args.notices
        else None
    )
    bad = []
    for path in args.artifacts:
        with open(path, "rb") as fh:
            bad += artifact_problems(
                PurePosixPath(path).name, fh.read(), expected
            )
    for b in bad:
        print(f"check-artifact-licenses: {b}", file=sys.stderr)
    if not bad:
        print(
            f"check-artifact-licenses: {len(args.artifacts)} artifact(s) pass"
        )
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
