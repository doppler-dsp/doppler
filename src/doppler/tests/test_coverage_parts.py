"""CI's coverage legs, together, run every part `make coverage` has.

``make coverage COV_PART=c`` and ``COV_PART=python`` each run one half of the
suites, and ``COV_PART=report`` merges their profiles. A part with no leg
would run nowhere, and the report would show its lines as not covered.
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
    """Parts the Makefile defines that no CI job runs, or the reverse."""
    named = re.search(r"^COV_PARTS\s*=\s*(.+)$", makefile, re.M)
    assert named, "no COV_PARTS in the Makefile"
    jobs = yaml.safe_load(workflow)["jobs"]
    suites = jobs["coverage-suites"]["strategy"]["matrix"]["part"]
    ran = {leg["name"] for leg in suites}
    for step in jobs["coverage"]["steps"]:
        ran |= {*re.findall(r"COV_PART=(\w+)", step.get("run", ""))}
    return {*named[1].split()} ^ ran


@pytest.mark.skipif(not CI.exists(), reason="no workflow in this tree")
def test_ci_runs_every_coverage_part() -> None:
    ci, make = (p.read_text(encoding="utf-8") for p in (CI, MAKEFILE))
    assert missing_parts(ci, make) == set()
    # Its failing cases: a part with no leg, and a leg dropped.
    assert missing_parts(
        ci, make.replace("COV_PARTS      = ", "COV_PARTS      = new ")
    ) == {"new"}
    dropped = ci.replace("          - { name: c, label: C }\n", "")
    assert missing_parts(dropped, make) == {"c"}
