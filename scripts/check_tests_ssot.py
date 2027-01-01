#!/usr/bin/env python3
"""Fail when a C test re-defines something the shared harness provides.

This directory held **90 copies of `CHECK` in six incompatible variants** --
two arities, two failure semantics, and one whose condition was inverted --
while `dp_state_test.h` documented the macro as "already present in every
test_*_core.c". Twenty of those copies had their failure gate drift above
later assertions, so 75 checks printed FAIL and their tests still exited 0.

None of that was a knowledge problem. `dp_state_test.h` said what it needed
and the convention was written down; the copies accumulated anyway. So the
rule is a gate, not a paragraph.

What it forbids
---------------
1. Re-defining any macro the `dp_*.h` family defines (`DP_CHECK`,
   `DP_TEST_END`, `DP_STATE_ROUNDTRIP_TEST`, ...).
2. Defining an assertion macro of your own -- anything named `CHECK`,
   `REQUIRE`, `EXPECT` or `ASSERT`, with or without a suffix. That is the
   original sin, and it is what a new file scaffolded from an old template
   will do. **This rule covers all of `native/`**: twelve examples each
   carried a `CHECK(` copied from the last one (#4136). Outside
   `native/tests/` only a macro that takes arguments counts, because a
   validator's `CHECK_N` is a size. There a prefix hides nothing either:
   `DP_CHECK(` and `EX_REQUIRE_MSG(` are the same copy, while `buffer.h`'s
   `DP_ASSERT_2X(` names what it asserts and is its own macro.
3. Re-implementing a helper the family exports (`dp_nearf`, `dp_cgauss`,
   `dp_dsss_capture`, ...), including under the historical names the
   consolidation retired.
4. Rolling a private random source: an inline xorshift step, an inline
   linear-congruential step, a hand-written Box-Muller, or either of the two
   uniform mappings. `dp_rng_test.h` is the sanctioned home and the only file
   exempt. **This rule and rule 5 scan `native/validation/` too** -- see
   "Scope is per rule" below.
5. Drawing twice from ONE generator state inside one expression. The two
   calls are indeterminately sequenced (C11 6.5.2.2p10), so the order is the
   compiler's -- and gcc and clang really do disagree, which means such a
   line draws a different noise stream under `make test` (gcc) than under
   `make coverage` (clang).
   Nor may `dp_bit()`, which is +-1, be used as a 0 or a 1: cast to a byte or
   taken for a condition it is the same value every time (#4311).
6. Drawing Gaussian noise with `dp_rng_test.h` in a file that is not on
   `scripts/.harness-noise`. The library ships white noise (`dp_awgn_*`),
   and a harness that makes its own never runs it (#937). The files that
   did so when the rule arrived are listed, each with its reason; the list
   may only shrink. A drawn bit or uniform is not noise and is not read.

The forbidden list is DERIVED from the family on every run, not written here,
so a macro added to any member -- or a whole new member -- is covered without
editing this file.

Scope is per rule, not per script
---------------------------------
Rules 4, 5 and 6 -- the randomness rules -- scan `native/tests/` AND
`native/validation/`. Everything else scans `native/tests/` only.

That split is the point rather than an oversight. Rules 1-3 and the assertion
ratchet are about who owns the ASSERTIONS, and a validation harness does not
assert; it prints a number. Rules 4 and 5 are about who owns the RANDOMNESS,
and that is a claim about the whole C-side harness.

`native/validation/` is in fact where a private generator does the MOST
damage, for the reason it is exempt from the others: with no assertion there
is no margin, and no failure. A generator that is quietly wrong becomes a
PUBLISHED figure that is quietly wrong.

The gate did not scan it until this widening -- while printing a summary
line that said `no private RNG` without qualification, over four harnesses
that had one. `check_stimulus_sources.py` had scanned both directories all
along, so the two SSOT gates disagreed about their own scope and the
narrower one was the one whose rule was stated as absolute.

What widening it found is the argument for having done it. `rx_dynamics.c`
drew both Gaussian components from ONE state inside one expression -- rule
5, a different noise stream under gcc than under clang -- and rule 5 could
not see that either, because its wrapper fold starts from the `dp_*` names
and that file's generator chain was private all the way down. **A private
generator does not just risk being wrong; it hides the other rules from the
code that uses it.**

Why (4) is here and not in check_stimulus_sources.py
---------------------------------------------------
That gate looked at hand-rolled Gaussian noise and declined: it "hits 72
files, most of them legitimately", and a ratchet that large is noise, and a
noisy gate gets switched off. Correct across the Python layer. Not correct
HERE, where the xorshift and Box-Muller copies were all migrated rather than
excused -- so for those shapes the rule is ABSOLUTE across both directories,
and an absolute rule is worth a gate.

The one ratchet is `scripts/.private-rng-ratchet`, and it holds only what
the LCG idiom found on its first run: four inline linear-congruential
streams the xorshift-only scan had never looked for, three of them in the
directory this docstring called zero. Migrating those moves their streams
and therefore the numbers measured against them, so they are listed with a
reason. The list may only shrink, and an entry matching nothing fails.

The cost of not having had it: the xorshift step was written out twenty times
and `gauss` five, and the fifth was a half-finished edit -- `(void)u1`, then
two uniforms drawn one shift apart from a two-shift recurrence. It delivered
mean +0.056 and variance 1.115 where it claimed N(0,1), so the file's only
AWGN test ran 0.47 dB hot on biased, heavy-tailed noise for as long as it
existed. Nothing failed. A private generator cannot be wrong in a way
anything notices, which is exactly why it may not be private.

The assertion ratchet
---------------------
The second half of this gate exists because naming was not the only way the
harness lost ground. A migration, a rebase, or a badly resolved conflict can
silently REDUCE the number of assertions in a file: it still compiles, the
survivors still pass, `ctest` still reports 100%, and nothing announces that
coverage went backwards. That is a smaller-denominator failure -- read the
count, not the percentage.

It is not hypothetical either. This branch was cut before
`feat(telemetry)` landed on `main`, and the consolidation would have dropped
**43 assertions across three files** (`test_RateConverter_core.c` -20,
`test_mpsk_receiver_core.c` -12, `test_agc_core.c` -11) with a green suite.
One of the three was spotted by review; the other two only by counting.

So: no test file may end up with fewer assertions than the base ref has,
unless it is listed in `native/tests/.assertion-ratchet-ignore` with a
reason. Deliberate removals are fine and rare; silent ones are the bug.

Usage
-----
    python scripts/check_tests_ssot.py                  # naming only
    python scripts/check_tests_ssot.py --base origin/main   # + the ratchet
"""

from __future__ import annotations

import pathlib
import re
import subprocess
import sys
from collections import Counter
from typing import TYPE_CHECKING, NamedTuple

from _c_source import strip_comments
from _gitbase import (
    BaseUnreadableError,
    added_since_base,
    ls_tree_at,
    resolve_base,
    show_at,
    show_at_base,
)

if TYPE_CHECKING:
    from collections.abc import Callable, Collection, Mapping

ROOT = pathlib.Path(__file__).resolve().parent.parent
TESTS = ROOT / "native" / "tests"
VALIDATION = ROOT / "native" / "validation"
HEADER = TESTS / "dp_test.h"

#: The directories each rule scans. SCOPE IS PER RULE, not per script, and
#: the split is the point rather than an oversight.
#:
#: The randomness rules (4 and 5) are about `dp_rng_test.h`, which is a claim
#: about the whole C-side harness: `native/validation/` includes that header
#: already, and its files are where a private generator does the MOST damage,
#: because a validation harness REPORTS a number rather than asserting a
#: bound. A generator that is quietly wrong there becomes a published figure
#: that is quietly wrong -- with nothing to notice, since there is no
#: assertion to have margin.
#:
#: The rest of this gate is genuinely `native/tests`-specific. Re-defining a
#: `dp_*.h` macro, naming your own assertion, and the assertion ratchet are
#: all about who owns the ASSERTIONS, and `native/validation/` does not
#: assert -- it prints. Widening those by changing one glob would have made
#: the gate opine about a directory whose contract is different.
#:
#: Both scopes are given as globs of tracked files, so a new harness in
#: either directory is covered the day it lands.
RNG_DIRS = (TESTS, VALIDATION)

#: The double-draw rule (5) reaches one directory further. Its harm is not
#: a private generator but one seed giving different inputs on different
#: compilers, and a benchmark's inputs are as much a record as a
#: validation's: `bench_correlator_core.c` drew each complex sample as
#: `_rand_uniform (s) + _rand_uniform (s) * I`, so its real and imaginary
#: parts swapped between compilers (#3838). A benchmark may keep its own
#: generator -- rule 4 does not look there -- but it draws in order.
BENCHMARKS = ROOT / "native" / "benchmarks"
DRAW_DIRS = (TESTS, VALIDATION, BENCHMARKS)


