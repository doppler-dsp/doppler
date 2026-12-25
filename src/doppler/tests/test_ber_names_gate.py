"""``ber-names-check`` goes red for each way a tool gets lost (#4110).

The real script runs on a copy of the files it reads, with one thing broken
at a time.
"""

from __future__ import annotations

import shutil
import subprocess
import sys

import pytest

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
SCRIPT = ROOT / "scripts" / "check_ber_names.py"
HEADER = "native/inc/doppler/ber/ber_core.h"
METER = "native/inc/doppler/ber_meter/ber_meter_core.h"
STUB = "src/doppler/ber/ber.pyi"
GUIDE = "docs/guide/error-rates.md"
EXEMPT = "scripts/.ber-names-exempt"

pytestmark = pytest.mark.skipif(
    not SCRIPT.exists(), reason="needs the source tree"
)


@pytest.fixture
def tree(tmp_path):
    frame = "native/inc/doppler/frame_meter/frame_meter_core.h"
    for path in (HEADER, METER, frame, STUB, GUIDE, EXEMPT):
        (tmp_path / path).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(ROOT / path, tmp_path / path)
    return tmp_path


def run(tree):
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(tree)],
        capture_output=True,
        encoding="utf-8",
        check=False,
    )


def append(tree, path, text):
    with (tree / path).open("a", encoding="utf-8") as fh:
        fh.write(text)


def test_the_tree_as_it_is_passes(tree):
    done = run(tree)
    assert done.returncode == 0, done.stderr


@pytest.mark.parametrize(
    ("path", "text", "said"),
    [
        (HEADER, "double dp_ber_new (int m);\n", "dp_ber_new has no Python"),
        (METER, "int dp_ber_meter_new (int m);\n", "dp_ber_meter_new has no"),
        (STUB, "\ndef ber_new(m: int) -> float: ...\n", "ber.ber_new is not"),
        (EXEMPT, "dp_ber_gone: a reason\n", "dp_ber_gone needs no exception"),
        (EXEMPT, "BerMeter.lag: a reason\n", "BerMeter.lag needs no"),
        (EXEMPT, "dp_ber_bare\n", "no reason given: dp_ber_bare"),
    ],
)
def test_each_way_to_lose_a_name_is_red(tree, path, text, said):
    append(tree, path, text)
    done = run(tree)
    assert done.returncode == 1
    assert said in done.stderr


@pytest.mark.parametrize("value", ["no_marker", "snr_off"])
def test_a_refusal_or_verdict_the_guide_leaves_out_is_red(tree, value):
    """The guide had no row for ``no_marker``, and the gate was green."""
    page = tree / GUIDE
    text = page.read_text(encoding="utf-8")
    page.write_text(text.replace(f'`"{value}"`', value), encoding="utf-8")
    done = run(tree)
    assert done.returncode == 1
    assert f'"{value}" is not in' in done.stderr


def test_a_name_in_a_comment_is_not_a_function(tree):
    append(tree, HEADER, "/* dp_ber_only_said (x) */\n")
    assert run(tree).returncode == 0


def test_a_name_in_prose_is_not_in_the_guide(tree):
    """A word such as ``lag`` counts as code only."""
    page = tree / GUIDE
    page.write_text("BerMeter.lag and ber_loss_db\n", encoding="utf-8")
    done = run(tree)
    assert "doppler.ber.ber_loss_db is not" in done.stderr
    assert "doppler.ber.BerMeter.lag is not" in done.stderr
