"""The chunk gate in ``scripts/check_tests_ssot.py``, proven by sabotage.

The gate decides which streaming objects are held to the harness in
``native/tests/dp_chunk_inv.h``. Its rule has three parts that each need a
case that breaks it:

- a test credits an object only by calling a harness (either one) AND wiring
  the object into a positive ``dp_ci_spec_t``, never by merely naming it;
- a wiring that sits only in a negative control (a spec that sets ``.quiet``)
  earns nothing, so a streaming object cannot be credited by proving it fails;
- ``dp_call_independence`` is accepted exactly where ``dp_chunk_invariance``
  is, and no other call is.

Each test seeds a small tree in ``tmp_path`` and points the gate's module
globals at it, so the discovery, the serializable scan, the streaming scan and
the wiring rule all run unchanged. A clean case must be green and each planted
violation red: a gate that stays green under a planted violation checks
nothing, so the planted cases are the claim.
"""

from __future__ import annotations

import importlib.util
import pathlib
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

REPO = repo_root(__file__)
GATE_PATH = REPO / "scripts" / "check_tests_ssot.py"

#: A streaming, serializable object: a header declaring state, set_state and an
#: execute that is called repeatedly on consecutive input.
OBJ_HEADER = """\
#ifndef FO_CORE_H
#define FO_CORE_H
typedef struct fo_state_t fo_state_t;
size_t fo_state_bytes (const fo_state_t *s);
void   fo_get_state (const fo_state_t *s, void *blob);
int    fo_set_state (fo_state_t *s, const void *blob);
size_t fo_execute (fo_state_t *s, const float *in, size_t n, float *out,
                   size_t cap);
#endif
"""

#: The C shape of a positive wiring: a spec whose create and process are the
#: object's own functions, and that does not set `.quiet`.
POSITIVE = """\
dp_ci_spec_t fo_spec = { .name = "fo", .create = fo_make,
                         .destroy = fo_free, .process = fo_run,
                         .in_size = 4, .out_size = 4, .out_cap = 64,
                         .state_bytes = fo_state_bytes,
                         .get_state = fo_get_state,
                         .set_state = fo_set_state };
DP_CHECK (dp_call_independence (&fo_spec, x, sizes, 3) == 0);
"""

#: The same wiring, but as a negative control: the harness is run to see it
#: fail, so it must not count as proof that fo is independent.
NEGATIVE = """\
dp_ci_spec_t fo_spec = { .name = "fo (negative control)",
                         .create = fo_make, .destroy = fo_free,
                         .process = fo_run, .in_size = 4, .out_size = 4,
                         .out_cap = 64, .state_bytes = fo_state_bytes,
                         .get_state = fo_get_state,
                         .set_state = fo_set_state, .quiet = 1 };
DP_CHECK (dp_call_independence (&fo_spec, x, sizes, 3) > 0);
"""

#: The object's own functions, which the wiring names.
FUNCTIONS = """\
static void *fo_make (void *a) { (void)a; return 0; }
static void  fo_free (void *o) { (void)o; }
static size_t fo_run (void *o, const void *in, size_t n, void *out,
                      size_t cap) { return fo_execute (o, in, n, out, cap); }
"""

#: A test that calls the harness and wires nothing: it names no object.
CALL_ONLY = """\
DP_CHECK (dp_call_independence (&spec, x, sizes, 3) == 0);
"""


def _load_gate() -> ModuleType:
    """Import the gate as a module, without running its ``__main__``."""
    # The gate imports its sibling helpers by bare name, as a script would.
    scripts = str(GATE_PATH.parent)
    if scripts not in sys.path:
        sys.path.insert(0, scripts)
    spec = importlib.util.spec_from_file_location(
        "check_tests_ssot", GATE_PATH
    )
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules.setdefault("check_tests_ssot", mod)
    spec.loader.exec_module(mod)
    return mod


GATE = _load_gate()