def _rel(path: pathlib.Path) -> str:
    """`path` under ROOT, with `/` on every platform.

    Every message and every ratchet key names a file this way, so a key
    written on Linux matches on Windows.
    """
    return path.relative_to(ROOT).as_posix()


def _text(path: pathlib.Path) -> str:
    """`path`'s text as UTF-8, which every file in this repo is.

    A bare `read_text()` decodes with the locale's codec, cp1252 on
    Windows, and fails there on the first byte cp1252 leaves undefined.
    """
    return path.read_text(encoding="utf-8")


# Names the consolidation retired. Kept as a short explicit list because they
# no longer exist anywhere to be derived FROM -- that is the whole point.
RETIRED = [
    "_almost_eq",
    "_almost_eq_c",
    "almost_eq_c",
    "_feq",
    "_ceq",
    "ceq",
    "ALMOST_EQ",
    "ALMOST_EQ_C",
    "FEQC",
]

ASSERTION_LIKE = re.compile(r"^(CHECK|REQUIRE|EXPECT|ASSERT)\w*$")

#: The same, as a macro that takes arguments: what the rest of `native/` may
#: not define (rule 2).
NATIVE = ROOT / "native"
ASSERTION_MACRO = re.compile(
    r"\s*#\s*define\s+((?:CHECK|REQUIRE|EXPECT|ASSERT)\w*"
    r"|\w+_(?:CHECK|REQUIRE|EXPECT|ASSERT)(?:_(?:MSG|FMT|EXIT|NEAR|EQ))?)\("
)


def private_assertions() -> list[str]:
    """Every assertion macro defined in `native/` outside `native/tests/`."""
    return [
        f"{_rel(path)}:{n}: defines its own assertion {m.group(1)} — "
        "include dp_test.h and use DP_REQUIRE / DP_REQUIRE_FMT"
        for path in sources(NATIVE)
        if TESTS not in path.parents
        for n, line in enumerate(_text(path).splitlines(), 1)
        if (m := ASSERTION_MACRO.match(line))
    ]


def _tracked(*dirs: pathlib.Path) -> set[pathlib.Path]:
    """The files under `dirs` that are actually in the repository.

    This gate is a claim about what doppler's test suite contains, so it
    must read what the repository contains — not whatever happens to be
    sitting in the working tree.

    The distinction is not hypothetical. `jm apply` materialises its own
    create-only `jm_test.h`, which doppler does not use (the C tests run on
    `dp_test.h`, and this gate is what makes that true) and which defines
    the retired `ALMOST_EQ` / `ALMOST_EQ_C` spellings. It is gitignored, so
    it never lands — but a plain glob still found it and failed `make lint`
    with four violations in a file nobody had written and nobody could
    remove for good. Deriving from `git ls-files` is the same fix
    `validate-c` already uses after a glob there ran a stale binary whose
    source had been deleted.

    A file has to be staged before this sees it, which is the repository's
    existing tradeoff for new files and lint.
    """
    dirs = dirs or (TESTS,)
    rel = [_rel(d) for d in dirs]
    out = subprocess.run(
        ["git", "ls-files", "--", *rel],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )
    if out.returncode != 0:  # not a checkout (a tarball, say) — scan it all
        found: set[pathlib.Path] = set()
        for d in dirs:
            found |= set(d.rglob("*.c")) | set(d.rglob("*.h"))
        return found
    return {ROOT / line for line in out.stdout.split() if line}


def sources(*dirs: pathlib.Path) -> list[pathlib.Path]:
    """Every tracked `.c` and `.h` under `dirs` (default `native/tests/`).

    Recursive: jm's mirrored layout puts each object's test under
    `native/tests/<obj>/`, so a flat glob would see only the harness.
    """
    dirs = dirs or (TESTS,)
    keep = _tracked(*dirs)
    out: list[pathlib.Path] = []
    for d in dirs:
        out += [
            p for p in list(d.rglob("*.c")) + list(d.rglob("*.h")) if p in keep
        ]
    return sorted(out)


def family() -> list[pathlib.Path]:
    """Every shared harness header, which is every `dp_*.h` here.

    Derived by glob rather than listed, for the same reason the forbidden
    macro set is derived from the headers: a new family member is covered the
    day it lands, without an edit here that someone has to remember.

    The glob is `dp_*.h` and NOT `dp_*_test.h`, which is the obvious spelling
    and is wrong: `dp_test.h` -- the founding member, and the one that owns
    every assertion -- does not match it. Written that way, this gate parsed
    six headers, reported a cheerful count of them, and quietly stopped
    noticing a test that re-defined `DP_CHECK`. Caught by sabotage; it read as
    correct. Hence the assertion in `main`.
    """
    return sorted(p for p in _tracked() if p.match("native/tests/dp_*.h"))


def provided() -> tuple[dict[str, str], dict[str, str]]:
    """(macros, functions) the family defines, each mapped to its owner.

    This read `dp_test.h` alone until `dp_rng_test.h` landed, which meant the
    gate covered the assertions and nothing else: a test could re-implement
    `dp_cgauss` or re-declare `DP_STATE_ROUNDTRIP_TEST` and the checker had
    no opinion. Owning the name is the point of the family, not a property of
    one member of it.
    """
    macros: dict[str, str] = {}
    funcs: dict[str, str] = {}
    for header in family():
        text = _text(header)
        for name in re.findall(r"^#define\s+(\w+)", text, re.M):
            macros.setdefault(name, header.name)
        for name in re.findall(r"^(dp_\w+)\s*\(", text, re.M):
            funcs.setdefault(name, header.name)
    return macros, funcs


#: Generator idioms that must not reappear in a test. `dp_rng_test.h` is the
#: sanctioned home and is exempt; everything else in `native/tests` gets its
#: randomness from there.
#:
#: This is the narrow version of a check `check_stimulus_sources.py`
#: deliberately declined to make. That gate says a hand-rolled Box-Muller
#: "hits 72 files, most of them legitimately", and a ratchet that large is
#: noise. True across the Python layer and the validation harnesses — and not
#: true HERE, where after the consolidation the count is zero and the rule is
#: absolute. A gate is only worth having where it can be a rule.
GENERATOR_IDIOMS = [
    (
        # The defining shape is that the SAME lvalue appears on both sides:
        # `x ^= x << 13`, `*st ^= *st >> 17`. Hence the backreference, and it
        # is load-bearing in both directions. Without the `*` form the pattern
        # missed nine of the twenty historical copies while looking like it
        # worked; with `*` but without the backreference it matched
        # `test_burst_demod_core.c`'s CRC-16 (`c ^= (bits[i] & 1u) << 15`),
        # which xors a DIFFERENT expression and is not a generator at all.
        # Both mistakes were made here, and both were caught by sabotage
        # rather than by reading.
        re.compile(r"(\*?\w+(?:\[\w+\])?)\s*\^=\s*\1\s*(?:<<|>>)\s*\d+"),
        "an inline xorshift step",
        "dp_xs32 / dp_xs64",
    ),
    (
        # The same shape spelled out: `x = x ^ (x << 13)`.
        re.compile(r"(\*?\w+)\s*=\s*\1\s*\^\s*\(?\s*\1\s*(?:<<|>>)\s*\d+"),
        "an inline xorshift step",
        "dp_xs32 / dp_xs64",
    ),
    (
        # `sqrt (-2.0 * log (u))` and `sqrt (-log (u))` were the only two
        # spellings the first version matched, which made a rule stated as
        # absolute into a ratchet on two literals. It missed `sqrtf`/`logf`
        # — the natural spelling in a float-heavy suite, and therefore the
        # one a new private Gaussian would actually use — as well as an
        # integer `-2 *` and `log1p`. Review caught it; the fix is to accept
        # any numeric factor and both float and double names.
        re.compile(r"sqrtf?\s*\(\s*-\s*[-\d.eEf*\s]*log(?:f|1p|1pf)?\s*\("),
        "a hand-rolled Box-Muller transform",
        "dp_gauss / dp_cgauss / dp_gauss64",
    ),
    (
        re.compile(r"/\s*4294967297\.0"),
        "the private (x + 1) / (2^32 + 1) uniform mapping",
        "dp_uni",
    ),
    (
        re.compile(r"/\s*9007199254740993\.0"),
        "the private 53-bit uniform mapping",
        "dp_uni64",
    ),
    (
        # `st = st * 6364136223846793005ULL + 1442695040888963407ULL`. The
        # second-most-obvious way to roll a generator, and the scan looked
        # for xorshift only -- so it printed `no private RNG` over four
        # live LCG streams, three of them in the directory where the rule
        # was stated as ABSOLUTE. Found on this rule's first run, which is
        # the argument for writing it rather than trusting the sentence.
        #
        # Same backreference discipline as the xorshift idioms, and
        # load-bearing for the same reason: the SAME lvalue on both sides
        # is what makes it a stream. `x = k * 1103515245u + 12345u`, the
        # one-shot index hash in `dp_mf_test.h`, multiplies a DIFFERENT
        # value and carries no state between calls -- it is a deterministic
        # bit pattern, not a random source, and reporting it would put
        # correct code on a ratchet.
        #
        # Five digits of multiplier is the discriminator. Every LCG in the
        # literature and in this tree uses a large odd constant (48271,
        # 69069, 1664525, 1103515245, 6364136223846793005); `n = n * 2 + 1`
        # is arithmetic and must stay silent.
        re.compile(r"(\*?\w+)\s*=\s*\1\s*\*\s*\d{5,}"),
        "an inline linear-congruential step",
        "dp_xs32 / dp_xs64",
    ),
    (
        re.compile(r"(\*?\w+)\s*\*=\s*\d{5,}"),
        "an inline linear-congruential step",
        "dp_xs32 / dp_xs64",
    ),
]

