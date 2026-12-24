"""The validation reports' certified envelope, as tests that actually run.

`dsss`'s copy of the campaign's limits gate. Each object under
`validation/` ends its report with a **Limits** section headed "Claims a
caller may rely on. A failure here is a regression, not a new finding" —
and that sentence is only true if something executes it.

Deliberately thin: it runs each object's own `build(write=False)` and
asserts every limit that run recorded, so the evidence and the gate are
the *same code* and cannot disagree the way a hand-copied assertion
would. `write=False` suppresses `results.md` and the CSVs — a test must
not write into the repo — while every measurement still executes.

Staleness of the committed `results.md` is a different question with its
own gate: `validate.py --check`, run by `make validate-check`.

Kept per-module rather than as one tree-wide collector because the
validators import their own module's objects: this one pulls in
`doppler.dsss`, and a shared collector would import every module's
extension to run any object's limits.
"""

from __future__ import annotations

import pytest

from doppler.dsss.tests.validation.async_dsss_pool import (
    validate as async_dsss_pool_validate,
)
from doppler.dsss.tests.validation.async_dsss_receiver import (
    validate as async_dsss_receiver_validate,
)
from doppler.dsss.tests.validation.burst_demod import (
    validate as burst_demod_validate,
)
from doppler.dsss.tests.validation.burst_despreader import (
    validate as burst_despreader_validate,
)
from doppler.dsss.tests.validation.dsss_burst_receiver import (
    validate as dsss_burst_receiver_validate,
)
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import assert_renders, harness_blocks

OBJECTS = {
    "async_dsss_pool": async_dsss_pool_validate,
    "async_dsss_receiver": async_dsss_receiver_validate,
    "burst_demod": burst_demod_validate,
    "burst_despreader": burst_despreader_validate,
    "dsss_burst_receiver": dsss_burst_receiver_validate,
}


#: A report whose envelope is being rebuilt, and the EXACT number of
#: limits it asserts while it is. The async receiver's certification moves
#: to the 415.1 point one harness at a time, each retiring its old-point
#: limits as it moves (docs/design/async-dsss-receiver.md). Its count is
#: pinned, not floored: a lower bound set to the current count accepts 5,
#: then 3, then 0. Each successor commit (ber, near_far, the floor brief's
#: limits) sets its new count here in the same commit. At release the
#: report returns to the shared floor or justifies its count, an open
#: finding on the design page. Every other report: at least 15.
ENVELOPE_EXACT = {"AsyncDsssReceiver": 27}


@pytest.fixture(
    scope="module",
    params=sorted(OBJECTS),
)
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

    Without this, deleting the limits phase — or an early return inside
    it — would leave `test_every_limit_holds` passing vacuously on an
    empty list, which is exactly the failure this module exists to end.
    """
    title = report.lines[0].removeprefix("# ").split(" — ")[0]
    if title in ENVELOPE_EXACT:
        assert len(report.limits) == ENVELOPE_EXACT[title], (
            title,
            len(report.limits),
        )
    else:
        assert len(report.limits) >= 15, (title, len(report.limits))
    assert report.findings, "a report with no findings has not been reviewed"


def test_the_report_renders_coherently(report):
    """The coherence gate, applied to a real report inside CI.

    `_self_check` runs from `render()`, which a `write=False` build never
    reaches, and the two targets that do reach it -- `make validate` and
    `make validate-check` -- are in NO CI workflow. So a report could
    point at a section it does not have, or count limits it never
    rendered, and every CI job stayed green. Free to fix here: this
    module already builds the report, so rendering it is string work on
    data already in memory. See `assert_renders`.
    """
    assert_renders(report)


def test_the_pullin_harness_emits_only_csv_blocks():
    """Pull-in's `--check --emit` stdout parses strictly (#3801).

    The near-far and loss harnesses are held by `test_harness_emit.py`;
    pull-in is here because its `--check` is a validation-sized run, and
    this file's `validation_limits` marker keeps it off the instrumented
    coverage leg while the plain suite runs it on every push.
    """
    name = "validate_async_dsss_receiver_pullin"
    path = exe(build_dir(__file__) / "native/validation" / name)
    blocks = harness_blocks(
        path, name, repo_root(__file__), ("--check", "--emit")
    )
    assert blocks.get("pullin"), f"{name}: no rows in `# pullin`"
