"""The guide's table says what each object's `n` is, and the code agrees.

A capture's sidecar names the event each probe is on. "block" is the one the
context makes for itself, whose place is the block's first sample; an object
that places its events has enables of its own. So an object is attached, and
its row in the guide has to say the same. The objects are those of
`test_tlm_prefix_refusal.FACES`, which is complete by discovery.
"""

import json
import re
from fnmatch import fnmatch
from pathlib import Path

import pytest

from doppler.telemetry import Capture, Telemetry
from doppler.tests._repo import repo_root
from doppler.tests.test_tlm_prefix_refusal import FACES

GUIDE = repo_root(__file__) / "docs/guide/telemetry.md"


def _table() -> dict[str, str]:
    """Object -> what its row says of `n`."""
    rows = {}
    text = GUIDE.read_text(encoding="utf-8")
    for line in text.split("## Instrumented objects")[1].splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) == 4 and re.fullmatch(r"`\w+\.\w+`", cells[0]):
            rows[f"doppler.{cells[0].strip('`')}"] = cells[3]
    return rows


def _wrong(says: str, on: dict[str, str]) -> list[str]:
    """The probes that are not on what a row says.

    A row says `block`, or `event`, or `event` and which are not:
    "event; `.agc.*` block".
    """
    first, _, rest = says.partition(";")
    assert first in ("block", "event"), says
    but = re.findall(r"`(\.[^`]+)`", rest)
    assert bool(but) == bool(rest), says
    return [
        name
        for name, event in on.items()
        if (event == "block")
        != (first == "block" or any(fnmatch(name, f"p{b}") for b in but))
    ]


def test_the_table_has_every_object():
    assert set(_table()) == set(FACES)


@pytest.mark.parametrize("face", FACES)
def test_the_table_says_what_the_code_does(face, tmp_path):
    tlm = Telemetry(1 << 12)
    obj = FACES[face]()
    obj.set_telemetry(tlm, "p")
    path = tmp_path / "t.tlm"
    Capture(tlm, 1, str(path), None).close()
    side = Path(f"{path}-meta").read_text(encoding="utf-8")
    on = json.loads(side)["probe_enables"]
    assert set(on) == set(tlm.probe_names)
    assert _wrong(_table()[face], on) == []


def test_a_row_that_is_wrong_is_found():
    on = {"p.lock": "p.symbol", "p.agc.gain_db": "block"}
    assert _wrong("event; `.agc.*` block", on) == []
    assert _wrong("event", on) == ["p.agc.gain_db"]
    assert _wrong("block", on) == ["p.lock"]
    assert _wrong("event; `.lock` block", on) == ["p.lock", "p.agc.gain_db"]
