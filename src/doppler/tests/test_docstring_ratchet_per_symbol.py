"""The per-symbol half of the docstring ratchet, driven over seeded flags.

`scripts/check_docstring_coverage.py` used to ratchet only a per-module count
of incomplete surfaces. That container cannot represent the failure it is meant
to catch: the interesting event is a **pair that cancels**.

Measured 2026-08-28 adopting just-makeit 0.70.0. `doppler.track`'s incomplete
count read 1 -> 1 while `BpskReceiver` gained a description and
`MpskReceiverR` lost one, so the module was silent over a real loss;
`doppler.wfm` tripped in the same run only because nothing there happened to
improve at the same time. The regression was found by a hand-written
before/after diff, which is not a gate.

The cancelling pair is the case that needs proof, so it is the first test here.
A gate proven only against the tree it ships with is a gate nobody has watched
fail.
"""

from __future__ import annotations

import importlib.util

from doppler.tests._repo import repo_root

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_docstring_coverage.py"
BASELINE = REPO / "docs" / ".docstring-coverage-baseline"


def _gate():
    """Import the gate as a module — the real code path `--check` runs."""
    spec = importlib.util.spec_from_file_location("_dcov", SCRIPT)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def test_cancelling_pair_is_caught() -> None:
    """The 0.70.0 shape: one symbol loses, another gains, count unchanged.

    This is the whole reason the per-symbol rule exists. Both maps have
    exactly one covered symbol, so any count-based rule sees no change.
    """
    gate = _gate()
    base = {"m.Lost": "s", "m.Gained": ""}
    now = {"m.Lost": "", "m.Gained": "s"}

    assert sum(bool(v) for v in base.values()) == sum(
        bool(v) for v in now.values()
    ), "the fixture must be count-neutral, or it proves nothing"

    losses = gate.symbol_losses(base, now, have_runtime=False)
    assert len(losses) == 1
    assert "m.Lost" in losses[0]
    assert "LOST" in losses[0]
    assert "m.Gained" not in " ".join(losses)


def test_gaining_a_face_is_not_a_loss() -> None:
    gate = _gate()
    assert gate.symbol_losses({"m.A": ""}, {"m.A": "s"}, False) == []
    assert gate.symbol_losses({"m.A": "s"}, {"m.A": "sr"}, True) == []


def test_removed_symbol_is_not_a_loss() -> None:
    """A rename or deletion is the module count's business, not this rule.

    Absence is unambiguous because `face_flags` emits every symbol it scored,
    including ones covered on no face — so a symbol that merely lost its
    docstring is still present with an empty flag string, and is caught above.
    """
    gate = _gate()
    assert gate.symbol_losses({"m.Gone": "sr"}, {}, True) == []


def test_runtime_loss_is_ignored_when_not_built() -> None:
    """Unscored is not failed — a missing build must not fail the runtime face.

    Without this, running the gate in a tree with no compiled extension would
    report every runtime-covered symbol as regressed.
    """
    gate = _gate()
    base, now = {"m.A": "sr"}, {"m.A": "s"}
    assert gate.symbol_losses(base, now, have_runtime=False) == []
    caught = gate.symbol_losses(base, now, have_runtime=True)
    assert len(caught) == 1 and "runtime" in caught[0]


def test_runtime_unseen_symbol_is_unscored_not_lost() -> None:
    """The per-SYMBOL half of "unscored is not failed".

    The whole-tree case above is not enough, and shipping only it is how this
    reached CI. `import doppler` succeeds from the pure-Python package alone,
    so a tree whose extension modules are absent still sets
    `have_runtime=True` — and every symbol of a module that failed to import
    was then read as having LOST its runtime description, starting at
    `doppler.accumulator`. `incomplete_counts` always had the rule
    (`not s.runtime_seen` -> skip); the per-symbol path did not mirror it.

    An absent "r" cannot carry this, because it already means "seen and not
    covered" — the real regression. Hence the third state.
    """
    gate = _gate()
    base = {"m.A": "sr"}

    # Seen, and genuinely lost: still a failure.
    assert len(gate.symbol_losses(base, {"m.A": "s"}, True)) == 1
    # Never exposed by this build: unscored, so silent.
    assert gate.symbol_losses(base, {"m.A": "s" + gate.UNSEEN}, True) == []
    # The stub face is still judged while the runtime face is unscored.
    stub = gate.symbol_losses(base, {"m.A": gate.UNSEEN}, True)
    assert len(stub) == 1 and "stub" in stub[0]


