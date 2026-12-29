"""The MpskReceiver report still speaks to the timing harness it runs.

`make validate-mpsk-receiver-timing` takes nine minutes and nothing runs it
on a push, so an option or a block renamed in the C program alone would show
only there.
"""

from __future__ import annotations

import subprocess

import pytest

from doppler.tests._repo import repo_root
from doppler.tests._validation_common import harness_blocks, parse_blocks
from doppler.track.tests.validation.mpsk_receiver import validate


@pytest.mark.parametrize("args", validate.TIMING_RUNS)
def test_the_harness_takes_the_options_the_report_passes(args):
    """Options are read in order and the first unknown one ends the run, so
    one put last is the one refused only when all before it are known."""
    r = subprocess.run(
        [str(validate.TIMING_HARNESS), *args, "--emit", "--no-such-option"],
        capture_output=True,
        text=True,
        check=False,
    )
    assert (r.returncode, r.stderr) == (2, "refused: --no-such-option\n")


def test_the_committed_blocks_are_the_ones_the_harness_prints():
    """The gaps block of `data/timing.csv` has today's name and columns."""
    now = harness_blocks(
        validate.TIMING_HARNESS,
        "timing",
        repo_root(__file__),
        ("--gaps", "30", "--emit"),
    )
    kept = parse_blocks(
        validate.TIMING.read_text(encoding="utf-8"), "data/timing.csv"
    )
    assert list(now["gaps"][0]) == list(kept["gaps"][0])
