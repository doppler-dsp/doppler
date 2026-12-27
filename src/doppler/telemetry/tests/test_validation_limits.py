"""The telemetry report's limits, as tests that run.

`telemetry`'s copy of the campaign's limits gate: it runs each object's own
`build(write=False)` and asserts every limit that run recorded, so the report
and the gate are the same code. `write=False` writes nothing into the
repository, while every measurement still executes.

Whether the committed `results.md` is up to date is another question, and
`make validate-check` answers it.
"""

from __future__ import annotations

import pytest

from doppler.telemetry.tests.validation.dp_tlm import (
    validate as dp_tlm_validate,
)
from doppler.telemetry.tests.validation.dp_tlm_capture import (
    validate as dp_tlm_capture_validate,
)
from doppler.tests._validation_common import assert_renders

OBJECTS = {
    "dp_tlm": dp_tlm_validate,
    "dp_tlm_capture": dp_tlm_capture_validate,
}


@pytest.fixture(scope="module", params=sorted(OBJECTS))
def report(request):
    """One object's measured report, built once and shared."""
    return OBJECTS[request.param].build(write=False)


def test_every_limit_holds(report):
    """No claim in the certified envelope may fail; all are listed at once."""
    failed = list(report.failures())
    assert not failed, "\n".join(
        [f"{len(failed)}/{len(report.limits)} limits FAILED:", *failed]
    )


def test_the_envelope_is_not_empty(report):
    """A build that silently stops asserting must not pass on no limits."""
    assert len(report.limits) >= 20
    assert report.findings, "a report with no findings has not been reviewed"


def test_the_report_renders_coherently(report):
    """The report names no section it lacks; see `assert_renders`."""
    assert_renders(report)
