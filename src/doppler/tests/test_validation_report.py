"""`Report._self_check` — the coherence gate, driven over seeded reports.

`make validate-check` proves a committed `results.md` matches what its
`validate.py` renders. It cannot say whether what is rendered is TRUE, so
a report can state something false and stay green forever because the
generator reproduces it faithfully every time. `_self_check` is the gate
for that class, and these are its cases.

Driven over reports built here rather than over the ten committed ones,
for the reason `issue-link-check`'s tests give: a gate proven only
against real content is proven only against the cases that happen to
exist today, and every one of them passes by construction.

Each case below corresponds to a mistake that actually shipped:

- a positive result filed under an open verdict (mpsk, one commit);
- an open finding with no issue behind it (agc's finding
  `object_no_notion_signal_presence`, until gh-750, and RateSync's finding
  `dttl_low_snr_claim_unmeasurable` until gh-751);
- a `§x.y` pointing at a section the report does not have;
- a finding number typed into prose, which re-pointed when a finding
  before it was dropped (#2056: five citations, none caught; #2059).

The verdict-vocabulary cases have no shipped instance, and are the reason
this file exists at all — `find()` took any string, `open_findings`
matched exact ones, so a typo counted a real defect as CLOSED. That fails
in the direction that hides work, and nothing would have printed a
warning.
"""

from __future__ import annotations

from pathlib import Path

import pytest

from doppler.tests._finding_keys import REF
from doppler.tests._validation_common import (
    _DIGEST,
    OPEN_VERDICTS,
    VERDICTS,
    Report,
    _numeric_drift,
    _structural,
    cli,
)

#: The package root: every report is a ``results.md`` under a
#: ``tests/validation/<obj>/`` beneath it.
_PKG = Path(__file__).resolve().parents[1]


def _report(*findings: tuple[str, str, str]) -> Report:
    """A minimal renderable report carrying `findings`."""
    r = Report(write=False)
    r.md("# t")
    r.md()
    r.md("## 1. The object")
    r.md()
    for tag, verdict, body in findings:
        r.find(tag, verdict, body)
    return r


def _problems(r: Report) -> str:
    """Render, returning '' when coherent and the complaint when not."""
    try:
        r.render()
    except ValueError as exc:
        return str(exc)
    return ""


# ── the vocabulary is closed ─────────────────────────────────────────


@pytest.mark.parametrize("verdict", VERDICTS)
def test_every_documented_verdict_renders(verdict):
    """The five names in the vocabulary are all usable.

    Guards the gate against being wrong about compliant input, which is
    worse than no gate: an open verdict is given an issue so it satisfies
    the citation rule too.
    """
    body = "detail, gh-1" if verdict in OPEN_VERDICTS else "detail"
    assert _problems(_report(("first", verdict, body))) == ""


@pytest.mark.parametrize("bogus", ["Gap", "gap", "GAP ", "OPEN", "PASS", ""])
def test_a_verdict_outside_the_vocabulary_is_rejected(bogus):
    """The failure mode is silent under-reporting, so it must be loud.

    `open_findings` matches exact strings. Before this check, each of
    these was accepted and then counted as NOT open — a real defect made
    invisible in the executive summary and in the validation log's
    `still open` column at once, by a typo.
    """
    out = _problems(_report(("first", bogus, "real defect, gh-1")))
    assert "not one of" in out
    assert repr(bogus) in out


def test_open_verdicts_are_a_subset_of_the_vocabulary():
    """The two constants cannot drift apart."""
    assert set(OPEN_VERDICTS) <= set(VERDICTS)


# ── an open finding is filed, not merely written down ────────────────


@pytest.mark.parametrize("verdict", OPEN_VERDICTS)
@pytest.mark.parametrize("cite", ["gh-750", "#747", "issues/751"])
def test_an_open_finding_may_cite_an_issue_three_ways(verdict, cite):
    assert _problems(_report(("first", verdict, f"broken — {cite}"))) == ""