RNG_HOME = "dp_rng_test.h"

#: Pre-existing private generators, one per line, each with a reason.
#: A RATCHET: it may only shrink. See the file's own header.
RNG_RATCHET = ROOT / "scripts" / ".private-rng-ratchet"


#: The draws `dp_rng_test.h` exports, as one alternation: the one list of
#: them, which `DRAW` and `double_draws()` both read.
DRAW_FAMILY = r"dp_(?:xs32|xs64|uni|uni64|bit|data_bit|gauss|gauss64|cgauss)"

#: A draw call from `dp_rng_test.h`, with the state it advances.
DRAW = re.compile(r"\b" + DRAW_FAMILY + r"\s*\(\s*&?(\w+)")


#: `dp_bit()` used as a 0 or a 1. It is +-1, so as a byte both values read as
#: a 1, and as a condition both are true.
BIT_AS_FLAG = re.compile(
    r"\(\s*(?:u?int8_t|(?:un)?signed\s+char|char|_Bool|bool)\s*\)\s*dp_bit\b"
    r"|!\s*dp_bit\s*\("
    r"|\bdp_bit\s*\([^()]*\)\s*(?:\?|&&|\|\|)"
)


def bits_as_flags() -> list[str]:
    """Fail a `dp_bit()` that is cast to a byte or taken for a condition.

    Four tests had it (#4311), and each sent all ones, or a carrier, where its
    comment said random data. A comparison (`dp_bit (&st) < 0`) is the way to
    a flag and `dp_data_bit()` the way to a 0/1 bit. Not seen: `if (dp_bit
    (&st))`, and a bit kept in an `int` and used so later.
    """
    bad = []
    for path in sources(*DRAW_DIRS):
        code = strip_comments(_text(path))
        bad += [
            f"{_rel(path)}:{code.count(chr(10), 0, m.start()) + 1}: takes "
            "dp_bit(), which is -1 or +1, for a 0 or a 1 — use dp_data_bit() "
            "for a data bit, or compare with 0"
            for m in BIT_AS_FLAG.finditer(code)
        ]
    return bad


def double_draws() -> list[str]:
    """Fail an expression that draws twice from ONE generator state.

    Two calls in one expression are indeterminately sequenced (C11
    6.5.2.2p10) -- no undefined behaviour, but the order is the compiler's,
    and gcc and clang really do choose differently: for
    `(..) + (..) * I` gcc evaluates the imaginary operand first and clang the
    real one, at -O0 and -O2 alike. doppler compiles these tests with both
    (`make test` is gcc, `make coverage` is clang), so such a line draws a
    different noise stream per job -- silently, since the assertions are
    statistical and both orders pass.

    Eleven sites across seven files had this when the check was written,
    seven of them genuinely divergent. That is too many to hold with a
    paragraph, which is the only reason this is a gate: the review that found
    the class judged a regex not obviously worth it, and it would have been
    right at three sites.

    Statements are split on `;`, `{` and `}`, and only a REPEATED state
    name counts, so `dp_bit (&bst) + dp_gauss (&nst)` -- two streams, order
    irrelevant -- is silent, which is the form the header teaches.

    A local wrapper counts as a draw. `test_correlator_core.c` writes
    `_rand_uniform (&seed) + _rand_uniform (&seed) * I`, where the draw is one
    call deeper; a scan that only knew the `dp_*` names walked straight past
    it, and review had to point at it. Any `static` function in the file whose
    body draws is folded into the set first, so the check follows one level of
    indirection instead of trusting that nobody wraps.

    That fold reads function definitions in GNU style -- name at the start of
    a line, brace on its own line -- because that is what `clang-format`
    produces and `make lint` runs it before this gate. A wrapper written all
    on one line would be missed. Stated rather than hidden: it is a real
    precondition, and it is why the sabotage for this rule has to be written
    in the repo's own style to mean anything. A one-line sabotage passed and
    proved nothing.

    Two more ways in, both found by #3838, where one seed gave the Field
    corpus 2606 accepted texts on x86-64 and 2605 on aarch64:

    * A wrapper with NO argument draws from a static, so there is no state
      name to repeat: `wfm_field_explore.c`'s `rnd ()` was called three
      times as one `snprintf`'s arguments, and GCC drew them right to left
      on one target and left to right on the other. A call of a nullary
      wrapper counts as a draw from a stream named after the wrapper.
    * A wrapper over a generator of its own: `bench_correlator_core.c`'s
      `_rand_uniform` calls `_xorshift32`, no `dp_*` name at all. A
      function whose body holds a `GENERATOR_IDIOMS` step is a draw too, so
      the fold starts from it.

    What this still cannot see: two draws through a MACRO (the scan reads
    source, not the preprocessor's output), a draw through a function
    pointer, and a wrapper defined in another file -- the fold reads one
    file at a time, so only `dp_rng_test.h`'s names are known across files.
    """
    bad = []
    for path in sources(*DRAW_DIRS):
        code = strip_comments(_text(path))
        names = [DRAW_FAMILY]
        nullary: set[str] = set()
        defs = [
            (m.group(1), m.group(2).strip(), m.group(3))
            for m in re.finditer(
                r"^(\w+)\s*\(([^;]*?)\)\s*\n\{(.*?)\n\}", code, re.M | re.S
            )
        ]
        for _ in range(3):  # to a fixpoint; three levels is generous
            drawer = re.compile(r"\b(?:" + "|".join(names) + r")\s*\(")
            found = set()
            for name, params, body in defs:
                if drawer.search(body) or any(
                    pat.search(body) for pat, _w, _u in GENERATOR_IDIOMS
                ):
                    found.add(name)
                    if params in ("", "void"):
                        nullary.add(name)
            fresh = [re.escape(f) for f in found if re.escape(f) not in names]
            if not fresh:
                break
            names += fresh
        draw = re.compile(r"\b(?:" + "|".join(names) + r")\s*\(\s*&?(\w+)")
        bare = (
            re.compile(
                r"\b(" + "|".join(map(re.escape, sorted(nullary))) + r")"
                r"\s*\(\s*\)"
            )
            if nullary
            else None
        )
        line, buf, start = 1, [], 1
        for ch in code:
            if ch == "\n":
                line += 1
            # `{` and `}` end a statement too: without them a `switch
            # (rnd () % 5u)` and the first draw of its first case read as
            # one statement, and two draws in order looked like two in one.
            if ch in ";{}":
                stmt = "".join(buf)
                states = draw.findall(stmt)
                if bare:
                    states += [f"{n} ()" for n in bare.findall(stmt)]
                dupes = {s for s in states if states.count(s) > 1}
                if dupes:
                    bad.append(
                        f"{_rel(path)}:{start}: draws twice from "
                        f"'{sorted(dupes)[0]}' in one expression — the order "
                        f"is the compiler's (gcc and clang differ). Draw into "
                        f"named locals first."
                    )
                buf, start = [], line
            else:
                buf.append(ch)
    return bad


def rng_occurrences() -> list[tuple[str, str, int, str]]:
    """Every private-generator idiom across `RNG_DIRS`.

    Each occurrence as `(what, rel, line_number, source_line)`.
    """
    found: list[tuple[str, str, int, str]] = []
    for path in sources(*RNG_DIRS):
        if path.name == RNG_HOME:
            continue
        code = strip_comments(_text(path))
        for n, line in enumerate(code.splitlines(), 1):
            for pattern, what, _use in GENERATOR_IDIOMS:
                if pattern.search(line):
                    found.append((what, _rel(path), n, line.strip()))
    return found


