"""Sabotage tests for the runtime package's license-text check (#3753).

``tests/install/notices-in-listing.sh`` reads a package's file list and fails
unless it ships LICENSE and THIRD_PARTY_NOTICES under share/doc/doppler. The
package smoke calls it on the runtime .deb and .rpm before installing them.
Each test here feeds the checker one list and requires its verdict, and one
test requires the smoke to call the checker before the runtime install, so
that removing the call turns this gate red.

Examples
--------
Run the gate's own tests through make::

    make test-python TEST_PATHS=src/doppler/tests/test_package_notices_gate.py
"""

from __future__ import annotations

import subprocess

import pytest

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
CHECKER = ROOT / "tests" / "install" / "notices-in-listing.sh"
SMOKE = ROOT / "tests" / "install" / "linux-package-smoke.sh"

DEB_LINE = (
    "-rw-r--r-- root/root {n} 2026-12-18 00:00 ./usr/share/doc/doppler/{f}"
)
RPM_LINE = "/usr/share/doc/doppler/{f}"


def _run(listing: str) -> subprocess.CompletedProcess:
    """Run the checker on ``listing`` as the smoke pipes it.

    Parameters
    ----------
    listing : str
        A package's file list, one path per line.

    Returns
    -------
    subprocess.CompletedProcess
        The checker's exit status and its stderr.
    """
    return subprocess.run(
        ["sh", str(CHECKER)],
        input=listing,
        capture_output=True,
        text=True,
        check=False,
    )


def _deb(*names: str) -> str:
    return "\n".join(DEB_LINE.format(n=10, f=f) for f in names) + "\n"


def _rpm(*names: str) -> str:
    return "\n".join(RPM_LINE.format(f=f) for f in names) + "\n"


def test_dpkg_listing_with_both_texts_passes():
    """A .deb file list (``dpkg-deb -c``) carrying both texts passes."""
    res = _run(_deb("LICENSE", "THIRD_PARTY_NOTICES"))
    assert res.returncode == 0, res.stderr


def test_rpm_listing_with_both_texts_passes():
    """An .rpm file list (``rpm -qlp``) carrying both texts passes."""
    res = _run(_rpm("LICENSE", "THIRD_PARTY_NOTICES"))
    assert res.returncode == 0, res.stderr


def test_missing_third_party_notices_turns_the_gate_red():
    """A runtime package without THIRD_PARTY_NOTICES is refused, by name.

    The file is what carries the vendored code's notices, so a package
    shipping only LICENSE is the obligation this gate exists to keep.
    """
    res = _run(_deb("LICENSE"))
    assert res.returncode != 0
    assert "THIRD_PARTY_NOTICES" in res.stderr


@pytest.mark.parametrize("keep", ["LICENSE", "THIRD_PARTY_NOTICES"])
def test_rpm_missing_either_text_turns_the_gate_red(keep):
    """Either text missing from an .rpm list is refused, by its name."""
    listing = _rpm(keep)
    res = _run(listing)
    gone = (
        "LICENSE" if keep == "THIRD_PARTY_NOTICES" else "THIRD_PARTY_NOTICES"
    )
    assert res.returncode != 0
    assert gone in res.stderr


def test_a_near_miss_name_does_not_count():
    """A ``.bak`` copy of the notices is not the notices.

    The path is anchored at both ends, so a renamed or suffixed file in the
    right directory cannot stand in for the shipped one.
    """
    listing = _rpm("LICENSE") + _rpm("THIRD_PARTY_NOTICES.bak")
    res = _run(listing)
    assert res.returncode != 0
    assert "THIRD_PARTY_NOTICES" in res.stderr


def test_another_packages_doc_directory_does_not_count():
    """The texts under ``doppler-tools``'s doc directory are not the runtime's.

    Only ``share/doc/doppler/`` exactly satisfies the check; a sibling
    package's ``doppler-tools/`` or ``doppler-dev/`` directory does not.
    """
    listing = (
        _rpm("LICENSE") + "/usr/share/doc/doppler-tools/THIRD_PARTY_NOTICES\n"
    )
    res = _run(listing)
    assert res.returncode != 0


def test_smoke_calls_the_checker_before_the_runtime_install():
    """The smoke checks the runtime's file list before it installs it.

    The call sits above the install, so a failing package is named as the
    package and nothing is installed from it. Removing the call, or moving it
    below the install, turns this test red.
    """
    text = SMOKE.read_text(encoding="utf-8").splitlines()
    call = [i for i, ln in enumerate(text) if "notices-in-listing.sh" in ln]
    install = [
        i for i, ln in enumerate(text) if ln.startswith('install "${rt[0]}"')
    ]
    assert call, "the smoke does not call notices-in-listing.sh"
    assert install, "the smoke no longer installs the runtime package"
    assert call[0] < install[0], "the check must run before the install"
