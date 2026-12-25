"""CI's TSan legs, together, run the whole C suite (#3642).

``make test-tsan TSAN_PART=<name>`` runs one long test and
``TSAN_PART=rest`` runs every test that is not one of them. ``rest`` leaves
the long ones out, so a long test with no leg of its own would run nowhere
and nothing else would say so.
"""

from __future__ import annotations

import re

import pytest
import yaml

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
CI = ROOT / ".github" / "workflows" / "ci.yml"
MAKEFILE = ROOT / "Makefile"


def missing_parts(workflow: str, makefile: str) -> set[str]:
    """Parts the Makefile defines that no CI leg runs, or the reverse."""
    named = re.search(r"^TSAN_LONG\s*=\s*(.+)$", makefile, re.M)
    assert named, "no TSAN_LONG in the Makefile"
    want = {*named[1].split(), "rest"}
    legs = yaml.safe_load(workflow)["jobs"]["sanitizers"]["strategy"][
        "matrix"
    ]["san"]
    ran = {
        leg.get("part", "").removeprefix("TSAN_PART=")
        for leg in legs
        if leg["target"] == "test-tsan"
    }
    return want ^ ran


@pytest.mark.skipif(not CI.exists(), reason="no workflow in this tree")
def test_ci_runs_every_tsan_part() -> None:
    ci, make = (p.read_text(encoding="utf-8") for p in (CI, MAKEFILE))
    assert missing_parts(ci, make) == set()
    # Its failing cases: a long test with no leg, and `rest` dropped.
    assert missing_parts(
        ci, make.replace("TSAN_LONG     = ", "TSAN_LONG     = test_new ")
    ) == {"test_new"}
    assert missing_parts(ci.replace("part: TSAN_PART=rest", ""), make)