def rng_key(what: str, rel: str, line: str) -> str:
    """Line-number-free identity, so an unrelated edit does not churn the
    ratchet. Same shape as check_stimulus_sources.py's allowlist key."""
    return f"{what}::{rel}::{' '.join(line.split())}"


def generators() -> list[str]:
    """Fail any harness that rolls its own random source.

    Scans `native/tests/` AND `native/validation/`. The gate looked only at
    `native/tests` until this widening, while printing a summary line that
    said `no private RNG` without qualification -- and four validation
    harnesses had one, in the directory where a private generator does the
    most damage, because a validation harness REPORTS a number instead of
    asserting a bound. There is no assertion there to have margin, so a
    generator that is quietly wrong becomes a published figure that is
    quietly wrong. `check_stimulus_sources.py` had scanned both directories
    all along, so the two SSOT gates disagreed about their own scope and the
    narrower one was the one whose rule was stated as absolute.

    Widening it found the second half of the same defect: `rx_dynamics.c`
    drew both Gaussian components from ONE state inside one expression --
    rule 5, indeterminately sequenced, a different noise stream under gcc
    than under clang -- and rule 5 could not see it either, because its
    wrapper fold starts from the `dp_*` names and this file's chain was
    private all the way down. A private generator does not just risk being
    wrong; it hides the OTHER rules from the code that uses it.

    The four were migrated rather than ratcheted (all bit-exact: three were
    `dp_xs32`/`dp_cgauss`/`dp_bit` spelled out by hand, and
    `ber_despreader.c`'s (13, 7, 17) triple on a `uint64_t` is `dp_xs64`),
    so the rule stays ABSOLUTE for the shapes it already knew.

    What is on the ratchet is what the NEW idiom found: four inline LCG
    streams that the xorshift-only scan had never looked for. Migrating
    those moves their streams, which moves published numbers, so they are
    listed with a reason and the list may only shrink.
    """
    found = rng_occurrences()
    allowed: dict[str, str] = {}
    if RNG_RATCHET.exists():
        for raw in _text(RNG_RATCHET).splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            key, _, reason = line.partition("|")
            allowed[key.strip()] = reason.strip()

    bad: list[str] = []
    seen: set[str] = set()
    for what, rel, n, line in found:
        k = rng_key(what, rel, line)
        seen.add(k)
        if k in allowed:
            continue
        use = next(u for _p, w, u in GENERATOR_IDIOMS if w == what)
        bad.append(
            f"{rel}:{n}: {what} — use {use} from {RNG_HOME}.\n"
            f"      If it genuinely cannot, add to "
            f"{_rel(RNG_RATCHET)}:\n"
            f"      {k} | why"
        )

    # A ratchet may only shrink, so an entry matching nothing is a failure,
    # not a tidy-up: it means the rule got stricter and the list did not
    # follow, and the next reader cannot tell a live excuse from a dead one.
    for k in sorted(set(allowed) - seen):
        bad.append(
            f"{_rel(RNG_RATCHET)}: '{k}' matches nothing — "
            f"the ratchet went stale. Delete the line; the rule just got "
            f"stricter, which is the direction it may move."
        )
    return bad


#: A RATCHET: it may only shrink. See state_roundtrips().
STATE_RATCHET = ROOT / "scripts" / ".state-roundtrip-ratchet"
INC = ROOT / "native" / "inc"
SET_STATE = re.compile(r"\bint\s+(\w+)_set_state\s*\(")
ROUNDTRIP = re.compile(r"\bDP_STATE_ROUNDTRIP_TEST\s*\(\s*(\w+)\s*,")


def serializable() -> set[str]:
    """Every prefix whose public header declares `int <p>_set_state (`.

    A `*_private.h` is not one: it holds an object's internals, never a
    caller's triplet. The correlator's search flavors declare their halves
    of the shared functions there (`dp__search_set_state`, dispatched to by
    `dp_correlator_set_state`), and read as an object of their own they
    asked for a round trip under a name no caller can reach (#2752 3.4b).
    """
    found: set[str] = set()
    for h in sorted(INC.rglob("*.h")):
        if h.name.endswith("_private.h"):
            continue
        found.update(SET_STATE.findall(strip_comments(_text(h))))
    return found


def roundtripped() -> set[str]:
    """Every prefix a C test hands to the shared round trip."""
    found: set[str] = set()
    for path in sources():
        if path.suffix == ".c":
            found.update(ROUNDTRIP.findall(strip_comments(_text(path))))
    return found


class RatchetEntry(NamedTuple):
    """One ratchet line: why it is held, and which keys it carries forward."""

    reason: str
    #: Keys this line takes over, for a rename (`ratchet_added`); empty for
    #: an ordinary line.
    replaces: tuple[str, ...] = ()


#: The optional last field of a ratchet line: `| replaces: <key> <key> ...`.
REPLACES = "replaces:"


def parse_ratchet(text: str) -> dict[str, RatchetEntry]:
    """`key | reason [| replaces: <key> ...]` lines; `#` and blanks out.

    The one reader of every `key | reason` ratchet. The last field, when it
    opens with `replaces:`, names the keys the line takes over when an
    object is renamed; ratchet_added() decides whether that carry is
    allowed. Any other `|` stays part of the reason.

    >>> e = parse_ratchet("dp_b | renamed | replaces: dp_a dp_c\\n")["dp_b"]
    >>> e.reason, e.replaces
    ('renamed', ('dp_a', 'dp_c'))
    >>> parse_ratchet("# c\\ndp_x | a | b\\n")["dp_x"]
    RatchetEntry(reason='a | b', replaces=())
    """
    held: dict[str, RatchetEntry] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        key, *fields = (f.strip() for f in line.split("|"))
        replaces: tuple[str, ...] = ()
        if len(fields) > 1 and fields[-1].startswith(REPLACES):
            replaces = tuple(fields.pop()[len(REPLACES) :].split())
        held[key] = RatchetEntry(" | ".join(fields), replaces)
    return held


def read_ratchet(path: pathlib.Path) -> dict[str, RatchetEntry]:
    return parse_ratchet(_text(path)) if path.exists() else {}


def state_ratchet() -> dict[str, RatchetEntry]:
    return read_ratchet(STATE_RATCHET)


def state_roundtrips() -> list[str]:
    """Every serializable object is tested by the shared round trip.

    `DP_STATE_ROUNDTRIP_TEST` is where the state standard's claims are
    checked -- fidelity, the envelope reject, and (doppler#1471) that
    `get_state` writes EVERY byte of the blob it sizes. A check in a shared
    macro is only a gate for the objects that call it, and nothing required
    one to: acq's own round trips were hand-written, so the macro never saw
    the engine whose blob carried an unwritten ring tail -- the caller's
    heap, shipped along with the state to whichever pod restored it.

    Both sides are derived, nothing is registered: an object is serializable
    when its header declares `int <p>_set_state (`, and covered when a C test
    calls `DP_STATE_ROUNDTRIP_TEST (<p>, ...)`. What was uncovered when the
    rule arrived is ratcheted with a reason; the list may only shrink, and an
    entry that is covered, or no longer serializable, fails as stale.
    """
    have = serializable()
    if not have:
        return [
            f"found no `int <p>_set_state (` in {_rel(INC)} -- "
            "the scan did not run, so it has not passed"
        ]
    covered = roundtripped()
    held = state_ratchet()
    bad: list[str] = []
    for p in sorted(have - covered - set(held)):
        bad.append(
            f"{p}: serializable ({p}_set_state) but no C test calls "
            f"DP_STATE_ROUNDTRIP_TEST ({p}, ...) -- the shared round trip "
            "is what proves fidelity, the envelope reject and that every "
            "byte of the blob is written."
        )
    for p in sorted(set(held) & covered):
        bad.append(
            f"{_rel(STATE_RATCHET)}: '{p}' is now under "
            "DP_STATE_ROUNDTRIP_TEST -- the ratchet went stale. Delete the "
            "line."
        )
    for p in sorted(set(held) - have):
        bad.append(
            f"{_rel(STATE_RATCHET)}: '{p}' declares no "
            "_set_state -- the ratchet went stale. Delete the line."
        )
    return bad


#: A RATCHET: it may only shrink. See chunk_invariance().
CHUNK_RATCHET = ROOT / "scripts" / ".chunk-invariance-ratchet"
#: The harness a test uses to state the property, and the call that runs it.
CHUNK_HARNESS = "dp_chunk_inv.h"
#: Either harness states the property; a test calls one of the two.
CHUNK_CALL = re.compile(r"\b(?:dp_chunk_invariance|dp_call_independence)\s*\(")
#: A spec initializer that sets `.quiet` is a NEGATIVE CONTROL: it runs the
#: harness to see it fail. Its wiring proves nothing about the object, so it
#: earns no credit. Matched per initializer, so a file's positive specs still
#: count.
CHUNK_QUIET = re.compile(r"\.quiet\s*=\s*[1-9]")
#: The initializer of a `dp_ci_spec_t`, through its closing brace.
CHUNK_SPEC = re.compile(r"\bdp_ci_spec_t\s+\w+\s*=\s*\{")