@pytest.mark.parametrize("verdict", OPEN_VERDICTS)
def test_an_open_finding_with_no_issue_is_rejected(verdict):
    """agc's open gap's shape: a real gap that lived only inside one report.

    The repo's rule is that a carve-out gets filed rather than explained
    in prose, and a gap recorded only in a report is invisible to anyone
    not reading that report.
    """
    out = _problems(
        _report(
            ("first", verdict, "no presence detection, see the design doc")
        )
    )
    assert "must cite the issue" in out


def test_a_positive_result_under_an_open_verdict_is_rejected():
    """THE mpsk mistake, which shipped for one commit.

    `CONFIRMED` means a confirmed DEFECT. Filing a result that HOLDS
    under it made a clean object advertise three open findings against
    one real one. The citation rule catches it for a reason worth
    stating: a result that holds has no issue to cite, because there is
    nothing to fix.
    """
    out = _problems(
        _report(
            (
                "first",
                "CONFIRMED",
                "The header's ~2x figure is confirmed correct.",
            )
        )
    )
    assert "must cite the issue" in out
    assert "not a finding" in out


@pytest.mark.parametrize("verdict", ["BY DESIGN", "FIXED", "C-ONLY"])
def test_a_closed_verdict_needs_no_issue(verdict):
    """The complement, so the rule cannot creep into closed findings.

    Most findings are `BY DESIGN` or `FIXED` and have nothing to file —
    demanding a link from them is the failure mode `changelog-check`'s
    comment warns about, a gate that argues with its author.
    """
    assert (
        _problems(_report(("first", verdict, "explained in full, no link")))
        == ""
    )


# ── the pre-existing section check still holds ───────────────────────


def test_a_section_reference_that_does_not_resolve_is_rejected():
    """Regression guard for the check that caught a real edit.

    Correcting mpsk's verdicts cited the DESIGN doc's "§9.5"; inside a
    report `§x.y` means that report's own section, and the render was
    refused until the reference named the document instead.
    """
    r = _report(("first", "FIXED", "corrected"))
    r.md("see §9.5 for the derivation")
    assert "§9.5 is referenced" in _problems(r)


@pytest.mark.parametrize(
    "line",
    [
        "| pn | `513c1b14820a…` |",  # wfmgen's md5 prefix, as it shipped
        "sha256 9f86d081884c7d659a2feaa0c55ad015"
        "a3bf4f1b2b0b822cd15d6c15b0f00a08",
    ],
)
def test_a_printed_digest_is_rejected(line):
    """A digest of platform-decided bytes makes the report one machine's.

    wfmgen printed md5 prefixes of float output; on a target without the
    fused multiply-add the bytes differ, the prefix's letters survive the
    number mask, and validate-check read the report as STALE (#3759).
    """
    r = _report(("first", "FIXED", "corrected"))
    r.md(line)
    assert "prints the digest" in _problems(r)


@pytest.mark.parametrize(
    "line",
    [
        "checksum 304918274650129",  # a decimal checksum: all digits
        "deadbeefcafe is not a digest here",  # hex letters, no digit
        "commit c4229d8c3",  # a short hash, under twelve characters
        "| pn | A | A | A | **yes** |",  # the class letters wfmgen prints
    ],
)
def test_what_is_not_a_digest_renders(line):
    """Vacuity guard: the digest check does not reach ordinary text."""
    r = _report(("first", "FIXED", "corrected"))
    r.md(line)
    assert _problems(r) == ""


def test_no_committed_report_carries_a_digest():
    """Every committed report, not only those a validator renders.

    The render-time check refuses a digest in a report as it is written;
    this one reads the committed files themselves, so a report whose
    validator is gone, or a digest written into one by hand, is named
    here rather than read as STALE (#3759). The pattern is the
    renderer's own ``_DIGEST``.
    """
    reports = sorted(_PKG.glob("**/tests/validation/*/results.md"))
    assert len(reports) > 10, f"found only {len(reports)} reports"
    found = [
        f"{r.relative_to(_PKG)}: {d}"
        for r in reports
        for d in sorted(set(_DIGEST.findall(r.read_text(encoding="utf-8"))))
    ]
    assert found == [], "\n".join(found)


