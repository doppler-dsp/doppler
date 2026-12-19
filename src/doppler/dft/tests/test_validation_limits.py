"""The validation reports' certified envelope, as tests that actually run.

`dft`'s copy of the campaign's limits gate. The matrix DFT's report ends
with a **Limits** section, "claims a caller may rely on", and that is only
true if something executes it. Until this file existed nothing did: `make
validate-check` gates the report's staleness, not its limits, so a limit
could fail inside a report that rendered and passed every gate.

Deliberately thin: it runs the object's own `build(write=False)` and
asserts every limit that run recorded, so the evidence and the gate are the
*same code*. `write=False` suppresses `results.md`, while every measurement
still executes.

Kept per-module, as the others are, because the validator imports its own
module's objects.
"""

from __future__ import annotations

import pytest

from doppler.dft.tests.validation.dft_matrix import (
    validate as dft_matrix_validate,
)
from doppler.tests._validation_common import assert_renders

OBJECTS = {"dft_matrix": dft_matrix_validate}


@pytest.fixture(scope="module", params=sorted(OBJECTS))
def report(request):
    """One object's measured report, built once and shared."""
    return OBJECTS[request.param].build(write=False)


def test_every_limit_holds(report):
    """No claim in the certified envelope may fail.

    Reported all at once rather than one assert per limit: when a shared
    primitive moves, several usually go together, and the set is the
    diagnosis.
    """
    failed = list(report.failures())
    assert not failed, "\n".join(
        [f"{len(failed)}/{len(report.limits)} limits FAILED:", *failed]
    )


def test_the_envelope_is_not_empty(report):
    """Guard against a build that silently stops asserting.

    Without this, an early return inside the report would leave
    `test_every_limit_holds` passing vacuously on a short list.
    """
    assert len(report.limits) >= 15
    assert report.findings, "a report with no findings has not been reviewed"


def test_the_report_renders_coherently(report):
    """The coherence gate, applied to the real report inside CI."""
    assert_renders(report)