def streaming() -> set[str]:
    """The serializable prefixes that also STREAM.

    Same population as the state rule (an object is stateful when its header
    declares `int <p>_set_state (`), narrowed to those whose header declares a
    call made repeatedly on consecutive pieces of one input:
    `<p>_step`, `<p>_steps*`, `<p>_execute*` or `<p>_push*`. An object that
    carries state across calls and streams is the one whose output can depend
    on where the calls fall.
    """
    text = "\n".join(
        strip_comments(_text(h)) for h in sorted(INC.rglob("*.h"))
    )
    return {
        p
        for p in serializable()
        if re.search(
            rf"\b{re.escape(p)}_(?:step|steps\w*|execute\w*|push\w*)\s*\(",
            text,
        )
    }


#: `.create = f` / `.process = (cast) f` in a `dp_ci_spec_t` initializer.
CHUNK_WIRED = re.compile(
    r"\.(?:create|process)\s*=\s*(?:\([^()]*(?:\([^()]*\)[^()]*)*\)\s*)?(\w+)"
)


def function_body(text: str, name: str) -> str:
    """The braces after `name (...)` where it is DEFINED, else ''."""
    for m in re.finditer(rf"\b{re.escape(name)}\s*\([^;{{}}]*\)\s*\{{", text):
        depth, i = 1, m.end()
        while i < len(text) and depth:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        return text[m.end() : i]
    return ""


def credited_specs(text: str) -> str:
    """The text of every POSITIVE `dp_ci_spec_t` initializer in `text`.

    A negative control (one that sets `.quiet`) is left out, so wiring an
    object into a harness it is meant to fail earns nothing. The wiring of the
    other specs in the same file still counts.
    """
    out = []
    for m in CHUNK_SPEC.finditer(text):
        depth, i = 1, m.end()
        while i < len(text) and depth:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        body = text[m.end() : i]
        if not CHUNK_QUIET.search(body):
            out.append(body)
    return "\n".join(out)


def chunk_tested() -> set[str]:
    """Every prefix a harness-driven test actually EXERCISES.

    A test counts when it includes the harness, calls `dp_chunk_invariance (`,
    and the prefix's API is called inside a function wired into the
    `dp_ci_spec_t` as `.create` or `.process` -- the code the harness runs
    under every partition. Merely mentioning `<p>_` in a test that carries the
    harness does not count: a helper elsewhere in the file would otherwise take
    an object off the ratchet without it ever being partitioned.
    """
    have = serializable()
    found: set[str] = set()
    for path in sources():
        if path.suffix != ".c":
            continue
        raw = _text(path)
        text = strip_comments(raw)
        if CHUNK_HARNESS not in raw or not CHUNK_CALL.search(text):
            continue
        wired = "\n".join(
            function_body(text, f)
            for f in set(CHUNK_WIRED.findall(credited_specs(text)))
        )
        # Credit each identifier to the LONGEST prefix it begins with, never
        # to every prefix it begins with: `dp_hbdecim_q15_execute` starts with
        # `dp_hbdecim_` too, and a test wiring only the q15 object must not
        # take `dp_hbdecim` off the ratchet without ever partitioning it.
        for ident in set(re.findall(r"\b[A-Za-z_]\w*", wired)):
            owners = [p for p in have if ident.startswith(p + "_")]
            if owners:
                found.add(max(owners, key=len))
    return found


def chunk_invariance() -> list[str]:
    """Every stateful streaming object has a chunk-invariance test.

    A streaming object's output must be a function of the INPUT STREAM, not
    of how it was split into calls. That was tested three times by hand
    (doppler_channel, wfm_synth, a resampler's split) and not at all for the
    rest, so a carry that is off by one at a chunk size nobody tried shipped.
    `native/tests/dp_chunk_inv.h` states the property once; this makes using
    it the default. Both sides are derived, nothing is registered. What
    lacked the test when the rule arrived is ratcheted; the list may only
    shrink -- an entry that is covered, or no longer a streaming object,
    fails as stale, and ratchet_added() fails one added since the merge base.

    A block transform has no partition of one stream to cut, so it is held to
    `dp_call_independence()` instead: each call against a fresh object, with a
    state checkpoint between calls. That test cannot be dodged by a streaming
    object, and no list is needed to catch one, because the carried state is
    what fails it: after call A the object's state is not the fresh state, so
    call B on it differs from B on a fresh object, and the checkpoint carries
    the difference across. A streaming object therefore needs no entry here;
    it is either credited by a test that passes, or red.
    """
    need = streaming()
    if not need:
        return [
            "found no serializable object that streams -- the scan did not "
            "run, so it has not passed"
        ]
    covered = chunk_tested()
    held = read_ratchet(CHUNK_RATCHET)
    rel = _rel(CHUNK_RATCHET)
    bad: list[str] = []
    for p in sorted(need - covered - set(held)):
        bad.append(
            f"{p}: serializable and streams, but no C test using "
            f"{CHUNK_HARNESS} (and calling dp_chunk_invariance) names "
            f"{p}_* -- its output must not depend on how the input is "
            "chunked. A dozen lines against the harness."
        )
    for p in sorted(set(held) & covered):
        bad.append(
            f"{rel}: '{p}' has the test now -- the ratchet went stale. "
            "Delete the line."
        )
    for p in sorted(set(held) - need):
        bad.append(
            f"{rel}: '{p}' is not a serializable streaming object -- the "
            "ratchet went stale. Delete the line."
        )
    return bad


#: The files that draw Gaussian noise from `dp_rng_test.h` (rule 6), each
#: with why: `<path> | reason`.
NOISE_LIST = ROOT / "scripts" / ".harness-noise"
NOISE_DRAW = re.compile(r"\bdp_(?:gauss|gauss64|cgauss)\s*\(")


def noise_draws() -> set[str]:
    """Every file across `RNG_DIRS` that draws Gaussian noise of its own."""
    return {
        _rel(path)
        for path in sources(*RNG_DIRS)
        if path.name != RNG_HOME
        and NOISE_DRAW.search(strip_comments(_text(path)))
    }


def harness_noise() -> list[str]:
    """Fail a file that draws its own Gaussian noise and is not listed.

    A file, not a call, is what is held: a listed one may draw again, and
    its noise is converted whole or not at all. An entry whose file draws
    none any more fails as stale, and ratchet_added() fails one added since
    the merge base.
    """
    held = read_ratchet(NOISE_LIST)
    drawing = noise_draws()
    where = _rel(NOISE_LIST)
    bad = [
        f"{rel}: draws its own Gaussian noise — use the library's "
        "dp_awgn_generate(), its level from dp_awgn_amplitude_for_snr(); "
        "for random input that is not noise, dp_uni() will do"
        for rel in sorted(drawing - set(held))
    ]
    bad += [
        f"{where}: '{rel}' has no reason"
        for rel, entry in sorted(held.items())
        if not entry.reason
    ]
    bad += [
        f"{where}: '{rel}' draws no noise of its own now — the list went "
        "stale. Delete the line."
        for rel in sorted(set(held) - drawing)
    ]
    return bad


def carry_refusals(
    before: Collection[str],
    now: Collection[str],
    carries: Mapping[str, tuple[str, ...]],
    live: Callable[[str], bool],
) -> dict[str, list[str]]:
    """Why each new key may NOT take over the keys it says it replaces.

    The one statement of the carry rule, for every list that may only
    shrink (ratchet_added, mutator_list_added). **A rename carries its
    line; nothing else does.** `carries` maps each key that is on the list
    now and was not at the base to the keys its line says it replaces. It
    is carried, with no reasons, only when all four hold:

    1. every replaced key was on the merge base's list (`before`);
    2. every replaced key is gone at head (`now`);
    3. no replaced key backs a second new key, so a carry can merge entries
       but never multiply them, and the list cannot grow by count;
    4. no replaced key is still `live` at head. Without it, an entry that
       was fixed could hand its line to a NEW one instead of the list
       shrinking: a fixed entry traded for a fresh exemption. What "live"
       means is the list's own (an object, a mutator), so the caller says.

    A key that replaces nothing has the plain reason: a list may only
    shrink. Every key in `carries` is in the result; an empty reason list
    is a carry that holds.

    >>> carry_refusals({"a", "b"}, {"ab"}, {"ab": ("a", "b")}, lambda k: False)
    {'ab': []}
    >>> carry_refusals({"a"}, {"a", "n"}, {"n": ()}, lambda k: False)
    {'n': ['the list may only shrink']}
    """
    backs = Counter(o for old in carries.values() for o in old)
    out: dict[str, list[str]] = {}
    for key, old in carries.items():
        why: list[str] = []
        if not old:
            why.append("the list may only shrink")
        else:
            if not_base := [o for o in old if o not in before]:
                why.append(f"it replaces {not_base}, not on the base's list")
            if kept := [o for o in old if o in now]:
                why.append(f"it replaces {kept}, still listed at head")
            if twice := [o for o in old if backs[o] > 1]:
                why.append(f"{twice} would back more than one new line")
            if alive := [o for o in old if live(o)]:
                why.append(
                    f"it replaces {alive}, still live at head (a fixed "
                    "entry is deleted, not traded)"
                )
        out[key] = why
    return out