def test_a_coherent_report_renders():
    """Vacuity guard: the cases above must fail for their own reason."""
    r = _report(
        ("first", "GAP", "unfixed, gh-747"),
        ("second", "BY DESIGN", "intended"),
    )
    r.summary()
    assert _problems(r) == ""
    assert len(r.open_findings) == 1


# ── section 4 must STATE the envelope, not only count it ──────────────


def test_summary_renders_one_row_per_limit():
    """`summary()` is what closes section 4, so it owns the table.

    Seven of the eleven certified objects rendered section 4 as a heading
    and a sentence with no rows at all, while section 5 beside it closed
    with `N/N limits hold`. Neither gate could see it: the limits test
    never reads the report, and `make validate-check` re-renders and
    compares bytes, so an empty section agrees with itself perfectly.
    """
    r = _report(("first", "BY DESIGN", "intended"))
    r.limit(True, "a claim that holds")
    r.limit(False, "one that does not")
    r.summary()
    text = r.render()
    assert "| PASS | a claim that holds |" in text
    assert "| **FAIL** | one that does not |" in text
    # The table closes section 4, so it must precede section 5's heading.
    assert text.index("| PASS |") < text.index("## 5. Summary")


def test_recorded_limits_that_reach_no_table_are_rejected():
    """The shipped defect, reproduced: limits counted but never stated.

    Built by hand rather than through `summary()`, because `summary()` is
    the fix — this is what every report looked like before it.
    """
    r = _report(("first", "BY DESIGN", "intended"))
    r.limit(True, "a claim nobody can read")
    r.md()
    r.md("## 5. Summary")
    r.md()
    r.md("- **1/1 limits** hold")
    assert "renders 0 limit rows against 1 recorded" in _problems(r)


def test_a_report_asserting_no_limits_needs_no_table():
    """Vacuity guard for the case above, from the other side.

    A report with an empty envelope is a different problem — `executive()`
    already calls it NOT CERTIFIED — and it must not be reported as a
    missing table.
    """
    r = _report(("first", "GAP", "unfixed, gh-747"))
    r.summary()
    assert _problems(r) == ""


# ── what --check gates: structure, not measurements ───────────────────


def _rep(body: str) -> str:
    """A minimal rendered report carrying `body`.

    Carries real `### 2.1` / `### 2.2` headings so a `§2.x` reference in
    `body` resolves — otherwise `_self_check` refuses the render and the
    case fails for the wrong reason, which is how the section-reference
    case first failed.
    """
    r = _report(("first", "GAP", "unfixed, gh-747"))
    r.md("## 2. Characterisation")
    r.md("### 2.1 One")
    r.md("### 2.2 Two")
    r.md(body)
    r.limit(True, "a claim about 1.234e-02 at 8 dB")
    r.summary()
    return r.render()


def test_measurement_drift_is_not_staleness():
    """The real toolchain difference this exists for, verbatim.

    Measured gcc 15.2/glibc 2.43 against gcc 13.3/glibc 2.39 on one CPU:
    `carrier_nda`'s already-converged frequency error moved from -3.45e-08
    to -1.22e-09 — a 96.5% relative change in a quantity whose value is
    "zero". Byte-comparison called that staleness and sent the reader to
    `make validate`, which on another machine moves the problem rather
    than fixing it.
    """
    a = _rep("| 2 | 0.001000 | -3.45e-08 | -2.3e-11 |")
    b = _rep("| 2 | 0.001000 | -1.22e-09 | -2.1e-11 |")
    assert a != b, "the fixture must differ, or this passes vacuously"
    assert _structural(a) == _structural(b)
    n, worst = _numeric_drift(a, b)
    assert n == 2 and worst > 0.9


