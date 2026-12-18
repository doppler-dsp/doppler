"""Sabotage tests for the built-artifact license check.

The check reads what a build produced, so these tests build synthetic wheels
and sdists in memory that match the real layout, and require the check to
pass the good one and refuse each specific fault by name.

Examples
--------
Run the check's tests through make::

    make test-python \
        TEST_PATHS=src/doppler/tests/test_artifact_licenses_gate.py
"""

from __future__ import annotations

import importlib.util
import io
import tarfile
import zipfile

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
_spec = importlib.util.spec_from_file_location(
    "check_artifact_licenses", ROOT / "scripts" / "check_artifact_licenses.py"
)
check = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(check)

GOOD_EXPR = (
    "MIT AND Apache-2.0 AND BSD-3-Clause AND LicenseRef-pffft-FFTPACK-UCAR"
)


def _metadata(
    expr: str | None,
    files: list[str],
    classifiers=(),
    legacy: str | None = None,
) -> str:
    """Render a METADATA document with the license fields under test.

    Parameters
    ----------
    expr : str or None
        The License-Expression value, or None to omit the field.
    files : list of str
        The License-File entries.
    classifiers : sequence of str
        Classifier lines to add.
    legacy : str or None
        A legacy ``License`` value, or None to omit it.

    Returns
    -------
    str
        The METADATA text.
    """
    lines = ["Metadata-Version: 2.4", "Name: doppler-dsp", "Version: 0.0.0"]
    if expr is not None:
        lines.append(f"License-Expression: {expr}")
    if legacy is not None:
        lines.append(f"License: {legacy}")
    lines += [f"License-File: {f}" for f in files]
    lines += [f"Classifier: {c}" for c in classifiers]
    return "\n".join(lines) + "\n\n"


def _wheel(meta: str, shipped: dict[str, str]) -> bytes:
    """Build an in-memory wheel with the given METADATA and license files.

    Parameters
    ----------
    meta : str
        The METADATA text.
    shipped : dict
        ``{path under dist-info/licenses/: text}`` for each file to ship.

    Returns
    -------
    bytes
        The wheel's bytes.
    """
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("doppler_dsp-0.0.0.dist-info/METADATA", meta)
        for rel, text in shipped.items():
            z.writestr(f"doppler_dsp-0.0.0.dist-info/licenses/{rel}", text)
    return buf.getvalue()


def _sdist(meta: str, shipped: dict[str, str]) -> bytes:
    """Build an in-memory sdist with the given PKG-INFO and license files.

    Parameters
    ----------
    meta : str
        The PKG-INFO text.
    shipped : dict
        ``{path under the project root: text}`` for each file to ship.

    Returns
    -------
    bytes
        The sdist's gzipped tar bytes.
    """
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as t:
        root = "doppler_dsp-0.0.0/"
        members = {"PKG-INFO": meta, **shipped}
        for rel, text in members.items():
            data = text.encode("utf-8")
            info = tarfile.TarInfo(root + rel)
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))
    return buf.getvalue()


_FILES = ["LICENSE", "THIRD_PARTY_NOTICES"]
_SHIPPED = {"LICENSE": "MIT text\n", "THIRD_PARTY_NOTICES": "notices\n"}


def test_good_wheel_and_sdist_pass():
    """A wheel and an sdist that carry what they name pass the check."""
    wheel = _wheel(_metadata(GOOD_EXPR, _FILES), _SHIPPED)
    sdist = _sdist(_metadata(GOOD_EXPR, _FILES), _SHIPPED)
    assert (
        check.artifact_problems("doppler_dsp-0.0.0-py3-none-any.whl", wheel)
        == []
    )
    assert check.artifact_problems("doppler_dsp-0.0.0.tar.gz", sdist) == []