def test_face_flags_marks_an_unimported_module_unseen() -> None:
    """`face_flags` must EMIT the third state, not just tolerate it.

    Proven over a `Sym` in the state `attach_runtime_face` leaves behind when
    `importlib.import_module` raises: `runtime_seen` False on a built tree.
    """
    gate = _gate()
    s = gate.Sym("m.A", "method", [], False, False, "x")
    s.runtime_seen = False
    flags = gate.face_flags({"m": [s]}, True, set())
    assert gate.UNSEEN in flags["m.A"], "unseen was encoded as a mere absence"

    # Seen with a real docstring scores "r" — the flag is not always UNSEEN.
    s.runtime_seen, s.runtime_doc = True, s.stub_doc
    seen = gate.face_flags({"m": [s]}, True, set())["m.A"]
    assert gate.UNSEEN not in seen


def test_baseline_never_records_the_unseen_marker(tmp_path) -> None:
    """The baseline records COVERED faces; UNSEEN is not one of them.

    A refresh run on a partially-built tree must not write "?" into the file
    and have a later read treat it as a face. The real guard against that is
    the constraint that the baseline is only ever regenerated from a BUILT
    tree, but the writer should not depend on it holding.
    """
    gate = _gate()
    gate.BASELINE_FILE = str(tmp_path / "baseline")
    rows = {"m": {"stub_incomplete": 0, "runtime_incomplete": 0}}
    flags = {"m.A": "s" + gate.UNSEEN, "m.B": gate.UNSEEN}
    gate.write_baseline(rows, True, 0, flags)

    text = (tmp_path / "baseline").read_text(encoding="utf-8")
    assert gate.UNSEEN not in text.split("[symbols]", 1)[1]
    _, got = gate.read_baseline()
    assert got == {"m.A": "s"}, "an unseen face leaked into the baseline"


def test_stub_loss_is_caught_even_while_runtime_holds() -> None:
    gate = _gate()
    losses = gate.symbol_losses({"m.A": "sr"}, {"m.A": "r"}, True)
    assert len(losses) == 1 and "stub" in losses[0]


def test_baseline_round_trips_flags(tmp_path) -> None:
    """write_baseline -> read_baseline preserves the per-symbol flags.

    A writer and reader that disagree would leave the rule quietly inert,
    which is the failure mode the committed-baseline test below guards.
    """
    gate = _gate()
    gate.BASELINE_FILE = str(tmp_path / "baseline")
    rows = {
        "m": {
            "stub_incomplete": 3,
            "runtime_incomplete": 4,
        }
    }
    flags = {"m.A": "sr", "m.B": "s", "m.C": ""}
    gate.write_baseline(rows, True, 0, flags)

    mods, got = gate.read_baseline()
    assert mods["m"] == {"stub": 3, "runtime": 4}
    # Only covered symbols are written; the uncovered one has nothing to lose.
    assert got == {"m.A": "sr", "m.B": "s"}


def test_face_flags_emits_every_symbol_including_uncovered() -> None:
    """The invariant that makes "absent means removed" safe to act on.

    `symbol_losses` skips a symbol missing from the current map, reading it as
    renamed or deleted. That is only sound because `face_flags` emits EVERY
    symbol it scored, so one that merely lost its last docstring is still
    present carrying an empty flag string. Were `face_flags` to omit the
    uncovered — the obvious way to write it, since only covered symbols reach
    the baseline file — a symbol losing both faces would vanish and be read as
    removed, silently swallowing exactly the regression this gate exists for.

    Scored on the stub face alone so this runs in an unbuilt tree.
    """
    gate = _gate()
    mods = gate.parse_stub_face()
    ignore = gate.load_ignore()
    flags = gate.face_flags(mods, False, ignore)

    scored = {s.qual for syms in mods.values() for s in syms} - ignore
    assert flags.keys() == scored, "face_flags dropped symbols it scored"
    assert any(v == "" for v in flags.values()), (
        "no uncovered symbol present — the invariant is untested by this tree"
    )


