"""The stimulus-sources gate's C noise-level and lag markers, seeded.

`scripts/check_stimulus_sources.py` refuses a private stimulus convention.
Its `level` marker gained a C spelling from doppler#689: `dp_cgauss` is
already unit power (``E|z|^2 = 1``, 0.5 per component), and nine DSSS noise
sites scaled it by a further ``/ sqrt (2.0)`` per component, so each capture
carried 3.01 dB less noise than its C/N0 label said.

Each case seeds a fake tree and points ``--root`` at it, because a gate that
can only run against the real tree cannot be sabotaged. The cases past the
defect itself guard against an eager gate: a draw scaled by a literal states
its own level, ``M_SQRT1_2`` mixing two values with no draw is arithmetic,
and the library under ``native/src`` is the sanctioned home. The allowlist
cases pin that the ratchet counts SITES, not distinct line texts: three
identical draws in one file are three entries, and a fourth goes red.

The `lag` marker (doppler#4051) refuses a loop that tries a range of lags and
keeps the best: its cases are the loops the tree held, in both languages, and
the look-alikes that choose no lag.

The `frame` marker (doppler#4224) refuses a frame found or cut out by hand
where a user copies code from.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_stimulus_sources.py"
ALLOW = "scripts/.stimulus-sources-allow"
TEST = "native/tests/a/test_a_core.c"

#: The defect as found in native/tests/dp_dsss_test.h.
DRAW = "x[i] = (float _Complex) (sigma / sqrt (2.0)) * dp_cgauss (&st);"
#: Its allowlist key: marker, path, the STATEMENT (no `;`) with whitespace
#: normalised.
KEY = f"level::{TEST}::{DRAW.rstrip(';')}"


def _run(tmp_path: Path, body: str, rel: str = TEST, allow: str = ""):
    """Seed one file at ``rel`` (and an allowlist), run the gate over it."""
    p = tmp_path / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(body, encoding="utf-8")
    if allow:
        a = tmp_path / ALLOW
        a.parent.mkdir(parents=True, exist_ok=True)
        a.write_text(allow, encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(tmp_path)],
        capture_output=True,
        text=True,
    )


def _fn(*lines: str) -> str:
    """Wrap statements in a C function body, GNU-indented as the tree is."""
    return "static void\nf (void)\n{\n" + "".join(f"  {s}\n" for s in lines)


def test_a_clean_tree_passes(tmp_path: Path) -> None:
    r = _run(tmp_path, _fn("double a = 1.0;"))
    assert r.returncode == 0, r.stdout + r.stderr
    assert "level 0" in r.stdout


def test_the_689_draw_fails_and_names_the_call_instead(tmp_path: Path):
    """The site as found, refused with the primitive to call instead."""
    r = _run(tmp_path, _fn(DRAW))
    assert r.returncode == 1, r.stdout
    assert f"[level] {TEST}:4" in r.stdout
    assert "dp_awgn_amplitude_for_snr" in r.stdout
    assert "snr/snr_mode" in r.stdout
    assert "doppler#689" in r.stdout


def test_every_spelling_of_the_second_sqrt2_fails(tmp_path: Path) -> None:
    """Every spelling of 1/sqrt(2), in any order, is one defect.

    The adversary review of #3086 found each of these passing the first,
    line-wise cut of the gate: float spellings, ``M_SQRT2`` as a divisor, a
    cast between the factor and the draw, the draw written first, the
    factor trailing, sqrt(1/2) as a factor, and the constant written out.
    """
    for line in (
        "x[i] += (float complex) (sd / sqrt (2)) * dp_cgauss (&nst);",
        "y = sigma/sqrt(2.0)*dp_cgauss(&st);",
        "y = (float _Complex) (M_SQRT1_2 * sigma) * dp_cgauss (&st);",
        "y = (sigma / sqrtf (2.0f)) * dp_cgauss (&st);",
        "y = (sigma / sqrt (2.0f)) * dp_cgauss (&st);",
        "y = (sigma / M_SQRT2) * dp_cgauss (&st);",
        "y = (sigma / (float) sqrt (2)) * dp_cgauss (&st);",
        "y = (sigma / sqrt (2.0)) * (double _Complex) dp_cgauss (&st);",
        "y = dp_cgauss (&st) * sigma / sqrt (2.0);",
        "y = sigma * dp_cgauss (&st) / sqrt (2.0);",
        "y = sigma * sqrt (0.5) * dp_cgauss (&st);",
        "y = 0.70710678 * sigma * dp_cgauss (&st);",
        "y = sigma / 1.41421356 * dp_cgauss (&st);",
        # The re-review's spellings: doubled and multi-word casts, a cast
        # inside the sqrt, long-double and short constants, M_SQRT2 / 2.
        "y = (sigma / ((double)) sqrt (2)) * dp_cgauss (&st);",
        "y = (sigma / (long double) sqrtl (2.0L)) * dp_cgauss (&st);",
        "y = (sigma / sqrt ((double) 2)) * dp_cgauss (&st);",
        "y = sigma / 1.4142 * dp_cgauss (&st);",
        "y = 0.707f * sigma * dp_cgauss (&st);",
        "y = M_SQRT2 / 2.0 * sigma * dp_cgauss (&st);",
        "y = dp_cgauss (&st) * sigma * M_SQRT1_2;",
        # A unary sign or an exponent's sign is not a sum: the confirm
        # review found both escaping the first term split.
        "y = sigma / sqrt (2.0) * -dp_cgauss (&st);",
        "y = sigma / sqrt (2.0) * 1e-3 * dp_cgauss (&st);",
        "y = sigma / sqrt (2.0) * 1.5E+2 * dp_cgauss (&st);",
        "y = -sigma / sqrt (2.0) * dp_cgauss (&s->st);",
        # A sign after a cast is unary too.
        "y = sigma / sqrt (2.0) * (float _Complex) -dp_cgauss (&st);",
        "y = sigma / sqrt (2.0) * (double) -1.0 * dp_cgauss (&st);",
    ):
        r = _run(tmp_path, _fn(line))
        assert r.returncode == 1, line + "\n" + r.stdout
        assert "[level]" in r.stdout, line


def test_a_continuation_line_is_still_the_draw(tmp_path: Path) -> None:
    """test_dsss_receiver_core.c:316 breaks the statement before the `=`."""
    body = _fn(
        "x[i]",
        "    = (float _Complex) (sigma / sqrt (2.0)) * dp_cgauss (&nst);",
    )
    r = _run(tmp_path, body)
    assert r.returncode == 1, r.stdout


def test_a_wrap_before_the_product_is_still_the_draw(tmp_path: Path):
    """GNU clang-format breaks a long product BEFORE its ``*``, so the
    continuation line starts with ``*`` -- which a line-wise scan skipped as
    comment prose, and then called the allowlist entry stale."""
    body = _fn(
        "x[i] = (float _Complex) (sigma / sqrt (2.0))",
        "       * dp_cgauss (&st);",
    )
    r = _run(tmp_path, body)
    assert r.returncode == 1, r.stdout
    assert f"[level] {TEST}:4" in r.stdout


def test_a_string_literal_does_not_hide_the_draw(tmp_path: Path):
    """A ``"/*"`` or a URL in a string earlier on the line opened a
    comment in the first statement cut and swallowed the draw."""
    for pre in ('puts ("/*");', 'puts ("http://x");', "char c = '/';"):
        r = _run(tmp_path, _fn(pre + " " + DRAW))
        assert r.returncode == 1, pre + "\n" + r.stdout


def test_a_macro_is_read_whole(tmp_path: Path) -> None:
    """A ``#define`` (with a continuation) is one statement, not skipped."""
    body = (
        "#define NOISE(s, st) \\\n  ((s) / sqrt (2.0) * dp_cgauss (st))\n"
    ) + _fn("double a = 1.0;")
    r = _run(tmp_path, body)
    assert r.returncode == 1, r.stdout
    assert f"[level] {TEST}:1" in r.stdout


