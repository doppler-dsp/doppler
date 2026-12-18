"""Sabotage tests for the vendor gate (scripts/vendor_notices.py).

A gate that has never gone red has not been shown to work. Each test here
breaks one fact in a copy of ``vendor/`` and requires the gate to refuse it
with a message that names the cause, and one test requires the real tree to
pass. The copy is made in ``tmp_path``, so the repository is never touched.

Examples
--------
Run the gate's own tests through make::

    make test-python TEST_PATHS=src/doppler/tests/test_vendor_notices_gate.py
"""

from __future__ import annotations

import importlib.util
import shutil
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

ROOT = repo_root(__file__)
_spec = importlib.util.spec_from_file_location(
    "vendor_notices", ROOT / "scripts" / "vendor_notices.py"
)
vendor_notices = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(vendor_notices)


def _copy_tree(tmp_path: Path) -> Path:
    """Copy the declaration, the vendor tree and the notices into ``tmp_path``.

    Parameters
    ----------
    tmp_path : pathlib.Path
        The pytest temporary directory.

    Returns
    -------
    pathlib.Path
        The root of the copy, which the gate is pointed at with ``--root``.
    """
    shutil.copytree(ROOT / "vendor", tmp_path / "vendor")
    shutil.copy(ROOT / vendor_notices.NOTICES_FILE, tmp_path)
    shutil.copy(ROOT / "pyproject.toml", tmp_path)
    # compiled_by names build files outside vendor/; the gate reads them, so
    # the copy carries exactly the ones the declaration names.
    for c in vendor_notices.load_components(ROOT):
        for cm in c["compiled_by"]:
            dst = tmp_path / cm
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(ROOT / cm, dst)
    return tmp_path


def _edit_declaration(root: Path, old: str, new: str) -> None:
    """Replace one line of the copied declaration, and require it to match.

    Parameters
    ----------
    root : pathlib.Path
        The copied repository root.
    old : str
        The exact text to replace; it must occur exactly once.
    new : str
        The replacement text.
    """
    path = root / vendor_notices.DECLARATION
    text = path.read_text(encoding="utf-8")
    assert text.count(old) == 1, f"fixture drifted: {old!r}"
    path.write_text(text.replace(old, new), encoding="utf-8")


def test_real_tree_passes_the_gate():
    """The committed declaration, tree and notices agree."""
    assert vendor_notices.check(ROOT) == []
    assert vendor_notices.main(["--check", "--root", str(ROOT)]) == 0


def test_deleting_a_license_file_turns_the_gate_red(tmp_path):
    """Deleting cJSON's LICENSE is refused, and the message names it.

    This is the sabotage the design names: a component whose license text
    is gone would ship with no notice, which is the obligation this gate
    exists to keep.
    """
    root = _copy_tree(tmp_path)
    (root / "vendor/cjson/LICENSE").unlink()
    problems = vendor_notices.check(root)
    assert any("cJSON" in p and "vendor/cjson/LICENSE" in p for p in problems)
    assert vendor_notices.main(["--check", "--root", str(root)]) == 1


def test_misspelled_spdx_id_turns_the_gate_red(tmp_path):
    """A misspelled id is refused by the canonicalizer, not accepted.

    ``BSD-3-Clauss`` is one letter from the real id. The check is the
    canonicalizer PEP 639 metadata uses, so a misspelling that would be
    refused on upload is refused here first.
    """
    root = _copy_tree(tmp_path)
    _edit_declaration(root, 'spdx = "BSD-3-Clause"', 'spdx = "BSD-3-Clauss"')
    problems = vendor_notices.check(root)
    assert any("pocketfft" in p and "BSD-3-Clauss" in p for p in problems)


def test_header_that_disagrees_with_declared_id_turns_the_gate_red(tmp_path):
    """cJSON's MIT header refuses a declaration that says Apache.

    The declaration is changed to Apache-2.0 with family Apache, so the
    only thing left to disagree is the header on disk. The gate must name
    the file whose header is MIT.
    """
    root = _copy_tree(tmp_path)
    _edit_declaration(
        root,
        'spdx = "MIT"\nfamily = "MIT"',
        'spdx = "Apache-2.0"\nfamily = "Apache"',
    )
    problems = vendor_notices.check(root)
    assert any(
        "cJSON.c" in p and ("no Apache" in p or "markers beside" in p)
        for p in problems
    )


def test_undeclared_vendor_directory_turns_the_gate_red(tmp_path):
    """A directory under vendor/ that no entry declares is refused.

    The reverse of the missing-directory check: code that the tree carries
    but the declaration never mentions is the silent drop this gate exists
    to prevent.
    """
    root = _copy_tree(tmp_path)
    (root / "vendor/unlisted").mkdir()
    (root / "vendor/unlisted/x.c").write_text("/* x */\n", encoding="utf-8")
    problems = vendor_notices.check(root)
    assert any("vendor/unlisted is not declared" in p for p in problems)


