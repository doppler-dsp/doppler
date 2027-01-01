# doppler's C test harness

Every `test_*.c` here is a plain C program: it asserts, it counts, it exits
non-zero if anything failed. An object's test sits in a directory named for
it, mirroring its header (`native/tests/fir/` beside
`native/inc/doppler/fir/`, jm's `layout = "mirrored"`); the harness headers
and the tests of the top-level `dp_*.h` stay here at the root. CTest runs them. There is no framework, and the
shared parts live in the `dp_*_test.h` family rather than in each file.

## The family

| header                | owns                                                                |
| --------------------- | ------------------------------------------------------------------- |
| `dp_test.h`           | **assertions, the counters, the epilogue** — everything below       |
| `dp_rng_test.h`       | **randomness**: the generator, the uniforms, the Gaussians          |
| `dp_state_test.h`     | the serialize → restore → reject round trip; every byte written     |
| `dp_tlm_place_test.h` | an object's telemetry is on the input sample its event fell on      |
| `dp_tx_test.h`        | stimulus: one shaped symbol stream, one place                       |
| `dp_dsss_test.h`      | stimulus: the code-spread BPSK capture, fixed or ramped             |
| `dp_air_test.h`       | stimulus: emitters on the air at any input rate, and their truth    |
| `dp_truth_test.h`     | a scene's truth, and the loops' errors, beside a receiver's records |
| `dp_edge_test.h`      | the DSSS symbol clock's edges in integers, for its tests            |
| `dp_live_test.h`      | live values: emitters with known frames, a look into a message      |
| `dp_s415_test.h`      | the 415.1-B-1 point, once: geometry, receiver, pool, the draw       |
| `dp_sym_test.h`       | truth-free symbol-quality verdicts for receiver tests               |
| `dp_ber_test.h`       | error-rate measurement: settling, alignment, sampling, the CI       |
| `dp_mf_test.h`        | matched-filter fixtures (RRC-BPSK on a carrier, EVM)                |
| `dp_frame_test.h`     | the named frame set — what a framed stimulus transmits              |
| `dp_cadu_test.h`      | one CCSDS TM frame coded in the standard's order, no description    |
| `dp_rx_test.h`        | **the receiver instrument**: one struct, one run, every receiver    |
| `dp_nats_test.h`      | the live-broker fixture: reachable?, a unique subject, the settle   |
| `dp_round_test.h`     | two readings of one polyphase arm, against a dot product's rounding |
| `dp_wlan_ref_test.h`  | one 802.11 non-HT PPDU from its PSDU, and samples compared with it  |
| `dp_tmpdir_test.h`    | the scratch directory, `dp_test_tmpdir()`; `dp_test.h` includes it  |
| `dp_thread_test.h`    | separate instances on separate threads give the serial bytes        |
| `dp_consumed_test.h`  | a converter's `_consumed()` against its room and its memory         |

`dp_test.h` is the one every other member depends on. Include it first;
include the others as the test needs them.

`dp_rx_test.h` is the odd one out and is used differently from the rest: it
does not supply a piece, it runs the whole measurement. If what you have is a
receiver, start at
[Measuring a Receiver](../../docs/dev/contributing/measuring-a-receiver.md) rather than
here — you write an adapter, not a harness.

Before a test places received symbols against the truth, read
[Aligning a record that has no frame](../../docs/dev/contributing/measuring-a-receiver.md#aligning-a-record-that-has-no-frame):
the lag is detected or refused, never the best of a few.

## The family tests itself

Every member has a self-test, registered in CTest and run by `make test`:

| member                | its own test                                               |
| --------------------- | ---------------------------------------------------------- |
| `dp_test.h`           | `test_dp_test.c`, `test_dp_test_end.c`                     |
| `dp_rng_test.h`       | `test_dp_rng.c`                                            |
| `dp_state_test.h`     | `test_dp_state.c`                                          |
| `dp_tlm_place_test.h` | `test_dp_tlm_place.c`                                      |
| `dp_tx_test.h`        | `test_dp_tx.c`                                             |
| `dp_dsss_test.h`      | `test_dp_dsss.c`                                           |
| `dp_air_test.h`       | `test_dp_air.c`                                            |
| `dp_truth_test.h`     | none: the async receiver report's §2.12 reads its code     |
| `dp_edge_test.h`      | `test_dp_edge.c`                                           |
| `dp_pass_test.h`      | `test_dp_pass.c`                                           |
| `dp_live_test.h`      | `test_dp_live_core.c`, `test_dp_live_async_dsss.c`         |
| `dp_s415_test.h`      | `test_dp_air.c` §0, `test_dp_s415_draw.c`                  |
| `dp_sym_test.h`       | `test_dp_sym.c`                                            |
| `dp_ber_test.h`       | `test_dp_ber.c`                                            |
| `dp_mf_test.h`        | `test_dp_mf.c`                                             |
| `dp_frame_test.h`     | `test_dp_frame.c`                                          |
| `dp_cadu_test.h`      | `test_ccsds_tm_frame.c`, section 15                        |
| `dp_round_test.h`     | `test_dp_round.c`                                          |
| `dp_wlan_ref_test.h`  | the controls in `test_wlan_core.c`, section 13             |
| `dp_thread_test.h`    | `test_dp_thread.c`                                         |
| `dp_tmpdir_test.h`    | none: a constant on POSIX, used by every scratch-file test |
| `dp_rx_test.h`        | `test_dp_rx.c`: the per-frame scorer only                  |
| `dp_consumed_test.h`  | none: each user's sabotages, named at its call             |

This is not symmetry for its own sake. These headers decide what every other
test in the directory *means*, so their failure mode is not a red suite but a
**green** one: a `DP_CHECK` that stops recording failures turns 97 files into
programs that run to completion and report success. Writing the self-tests
found four defects that review had not — among them a `DP_STATE_ROUNDTRIP_TEST`
that checked what `set_state` returned and never that the restored object
carried the state, which 31 call sites rested on.

Two techniques recur, and are worth copying if you add a member:

- **To assert that an assertion FAILS**, observe `dp_test.h`'s counters rather
    than an exit status — snapshot, run the check that is meant to fail,
    measure the deltas, restore. The deliberate failure never reaches the
    verdict.
- **Capture stderr rather than muting it.** Muting keeps fake `FAIL` lines out
    of a passing test's log; capturing also pins the diagnostic, and a check
    that records a failure but prints nothing useful is still broken.

## Assertions

Two failure semantics, because both are legitimate and the codebase used
both. The names are the ones Catch2 and doctest use for the same split:

| macro                        | on failure                                    |
| ---------------------------- | --------------------------------------------- |
| `DP_CHECK(cond)`             | report, count it, **carry on**                |
| `DP_REQUIRE(cond)`           | report, count it, **`return 1` immediately**  |
| `DP_CHECK_MSG(cond, msg)`    | as `DP_CHECK`, with your wording              |
| `DP_REQUIRE_MSG(cond, msg)`  | as `DP_REQUIRE`, with your wording            |
| `DP_REQUIRE_FMT(cond, ...)`  | the same, wording and arguments as `printf`   |
| `DP_REQUIRE_EXIT(cond, ...)` | as `DP_REQUIRE_FMT`, and `exit (1)`           |
| `DP_CHECK_NEAR(a, b, tol)`   | as `DP_CHECK`, printing both values and tol   |
| `DP_RECORD_FAIL()`           | count a failure you already reported yourself |

Reach for `DP_CHECK` by default — you learn about all ten broken cases in one
run instead of the first. Reach for `DP_REQUIRE` when the checks below would
be unsafe: a `create()` that returned NULL, a buffer that failed to allocate.

Prefer the condition forms over the `_MSG` ones. `#cond` is stringified by the
preprocessor and cannot go stale; a hand-written sentence can, and did.

## Ending a test

```c
int
main (void)
{
  thing_t *t = thing_create ();
  DP_REQUIRE (t != NULL);
  DP_CHECK (thing_size (t) == 3);
  DP_CHECK (dp_nearf (thing_gain (t), 0.5f, 1e-6f));
  thing_destroy (t);
  DP_TEST_END ("test_thing_core");
}
```

`DP_TEST_END` **must be the last statement of `main`**, and that is not a
style rule. The shape it replaced was a hand-written
`if (_fails) { ...; return 1; } printf ("... PASSED"); return 0;`, and in 20
files that block had drifted to sit *before* later assertions — so 75 checks
printed `FAIL` and the test still exited 0. Because `DP_TEST_END` reports and
returns, nothing can be appended after it.

It also fails a test that asserted **nothing**. A body that is `#if 0`-ed out,
or a loop that never ran, otherwise exits 0 and reads as passing forever.

## Comparisons and tolerances

```c
dp_nearf  (a, b, tol)   /* float           */
dp_near   (a, b, tol)   /* double          */
dp_cnearf (a, b, tol)   /* float complex   */
dp_cnear  (a, b, tol)   /* double complex  */
```

Four names rather than one because doppler is C99 — no `_Generic`, the same
reason the C library spells `fabsf` and `fabs` separately.

**Tolerance is always an argument.** It is a property of the measurement, not
of the comparison: a CF32 round-trip and a double-precision spectral estimate
do not share an epsilon, and the suite's per-file `TOL` constants deliberately
range from `1e-3f` to `1e-12`. Keep yours at the call site or in your file;
never push one into `dp_test.h`.

## Randomness

A test's data bits come from `dp_rng_test.h`. Its Gaussian noise comes from
the library: `dp_awgn_generate()`, at the level `dp_awgn_amplitude_for_snr()`
gives. The same holds for the harnesses in `native/validation/`.

The files that drew their noise from `dp_gauss` or `dp_cgauss` when that rule
arrived are on [`scripts/.harness-noise`](../../scripts/.harness-noise), each
with its reason. `make lint` refuses a new one, and the list may only shrink.
The scales differ: `dp_cgauss` has `E|z|^2 = 1`, and `awgn`'s amplitude is the
standard deviation of one component.

```c
uint32_t st = 12345u;              /* the seed is yours, and explicit */
int   b = dp_bit (&st);            /* +-1                             */
double u = dp_uni (&st);           /* (0, 1]                          */
double g = dp_gauss (&st);         /* N(0, 1)                         */
float complex z = dp_cgauss (&st); /* E|z|^2 = 1, 0.5 per component   */
```

`dp_xs32` is the generator itself; `dp_xs64` / `dp_uni64` / `dp_gauss64` are
the 64-bit width, which exists so `test_dp_ber.c` can measure into the tail of
the error-rate curve with a full 53-bit mantissa.

**`dp_cgauss` is not `dp_gauss() + I * dp_gauss()`.** It draws two words and
uses both Box-Muller branches, landing at `E|z|^2 = 1` — so a caller scaling
by `sigma` gets noise power `sigma^2`. The sum form draws four, discards half
of them, and lands at unit variance *per component*, which is twice the power.
Both are defensible readings of "complex Gaussian", which is precisely why the
one this suite uses is a function rather than a convention.

Twenty copies of the xorshift step and five of `gauss` accumulated before this
header existed, and one of the five was a half-finished edit that delivered
mean +0.056 and variance 1.115 while claiming N(0, 1). Nothing failed —
`test_costas_core.c` ran its only AWGN test 0.47 dB hot on biased,
heavy-tailed noise for as long as the copy existed. A private generator cannot
be wrong in a way anything notices, so `make lint` rejects a new one: an
inline xorshift, an inline linear-congruential step, a hand-written
Box-Muller, or either uniform mapping fails `tests-ssot` outside
`dp_rng_test.h`.

That rule covers **`native/validation/` too**, and it did not until it was
widened — while the gate's summary line said `no private RNG` without
qualification, over four harnesses that had one. A validation harness is
where a private generator does the most damage, because it *reports* a
number rather than asserting a bound: there is no margin to absorb a wrong
generator, and no failure. All four were bit-exact and were migrated rather
than excused, so for those shapes the rule stays absolute in both
directories.

`test_dp_rng.c` pins it. The integer streams are compared bit-for-bit against
recorded vectors; the Gaussians are checked to a tolerance and then measured
(mean, variance, two-sigma tail, and `E|z|^2`). The split is not fussiness —
`log`, `cos` and `sin` are libm, libm is not correctly rounded by any
standard, and the arm64 and macOS runners return their own last ulp. Pinning a
Gaussian's bits would be a flaky test wearing a strict one's clothes.

## Where a new helper goes

- **Used by one test** → keep it `static` in that test. Not everything shared
    by two files wants to be shared by all of them.
- **A measurement or verdict several suites need** → the matching family
    header above, or a new `dp_<topic>_test.h` if it is genuinely a new topic.
- **An assertion or a counter** → `dp_test.h`, and only after asking whether
    an existing macro composes into it.
- **A distribution or a generator** → `dp_rng_test.h`, always, even for one
    caller. Nothing else in this directory may hold one, and the gate enforces
    that rather than trusting this bullet.

What does *not* go here: a per-object test that happens to share a name with
another one. `test_state_roundtrip` is defined in six files with six different
bodies — each drives its own object's split-stream resume. Same property,
different test. Consolidating those would delete coverage, not duplication.

`make_signal` is the same trap one level up. It is defined in eight files, and
only two of those were one function written twice (the DSSS pair, now
`dp_dsss_test.h`). The other six build genuinely different signals that happen
to share a name: a tone times NRZ data, an M-PSK stream with a frequency ramp,
a carrier-free spread signal at code rate, an RC-shaped stream at a timing
offset. Count implementations, not names.

## Gates

`make lint` runs `tests-ssot`, which enforces three things.

**One definition.** A test may not re-define anything the family already
provides, nor roll its own `CHECK`/`REQUIRE`/`EXPECT`/`ASSERT`. The forbidden
set is derived from every `dp_*.h` here on every run, so a name added to any
member — or a whole new member — is covered without touching the checker. This
exists because 90 copies of `CHECK` in six incompatible variants accumulated
under a convention that was already written down — a note in a README is not a
control.

**No private randomness.** An inline xorshift, an inline linear-congruential
step, a hand-written Box-Muller, or either of the two uniform mappings fails
the gate anywhere but `dp_rng_test.h` — across `native/tests/` **and**
`native/validation/`, which is the one rule in this gate that reaches outside
this directory. `check_stimulus_sources.py` deliberately declines this check
at repo scale, where hand-rolled noise hits 72 files and a ratchet that large
is noise; here the xorshift and Box-Muller count is zero, so it is a rule.

The exception is `scripts/.private-rng-ratchet`, which holds the four inline
LCG streams the newer idiom found on its first run. Migrating those moves
their streams and therefore the numbers measured against them, so they are
listed with a reason. **It may only shrink**, and an entry matching nothing
is a failure rather than a tidy-up.

**No two draws from one state in one expression.** Also both directories.
The two calls are indeterminately sequenced, so gcc and clang pick different
orders and the same seed yields different noise per job. Widening the scan
found one live in `rx_dynamics.c` — invisible until then, because the check
follows `dp_*` draws and that file's generator chain was private all the way
down. A private generator does not just risk being wrong; it hides the other
rules from the code that uses it.

**No silent loss of coverage.** No `native/tests/**/*.c` may end up with fewer
assertions than `$(ASSERT_BASE)` (default `origin/main`) has. A migration or a
badly resolved rebase can drop assertions while everything stays green: the
file compiles, the survivors pass, `ctest` reports 100%. Read the count, not
the percentage. This consolidation itself dropped **43 assertions across three
files** — cut before `feat(telemetry)` reached `main` — and only one of the
three was visible to review; the other two were found by counting.

Deliberate removals go in `native/tests/.assertion-ratchet-ignore` with a
reason. Deleting a whole file needs no entry: a deletion is visible in the
diff, which is exactly what the silent case is not.

**Every serializable object takes the shared round trip.** An object whose
header declares `int <p>_set_state (` must have a C test calling
`DP_STATE_ROUNDTRIP_TEST (<p>, a, b)`, which is what checks fidelity, the
envelope reject, and that `get_state` writes every byte of the blob it sizes.
That last check is new: `acq`'s hand-written round trips `memcmp`'d two fresh
`malloc`s, which agree on zeroed pages, so its unwritten ring tail went unseen
(doppler#1471). The 30 objects outside the macro when the rule arrived are in
`scripts/.state-roundtrip-ratchet`, which may only shrink (doppler#1475).

**A composition whose child grows takes the shrunk-blob pin.** A child that
gains a field bumps its own version, and its parents keep theirs: they sum
their children's sizes, so a parent blob from before the growth carries the
parent's current version and an envelope the growth smaller.
`DP_STATE_SHRUNK_TEST (<p>, s, gone)` builds that blob from the parent's own
and checks that `set_state` refuses it by its size, leaves the instance
untouched and still takes the real blob. `test_despreader_core.c` rebuilds
Costas's pre-growth layout exactly once; the other parents take the macro.

## The one exception

`examples/downstream-jm/native/tests/` keeps its own `CHECK`. That is a
separate downstream project demonstrating what consuming doppler looks like
from outside, so it cannot reach into this directory — and should not.