def test_a_benchmark_or_an_example_is_in_scope(tmp_path: Path) -> None:
    for rel in ("native/benchmarks/b.c", "native/examples/e.c"):
        r = _run(tmp_path / rel.split("/")[1], _fn(DRAW), rel=rel)
        assert r.returncode == 1, rel + "\n" + r.stdout


def test_what_is_not_the_defect_passes(tmp_path: Path) -> None:
    """A level the line states, arithmetic with no draw, a draw scaled on
    another statement, prose, and the library itself."""
    cases = [
        (_fn("x[i] = 0.3f * dp_cgauss (&st);"), TEST),
        (_fn("x[i] = (float _Complex) sigma * dp_cgauss (&st);"), TEST),
        (_fn("double c = M_SQRT1_2 * b;"), TEST),
        (_fn("double c = a / sqrt (2.0) * b;"), TEST),
        # sqrt(2) as a MULTIPLIER is a different, louder scaling with real
        # uses: test_detection_core.c builds a real Gaussian this way.
        (
            _fn("v = M_SQRT2 * creal ((double _Complex) dp_cgauss (&st));"),
            TEST,
        ),
        (_fn("v = sqrt (2.0) * creal (dp_cgauss (&st));"), TEST),
        # A unit-power QPSK symbol PLUS correctly-scaled noise: the root-2
        # and the draw are in different product terms.
        (
            _fn("y = M_SQRT1_2 * (b0 + I * b1) + sigma * dp_cgauss (&st);"),
            TEST,
        ),
        (
            _fn("y = (si + I * sq) / sqrt (2.0) + sigma * dp_cgauss (&st);"),
            TEST,
        ),
        (_fn("y = s->a / sqrt (2.0) - s->sigma * dp_cgauss (&s->st);"), TEST),
        # A parenthesised VALUE (not a type) is an operand: this is a sum.
        (_fn("y = (a) / sqrt (2.0) - (sigma) * dp_cgauss (&st);"), TEST),
        # A string mentioning the defect is not code.
        (_fn('puts ("sigma / sqrt (2.0) * dp_cgauss (&st)");'), TEST),
        (
            _fn(
                "double s = sigma / sqrt (2.0);", "x = s; y = dp_cgauss (&st);"
            ),
            TEST,
        ),
        (_fn("/* sigma / sqrt (2.0) * dp_cgauss (&st); */"), TEST),
        (_fn(DRAW), "native/src/awgn/awgn_core.c"),
        (_fn(DRAW), "native/tests/a/test_a.py"),
    ]
    for i, (body, rel) in enumerate(cases):
        r = _run(tmp_path / str(i), body, rel=rel)
        assert r.returncode == 0, f"case {i} ({rel})\n" + r.stdout