@pytest.mark.parametrize(
    ("name", "before", "after"),
    [
        ("prose", "the loop settles", "the loop diverges"),
        ("a table column", "| M | lock |", "| M | lock | extra |"),
        ("a section reference", "see §2.1", "see §2.2"),
        ("an issue citation", "filed as gh-733", "filed as gh-999"),
        ("a hash citation", "tracked by #781", "tracked by #999"),
    ],
)
def test_structural_change_is_staleness(name, before, after):
    """Everything `validate.py` DETERMINES must still be byte-gated.

    Section references and issue citations are the subtle ones: they are
    structure written with digits, so a masker that treats every digit as
    a measurement lets a re-pointed citation through. An earlier version
    did exactly that — it numbered its own placeholders, `_NUMBER` masked
    the indices, and both cases silently passed.
    """
    assert _structural(_rep(before)) != _structural(_rep(after)), name


def test_a_dropped_limit_is_staleness():
    """The claim TEXT is code, even though it embeds measured numbers."""
    keep = _report(("first", "GAP", "unfixed, gh-747"))
    keep.limit(True, "the first claim")
    keep.limit(True, "the second claim")
    keep.summary()
    drop = _report(("first", "GAP", "unfixed, gh-747"))
    drop.limit(True, "the first claim")
    drop.summary()
    assert _structural(keep.render()) != _structural(drop.render())


def test_a_changed_verdict_is_staleness():
    """A verdict is a judgement, so it is never measurement noise."""
    gap = _report(("first", "GAP", "unfixed, gh-747"))
    gap.summary()
    fixed = _report(("first", "FIXED", "repaired here"))
    fixed.summary()
    assert _structural(gap.render()) != _structural(fixed.render())


def test_protected_spans_keep_their_places():
    """Masking keeps every protected span where it stood, in line order.

    Held one form at a time, the spans came back grouped by form, so a
    STALE diff printed `§2.1` where the issue number had been. The
    comparison never noticed (both sides scrambled alike); the reader did.
    """
    line = "- see gh-750 and §2.1, then #12 (issues/13) and §3"
    assert _structural(line) == line


# ── a finding is cited by key and numbered at render (#2059) ──────────


def test_a_renumbered_finding_is_staleness():
    """A finding's number is structure, not a measurement (#2059).

    Masked as a number, `F3` and `F4` both read `F«n»`, so a report whose
    findings were renumbered compared as up to date.
    """
    assert _structural("- **F3 · FIXED** — x") != _structural(
        "- **F4 · FIXED** — x"
    )


def _cite(key: str) -> str:
    """What `Report.ref(key)` returns, for a body built before the report."""
    return REF.format(key)


def _three(*keys: str) -> Report:
    """A report citing `last` before it, then recording `keys` in order."""
    r = Report(write=False)
    r.md("# t")
    r.md()
    r.md(f"the inventory cites {r.ref('last')}")
    for k in keys:
        r.find(k, "FIXED", f"{k}, which cites {_cite('last')}")
    return r


def test_a_citation_resolves_to_the_number_find_assigned():
    text = _three("a", "b", "last").render()
    assert "the inventory cites F3" in text
    assert "- **F3 · FIXED** — last, which cites F3" in text
    assert "[[" not in text


def test_dropping_a_finding_renumbers_every_citation_with_it():
    """#2056's shape: a finding before the cited one is dropped.

    With typed numbers the inventory went on saying F3 about what was now
    F2. With keys it cannot: every citation follows its finding.
    """
    text = _three("a", "last").render()
    assert "the inventory cites F2" in text
    assert "- **F2 · FIXED** — last, which cites F2" in text


@pytest.mark.parametrize("where", ["prose", "finding", "limit"])
def test_a_typed_number_is_rejected(where):
    r = _report(("first", "FIXED", "see F1" if where == "finding" else "ok"))
    if where == "prose":
        r.md("as F1 records")
    if where == "limit":
        r.limit(True, "the bound F1 sets holds")
        r.summary()
    assert "F1 is typed into this report" in _problems(r)