def ratchet_added(path: pathlib.Path, base: str) -> list[str]:
    """Entries on the ratchet at `path` that the merge base with `base` lacked.

    The stale checks make a ratchet shrink; this stops it growing. Without it
    the file is the place a new object goes to be forgiven. Compared with the
    merge base for the reason ratchet() gives; a file that is new on this
    branch has no earlier list to have grown from. One helper for the state and
    chunk-invariance ratchets, so they cannot disagree about what "added" is.

    A new line may carry a rename (`| replaces: <old> ...`) under
    carry_refusals' four conditions; an object is live when its header still
    declares `<p>_set_state` (`serializable()`), the set both ratchets judge.
    """
    try:
        rev = resolve_base(ROOT, base)
    except BaseUnreadableError:
        raise LookupError(
            f"base ref {base!r} does not resolve.\n"
            "  A ratchet that cannot read its baseline has not passed."
        ) from None
    rel = _rel(path)
    then = show_at(ROOT, rev, rel)
    if then is None:
        return []
    before = parse_ratchet(then)
    now = read_ratchet(path)
    carries = {k: now[k].replaces for k in sorted(set(now) - set(before))}
    objects = serializable() if any(carries.values()) else set()
    return [
        f"{rel}: '{k}' ADDED -- {'; '.join(why)}; fix the cause "
        "(a test, a header) instead of forgiving it"
        for k, why in carry_refusals(
            before, now, carries, objects.__contains__
        ).items()
        if why
    ]


#: A RATCHET over a Python gate's list: src/doppler/tests/test_mutator_state.py
#: judges each entry against the probe, and mutator_list_added() stops the
#: list growing. The gate's own file is ``since`` for added_since_base.
MUTATOR_LIST = ROOT / "scripts" / ".mutator-state-exempt"
MUTATOR_GATE = "src/doppler/tests/test_mutator_state.py"


class MutatorEntry(NamedTuple):
    """One row of the mutator-state list."""

    key: str  #: `Class.c_function`
    verdict: str
    reason: str
    #: Keys this row takes over, for a rename (mutator_list_added); from a
    #: trailing `replaces: <key> ...` in the reason column, which is not
    #: part of `reason`.
    replaces: tuple[str, ...] = ()


#: A trailing `replaces: <key> ...` in a mutator row's reason column.
MUTATOR_REPLACES = re.compile(r"(?:^|\s)replaces:((?:\s+\S+)+)\s*$")


def parse_mutator_list(text: str) -> list[MutatorEntry]:
    """`key verdict reason [replaces: <key> ...]` rows, in file order.

    The one reader of that file's format: the gate imports it, and so does
    the growth check below. A list rather than a dict, so a key written
    twice reaches the gate as two entries and is refused there, instead of
    the second silently winning.

    >>> e = parse_mutator_list("A.b  C_ONLY  why; replaces: A.a\\n")[0]
    >>> e.key, e.verdict, e.reason, e.replaces
    ('A.b', 'C_ONLY', 'why;', ('A.a',))
    """
    out: list[MutatorEntry] = []
    for raw in text.splitlines():
        line = raw.strip()
        if line and not line.startswith("#"):
            key, *rest = line.split(None, 2)
            verdict = rest[0] if rest else ""
            reason = rest[1].strip() if len(rest) > 1 else ""
            replaces: tuple[str, ...] = ()
            if m := MUTATOR_REPLACES.search(reason):
                replaces = tuple(m[1].split())
                reason = reason[: m.start()].strip()
            out.append(MutatorEntry(key, verdict, reason, replaces))
    return out


def declared_functions() -> set[str]:
    """Every identifier a public header declares or defines as a function.

    The mutator list's liveness source for a carry: a row keyed
    `Class.c_function` names a live mutator while its C function is still
    in `native/inc`, the same headers `serializable()` reads.
    """
    call = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
    found: set[str] = set()
    for h in sorted(INC.rglob("*.h")):
        found.update(call.findall(strip_comments(_text(h))))
    return found


#: Verdicts a listed key may not move INTO: each says a value is lost or
#: cannot be judged, and relabelling an entry to one is forgiving a new
#: failure by an edit. A key moving OUT of these two never ran a probe
#: before, so where it lands is news, not growth.
MUTATOR_FAILING = frozenset({"LOST", "NONDETERMINISTIC", "CRASHES"})
MUTATOR_UNPROBED_BEFORE = frozenset({"NO_RECIPE", "C_ONLY"})


def mutator_list_added(base: str) -> list[str]:
    """What the mutator-state list GAINED since the merge base with `base`.

    The gate's stale checks make the list shrink; this stops it growing,
    so a PR that breaks a mutator cannot forgive it with an edit (#2085
    review). An entry is its (key, verdict), so two things are growth: a
    key the base did not hold, and a key that moved INTO a failing verdict
    (`UNPROBED` -> `LOST` after a regression is round 1's blocker done by
    relabelling). A move out of `NO_RECIPE` or `C_ONLY` is free: the probe
    newly ran. Asked through _gitbase.added_since_base, the one ratchet
    read: a list absent at the base holds nothing, unless the gate is new
    too. A list absent at HEAD is an error, not an empty list, or moving it
    would disarm this.

    A new key may carry a rename (`replaces: <old key>` ending the reason)
    under carry_refusals' four conditions; a key is live while its C
    function is still declared (`declared_functions()`) -- unless the new
    key names the SAME function: a class renamed around an unchanged C
    function is the one entry under a new name, not a fixed entry traded
    for a new one (#2752 step 4). One more, this list's own: **the verdict
    is unchanged across the carry**, so a rename cannot move a row into
    another verdict -- except out of `NO_RECIPE` or `C_ONLY`, which is free
    for the reason it is free above: the probe newly ran.
    """

    def pairs(text: str) -> list[tuple[str, str]]:
        return [(e.key, e.verdict) for e in parse_mutator_list(text)]

    rel = _rel(MUTATOR_LIST)
    if not MUTATOR_LIST.exists():
        raise LookupError(
            f"{rel} is missing at HEAD; {MUTATOR_GATE} reads it from this "
            "path (MUTATOR_LIST), so a ratchet over nothing has not passed."
        )
    try:
        added = added_since_base(
            ROOT,
            base,
            rel,
            pairs(_text(MUTATOR_LIST)),
            pairs,
            since=MUTATOR_GATE,
        )
        was = dict(pairs(show_at_base(ROOT, base, rel) or "")) if added else {}
    except BaseUnreadableError:
        raise LookupError(
            f"base ref {base!r} does not resolve.\n"
            "  A ratchet that cannot read its baseline has not passed."
        ) from None
    now = {e.key: e for e in parse_mutator_list(_text(MUTATOR_LIST))}
    new = sorted({k for k, _ in added if k not in was})
    carries = {k: now[k].replaces for k in new}
    funcs = declared_functions() if any(carries.values()) else set()
    carrier = {o: k for k, old in carries.items() for o in old}

    def live(o: str) -> bool:
        fn = o.partition(".")[2]
        return fn in funcs and fn != carrier[o].partition(".")[2]

    refused = carry_refusals(was, now, carries, live)
    for k, old in carries.items():
        if moved := [
            o
            for o in old
            if o in was
            and was[o] != now[k].verdict
            and was[o] not in MUTATOR_UNPROBED_BEFORE
        ]:
            refused[k].append(
                f"it replaces {moved} under another verdict "
                f"({', '.join(was[o] for o in moved)} -> {now[k].verdict}); "
                "a rename keeps the verdict"
            )
    bad = [
        f"{rel}: '{k}' ADDED -- {'; '.join(why)}; make the blob carry the "
        "value instead of forgiving it"
        for k, why in refused.items()
        if why
    ]
    for key, verdict in sorted(set(added)):
        before = was.get(key)
        if before is None:
            continue  # a new key: judged by the carry above
        if (
            verdict in MUTATOR_FAILING
            and before not in MUTATOR_UNPROBED_BEFORE
        ):
            bad.append(
                f"{rel}: '{key}' moved {before} -> {verdict} -- a move into "
                "a failing verdict is growth; fix the cause"
            )
    return bad