def test_an_allowlisted_site_passes(tmp_path: Path) -> None:
    r = _run(tmp_path, _fn(DRAW), allow=f"{KEY} | debt, #689\n")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "level 1" in r.stdout


def test_the_ratchet_counts_sites_not_line_texts(tmp_path: Path) -> None:
    """A second identical draw in the same file does not ride in on the
    first one's entry, and two entries cover two sites exactly."""
    one = f"{KEY} | debt, #689\n"
    r = _run(tmp_path, _fn(DRAW, DRAW), allow=one)
    assert r.returncode == 1, r.stdout
    assert f"[level] {TEST}:5" in r.stdout
    r = _run(tmp_path, _fn(DRAW, DRAW), allow=one * 2)
    assert r.returncode == 0, r.stdout


def test_an_entry_for_a_site_that_went_away_is_stale(tmp_path: Path) -> None:
    r = _run(tmp_path, _fn(DRAW), allow=f"{KEY} | debt, #689\n" * 2)
    assert r.returncode == 1, r.stdout
    assert "gone stale" in r.stdout
    assert KEY in r.stdout


# ── lag: the best of a range of lags (doppler#4051) ─────────────────────

PY = "src/doppler/a/tests/test_a.py"

#: Best-lag error rates, as they stood in the tree.
C_LAG = {
    "keeps it in an if": _fn(
        "double best = 1.0;",
        "for (int lag = -80; lag <= 80; lag++)",
        "  {",
        "    double b = rate (lag);",
        "    if (b < best)",
        "      best = b;",
        "  }",
    ),
    "keeps it with fmin": _fn(
        "for (long k = -(long)N; k <= N; k++)",
        "  best = fmin (best, rate (k));",
    ),
    "named, from zero": _fn(
        "for (size_t lag = 0; lag < N; lag++)",
        "  if (best > rate[lag])",
        "    {",
        "      best = rate[lag];",
        "    }",
        "for (int lag = 0; lag < N; lag++)",
        "  {",
        "    double e = rate (lag);",
        "    if (e < best) { best = e; at = lag; }",
        "  }",
    ),
}
PY_LAG = {
    "keeps it with min": (
        "for k in range(-30, 31):\n    best = min(best, rate(k))\n"
    ),
    "keeps it in an if": (
        "for lag in range(140):\n"
        "    e = rate(lag)\n"
        "    if e < best:\n"
        "        best, at = e, lag\n"
    ),
    "min of a generator": "e = min(rate(k) for k in range(-6, 7))\n",
    "argmin of a list": "e = np.argmin([rate(k) for k in range(-6, 7)])\n",
    "numpy's range": (
        "for k in np.arange(-n, n + 1):\n    best = min(best, rate(k))\n"
    ),
}


