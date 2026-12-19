"""The CPU identity: one function, four sources, each branch proven.

``bench_levels.cpu_model`` is the one function the benchmark labels and the
record stamp both call, so the two agree on which machine a run was. It tries
the sources in order and returns the first that answers:

1. the ``model name`` line of /proc/cpuinfo;
2. lscpu's ``Model name``, with LC_ALL=C, when lscpu is on PATH;
3. the raw ``CPU implementer`` and ``CPU part`` identifiers;
4. ``"unknown"``.

Each case gives the function a fake cpuinfo file and, where lscpu matters, a
fake lscpu on PATH, so every branch is reached on any machine. The case that
matters most is the one where cpuinfo has no name and lscpu does: it is the
aarch64 case that returned "unknown" before the fix.
"""

from __future__ import annotations

import importlib.util
import os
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


def _load() -> ModuleType:
    """bench_levels as a module, so the test calls the real function."""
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


def _fake_lscpu(tmp_path: Path, model: str | None, exit_code: int = 0) -> Path:
    """A ``lscpu`` on a private bin directory, printing *model* as its
    Model name line. Returns the directory to put first on PATH."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir(exist_ok=True)
    body = "" if model is None else f"Model name:  {model}\n"
    script = bin_dir / "lscpu"
    script.write_text(
        f"#!/bin/sh\nprintf '%s' '{body}'\nexit {exit_code}\n",
        encoding="utf-8",
    )
    script.chmod(0o755)
    return bin_dir


def _path_with(*dirs: Path) -> str:
    """A PATH holding exactly these directories and nothing else, so the
    host's real lscpu cannot answer in place of the fake one."""
    return os.pathsep.join(str(d) for d in dirs)


def test_cpuinfo_model_name_wins(tmp_path: Path, monkeypatch) -> None:
    """Source 1: a model name in cpuinfo is the answer, even when lscpu would
    give another. The order is the point: the kernel's own name comes first."""
    bl = _load()
    lscpu_dir = _fake_lscpu(tmp_path, "Lscpu Disagrees")
    monkeypatch.setenv("PATH", _path_with(lscpu_dir))
    got = bl.cpu_model(_cpuinfo(tmp_path, X86_CPUINFO))
    assert got == "Fake Core 9000 @ 3.0GHz"


def test_lscpu_answers_when_cpuinfo_has_no_name(
    tmp_path: Path, monkeypatch
) -> None:
    """Source 2: the aarch64 case that was "unknown". cpuinfo has identifiers
    and no name, so lscpu's Model name is the answer."""
    bl = _load()
    lscpu_dir = _fake_lscpu(tmp_path, "Neoverse Fake 2")
    monkeypatch.setenv("PATH", _path_with(lscpu_dir))
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO))
    assert got == "Neoverse Fake 2"


def test_absent_lscpu_contributes_nothing(tmp_path: Path, monkeypatch) -> None:
    """No lscpu on PATH is not an error: the fall-through reaches source 3."""
    bl = _load()
    empty = tmp_path / "empty"
    empty.mkdir()
    monkeypatch.setenv("PATH", _path_with(empty))
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO))
    assert got == "implementer 0x41 part 0xd0c,0xd4f"


def test_failing_lscpu_contributes_nothing(
    tmp_path: Path, monkeypatch
) -> None:
    """An lscpu that exits non-zero names nothing, even if it printed one."""
    bl = _load()
    lscpu_dir = _fake_lscpu(tmp_path, "Should Not Appear", exit_code=1)
    monkeypatch.setenv("PATH", _path_with(lscpu_dir))
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO))
    assert got == "implementer 0x41 part 0xd0c,0xd4f"


def test_lscpu_dash_is_not_a_name(tmp_path: Path, monkeypatch) -> None:
    """lscpu prints ``-`` for a field it cannot read. That is nothing, not a
    model called ``-``."""
    bl = _load()
    lscpu_dir = _fake_lscpu(tmp_path, "-")
    monkeypatch.setenv("PATH", _path_with(lscpu_dir))
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO))
    assert got == "implementer 0x41 part 0xd0c,0xd4f"


def test_raw_identifiers_join_the_distinct_parts(
    tmp_path: Path, monkeypatch
) -> None:
    """Source 3: two parts across the processors (0xd0c, 0xd4f) are both
    reported, once each and sorted. No table decodes them to core names."""
    bl = _load()
    empty = tmp_path / "empty"
    empty.mkdir()
    monkeypatch.setenv("PATH", _path_with(empty))
    got = bl.cpu_model(_cpuinfo(tmp_path, ARM_CPUINFO))
    assert got == "implementer 0x41 part 0xd0c,0xd4f"


def test_nothing_answers_is_unknown(tmp_path: Path, monkeypatch) -> None:
    """Source 4: no name, no lscpu, no identifiers: the string says so."""
    bl = _load()
    empty = tmp_path / "empty"
    empty.mkdir()
    monkeypatch.setenv("PATH", _path_with(empty))
    got = bl.cpu_model(_cpuinfo(tmp_path, BARE_CPUINFO))
    assert got == "unknown"


def test_a_missing_cpuinfo_file_is_unknown(
    tmp_path: Path, monkeypatch
) -> None:
    """No /proc/cpuinfo at all (a non-Linux host) reads as no text, so the
    fall-through still runs and ends at "unknown" without an exception."""
    bl = _load()
    empty = tmp_path / "empty"
    empty.mkdir()
    monkeypatch.setenv("PATH", _path_with(empty))
    got = bl.cpu_model(tmp_path / "no-such-cpuinfo")
    assert got == "unknown"