IGNORE = TESTS / ".assertion-ratchet-ignore"

# What counts as an assertion, on either side of the migration. Both sets are
# counted the same way -- per line, skipping `#define` -- so the comparison is
# between call sites, never between a definition and a call.
OLD_ASSERT = re.compile(r"(?<![A-Za-z0-9_])CHECK\w*\s*\(")
NEW_ASSERT = re.compile(
    r"(?<![A-Za-z0-9_])(DP_CHECK|DP_REQUIRE|DP_CHECK_MSG|DP_REQUIRE_MSG"
    r"|DP_CHECK_NEAR|DP_RECORD_FAIL|DP_STATE_ROUNDTRIP_TEST)\s*\("
)


def unreported_checks() -> list[str]:
    """Fail a test that accumulates failures and never reports them.

    `DP_CHECK` counts into `dp_test_fails_` and returns; only `DP_TEST_END`
    turns that counter into a non-zero exit. A file that ends with its own
    `printf ("... OK ...")` and `return 0` therefore runs every check,
    records every failure, and exits 0 — so each of its `DP_CHECK`s is
    decoration, and `ctest` reports the test as passing while it asserts
    nothing that can fail.

    Measured, not hypothetical, and in both of the ways it bites.
    `test_frame_meter_core.c` shipped 3 `DP_CHECK`s that could not fail.
    `test_wfm_frame.c` had none — it asserted entirely through `DP_REQUIRE`,
    which does return 1 — so its epilogue was latent rather than broken, and
    it went off the moment 12 `DP_CHECK`s were added to it. That is the worse
    half: the file looked fine, and writing an ordinary assertion into it
    produced an assertion that could not fail.

    Found by sabotage, not by review — making `preamble_reps = 0` emit a
    preamble instead of nothing changed the layout and every test still
    passed. It is exactly the shape `DP_TEST_END`'s own "ASSERTED NOTHING"
    guard exists to catch and cannot, because a file that never calls it
    never runs that guard either.

    `DP_REQUIRE` is not affected: it returns 1 on the spot. So the rule is
    narrow — a file using the ACCUMULATING flavour must end by reporting the
    accumulator — and it is absolute rather than a ratchet, because after
    the fix the count is zero.

    Registration-free: derived by scanning, so a new test written from an old
    template is covered the moment it lands.
    """
    bad: list[str] = []
    for path in sources():
        if path.suffix != ".c":
            continue
        text = strip_comments(_text(path))
        if not re.search(r"\bDP_CHECK\w*\s*\(", text):
            continue
        if "DP_TEST_END" in text:
            continue
        n = len(re.findall(r"\bDP_CHECK\w*\s*\(", text))
        bad.append(
            f"{_rel(path)}: {n} DP_CHECK(s) and no "
            f"DP_TEST_END — the failure counter is never reported, so "
            f"none of them can fail the test"
        )
    return bad


def count_assertions(text: str) -> int:
    n = 0
    for line in text.splitlines():
        if re.match(r"\s*#\s*define", line):
            continue
        n += len(OLD_ASSERT.findall(line)) + len(NEW_ASSERT.findall(line))
    return n


def ratchet(base: str) -> list[str]:
    """Fail any test file that has fewer assertions than `base` has.

    `base` is resolved to the **merge base** with the working tree, not
    taken as given. The question this gate asks is "did THIS branch remove
    assertions", and the only honest baseline for that is where the branch
    started. Compared against the tip of `origin/main` instead, a branch
    that is merely BEHIND fails for assertions someone else ADDED --
    naming a file the branch never touched, with a message that says a
    test lost coverage.

    Measured twice on one branch: `test_mpsk_receiver_core.c` at -13 while
    `main` was 19 commits ahead, then `test_mpsk_core.c` at -10 after a
    soft-demapping commit landed 30 commits ahead. Neither file had been
    edited on the branch. Both cleared by rebasing, which is the tell: a
    gate whose verdict changes when you rebase is measuring the gap to
    `main`, and `git` already reports that.

    The cost of getting this wrong is not the false alarm, it is the habit
    it teaches -- a gate that cries wolf for a reason unrelated to the diff
    trains the reader to rebase-and-ignore, which is exactly how a REAL
    lost assertion would slip past. The ratchet's own docstring says a
    suite can go green while covering less; a ratchet can go red while
    nothing was lost, and that is the same defect from the other side.

    Falls back to `base` itself when no merge base exists (unrelated
    histories, a shallow clone that fetched only a tip): a baseline that
    cannot be computed is not silently skipped.
    """
    ref = base
    try:
        base = resolve_base(ROOT, ref)
    except BaseUnreadableError:
        raise LookupError(
            f"base ref {ref!r} does not resolve.\n"
            "  A ratchet that cannot read its baseline has not passed, so\n"
            "  this is a failure rather than a skip — but it is NOT a lost\n"
            "  assertion, and reporting it as one sends the reader hunting\n"
            "  a regression that is not there.\n"
            "  Fetch it:  git fetch --no-tags --depth=1 origin \\\n"
            "               +refs/heads/main:refs/remotes/origin/main"
        ) from None
    shown = f"the merge base with {ref} ({base[:9]})" if base != ref else ref

    # Two forms, and the difference matters. A bare `<file>  <reason>` is a
    # permanent, unbounded excuse -- the file's ratchet is off from then on,
    # for any future drop. A `<file> -> <dest>  <reason>` says the assertions
    # MOVED, and is checked: `dest` must have gained at least what `file`
    # lost, over the same base. A move is the common case (splitting one
    # object's tests out of another's) and it is not a removal, so writing it
    # as one both lies in the ignore file and disarms a ratchet that should
    # stay armed.
    #
    # A move may also carry `removes=N` right after the destination: N of the
    # lost assertions pinned something deleted in the same change, and the
    # rest moved. It excuses N and no more, so the ratchet stays armed on
    # both files -- the bare form would switch this file's off for good.
    excused: dict[str, tuple[str | None, int, str]] = {}
    if IGNORE.exists():
        for line in _text(IGNORE).splitlines():
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            name, _, rest = line.partition(" ")
            rest = rest.strip()
            dest, removed = None, 0
            if rest.startswith("-> "):
                dest, _, rest = rest[3:].partition(" ")
                rest = rest.strip()
                m = re.match(r"removes=(\d+)\s", rest + " ")
                if m:
                    removed = int(m.group(1))
                    rest = rest[m.end() :]
            excused[name] = (dest, removed, rest.strip())

    listing = ls_tree_at(ROOT, base, "native/tests/")

    def at_base(rel: str) -> int:
        """Assertion count for a repo-relative path at the base ref. A file
        the base does not have counts zero, which is what a move into a
        brand-new file needs."""
        text = show_at(ROOT, base, rel)
        return 0 if text is None else count_assertions(text)

    def moved_to(name: str) -> pathlib.Path | None:
        """The one file named `name` anywhere under native/tests/, or None.

        A test that moved directories (jm's mirrored layout put each under
        `native/tests/<obj>/`) keeps its name, so a file missing at its base
        path is looked up by name. Without this every moved file was
        skipped as a deletion, and the ratchet compared nothing across the
        move -- exactly when a badly resolved rebase can drop assertions.
        """
        hits = sorted(TESTS.rglob(name))
        return hits[0] if len(hits) == 1 else None

    bad = []
    for rel in (f for f in listing if f.endswith(".c")):
        was = show_at(ROOT, base, rel)
        if was is None:
            continue
        now = ROOT / rel
        if not now.exists():
            found = moved_to(pathlib.Path(rel).name)
            if found is None:
                continue  # deletion is a visible act, not a silent loss
            now = found
        before, after = (
            count_assertions(was),
            count_assertions(_text(now)),
        )
        if after >= before:
            continue
        key = pathlib.Path(rel).name
        if key not in excused:
            bad.append(
                f"{rel}: {before} assertions at {shown}, {after} here "
                f"(-{before - after})"
            )
            continue
        dest, removed, _why = excused[key]
        if dest is None:
            continue  # stated, permanent removal
        drel = f"{_rel(TESTS)}/{dest}"
        dpath = ROOT / drel
        if not dpath.exists() and (hit := moved_to(dest)) is not None:
            # The destination is named bare and may have moved since.
            dpath = hit
        if not dpath.exists():
            bad.append(
                f"{rel}: excused as moved to {dest}, which does not exist"
            )
            continue
        lost_here = before - after
        moved = lost_here - removed
        # The base had the destination at ONE of the two paths (flat, or
        # where it sits now), so the other reads zero and the sum is it.
        here = _rel(dpath)
        then = at_base(drel) + (at_base(here) if here != drel else 0)
        gained = count_assertions(_text(dpath)) - then
        if gained < moved:
            bad.append(
                f"{rel}: -{lost_here} assertions ({removed} stated removed), "
                f"excused as moved to {dest} — but {dest} gained only "
                f"{gained} since {shown}, so {moved - gained} went nowhere"
            )
    return bad


