"""The double-draw rule in `scripts/check_tests_ssot.py`, over copies.

`double_draws()` fails a C statement that draws twice from one generator
stream: C leaves the order of a call's arguments, and of an operator's
operands, to the compiler, so one seed gives different values on different
compilers. Two shapes got past it (doppler#3838): the Field corpus called
its no-argument wrapper `rnd ()` three times as one `snprintf`'s
arguments, and the correlator bench, outside the rule's directories then,
drew `_rand_uniform (s) + _rand_uniform (s) * I` through a wrapper over a
generator of its own. The one seed gave the corpus 2606 accepted texts on
x86-64 and 2605 on aarch64.

Each case copies the two real files into a temporary root, puts one shape
back, and points the module there, because a rule that can only run
against the real tree cannot be sabotaged.
"""

from __future__ import annotations

import importlib.util
from pathlib import Path, PurePath, PureWindowsPath
from typing import TYPE_CHECKING, Any

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_tests_ssot.py"

CORPUS = "native/validation/wfm_field_explore.c"
BENCH = "native/benchmarks/correlator/bench_correlator_core.c"

#: The corpus's Gold draws put back as three arguments of one call.
THREE_IN_ONE = (
    """        const unsigned long long len    = 1u + rnd () % 2000u;
        const unsigned long long seed_a = 1u + rnd () % 1023u;
        const unsigned long long seed_b = 1u + rnd () % 1023u;
        snprintf (s, cap, "gold:%llu:10:934:%llu:567:%llu", len, seed_a,
                  seed_b);""",
    """        snprintf (s, cap, "gold:%llu:10:934:%llu:567:%llu",
                  1u + rnd () % 2000u, 1u + rnd () % 1023u,
                  1u + rnd () % 1023u);""",
)

#: The bench's complex sample put back as the operands of `+` and `*`.
PLUS_TIMES = (
    """  const float re = _rand_uniform (s);
  const float im = _rand_uniform (s);
  return re + im * I;""",
    """  return _rand_uniform (s) + _rand_uniform (s) * I;""",
)


def _load(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    # The gate imports its sibling `_gitbase`, as it does run as a script.
    monkeypatch.syspath_prepend(str(SCRIPT.parent))
    spec = importlib.util.spec_from_file_location("check_tests_ssot", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _seeded(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    path: str | None = None,
    edit: tuple[str, str] = ("", ""),
    kind: type[Path] = Path,
) -> list[str]:
    """double_draws() over the two real files, one exact edit applied.

    The root is not a git checkout, so `sources()` takes its every-file
    fallback and sees exactly what was written. `kind` is the Path class
    the gate walks the copy with.
    """
    root = kind(tmp_path / "repo")
    for rel in (CORPUS, BENCH):
        text = (REPO / rel).read_text(encoding="utf-8")
        if rel == path:
            old, new = edit
            assert text.count(old) == 1, old
            text = text.replace(old, new)
        dst = root / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_text(text, encoding="utf-8")
    mod = _load(monkeypatch)
    native = root / "native"
    monkeypatch.setattr(mod, "ROOT", root)
    monkeypatch.setattr(
        mod,
        "DRAW_DIRS",
        (native / "tests", native / "validation", native / "benchmarks"),
    )
    return list(mod.double_draws())


class _WindowsRelative(type(Path())):  # type: ignore[misc]
    """A real path whose relative form prints as it does on Windows."""

    def relative_to(self, *other: Any, **kw: Any) -> PurePath:
        """The relative path, separated by a backslash."""
        return PureWindowsPath(Path(self).relative_to(*other, **kw))


def _cp1252_default(monkeypatch: pytest.MonkeyPatch) -> None:
    """Decode a `read_text()` that names no encoding as Windows does."""
    real = Path.read_text

    def read_text(
        self: Path, encoding: str | None = None, *args: Any, **kw: Any
    ) -> str:
        return real(self, encoding or "cp1252", *args, **kw)

    monkeypatch.setattr(Path, "read_text", read_text)


def test_the_tree_is_clean(monkeypatch: pytest.MonkeyPatch) -> None:
    """No statement in the real tree draws twice from one stream, or takes a
    sign for a flag."""
    assert _load(monkeypatch).double_draws() == []
    assert _load(monkeypatch).bits_as_flags() == []


def test_the_copies_are_clean(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """The unedited copies pass, so a red sabotage is the edit's doing."""
    assert _seeded(tmp_path, monkeypatch) == []


@pytest.mark.parametrize(
    ("path", "edit", "stream"),
    [
        (CORPUS, THREE_IN_ONE, "'rnd ()'"),
        (BENCH, PLUS_TIMES, "'s'"),
    ],
    ids=["nullary-wrapper-arguments", "private-generator-plus-times"],
)
def test_sabotage_is_red(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    path: str,
    edit: tuple[str, str],
    stream: str,
) -> None:
    """Each shape #3838 was found in is one finding, naming its stream."""
    bad = _seeded(tmp_path, monkeypatch, path, edit)
    assert len(bad) == 1, bad
    assert bad[0].startswith(f"{path}:"), bad
    assert f"draws twice from {stream}" in bad[0], bad


@pytest.mark.parametrize(
    "use",
    [
        "bits[i] = (uint8_t)dp_bit (&st);",
        "bits[i] = (unsigned char) dp_bit (&st);",
        "d = nda_window (c, dp_bit (&st) ? 1.0 : -1.0);",
        "d = sig == 2 ? -d\n      : dp_bit (&st) ? 1.0 : -1.0;",
        "up = !dp_bit (&st);",
    ],
)
def test_a_sign_taken_for_a_flag_is_red(
    use: str, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """The shapes of doppler#4311, where the data was the same every time."""
    mod = _load(monkeypatch)
    monkeypatch.setattr(mod, "ROOT", tmp_path)
    monkeypatch.setattr(mod, "DRAW_DIRS", (tmp_path,))
    good = "bits[i] = dp_bit (&st) < 0;\nx = dp_bit (&st) > 0 ? 1 : 0;\n"
    (tmp_path / "t.c").write_text(good, encoding="utf-8")
    assert mod.bits_as_flags() == []
    (tmp_path / "t.c").write_text(good + use, encoding="utf-8")
    bad = mod.bits_as_flags()
    assert len(bad) == 1, bad
    assert "t.c:3: " in bad[0] or "t.c:4: " in bad[0], bad


def test_a_byte_cp1252_lacks_is_read(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A source is read as UTF-8 whatever the platform's default codec is.

    U+2550, the double rule in the tree's own section comments, ends in
    byte 0x90, which cp1252 leaves undefined.
    """
    old = PLUS_TIMES[0]
    _cp1252_default(monkeypatch)
    edit = (old, f"  /* \u2550\u2550 */\n{old}")
    assert _seeded(tmp_path, monkeypatch, BENCH, edit) == []


def test_the_path_is_posix_on_windows(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A finding names its file with `/` where the separator is not."""
    bad = _seeded(
        tmp_path, monkeypatch, CORPUS, THREE_IN_ONE, kind=_WindowsRelative
    )
    assert len(bad) == 1, bad
    assert bad[0].startswith(f"{CORPUS}:"), bad