def test_a_best_lag_loop_in_c_fails(tmp_path: Path) -> None:
    """Refused with the two detectors to call instead."""
    for i, (name, body) in enumerate(C_LAG.items()):
        r = _run(tmp_path / str(i), body)
        assert r.returncode == 1, name + "\n" + r.stdout
        assert f"[lag] {TEST}:" in r.stdout, name
        assert "dp_ber_sync()" in r.stdout and "BerMeter.align()" in r.stdout


def test_a_best_lag_loop_in_python_fails(tmp_path: Path) -> None:
    for i, (name, body) in enumerate(PY_LAG.items()):
        r = _run(tmp_path / str(i), body, rel=PY)
        assert r.returncode == 1, name + "\n" + r.stdout
        assert f"[lag] {PY}:1" in r.stdout, name


def test_a_loop_that_chooses_no_lag_passes(tmp_path: Path) -> None:
    """The look-alikes the tree is full of: a worst case, a least that each
    pass starts again, a signed range that keeps nothing, a real-valued
    sweep, an unsigned index with no lag in its name, and prose."""
    c = [
        _fn(
            "for (int lag = -8; lag <= 8; lag++)", "  worst = fmax (worst, e);"
        ),
        _fn(
            "for (int lag = -8; lag <= 8; lag++)",
            "  if (e > worst)",
            "    worst = e;",
        ),
        _fn(
            "for (int k = -26; k <= 26; k++)",
            "  {",
            "    double lo = 1.0;",
            "    for (int i = 0; i < 4; i++)",
            "      lo = fmin (lo, e[i]);",
            "    use (lo);",
            "  }",
        ),
        _fn("for (int k = -26; k <= 26; k++)", "  y[k + 26] = x (k);"),
        _fn(
            "for (double f = -0.5; f < 0.5; f += 0.1)",
            "  best = fmin (best, h (f));",
        ),
        _fn("for (int i = 0; i < N; i++)", "  best = fmin (best, e[i]);"),
        _fn(
            "/* for (int lag = -8; lag <= 8; lag++)",
            "     best = fmin (best, e); */",
        ),
    ]
    py = [
        "for lag in range(-8, 9):\n    worst = max(worst, e(lag))\n",
        "for k in range(-26, 27):\n    y[k] = x(k)\n",
        "for i in range(9):\n    best = min(best, e(i))\n",
        "e = max(rate(k) for k in range(-6, 7))\n",
        "# for lag in range(-8, 9): best = min(best, e)\n",
    ]
    cases = [(b, TEST) for b in c] + [(b, PY) for b in py]
    for i, (body, rel) in enumerate(cases):
        r = _run(tmp_path / str(i), body, rel=rel)
        assert r.returncode == 0, f"case {i}\n{body}\n{r.stdout}"
        assert "lag 0" in r.stdout


def test_a_listed_lag_loop_passes_and_goes_stale(tmp_path: Path) -> None:
    body = PY_LAG["keeps it with min"]
    allow = f"lag::{PY}::for k in range(-30, 31): | SAFE: a reason\n"
    r = _run(tmp_path / "a", body, rel=PY, allow=allow)
    assert r.returncode == 0, r.stdout
    r = _run(tmp_path / "b", "x = 1\n", rel=PY, allow=allow)
    assert r.returncode == 1 and "gone stale" in r.stdout, r.stdout