def test_the_refusal_names_the_report_and_the_key_not_the_token():
    """The message is for the author, who wrote a key, never a token."""
    r = Report(write=False)
    r.find("first", "FIXED", "ok")
    r.md(f"see {r.ref('dropped')} and F1")
    r.executive("Widget", [])
    out = _problems(r)
    assert "the Widget report cites finding 'dropped'" in out
    assert "F1 is typed into the Widget report" in out
    assert "[[" not in out


def test_the_status_line_carries_its_scope():
    """A report that limits its verdict does so on the line that has it.

    The control is the same report with no scope, whose line is the verdict
    alone.
    """
    for scope in ("", "That covers the widget's limits only."):
        r = Report(write=False)
        r.limit(True, "the widget turns")
        r.executive("Widget", ["it turns"], scope=scope)
        status = next(x for x in r.head if x.startswith("- **Status.**"))
        verdict = "- **Status.** **CERTIFIED** — the single limit holds."
        assert status == (f"{verdict} {scope}" if scope else verdict)


def test_a_problem_names_a_finding_by_number_and_key():
    out = _problems(_report(("first", "Gap", "real defect, gh-1")))
    assert "F1 (`first`) has verdict 'Gap'" in out
    assert "[[" not in out


def test_dtype_names_are_not_typed_numbers():
    """`F32`/`F64` are dtypes; the lint and the report share one regex."""
    r = _report(("first", "FIXED", "CF32 in, F32 and F64 out"))
    assert _problems(r) == ""


@pytest.mark.parametrize(
    "key", ["F3", "Has Space", "1st", "", "camelCase", "a" * 33]
)
def test_a_key_is_a_short_snake_case_name(key):
    with pytest.raises(ValueError, match="not a snake_case name"):
        Report(write=False).find(key, "FIXED", "x")


def test_a_key_of_the_longest_length_is_accepted():
    Report(write=False).find("a" * 32, "FIXED", "x")


def test_a_key_is_recorded_once():
    r = Report(write=False)
    r.find("same", "FIXED", "x")
    with pytest.raises(ValueError, match="recorded twice"):
        r.find("same", "BY DESIGN", "y")


def test_number_is_for_text_render_never_sees():
    """A figure title is drawn into a PNG, so it takes the number itself.

    Before the finding exists there is no number to give, and guessing
    would be a typed number by another route.
    """
    r = Report(write=False)
    with pytest.raises(KeyError, match="not recorded yet"):
        r.number("later")
    r.find("later", "FIXED", "x")
    assert r.number("later") == "F1"


def test_the_report_and_the_lint_share_one_typed_number_regex():
    """Two declarations disagreed on F32/F64 once; there is one now."""
    from doppler.tests import _finding_keys, _validation_common

    assert _validation_common.TYPED_F is _finding_keys.TYPED_F


# ── a figure never draws a citation token ────────────────────────────


@pytest.mark.parametrize("where", ["title", "xlabel", "legend", "text"])
def test_a_figure_carrying_a_ref_token_is_refused(where, tmp_path):
    """A PNG never passes through render(), so the token would be drawn.

    Every artist the figure holds is read, not only its title: a token in
    a legend entry is drawn exactly as visibly.
    """
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    from doppler.tests._validation_common import figures_refuse_refs

    r = Report(write=False)
    r.find("key_here", "FIXED", "x")
    fig, ax = plt.subplots()
    label = f"slope ({r.ref('key_here')})"
    if where == "title":
        ax.set_title(label)
    elif where == "xlabel":
        ax.set_xlabel(label)
    elif where == "legend":
        ax.plot([0, 1], label=label)
        ax.legend()
    else:
        ax.text(0.5, 0.5, label)
    try:
        with (
            figures_refuse_refs(),
            pytest.raises(ValueError, match="key_here"),
        ):
            fig.savefig(tmp_path / "x.png")
        assert not (tmp_path / "x.png").exists()
    finally:
        plt.close(fig)