def test_stale_notices_file_turns_the_gate_red(tmp_path):
    """An edited THIRD_PARTY_NOTICES is refused until it is regenerated.

    The file is derived, so a hand edit is a second source of truth; the
    gate compares it to what the declaration renders.
    """
    root = _copy_tree(tmp_path)
    notices = root / vendor_notices.NOTICES_FILE
    notices.write_text(
        notices.read_text(encoding="utf-8") + "\nhand edit\n", encoding="utf-8"
    )
    assert vendor_notices.main(["--check", "--root", str(root)]) == 1
    assert vendor_notices.main(["--write", "--root", str(root)]) == 0
    assert vendor_notices.main(["--check", "--root", str(root)]) == 0


@pytest.mark.parametrize(
    "old,new,expect",
    [
        ('lines = "1-46"', 'lines = "1-999999"', "outside"),
        ('lines = "16-18"', 'lines = "16-999999"', "outside"),
    ],
)
def test_line_range_outside_its_file_turns_the_gate_red(
    tmp_path, old, new, expect
):
    """A declared line range past the end of its file is refused.

    A range that quietly reads nothing would render an empty license
    section, so the gate refuses it instead.
    """
    root = _copy_tree(tmp_path)
    _edit_declaration(root, old, new)
    problems = vendor_notices.check(root)
    assert any(expect in p for p in problems)


def test_expression_missing_a_declared_component_turns_the_gate_red(
    tmp_path,
):
    """A declared component the pyproject expression omits is refused.

    The expression is a second copy of the declaration's ids. Dropping
    pffft's id from the copied pyproject is the same mismatch as adding a
    component without changing the expression: the two sets differ.
    """
    root = _copy_tree(tmp_path)
    path = root / "pyproject.toml"
    text = path.read_text(encoding="utf-8")
    old = " AND LicenseRef-pffft-FFTPACK-UCAR"
    assert text.count(old) == 1, "fixture drifted"
    path.write_text(text.replace(old, ""), encoding="utf-8")
    problems = vendor_notices.check(root)
    assert any(
        "pyproject.toml license names" in p and "LicenseRef-pffft" in p
        for p in problems
    )


def test_unheadered_nats_source_outside_the_old_glob_turns_red(tmp_path):
    """A nats.c file under src/unix with no Apache header is refused.

    src/unix was outside the old flat glob, so a file there was never
    checked. The recursive glob reads it, and it is not an exception, so
    the gate names it.
    """
    root = _copy_tree(tmp_path)
    unchecked = root / "vendor/nats.c/src/unix/unlicensed_probe.c"
    unchecked.parent.mkdir(parents=True, exist_ok=True)
    unchecked.write_text("int probe(void) { return 0; }\n", encoding="utf-8")
    problems = vendor_notices.check(root)
    assert any("unlicensed_probe.c" in p for p in problems)


def test_exception_whose_file_gains_the_header_turns_the_gate_red(tmp_path):
    """An exception is refused once its file carries the family header.

    The exception list must shrink as files are fixed, so a stale entry is
    an error rather than a silent skip. The copied protobuf-c header gets
    an Apache header, and the gate asks for the exception to be removed.
    """
    root = _copy_tree(tmp_path)
    pb = root / "vendor/nats.c/src/stan/protocol.pb-c.h"
    header = "/* Licensed under the Apache License, Version 2.0 */\n"
    pb.write_text(header + pb.read_text(encoding="utf-8"), encoding="utf-8")
    problems = vendor_notices.check(root)
    assert any(
        "protocol.pb-c.h" in p and "remove the exception" in p
        for p in problems
    )


def test_embedded_license_without_text_turns_the_gate_red(tmp_path):
    """An embedded license whose text is empty is refused.

    libsodium's ISC notice is carried inside nats.c's notices. An entry whose
    text file is blank would ship a notice with no copyright line, which is
    the obligation the gate exists to keep, so the gate names the entry.
    """
    root = _copy_tree(tmp_path)
    (root / "vendor/nats.c/LICENSE-libsodium").write_text(
        "\n", encoding="utf-8"
    )
    problems = vendor_notices.check(root)
    assert any("libsodium" in p and "no license text" in p for p in problems)


def test_embedded_entry_missing_its_text_file_turns_the_gate_red(tmp_path):
    """An embedded entry that names no text file is refused by key.

    The key is required, so an entry cannot slip through with its text left
    out of the declaration.
    """
    root = _copy_tree(tmp_path)
    path = root / vendor_notices.DECLARATION
    text = path.read_text(encoding="utf-8")
    old = ', license_file = "vendor/nats.c/LICENSE-libsodium" }'
    assert text.count(old) == 1, "fixture drifted"
    path.write_text(text.replace(old, " }"), encoding="utf-8")
    problems = vendor_notices.check(root)
    assert any("libsodium" in p and "license_file" in p for p in problems)
