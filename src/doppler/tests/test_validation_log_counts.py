"""A report states its number of limits once, not three ways.

A validation report gives the count in its headline, as the rows of section
4 and in its closing line. One `Report` writes all three, but
`make validate-check` masks every number before it compares, so a committed
report whose lines were kept by hand can disagree with itself and pass:
#4037's said "all 20 limits hold" above "21/21 limits hold". The validation
log's generator reads every report on every pull request, and refuses it.

Each case forges one of the three in a small report the generator accepts.
"""

from __future__ import annotations

import importlib.util
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

SCRIPT = repo_root(__file__) / "scripts" / "gen_validation_log.py"

HOLDS = "- **Status.** **CERTIFIED** — all 3 limits hold."
REGRESSED = (
    "- **Status.** **REGRESSED** — 1 of 3 limits does not hold, and a "
    "failure there is a regression rather than a new finding."
)


@pytest.fixture
def log() -> ModuleType:
    spec = importlib.util.spec_from_file_location("_t_gen_log", SCRIPT)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _report(
    log: ModuleType,
    monkeypatch: pytest.MonkeyPatch,
    root: Path,
    headline: str,
    rows: str,
    closing: str,
) -> Path:
    monkeypatch.setattr(log, "ROOT", root)
    path = root / "src/doppler/mod/tests/validation/obj/results.md"
    path.parent.mkdir(parents=True)
    verdicts = {"P": "| PASS | a limit |", "F": "| **FAIL** | a limit |"}
    path.write_text(
        "\n".join(
            [
                "# Obj — validation report",
                headline,
                *(verdicts[r] for r in rows),
                "- **0 findings**, 0 of them gaps or confirmed defects"
                " — none left",
                f"- **{closing} limits** hold",
            ]
        ),
        encoding="utf-8",
    )
    return path


@pytest.mark.parametrize(
    ("headline", "rows", "closing"),
    [
        (HOLDS, "PPP", "3/3"),
        (REGRESSED, "PFP", "2/3"),
        ("- **Status.** **CERTIFIED** — the single limit holds.", "P", "1/1"),
    ],
)
def test_a_report_that_agrees_with_itself_is_read(
    log, monkeypatch, tmp_path, headline, rows, closing
) -> None:
    got = log.parse(
        _report(log, monkeypatch, tmp_path, headline, rows, closing)
    )
    assert f"{got['limits_pass']}/{got['limits_total']}" == closing


@pytest.mark.parametrize(
    ("headline", "rows", "closing"),
    [
        # #4037's: a limit added, the headline left behind
        (HOLDS, "PPPP", "4/4"),
        (HOLDS, "PPPP", "3/3"),
        (HOLDS, "PPP", "4/4"),
        # a limit that fails under a headline that says all hold
        (HOLDS, "PFP", "2/3"),
        (REGRESSED, "PPP", "3/3"),
    ],
)
def test_a_report_that_disagrees_with_itself_is_refused(
    log, monkeypatch, tmp_path, headline, rows, closing
) -> None:
    path = _report(log, monkeypatch, tmp_path, headline, rows, closing)
    with pytest.raises(log.ParseError, match="the headline counts"):
        log.parse(path)


def test_a_report_with_no_headline_is_refused(
    log, monkeypatch, tmp_path
) -> None:
    path = _report(log, monkeypatch, tmp_path, "", "PPP", "3/3")
    with pytest.raises(log.ParseError, match="Status"):
        log.parse(path)