FENCED = "Text.\n\n```python\n{}\n```\n"
DEMO = "src/doppler/examples/a_demo.py"
#: As clang-format writes one: the name on a line of its own.
C_CRC = """
crc16 (const uint8_t *b, size_t n)
{
  uint16_t c = 0xFFFFu;
  for (size_t i = 0; i < n; i++)
    c ^= b[i];
  return c;
}
"""
HEADER = "native/" + "inc/doppler/a/a_core.h"


@pytest.mark.parametrize(
    ("rel", "body"),
    [
        (DEMO, "hit = SyncFinder(MARKER).find(bits, max_errors=4)\n"),
        (DEMO, "def crc16(bits):\n    return bits[0] ^ 1\n"),
        (DEMO, "def _my_crc(x):\n    x ^= x >> 1\n    return x\n"),
        (DEMO, "import zlib\nc = zlib.crc32(data)\n"),
        (DEMO, "bits = (rx[::4].real < 0).astype(np.uint8)\n"),
        (DEMO, "from binascii import crc_hqx as f\nc = f(data, 0)\n"),
        (DEMO, "peak = np.correlate(llr, sync_word)\n"),
        (DEMO, "peak = np.correlate(\n    llr,\n    asm_bits(),\n)\n"),
        (DEMO, "data = rx[d.field_off(2) : d.field_off(2) + 64]\n"),
        (DEMO, "data = rx[\n    d.field_off(2)\n    : end\n]\n"),
        (DEMO, "data = d.deframe(rx)[16 : 16 + n]\n"),
        ("docs/guide/a.md", FENCED.format("f = SyncFinder(asm)")),
        ("docs/gallery/a.md", FENCED.format(">>> f = SyncFinder(asm)")),
        ("example-projects/a/main.cpp", "h = dp_syncword_find (f, b, n);\n"),
        ("native/examples/a_demo.c", "static uint16_t" + C_CRC),
        ("native/examples/a_demo.c", "uint16_t" + C_CRC),
        ("native/examples/a_demo.c", "h = dp_syncword_find\n  (f, b, n);\n"),
        (
            HEADER,
            " * @code\n * f = dp_syncword_create (word, 32);\n * @endcode\n",
        ),
        ("src/doppler/a/a.pyi", "    >>> f = SyncFinder(asm)\n"),
    ],
)
def test_a_hand_made_frame_search_fails(
    tmp_path: Path, rel: str, body: str
) -> None:
    """Each way of finding or cutting a frame by hand, where a user would
    copy it from, is refused and names the reader instead (doppler#4224)."""
    r = _run(tmp_path, body, rel)
    assert r.returncode == 1, r.stdout
    assert f"[frame] {rel}:" in r.stdout
    assert "FrameReader" in r.stdout


@pytest.mark.parametrize(
    ("rel", "body"),
    [
        ("docs/guide/a.md", "`SyncFinder(asm)` finds a marker.\n"),
        ("docs/guide/a.md", "```text\nSyncFinder(asm)\n```\n"),
        (DEMO, "# SyncFinder(asm) finds it\n"),
        (DEMO, "bad[d.field_off(1)] ^= 1\n"),
        (DEMO, "data = d.read_field_bits(d.deframe(rx), 'data')\n"),
        (DEMO, "first = d.deframe(rx)[0]\n"),
        (DEMO, "def with_crc(octets):\n    return fecf(octets)\n"),
        (DEMO, "def crc_rate(rows):\n    return rows.mean()\n"),
        (DEMO, "def crc_line(ax, passed):\n    ax.plot(passed)\n"),
        (DEMO, "np.correlate(noise, taps)\n"),
        (DEMO, "np.correlate(async_rx, code)\n"),
        (DEMO, "np.correlate(symsync_out, taps)\n"),
        (DEMO, "np.correlate(plasma, w)\n"),
        (DEMO, "np.correlate(rx, code)  # the sync comes later\n"),
        (DEMO, 'np.correlate(rx, code, mode="sync")\n'),
        (DEMO, '"""One line.\n\nSyncFinder(asm) finds a marker.\n"""\n'),
        (DEMO, 'print("SyncFinder(asm) finds a marker")\n'),
        ("docs/guide/a.md", FENCED.format(">>> f(1)\nSyncFinder(asm)")),
        ("native/examples/a_demo.c", 'puts ("dp_syncword_find (f, b)");\n'),
        ("native/examples/a_demo.c", "f (x); /* dp_syncword_find (f, b) */\n"),
        (
            "native/examples/a_demo.c",
            "static int crc_failures (const int *ok, int n)\n"
            "{\n  return n - ok[0];\n}\n",
        ),
        ("native/examples/a_demo.c", "int crc_ok (const uint8_t *b);\n"),
        (HEADER, "int dp_syncword_find (void *s, int n);\n"),
        ("src/doppler/tests/test_a.py", "f = SyncFinder(asm)\n"),
        ("native/tests/a/test_a_core.c", "f = dp_syncword_create (w, 32);\n"),
    ],
)
def test_what_is_no_frame_search_passes(
    tmp_path: Path, rel: str, body: str
) -> None:
    """Prose, a damaged bit, a declaration, a name that only looks like a
    marker's or a CRC's, and the tests of the parts."""
    r = _run(tmp_path, body, rel)
    assert r.returncode == 0, r.stdout