#: A raw stderr write in a test. dp_test.h is the one place the write may
#: live: DP_TEST_ERR wraps it with the stdout flush that keeps diagnostics in
#: order (#2050).
RAW_STDERR = re.compile(r"fprintf\s*\(\s*stderr\b")


def raw_stderr() -> list[str]:
    """Every raw stderr write in native/tests/**/*.c, except dp_test.h."""
    hits: list[str] = []
    for path in sorted(TESTS.rglob("*.c")):
        if path == HEADER:
            continue
        for number, line in enumerate(_text(path).splitlines(), 1):
            if RAW_STDERR.search(line):
                hits.append(f"{_rel(path)}:{number}: {line.strip()}")
    return hits


def main() -> int:
    # An empty result set is not a pass, in either half of this gate. The
    # glibc gate went green on a missing .so and the C tarball gate on an
    # empty tarball; both looked exactly like this code path.
    for required in (HEADER, TESTS / RNG_HOME):
        if not required.exists():
            print(
                f"check_tests_ssot: {required} is missing — nothing to "
                "enforce,"
            )
            print("  so this gate has not run, so it has not passed.")
            return 1

    macros, funcs = provided()
    if not macros or not funcs:
        print("check_tests_ssot: parsed NO names out of the dp_*.h")
        print("  family — the scan found nothing, so it did not run.")
        return 1

    # The family glob must actually reach the founding members. A glob that
    # silently misses one leaves this gate reporting a healthy count while
    # covering less than it used to -- which is what `dp_*_test.h` did to
    # `dp_test.h`, and is the same smaller-denominator failure the assertion
    # ratchet below exists to catch.
    for anchor, macro in (
        ("dp_test.h", "DP_CHECK"),
        (RNG_HOME, "DP_RNG_TWO_PI"),
    ):
        if macros.get(macro) != anchor:
            print(
                f"check_tests_ssot: {macro} is not attributed to {anchor} — "
                "the family"
            )
            print("  glob is not reaching it, so this gate covers less than")
            print("  it claims. Not a pass.")
            return 1

    owners = {p.name for p in family()}
    bad: list[str] = []

    # A tracked test may not include the GITIGNORED harness. `jm apply`
    # materialises `native/tests/jm_test.h` as a create-only file, so a
    # scaffold that includes it compiles on the machine that ran apply and
    # nowhere else -- the header is in .gitignore, so CI checks out a tree
    # where it does not exist. Measured: six generated module tests landed
    # this way and every build job failed with `jm_test.h: No such file or
    # directory`, while the full local gate set was green.
    #
    # The docstring on _tracked() has claimed since it was written that
    # "this gate is what makes that true". It was not: _tracked() only
    # kept the untracked header out of its OWN scan. This is the check
    # that makes the sentence true.
    for path in sources():
        for n, line in enumerate(_text(path).splitlines(), 1):
            if re.match(r'\s*#\s*include\s*"jm_test\.h"', line):
                bad.append(
                    f"{_rel(path)}:{n}: includes jm_test.h, "
                    "which is gitignored — it exists only on a machine "
                    "that ran `jm apply`, so this builds here and fails "
                    "in CI. Use dp_test.h (DP_CHECK / DP_TEST_END)."
                )

    for path in sources():
        # A family header legitimately defines what it owns. It must still not
        # re-define what a SIBLING owns, so only its own names are skipped.
        mine = path.name if path.name in owners else None
        for n, line in enumerate(_text(path).splitlines(), 1):
            m = re.match(r"\s*#\s*define\s+(\w+)", line)
            if m:
                name = m.group(1)
                if name in macros and macros[name] != mine:
                    bad.append(
                        f"{_rel(path)}:{n}: re-defines "
                        f"{name}, which {macros[name]} provides"
                    )
                elif ASSERTION_LIKE.match(name):
                    bad.append(
                        f"{_rel(path)}:{n}: defines its own "
                        f"assertion {name} — use DP_CHECK / DP_REQUIRE"
                    )
                elif name in RETIRED:
                    bad.append(
                        f"{_rel(path)}:{n}: {name} was "
                        f"retired — use dp_nearf / dp_cnearf"
                    )
            m = re.match(
                r"\s*(?:static\s+)?(?:inline\s+)?\w[\w \t*]*?(\w+)\s*\($",
                line.rstrip(),
            )
            fn = re.match(r"^(\w+)\s*\(", line)
            for cand in (
                m.group(1) if m else None,
                fn.group(1) if fn else None,
            ):
                if cand in RETIRED:
                    bad.append(
                        f"{_rel(path)}:{n}: re-implements "
                        f"{cand} — it was retired"
                    )
                elif cand in funcs and funcs[cand] != mine:
                    bad.append(
                        f"{_rel(path)}:{n}: re-implements "
                        f"{cand} — {funcs[cand]} exports it"
                    )

    bad += private_assertions()
    bad += generators()
    bad += double_draws()
    bad += bits_as_flags()
    bad += harness_noise()
    bad += unreported_checks()
    bad += state_roundtrips()
    bad += chunk_invariance()

    if bad:
        print("check_tests_ssot: the shared harness is the single definition.")
        for b in bad:
            print(f"  {b}")
        print(f"\n  {len(bad)} violation(s). See native/tests/README.md.")
        return 1

    base = None
    for i, a in enumerate(sys.argv):
        if a == "--base" and i + 1 < len(sys.argv):
            base = sys.argv[i + 1]
    try:
        lost = ratchet(base) if base else []
        added = (
            ratchet_added(STATE_RATCHET, base)
            + ratchet_added(CHUNK_RATCHET, base)
            + ratchet_added(NOISE_LIST, base)
            + mutator_list_added(base)
            if base
            else []
        )
    except LookupError as exc:
        print(f"check_tests_ssot: {exc}")
        return 1
    if added:
        print("check_tests_ssot: a ratchet GREW.")
        for line in added:
            print(f"  {line}")
        return 1
    if lost:
        print("check_tests_ssot: a test file LOST assertions.")
        for line in lost:
            print(f"  {line}")
        print("\n  A suite can go green while covering less. If a removal is")
        print("  deliberate, list the file in")
        print(f"  {_rel(IGNORE)} with the reason.")
        return 1

    raw = raw_stderr()
    if raw:
        print("check_tests_ssot: a test writes stderr directly.")
        for line in raw:
            print(f"  {line}")
        print("\n  A raw fprintf(stderr) can land out of order against the")
        print("  stdout buffer (#2050). Write the line with DP_TEST_ERR, the")
        print("  macro in native/tests/dp_test.h that flushes stdout first.")
        return 1

    scanned = len([p for p in sources() if p.suffix == ".c"])
    # Say what was SCANNED and what is RATCHETED, not just "no private RNG".
    # That line printed unqualified while four validation harnesses rolled
    # their own, because the scan had never looked outside native/tests --
    # a summary that names its scope cannot make that claim again, and a
    # summary that names the ratchet count cannot read as zero.
    rng_scanned = len(sources(*RNG_DIRS))
    held = sum(
        1
        for raw in (
            _text(RNG_RATCHET).splitlines() if RNG_RATCHET.exists() else []
        )
        if raw.strip() and not raw.strip().startswith("#")
    )
    dirs = ", ".join(_rel(d) for d in RNG_DIRS)
    print(
        f"check_tests_ssot: OK — {scanned} tests, "
        f"{len(macros)} macros and {len(funcs)} helpers owned by "
        f"{len(family())} dp_*.h harness headers"
    )
    print(
        f"  randomness: {rng_scanned} file(s) across {dirs} — no new "
        f"private RNG"
        + (
            f", {held} ratcheted (may only shrink)"
            if held
            else ", and none held on the ratchet"
        )
    )
    print(
        f"  noise: {len(read_ratchet(NOISE_LIST))} file(s) draw their own "
        "Gaussian noise, all listed (may only shrink)"
    )
    have = serializable()
    print(
        f"  state: {len(have)} serializable object(s), "
        f"{len(have & roundtripped())} under DP_STATE_ROUNDTRIP_TEST, "
        f"{len(state_ratchet())} ratcheted (may only shrink)"
    )
    need = streaming()
    print(
        f"  chunk: {len(need)} streaming serializable "
        f"object(s), {len(need & chunk_tested())} under {CHUNK_HARNESS}, "
        f"{len(read_ratchet(CHUNK_RATCHET))} ratcheted (may only shrink)"
    )
    if base:
        print(f"  assertions: no file lost any vs the merge base with {base}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