def test_misspelled_license_id_turns_the_check_red():
    """A misspelled id is refused by the canonicalizer, not accepted.

    ``BSD-3-Clauss`` is one letter from the real id; the check names the
    expression it refused.
    """
    bad = GOOD_EXPR.replace("BSD-3-Clause", "BSD-3-Clauss")
    wheel = _wheel(_metadata(bad, _FILES), _SHIPPED)
    problems = check.artifact_problems(
        "doppler_dsp-0.0.0-py3-none-any.whl", wheel
    )
    assert any("BSD-3-Clauss" in p and "refused" in p for p in problems)


def test_third_party_notices_missing_from_license_files_turns_red():
    """Dropping THIRD_PARTY_NOTICES from license-files is refused.

    This is the sabotage the design names: the artifact carries vendored
    code, so its notices must be named, and a build that drops the name
    would ship them unlisted.
    """
    files = ["LICENSE"]
    wheel = _wheel(_metadata(GOOD_EXPR, files), _SHIPPED)
    problems = check.artifact_problems(
        "doppler_dsp-0.0.0-py3-none-any.whl", wheel
    )
    assert any("THIRD_PARTY_NOTICES is not named" in p for p in problems)


def test_license_file_named_but_not_shipped_turns_red():
    """A License-File the wheel does not contain is refused.

    The metadata promises a file the artifact does not carry, which is the
    dist-info the user would read and find empty.
    """
    wheel = _wheel(_metadata(GOOD_EXPR, _FILES), {"LICENSE": "MIT text\n"})
    problems = check.artifact_problems(
        "doppler_dsp-0.0.0-py3-none-any.whl", wheel
    )
    assert any("THIRD_PARTY_NOTICES is not shipped" in p for p in problems)


def test_legacy_license_beside_expression_turns_red():
    """A legacy License field beside License-Expression is refused.

    PEP 639 makes the two mutually exclusive, and PyPI rejects the upload.
    """
    wheel = _wheel(_metadata(GOOD_EXPR, _FILES, legacy="MIT"), _SHIPPED)
    problems = check.artifact_problems(
        "doppler_dsp-0.0.0-py3-none-any.whl", wheel
    )
    assert any("legacy License field" in p for p in problems)


def test_license_classifier_beside_expression_turns_red():
    """A License :: classifier beside License-Expression is refused.

    The classifier is the field this change removes from pyproject.toml; the
    check keeps it from coming back through the metadata.
    """
    meta = _metadata(
        GOOD_EXPR,
        _FILES,
        classifiers=["License :: OSI Approved :: MIT License"],
    )
    problems = check.artifact_problems(
        "doppler_dsp-0.0.0-py3-none-any.whl", _wheel(meta, _SHIPPED)
    )
    assert any("License :: classifier" in p for p in problems)


def test_sdist_with_missing_notices_turns_red():
    """The same rule holds for the sdist: a named file must be shipped.

    The sdist is the file a source build reads, so a missing notice there is
    the same obligation dropped one format over.
    """
    sdist = _sdist(_metadata(GOOD_EXPR, _FILES), {"LICENSE": "MIT text\n"})
    problems = check.artifact_problems("doppler_dsp-0.0.0.tar.gz", sdist)
    assert any("THIRD_PARTY_NOTICES is not shipped" in p for p in problems)


def test_shipped_notices_that_differ_from_the_checkout_turn_red():
    """A wheel that ships an older THIRD_PARTY_NOTICES is refused.

    The artifact names and ships the notices, so only the byte comparison
    can see that they are stale: a wheel built before a re-vendor. The same
    artifact passes when the checkout's text is the shipped text.
    """
    sdist = _sdist(_metadata(GOOD_EXPR, _FILES), _SHIPPED)
    shipped = _SHIPPED["THIRD_PARTY_NOTICES"]
    name = "doppler_dsp-0.0.0.tar.gz"
    assert check.artifact_problems(name, sdist, shipped) == []
    stale = check.artifact_problems(name, sdist, shipped + "re-vendored\n")
    assert any("shipped THIRD_PARTY_NOTICES differs" in p for p in stale)