def _plant(
    root: pathlib.Path, test_src: str, header: str = OBJ_HEADER
) -> pathlib.Path:
    """Write a one-object tree: the header, the functions, and one test."""
    inc = root / "native" / "inc" / "doppler" / "fo"
    tests = root / "native" / "tests" / "fo"
    inc.mkdir(parents=True)
    tests.mkdir(parents=True)
    (inc / "fo_core.h").write_text(header, encoding="utf-8")
    (tests / "test_fo_core.c").write_text(
        '#include "dp_chunk_inv.h"\n' + FUNCTIONS + test_src,
        encoding="utf-8",
    )
    return root


@pytest.fixture
def point_gate_at(monkeypatch: pytest.MonkeyPatch, tmp_path: pathlib.Path):
    """Aim the gate's globals at ``tmp_path`` and return a runner.

    Every discovered file is treated as tracked, since the tree is planted and
    not a git checkout; the ratchet is an empty file so nothing is held.
    """

    def run(root: pathlib.Path) -> tuple[set[str], list[str]]:
        tests = root / "native" / "tests"
        inc = root / "native" / "inc"
        ratchet = root / "scripts" / ".chunk-invariance-ratchet"
        ratchet.parent.mkdir(parents=True, exist_ok=True)
        ratchet.write_text("", encoding="utf-8")
        monkeypatch.setattr(GATE, "TESTS", tests)
        monkeypatch.setattr(GATE, "INC", inc)
        monkeypatch.setattr(GATE, "CHUNK_RATCHET", ratchet)
        monkeypatch.setattr(GATE, "ROOT", root)
        monkeypatch.setattr(
            GATE,
            "_tracked",
            lambda *dirs: {
                p
                for d in dirs
                for p in pathlib.Path(d).rglob("*")
                if p.is_file()
            },
        )
        return GATE.chunk_tested(), GATE.chunk_invariance()

    return run


def test_positive_call_independence_wiring_is_credited(
    point_gate_at, tmp_path
) -> None:
    """A streaming object wired into a positive dp_call_independence spec is
    credited, so the gate accepts it."""
    root = _plant(tmp_path / "ok", POSITIVE)
    covered, bad = point_gate_at(root)
    assert "fo" in covered
    assert bad == []


def test_negative_control_wiring_earns_no_credit(
    point_gate_at, tmp_path
) -> None:
    """The same wiring in a spec that sets .quiet proves the harness fails, not
    that the object passes, so the object stays unclaimed and the gate red."""
    root = _plant(tmp_path / "quiet", NEGATIVE)
    covered, bad = point_gate_at(root)
    assert "fo" not in covered
    assert any(b.startswith("fo:") for b in bad)


def test_a_call_with_no_wiring_is_not_credited(
    point_gate_at, tmp_path
) -> None:
    """Calling dp_call_independence names no object, so it credits nothing."""
    root = _plant(tmp_path / "calls", CALL_ONLY)
    covered, bad = point_gate_at(root)
    assert "fo" not in covered
    assert any(b.startswith("fo:") for b in bad)


def test_an_object_wired_into_neither_harness_stays_red(
    point_gate_at, tmp_path
) -> None:
    """A streaming object with no test at all is named, not passed over."""
    root = tmp_path / "none"
    _plant(root, "/* no harness */\n")
    covered, bad = point_gate_at(root)
    assert "fo" not in covered
    assert any(b.startswith("fo:") for b in bad)


def test_the_old_partition_harness_still_credits(
    point_gate_at, tmp_path
) -> None:
    """The partition harness keeps its credit: the change adds a harness, and
    takes nothing from the one that was already accepted."""
    partition = """\
dp_ci_spec_t fo_spec = { .name = "fo", .create = fo_make,
                         .destroy = fo_free, .process = fo_run,
                         .in_size = 4, .out_size = 4, .out_cap = 64 };
DP_CHECK (dp_chunk_invariance (&fo_spec, x, 64) == 0);
"""
    root = _plant(tmp_path / "partition", partition)
    covered, bad = point_gate_at(root)
    assert "fo" in covered
    assert bad == []
