"""The CPU identity: one function, four sources, each branch proven.

``bench_levels.cpu_model`` is the one function the benchmark labels and the
record stamp both call, so the two agree on which machine a run was. It tries
the sources in order and returns the first that answers:

1. the ``model name`` line of the cpuinfo text;
2. lscpu's ``Model name``, with LC_ALL=C, but only when the cpuinfo is the
   host's own /proc/cpuinfo: lscpu describes the host, so it must not answer
   for a caller's other file;
3. the raw ``CPU implementer`` and ``CPU part`` identifiers;
4. ``"unknown"``.

The sources are injected, not found on PATH: lscpu is a callable and the
process runner is a parameter. A fake executable on PATH cannot run on
Windows, and an injected source runs the same everywhere.
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "bench_levels.py"

#: cpuinfo with a model name, as x86 kernels report it.
X86_CPUINFO = """\
processor\t: 0
vendor_id\t: GenuineIntel
model name\t: Fake Core 9000 @ 3.0GHz
"""

#: cpuinfo as an aarch64 kernel reports it: no name, two identifiers.
ARM_CPUINFO = """\
processor\t: 0
CPU implementer\t: 0x41
CPU part\t: 0xd0c
processor\t: 1
CPU implementer\t: 0x41
CPU part\t: 0xd0c
processor\t: 2
CPU implementer\t: 0x41
CPU part\t: 0xd4f
"""

#: cpuinfo with neither a name nor identifiers.
BARE_CPUINFO = "processor\t: 0\nflags\t: fpu\n"

RAW = "implementer 0x41 part 0xd0c,0xd4f"


def _load() -> ModuleType:
    """bench_levels as a module, so the test calls the real functions."""
    if str(REPO / "scripts") not in sys.path:
        sys.path.insert(0, str(REPO / "scripts"))
    spec = importlib.util.spec_from_file_location("bench_levels", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_levels"] = mod
    spec.loader.exec_module(mod)
    return mod


def _cpuinfo(tmp_path: Path, text: str) -> Path:
    path = tmp_path / "cpuinfo"
    path.write_text(text, encoding="utf-8")
    return path


def _runner(stdout: str = "", returncode: int = 0):
    """A process runner standing in for lscpu: it answers with *stdout*."""

    def run(args, **_kwargs):
        return subprocess.CompletedProcess(
            args, returncode, stdout=stdout, stderr=""
        )

    return run


def _absent_runner(*_args, **_kwargs):
    """A runner for an lscpu that is not installed: the spawn fails."""
    raise FileNotFoundError("lscpu")


def _must_not_run(*_args, **_kwargs):
    """A lscpu stand-in that fails the test if it is ever consulted."""
    raise AssertionError("the host's lscpu must not answer here")


def test_cpuinfo_model_name_wins() -> None:
    """Source 1: a model name in cpuinfo is the answer, and lscpu is never
    consulted, even on the host. The kernel's own name comes first."""
    bl = _load()
    got = bl._identity(X86_CPUINFO, host=True, lscpu=_must_not_run)
    assert got == "Fake Core 9000 @ 3.0GHz"


def test_lscpu_answers_when_cpuinfo_has_no_name() -> None:
    """Source 2: the aarch64 case that was "unknown". On the host, with
    identifiers and no name, lscpu's Model name is the answer."""
    bl = _load()
    got = bl._identity(
        ARM_CPUINFO,
        host=True,
        lscpu=lambda: bl._lscpu_model(
            runner=_runner("Model name: Neo Fake\n")
        ),
    )
    assert got == "Neo Fake"


def test_lscpu_is_not_consulted_for_another_cpuinfo_file(
    tmp_path: Path,
) -> None:
    """Item 3b: a caller's cpuinfo file describes a CPU that may not be this
    one, so the host's lscpu must not run and must not override it. The raw
    identifiers from the file are the answer."""
    bl = _load()
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO), lscpu=_must_not_run)
    assert got == RAW


def test_a_missing_cpuinfo_file_never_asks_the_host(tmp_path: Path) -> None:
    """A path that is not /proc/cpuinfo reads as no text and never reaches
    the host's lscpu: it ends at "unknown"."""
    bl = _load()
    got = bl.cpu_model(tmp_path / "no-such-cpuinfo", lscpu=_must_not_run)
    assert got == "unknown"


def test_the_default_path_is_the_host(tmp_path: Path) -> None:
    """Only the host's own /proc/cpuinfo lets lscpu answer. The default is
    that path, and any other path is not the host."""
    bl = _load()
    assert bl._describes_host("/proc/cpuinfo") is True
    assert bl._describes_host(_cpuinfo(tmp_path, ARM_CPUINFO)) is False


def test_absent_lscpu_contributes_nothing() -> None:
    """No lscpu installed is not an error: the fall-through reaches source
    3."""
    bl = _load()
    got = bl._identity(
        ARM_CPUINFO,
        host=True,
        lscpu=lambda: bl._lscpu_model(runner=_absent_runner),
    )
    assert got == RAW


def test_failing_lscpu_contributes_nothing() -> None:
    """An lscpu that exits non-zero names nothing, even if it printed one."""
    bl = _load()
    assert (
        bl._lscpu_model(runner=_runner("Model name: Should Not Appear\n", 1))
        is None
    )


def test_lscpu_dash_is_not_a_name() -> None:
    """lscpu prints ``-`` for a field it cannot read. That is nothing, not a
    model called ``-``."""
    bl = _load()
    assert bl._lscpu_model(runner=_runner("Model name: -\n")) is None


def test_raw_identifiers_join_the_distinct_parts() -> None:
    """Source 3: two parts across the processors (0xd0c, 0xd4f) are both
    reported, once each and sorted. No table decodes them to core names."""
    bl = _load()
    assert bl._identity(ARM_CPUINFO, host=False) == RAW


def test_nothing_answers_is_unknown() -> None:
    """Source 4: no name, no lscpu, no identifiers: the string says so."""
    bl = _load()
    assert (
        bl._identity(BARE_CPUINFO, host=True, lscpu=lambda: None) == "unknown"
    )
