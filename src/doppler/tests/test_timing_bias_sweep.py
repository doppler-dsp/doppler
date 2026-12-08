"""The edge sweep's docstring examples run.

``native/validation/lock_trials/timing_bias_sweep.py`` is a documented
command, not a gate: no make target runs the sweep. Its arithmetic
(``phase_of``, the symbol edge's sub-sample place) carries a doctest, and
this test is what runs it, loading the script by path as
``test_summarize_payload_ber.py`` loads its sibling.
"""

from __future__ import annotations

import doctest
import importlib.util
import sys

from doppler.tests._repo import repo_root

_SCRIPT = (
    repo_root()
    / "native"
    / "validation"
    / "lock_trials"
    / "timing_bias_sweep.py"
)


def test_docstring_examples_run() -> None:
    spec = importlib.util.spec_from_file_location("timing_bias_sweep", _SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["timing_bias_sweep"] = mod
    spec.loader.exec_module(mod)
    result = doctest.testmod(mod)
    assert result.attempted > 0
    assert result.failed == 0
