"""Under `--emit`, a receiver harness's stdout is data and nothing else.

A report reads a harness's `--emit` stdout with the strict block reader
(`parse_blocks`, through `harness_blocks`), which refuses a row whose field
count differs from its header. Readable text printed among the rows used to
be zipped into a misnamed row instead: the lock harness's failing-case line
reached `data/ramp.csv` that way (#3801). The harnesses now send their text
through `dp_say` (`native/tests/dp_test.h`), to stderr under `--emit`.

These run near-far and loss, whose `--emit` output no report reads on a
push. Lock is read by the receiver report and so held by
`test_validation_limits.py`; pull-in is held there too, because its
`--check` is a validation-sized run and that file's marker keeps it out of
the instrumented coverage leg.
"""

from __future__ import annotations

import pytest

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import harness_blocks

ROOT = repo_root(__file__)


@pytest.mark.parametrize(
    ("harness", "block"),
    [
        ("validate_async_dsss_near_far", "near_far"),
        ("validate_async_dsss_receiver_loss", "loss"),
    ],
)
def test_check_emit_stdout_is_only_csv_blocks(harness: str, block: str):
    """Every stdout line parses strictly, and the block has rows."""
    path = exe(build_dir(__file__) / "native/validation" / harness)
    blocks = harness_blocks(path, harness, ROOT, ("--check", "--emit"))
    assert blocks.get(block), f"{harness}: no rows in `# {block}`"