def test_committed_baseline_actually_arms_the_rule() -> None:
    """The shipped baseline must carry a `[symbols]` section.

    Without one the per-symbol rule compares against nothing and reports no
    findings because it never looks. `--check` refuses outright in that state;
    this asserts the refusal is not what CI is quietly living with.
    """
    text = BASELINE.read_text(encoding="utf-8")
    assert "[symbols]" in text, "baseline lost its [symbols] section"

    body = text.split("[symbols]", 1)[1]
    entries = [
        ln
        for ln in body.splitlines()
        if ln.strip() and not ln.lstrip().startswith("#")
    ]
    assert len(entries) > 1000, f"only {len(entries)} symbols recorded"
    # The two classes jm 0.70.0 regressed must be represented, or this gate
    # would not have caught the event it was built for.
    assert any(ln.startswith("doppler.track.MpskReceiverR ") for ln in entries)
    assert any(ln.startswith("doppler.wfm.FrameDesc ") for ln in entries)


# ── a class's authored Examples (#3162) ─────────────────────────────────────

_SCAFFOLD = (
    "A thing.\n\nExamples\n--------\nCreate with defaults:\n\n"
    ">>> from doppler.m import X\n>>> obj = X()\n"
)
_AUTHORED = (
    "A thing.\n\nExamples\n--------\n>>> from doppler.m import X\n"
    ">>> X(bn=0.01).kp\n0.0236\n"
)


def _class(gate, doc: str):
    return gate.Sym("m.X", "class", [], False, False, doc)


def test_the_scaffold_example_is_not_authored() -> None:
    gate = _gate()
    assert not gate.authored_example(_SCAFFOLD)
    assert not gate.authored_example(None)
    assert not gate.authored_example("A thing.\n")
    assert gate.authored_example(_AUTHORED)


def test_an_authored_class_example_is_flagged_and_the_scaffold_is_not() -> (
    None
):
    gate = _gate()
    got = gate.face_flags({"m": [_class(gate, _AUTHORED)]}, False, set())
    assert gate.AUTHORED in got["m.X"]
    got = gate.face_flags({"m": [_class(gate, _SCAFFOLD)]}, False, set())
    assert gate.AUTHORED not in got["m.X"]


def test_a_class_losing_its_authored_example_is_a_loss() -> None:
    """The 4f676d1d4 shape: covered before, covered after, example gone.

    The scaffold is a valid `>>>` doctest, so the class stays covered on the
    stub face and only the authored flag moves.
    """
    gate = _gate()
    before = gate.face_flags({"m": [_class(gate, _AUTHORED)]}, False, set())
    after = gate.face_flags({"m": [_class(gate, _SCAFFOLD)]}, False, set())
    assert before["m.X"].replace(gate.AUTHORED, "") == after["m.X"], (
        "the stub face must be unchanged, or this is not the shape"
    )
    (loss,) = gate.symbol_losses(before, after, have_runtime=False)
    assert "m.X" in loss and "authored Examples LOST" in loss


def test_gaining_an_authored_example_is_not_a_loss() -> None:
    gate = _gate()
    base = gate.face_flags({"m": [_class(gate, _SCAFFOLD)]}, False, set())
    now = gate.face_flags({"m": [_class(gate, _AUTHORED)]}, False, set())
    assert gate.symbol_losses(base, now, have_runtime=False) == []


def test_methods_are_never_flagged_authored() -> None:
    gate = _gate()
    m = gate.Sym("m.X.step", "method", ["x"], True, False, _AUTHORED)
    assert (
        gate.AUTHORED
        not in gate.face_flags({"m": [m]}, False, set())["m.X.step"]
    )


def test_a_yields_section_documents_what_an_iterator_gives() -> None:
    """numpydoc: what a loop is handed is ``Yields``, not ``Returns``.

    Without either section the docstring is still incomplete, on the strict
    bar and on the one for generated glue.
    """
    gate = _gate()
    text = (
        "Hand out chunks.\n\n{}\n------\nndarray\n    A chunk.\n\n>>> 1\n1\n"
    )

    for section, documented in (
        ("Returns", True),
        ("Yields", True),
        ("Notes", False),
    ):
        doc = text.format(section)
        full = gate.classify(doc, [], True, False) == gate.FULL
        assert full is documented, section
        assert gate.covered(doc, [], True, False, True) is documented, section