def test_a_figure_titled_with_number_saves(tmp_path):
    """The supported path: `number()` gives the text the PNG should show."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    from doppler.tests._validation_common import figures_refuse_refs

    r = Report(write=False)
    r.find("key_here", "FIXED", "x")
    fig, ax = plt.subplots()
    ax.set_title(f"slope ({r.number('key_here')})")
    try:
        with figures_refuse_refs():
            fig.savefig(tmp_path / "x.png")
    finally:
        plt.close(fig)
    assert (tmp_path / "x.png").exists()


# ── the script's last line says what build() did to results.md (#3799) ──


def _run_cli(build, here: Path, monkeypatch, capsys) -> tuple[int, str]:
    """Run `cli` as `python validate.py` (no --check) would, and its text."""
    monkeypatch.setattr("sys.argv", ["validate.py"])
    rc = cli(build, here)
    return rc, capsys.readouterr().out


def test_a_build_that_returns_before_emit_does_not_say_wrote(
    tmp_path: Path, monkeypatch, capsys
):
    """The matrix DFT's build() returns early on a red sweep-coverage limit,
    and the script still printed "wrote results.md" over a file it never
    touched. It now says it did not write, names the failing limit, and
    exits 1; the file stays absent."""

    def build(write: bool = True) -> Report:
        r = Report(write=write)
        r.limit(False, "the sweep covers today's geometries")
        return r  # before emit(), as the matrix DFT's does

    rc, out = _run_cli(build, tmp_path, monkeypatch, capsys)
    assert "wrote" not in out, out
    assert "did NOT write" in out, out
    assert "the sweep covers today's geometries" in out, out
    assert rc == 1
    assert not (tmp_path / "results.md").exists()


def test_an_early_return_with_every_limit_held_is_not_a_pass(
    tmp_path: Path, monkeypatch, capsys
):
    """No limit explains the refusal, so the exit status must: the
    committed report is not what this code renders."""

    def build(write: bool = True) -> Report:
        return Report(write=write)

    rc, out = _run_cli(build, tmp_path, monkeypatch, capsys)
    assert "did NOT write" in out and "another reason" in out, out
    assert rc == 1


def test_a_build_that_emits_says_wrote_then_unchanged(
    tmp_path: Path, monkeypatch, capsys
):
    """The control: a build that reaches emit() says "wrote" when the bytes
    change and "unchanged" when the render matches them, and exits 0."""

    def build(write: bool = True) -> Report:
        r = _report()
        r.write = write
        r.emit(tmp_path / "results.md")
        return r

    rc, out = _run_cli(build, tmp_path, monkeypatch, capsys)
    assert f"wrote {tmp_path / 'results.md'}" in out, out
    assert rc == 0
    rc, out = _run_cli(build, tmp_path, monkeypatch, capsys)
    assert "unchanged:" in out and "wrote" not in out, out
    assert rc == 0


def _emit_over(old: bytes, tmp_path: Path) -> tuple[str | None, bytes]:
    """Emit a report over a results.md holding `old`; what it said, and
    the file's bytes after."""
    path = tmp_path / "results.md"
    path.write_bytes(old)
    r = _report()
    r.write = True
    r.emit(path)
    return r.emitted, path.read_bytes()


def test_a_crlf_file_with_the_same_text_is_rewritten_with_lf(tmp_path):
    """A text compare reads CRLF as LF and called this "unchanged", and a
    text write on Windows then put CRLF back. The bytes differ, so it is
    "wrote", and what lands is the LF render."""
    lf = _report().render().encode("utf-8")
    assert b"\n" in lf and b"\r" not in lf
    said, after = _emit_over(lf.replace(b"\n", b"\r\n"), tmp_path)
    assert said == "wrote"
    assert after == lf


def test_a_file_that_is_not_utf8_is_replaced(tmp_path):
    """A results.md left in cp1252 (0x93 is a curly quote there and no
    UTF-8 start byte) is replaced, not a UnicodeDecodeError."""
    said, after = _emit_over(b"\x93old report\x94\n", tmp_path)
    assert said == "wrote"
    assert after == _report().render().encode("utf-8")
