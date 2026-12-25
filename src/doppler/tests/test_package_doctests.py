"""Every package's own docstring example runs, and prints what it says.

``make test-stubs`` runs the examples in the stubs, and a package docstring is
in no stub: ``doppler.ber`` opened with an example that counted nothing, for as
long as nothing ran it (#4110).
"""

from __future__ import annotations

import doctest
import importlib
import pkgutil

import pytest

import doppler

PACKAGES = sorted(
    m.name
    for m in pkgutil.iter_modules(doppler.__path__, "doppler.")
    if m.ispkg and m.name not in ("doppler.tests", "doppler.examples")
)


def _failures(doc: str, name: str) -> int:
    test = doctest.DocTestParser().get_doctest(doc, {}, name, name, 0)
    return doctest.DocTestRunner().run(test).failed


@pytest.mark.parametrize("name", PACKAGES)
def test_package_example_runs(name: str) -> None:
    doc = importlib.import_module(name).__doc__ or ""
    if ">>>" not in doc:
        pytest.skip("no example in the package docstring")
    assert _failures(doc, name) == 0


def test_a_wrong_output_is_caught() -> None:
    assert _failures(">>> 1 + 1\n3\n", "control") == 1