def test_the_frame_list_only_shrinks(tmp_path: Path) -> None:
    """An entry for a search that has moved to the reader is refused."""
    gone = f"frame::{DEMO}::f = SyncFinder(asm) | x\n"
    r = _run(tmp_path, "r = FrameReader(d)\n", DEMO, gone)
    assert r.returncode == 1
    assert "gone stale" in r.stdout


@pytest.mark.parametrize(
    ("rel", "body", "line"),
    [
        ("docs/guide/a.md", FENCED.format("f = SyncFinder(asm"), 4),
        (HEADER, " * @code\n * >>> f = Sync Finder(asm)\n * @endcode\n", 2),
        ("src/doppler/a/a.pyi", "    >>> f = Sync Finder(asm)\n", 1),
    ],
)
def test_a_block_that_does_not_parse_is_refused(
    tmp_path: Path, rel: str, body: str, line: int
) -> None:
    """The marker cannot read it, so it says so and does not pass it over."""
    r = _run(tmp_path, body, rel)
    assert r.returncode == 1, r.stdout
    assert f"[frame] {rel}:{line}\n" in r.stdout
    assert "does not parse" in r.stdout


def test_a_new_frame_violation_needs_the_number_raised(
    tmp_path: Path,
) -> None:
    """The list says how many of its entries are debt. An entry more, or one
    gone and the number left, is refused; an exception with its reason is
    not counted."""
    body = "f = SyncFinder(asm)\n"
    owed = f"frame::{DEMO}::f = SyncFinder(asm) | VIOLATION: later\n"
    safe = owed.replace("VIOLATION: later", "SAFE: it explains the search")
    for said, entry, passes in (
        (1, owed, True),
        (0, owed, False),
        (2, owed, False),
        (0, safe, True),
        (1, safe, False),
    ):
        root = tmp_path / f"{said}{passes}{entry is safe}"
        r = _run(root, body, DEMO, f"# frame VIOLATIONS: {said}\n{entry}")
        assert (r.returncode == 0) is passes, r.stdout
        assert passes or "only falls" in r.stdout


@pytest.mark.parametrize("git", [True, False])
def test_what_git_ignores_is_not_read(tmp_path: Path, git: bool) -> None:
    """A checkout where `make plot` ran holds a `.venv` and a `build` in the
    project's folder. Neither is ours to judge, and the project's own file
    beside them still is, though it is new and not yet added."""
    project = "example-projects/a"
    if git:
        subprocess.run(["git", "init", "-q", str(tmp_path)], check=True)
        (tmp_path / ".gitignore").write_text(".venv/\nbuild/\n")
    crc = "def crc32(data):\n    return data[0] ^ 1\n"
    for rel in (".venv/lib/python3.14/site-packages/zlibs.py", "build/x.py"):
        r = _run(tmp_path, crc, f"{project}/{rel}")
        assert r.returncode == 0, r.stdout
    r = _run(tmp_path, crc, f"{project}/plot.py")
    assert r.returncode == 1
    assert r.stdout.count("[frame]") == 1
    assert f"[frame] {project}/plot.py:1" in r.stdout
