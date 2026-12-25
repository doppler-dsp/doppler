---
description: "inventory of the stimulus, measurement and gate layers a receiver measurement rests on, and where they do not yet meet"
---

# Receiver Test Harness

**Status:** goals (§0), inventory (§1–§6), the frame descriptor (§7) and the
sequence that drives the plan (§8). **Built through §8.3 step 6** — the trio
pinned, the refusals in place, the frame layer and its named set landed, the
frame-statistics accumulator shipped, and §8.7 running all four metrics on
`MpskReceiver` from one record. Step 7 — the measurements this document
interrupted — is what remains. Everything below was read from the tree, not
recalled; symbol lists are as measured, and every number in
§7.6, §8.4–§8.7 came out of a run. The immediate cause of this document was a
hand-rolled measurement harness that produced three wrong conclusions in one
session — one of which reached a filed issue.

______________________________________________________________________

## 0. Goals, and why an inventory comes first

One harness that produces a receiver number anyone can defend — **ours or a
caller's**. Ten goals, each phrased so it is possible to say whether it has
been met.

1. **A broken measurement fails loudly.** The harness never returns a
    plausible number from an untrustworthy state. Alignment that did not
    detect, a window that has not settled, too few trials for the interval
    claimed — each is a refusal to report, not a number with a caveat.
1. **Every measurement primitive is itself tested, and proven by sabotage.**
    `dp_ber_align_detect`, `dp_ber_evm_db`, `dp_snr_m2m4_db` and the harness headers
    that wrap them. A test nobody has watched fail is not evidence.
1. **Anchored to theory, not to itself.** Every rate is checked against
    closed form (`dp_ber_theory_ser`, `dp_ber_esn0_db_for_ser`), so "all
    configurations agree" can never be mistaken for "all configurations are
    correct". A comparison between configurations is not a measurement.
1. **BER, EVM, M2M4 and FER reported together, always.** They fail
    differently, and the disagreement is the diagnostic (§2.4, §2.5).
    Reporting one alone is what makes a false lock invisible.
1. **Stimulus and measurement come from the library, never from the test.**
    `wfm_synth`/`wfmgen` generate; `ber`/`snr` measure. The harness composes
    them and owns no pulse, no level convention and no estimator of its own —
    the rule `check_stimulus_sources.py` already enforces everywhere else.
1. **One harness, every receiver.** Parameterised by operating point, not
    forked per object, so two receivers are comparable by construction rather
    than by hoping two harnesses agree.
1. **A run is reproducible from its description.** A frame descriptor, the
    rates, and the seeds fully determine it — no stored truth arrays, no
    ambient state. The same description re-run anywhere gives the same number.
1. **It runs under `make`, in the tree.** Anything a conclusion is drawn from
    is reachable by a make target and visible to the gates. Exploratory work
    outside the tree is exactly where the failures behind this document
    happened (§5.5).
1. **Internal and external use are the same path.** The harness is a shipped
    capability, not a test rig: a caller measuring *their* receiver against
    *their* capture uses what we use. Every measurement piece therefore lives
    in the library with a binding, and anything reachable only from
    `native/tests/` is both unavailable to callers and exercised by nobody but
    us. This is already largely true and worth keeping true — `BerMeter` ships
    the whole alignment decision (`align_ok`, `align_margin_db`,
    `align_runner_db`, `align_slips`, `lag`, `phase`) plus `enough` and
    `interval`, so `dp_ber_sync()` is a convenience over shipped machinery
    rather than a private capability. The frame layer (§7) must land the same
    way.
1. **We use our own tools.** doppler generates its own stimulus, computes its
    own EVM, estimates its own SNR and checks its own CRC. No numpy
    re-implementation, no private estimator, no second convention — that is
    what `check_stimulus_sources.py` already enforces, and dogfooding is also
    the only thing that keeps the external path honest: a capability our own
    tests do not use is a capability nobody is testing.

### 0.1 Non-goals

- **Not object certification.** [Object Validation](../dev/contributing/validation.md)
    owns that process; this harness is something certification *uses*.
- **Not a new generator, and not a new estimator.** Every capability named
    above already exists somewhere in the tree. The work is connecting,
    testing and standardising it — a harness that invents its own is the
    failure being corrected, not the fix.
- **Not real-time.** Offline records and deterministic seeds. Nothing here
    promises a bounded per-sample cost or a streaming API for the *measurement*
    side — the receivers it measures are streaming, the harness around them is
    not. It is usable on a field capture (the truth-free metrics need no truth,
    and `*_series` forms already exist for both estimators); that is a
    consequence of goal 9, not a real-time claim.

### 0.2 Why the inventory comes first

A receiver measurement can fail in a way that returns a **plausible number**
rather than an error. That is the whole difficulty:

- a BER scored against an unaligned truth stream reads ≈ 0.5, which looks like
    a broken receiver rather than a broken measurement;
- the same number at ≈ 0.43 looks like a *partially* working receiver, and
    invites a diagnosis;
- and when every configuration under test reads the same wrong number, the
    comparison between them still looks self-consistent.

So the harness has to be trusted before anything measured through it means
anything. doppler already owns most of what that requires. The gap is not
capability — it is that the pieces were built at different times, two of them
have never met, and the most failure-prone ones have no direct test.

______________________________________________________________________

## 1. Stimulus — what generates a signal

### 1.1 The library generator (the sanctioned home)

`dp_wfm_synth_*` (`native/inc/doppler/wfm_synth/wfm_synth_core.h`) is the C generator.
Nine waveform types:

| type                   | value | notes                                |
| ---------------------- | ----- | ------------------------------------ |
| `DP_WFM_SYNTH_TONE`    | 0     | complex CW                           |
| `DP_WFM_SYNTH_NOISE`   | 1     | complex AWGN only                    |
| `DP_WFM_SYNTH_PN`      | 2     | BPSK-modulated PN chips              |
| `DP_WFM_SYNTH_BPSK`    | 3     | BPSK over PN-sourced data bits       |
| `DP_WFM_SYNTH_QPSK`    | 4     | Gray-coded QPSK over PN-sourced data |
| `DP_WFM_SYNTH_CHIRP`   | 5     | linear FM, no symbols                |
| `DP_WFM_SYNTH_BITS`    | 6     | user bit pattern, oversampled, once  |
| `DP_WFM_SYNTH_SYMBOLS` | 7     | raw constellation points             |
| `DP_WFM_SYNTH_DSSS`    | 8     | two-code burst **or** continuous     |

Attach functions: `dp_wfm_synth_set_bits`, `dp_wfm_synth_set_dsss_chips`,
`dp_wfm_synth_set_dsss_cont`, `dp_wfm_synth_set_symbols`, `dp_wfm_synth_set_rrc`,
`dp_wfm_synth_set_chirp_span`. Noise: `dp_wfm_synth_noise_steps`,
`dp_wfm_synth_reseed_noise`, with `snr_mode` selecting an Es/N0 convention.

### 1.2 The application

`wfmgen` (`native/src/app/wfmgen.c`) exposes that generator as a CLI,
including the output axes (`--file-type`, `--endian`, `--record`,
`--sample-type`) and the level/SNR controls (`--level`, `--snr`,
`--snr-mode`).

### 1.3 Framing — one description, every waveform

A frame is a description (`dp_wfm_frame_desc_t`,
`native/inc/doppler/wfm/wfm_frame.h`): fields, plus the stages that cover them.
The common layout `[preamble x reps | sync | payload | CRC-16]` is
`dp_wfm_frame_fixed()`, and the DSSS spreader takes whatever description it is
given:

<!-- docs-snippet: skip=a DECLARATION SKETCH with `…` elisions, not a translation unit; the real headers are native/inc/doppler/wfm/wfm_frame.h, native/inc/doppler/wfm/wfm_dsp.h and native/tests/dp_ber_test.h, each compiled and tested where it lives -->

```c
int    dp_wfm_frame_fixed (dp_wfm_frame_desc_t *d, const dp_wfm_seq_t *preamble, …);
size_t dp_wfm_dsss_desc_nchips (const dp_wfm_frame_desc_t *d, size_t acq_len, …);
size_t dp_wfm_dsss_desc_chips  (const dp_wfm_frame_desc_t *d,
                                const dp_wfm_frame_ops_t *ops, …);
```

The layout is expressed once, in the description. A DSSS burst assembles it
and spreads it, prepending the repeated preamble, which is not a field of the
description. An unspread waveform reaches the same description:
`dp_wfm_frame_assemble()` materialises the frame and `dp_wfm_synth_set_bits()`
modulates it.

Barker-13 is not a library constant. It appears as the literal
`"1111100110101"` in `scripts/gen_wfmgen_flag_matrix.py`, and as prose in
`wfmgen --sync`'s help and `burst_demod`'s docstrings. Every caller types it.

### 1.4 Sequence primitives

`dp_pn_create(poly, seed, length, lfsr)` / `dp_pn_generate` (`native/inc/doppler/pn/`) and
`gold_core` are the sequence sources. A PN payload is therefore reproducible
from three numbers rather than a stored array.

### 1.5 The test-layer stimulus

`native/tests/dp_tx_test.h` calls itself "the SSOT for harness
STIMULUS: one shaped symbol stream, one place." Its configuration is:

<!-- docs-snippet: skip=a DECLARATION SKETCH with `…` elisions, not a translation unit; the real headers are native/inc/doppler/wfm/wfm_frame.h, native/inc/doppler/wfm/wfm_dsp.h and native/tests/dp_ber_test.h, each compiled and tested where it lives -->

```c
dp_tx_pulse_t pulse;  double sps;   double beta;  int span;
double tau;   double rate;  double amp;  double fc;
size_t nsym;  uint32_t seed;
```

Pulse, rate, timing offset, amplitude, carrier, length, seed — and **no frame
structure**. It cannot express a preamble, a sync word or a payload.

`native/tests/dp_rng_test.h` is "the SSOT for harness RANDOMNESS:
one generator, one Box-Muller."

______________________________________________________________________

## 2. Measurement — what turns a signal into a number

### 2.1 `ber_core.h` — the theory and the window

```
dp_ber_qfunc              dp_ber_theory_ser       dp_ber_theory_ber
dp_ber_esn0_db_for_ser    dp_ber_evm_scatter_floor_db
dp_ber_settle_syms        dp_ber_settle_from      dp_ber_lock_symbol
dp_ber_evm_db             dp_ber_evm_ideal_db     dp_ber_confidence
```

`dp_ber_esn0_db_for_ser` is what anchors a measurement to theory rather than
to itself. `dp_ber_settle_syms` / `dp_ber_settle_from` define the settled
window; `dp_ber_evm_db` computes EVM over it.

### 2.2 `ber_meter_core.h` — alignment and accumulation

```
dp_ber_align_detect   dp_ber_align_t        dp_ber_meter_create   dp_ber_meter_set_truth
dp_ber_meter_detect   dp_ber_meter_align    dp_ber_meter_score    dp_ber_meter_set_align
dp_ber_meter_get_enough                  dp_ber_meter_interval
dp_ber_meter_ser      dp_ber_meter_ber      dp_ber_meter_get_errors
```

`dp_ber_align_detect` is the primitive that decides where the received stream
sits against truth. `dp_ber_meter_get_enough` answers "have I run enough trials",
and `dp_ber_meter_interval` gives the confidence interval.

**This layer is shipped, which is what makes goal 9 reachable.**
`doppler.ber.BerMeter` exposes the whole alignment decision — `align`,
`align_ok`, `align_stat`, `align_margin_db`, `align_runner_db`,
`align_occurrences`, `align_slips`, `align_saturated`, `lag`, `phase` — plus
`enough`, `interval`, `ber`, `ser`, `conf`, `target_errors` and the state
triplet. `doppler.snr` ships `snr_m2m4_db`, `snr_data_aided_db` and both
`*_series` forms; `doppler.ber` also ships `ber_evm_db`, `ber_settle_syms`,
`ber_settle_from`, `ber_theory_ser`/`_ber` and `ber_esn0_db_for_ser`.

So a caller measuring their own receiver already has the trio and the
alignment decision. What they do **not** have is the frame layer (§7) and any
frame-level accumulation (§2.5) — which is the gap this document exists to
close, on the external side as much as ours.

### 2.3 `dp_ber_test.h` — the statistical harness

Owns the settled window, the marker model and the sync decision:

<!-- docs-snippet: skip=a DECLARATION SKETCH with `…` elisions, not a translation unit; the real headers are native/inc/doppler/wfm/wfm_frame.h, native/inc/doppler/wfm/wfm_dsp.h and native/tests/dp_ber_test.h, each compiled and tested where it lives -->

```c
typedef struct { …; size_t period; size_t reps; } dp_ber_marker_t;
/* period == 0 is a single occurrence — a preamble. */

dp_ber_sync_t dp_ber_sync (rx, n_rx, truth, n_truth, mk, m, lag_span, pfa);
/* -> lag, phase, stat, threshold, margin_db, runner_db, occurrences, ok */
```

This is a **detection**, not a search: the threshold is Pfa-derived and
Šidák-corrected over the candidate lags (`dp_det_pfa_cell()`, called by
`dp_ber_align_detect()`), `runner_db` is an ambiguity
check against the best competitor outside the guard band, `phase` recovers the
residual constellation rotation (which resolves an M-fold ambiguity), and `ok`
says whether to believe any of it.

Also present: `dp_ber_settle`, `dp_ber_score`, `dp_ber_ci`, `dp_ber_enough`,
`dp_ber_measure`, `dp_ber_evm_m2m4`, `dp_ber_report`. `dp_ber_settle` wraps
`ber_core.h`'s `dp_ber_settle_syms`, `dp_ber_lock_symbol` and
`dp_ber_settle_from`. The settling budget it documents is
`2*(5/bn_timing + 5/bn_carrier)`, taken as
`max(budget, timing lock, carrier lock)`.

### 2.4 The trio — BER, EVM, M2M4

Three numbers describe a receiver's output, and the reason to carry all three
is that **they fail differently**. Each already exists in the library:

| metric        | needs                                            | primitive                                                                        | test-layer wrapper                |
| ------------- | ------------------------------------------------ | -------------------------------------------------------------------------------- | --------------------------------- |
| **BER / SER** | external truth **and** alignment                 | `dp_ber_meter_score`, `dp_ber_align_detect`                                      | `dp_ber_measure`                  |
| **EVM**       | nothing — self-referenced against hard decisions | `dp_ber_evm_db`                                                                  | `dp_test_evm_db_hard{,_m,_range}` |
| **M2M4**      | nothing — blind, from 2nd/4th moments            | `dp_snr_m2m4_db` (`native/inc/doppler/snr/snr_core.h`, Pauluzzi & Beaulieu 2000) | `dp_test_m2m4_snr_db{,_range}`    |

A fourth sits alongside them: `dp_snr_data_aided_db` (and the sliding-window
`*_series` forms of both estimators), which is the truth-using counterpart to
M2M4 and therefore a cross-check on it.

**The complementarity is the point, and MPSK §3.5 already records the trap.**
Under a stable false lock at `Δf = k·F/M` the constellation is stationary, so:

> self-referenced EVM looks clean, blind M2M4 looks clean, and the lock metric
> looks healthy. It takes an **external** frequency reference, or a sync word /
> known preamble.

So EVM and M2M4 — the two that need no truth — are exactly the two that cannot
see the failure mode this receiver family is most prone to. Only BER catches
it, and BER needs truth *and* a trustworthy alignment. That is the load-bearing
argument for structured stimulus: a sync word is what converts alignment from a
search into a detection, and it is what makes the one metric that can see a
false lock actually usable.

Read the other way: EVM and M2M4 run on captures with no truth at all, which is
what makes them the field metrics. The three are not redundant, and no two of
them substitute for the third.

### 2.5 Frame statistics — the missing accumulator

Framed stimulus (§1.3) makes a fourth outcome available, and it is the one
that closes the trio's blind spot.

**A CRC is a truth-free error detector that still catches a false lock.** EVM
and M2M4 need no truth and cannot see a stationary false constellation; BER
sees it but needs truth and alignment. A CRC-checked frame needs no payload
truth — the frame either checks or it does not — and a false lock fails it.
That makes frame error rate the one metric usable on a real capture that still
detects the failure §3.5 of the MPSK design calls Mode 1's "single quiet
failure".

| metric        | needs truth | sees a false lock |
| ------------- | ----------- | ----------------- |
| EVM           | no          | **no**            |
| M2M4          | no          | **no**            |
| BER / SER     | **yes**     | yes               |
| **FER (CRC)** | **no**      | **yes**           |

What exists today:

- `dp_crc16_ccitt (const uint8_t *bits, size_t n)` — `native/inc/doppler/dp_crc16.h`,
    header-only.
- `wfmgen --crc none|crc16` emits the trailer; `dp_wfm_frame_fixed()`
    describes `[preamble | sync | payload | CRC-16]` and
    `dp_wfm_frame_assemble()` builds it.
- `dp_burst_demod_state_t` exposes per-burst read-backs after `demod()`:
    `frame_offset` (sync word symbol offset),
    `n_symbols`, `est_freq_hz`, `est_rate_hz`, `est_cn0_dbhz`,
    `est_timing_chips`.

~~What does not exist: **any accumulation across frames.**~~ **`frame_meter`
now does** (`native/inc/doppler/frame_meter/frame_meter_core.h`,
`doppler.ber.FrameMeter`): frames attempted / sync detected / CRC passed, an
FER and a sync-MISS rate each with `dp_ber_confidence`'s exact interval, the same
stop-on-errors rule as `ber_meter`, and the state triplet so a record can be
split across processes and still add up to one measurement. It was shaped
after its sibling exactly as this section argued it should be, and it reuses
that interval rather than growing a second one.

Two things this section did not say, both worth recording. **Sharing the
interval means sharing the STOPPING RULE**: `dp_ber_confidence` is exact for
inverse-binomial sampling, so a fixed-frame-count meter would be handing a
binomial measurement to a Gamma/chi-square interval — the header states the
convention rather than leaving it to be assumed. And **`dp_ber_confidence` is
declared in `ber/ber_core.h` but DEFINED in `ber_meter_core.c`**, because jm
can only return a record from an object method; reusing it therefore means
depending on the sibling that houses it, which `frame_meter.toml` says out
loud.

What is still missing is the per-frame trio — `burst_demod` holds one frame's
outcome in its own struct, so the last frame overwrites the previous one, and
localising a degradation to a frame rather than smearing it across a record
needs that series.

The shape it should take is already set by its sibling: `ber_meter_*`
accumulates symbol outcomes and reports an interval via `dp_ber_confidence (errors, symbols, conf)` — which is a binomial confidence interval and is
therefore **already generic over frames**. A frame-statistics accumulator
reuses it rather than inventing a second one, and the natural read-backs are
frames attempted / sync detected / CRC passed, plus the trio evaluated
per-frame so a disagreement can be localised to a frame rather than smeared
across a record.

Two things this buys that the symbol-level metrics cannot:

- **Sync detection rate is a measurement, not an assumption.** `dp_ber_sync()`
    already returns `margin_db`, `runner_db` and `ok` per attempt; accumulating
    them answers "is this sync word long enough at this Es/N0" with a number
    (see §6's open question on Barker-13 against `DP_BER_SYNC_SYMS = 256`).
- **Localisation.** A record whose BER degrades halfway through is one
    cycle-slipped frame, not a uniformly worse receiver — indistinguishable in
    a single record-wide BER, obvious in a per-frame series.

### 2.6 The other harness headers

| header            | role                                                                                                                                                          |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `dp_test.h`       | foundation: `DP_CHECK`, `DP_CHECK_NEAR`, `DP_CHECK_MSG`, `DP_TEST_END`, `dp_bit_distance`                                                                     |
| `dp_sym_test.h`   | truth-free symbol quality: `dp_test_evm_db_hard`, `dp_test_evm_db_hard_m`, `dp_test_evm_db_hard_range`, `dp_test_evm_scatter_floor_db`, `dp_test_settle_syms` |
| `dp_mf_test.h`    | matched-filter fixtures: RRC-BPSK on a carrier + EVM                                                                                                          |
| `dp_dsss_test.h`  | DSSS fixtures                                                                                                                                                 |
| `dp_state_test.h` | `DP_STATE_ROUNDTRIP_TEST`                                                                                                                                     |
| `dp_tx_test.h`    | stimulus (§1.5)                                                                                                                                               |
| `dp_rng_test.h`   | randomness (§1.5)                                                                                                                                             |
| `dp_ber_test.h`   | statistics (§2.3)                                                                                                                                             |
| `dp_frame_test.h` | the named frame set (§7.4)                                                                                                                                    |
| `dp_rx_test.h`    | the instrument: the point, the burst, the standard record, the gates                                                                                          |
| `dp_rx_mpsk.h`    | the two `MpskReceiver` adapters — a SECOND harness is why they are a header and not a copy                                                                    |

**A harness that needs a helper adds it here rather than privately.** Two
landed with the coding-gain measurement, and both had been about to become
private copies: `dp_bit_distance` (bits differing between two packed-octet
buffers — the question `ber_meter` answers for a symbol stream and cannot be
pointed at two byte arrays) and `dp_rx_duty` (the share of a window where a
per-symbol flag is set). The second is evidence about a THRESHOLD, and a
threshold claim measured two different ways in two harnesses is a claim about
neither.

______________________________________________________________________

## 3. Runners — what executes a measurement

### 3.1 C validation harnesses (`native/validation/`)

| file                                                                  | measures                                        |
| --------------------------------------------------------------------- | ----------------------------------------------- |
| `mpsk_receiver_ber.c`                                                 | SER, complex-baseband M-PSK receiver            |
| `mpsk_receiver_real_ber.c`                                            | SER, real-IF M-PSK receiver                     |
| `mpsk_ber_common.h` (15 KB)                                           | **shared stimulus + measurement loop for both** |
| `ber_despreader.c`                                                    | BER, synchronous coherent despreader            |
| `carrier_nda_lock.c` / `_pullin.c` / `_scurve.c` / `_step_response.c` | NDA carrier loop                                |
| `carrier_mpsk_jitter.c` / `_scurve.c`                                 | M-PSK carrier loop                              |
| `costas_jitter.c`, `dll_jitter.c`, `symsync_lock.c`                   | loop jitter / lock                              |
| `ratesync_scurve.c`                                                   | each TED's S-curve                              |
| `loop_filter_noise_bw.c`                                              | does `bn` deliver `bn`                          |
| `lockdet_verify.c`                                                    | verify counts vs theory                         |
| `mpsk_diff_penalty.c`                                                 | differential M-PSK penalty                      |
| `rx_battery.c`                                                        | the standard battery, every named point         |
| `rx_frame_fer.c`                                                      | all four metrics on one receiver, with FER      |
| `rx_dynamics.c`                                                       | ramp law; the dynamics of the shipped tap       |
| `rx_coding_gain.c`                                                    | **the concatenated code, through a receiver**   |

The directory is the list; the rows above say what each is FOR. A count in
this heading went stale the first time one was added, which is why it is not
here any more.

`mpsk_ber_common.h` sets the **matched-filter-output** Es/N0 (not an input
SNR), with amplitude `A*sqrt(sps/(2*esn0))`, and anchors every measurement at
SER = 1e-3 via `ber_esn0_db_for_ser`. It is the closest thing to a
standard receiver harness that exists.

### 3.2 Python certification

A certified object carries a generated `results.md` under
`src/doppler/<pkg>/tests/validation/<obj>/`, or under
`src/doppler/tests/validation/<obj>/` when it has no package of its own. The
tree is the list — `git ls-files 'src/doppler/**/results.md'` — so the set is
not restated here.

### 3.3 Make targets

`validate-c` runs every C harness's full sweep; `validate-check` runs the CI
subset and is in the `gates` closure, alongside `lint`, `changelog-check`,
`drift-check`, `doxygen-check`, `docs-check`, `gen-c-api-check`.

______________________________________________________________________

## 4. Gates that already police this

The `scripts/check_*.py` family (`ls scripts/check_*.py` lists it). The two
that matter here:

- **`check_stimulus_sources.py`** — "stimulus and its measurement have ONE
    home, and it is the library." It forbids a private pulse, a private level
    normalisation, or a private EVM, and names the canonical primitive for
    each (`dp_wfm_synth_set_rrc`/`rrc_taps`; `Synth(level=, snr=, snr_mode=)`;
    `ber_evm_db` over `ber_settle_syms`/`ber_settle_from`). Its recorded
    motivation is a demo that peak-normalised an RRC stream and lost ~40x of
    loop gain with nothing pointing at the level.
- **`check_tests_ssot.py`** — enumerates the macros and helpers the
    `dp_*.h` test family defines, fails a test that re-defines one, and with
    `--base origin/main` checks no test file loses assertions against the
    base.

______________________________________________________________________

## 5. What the inventory shows

Five findings, each measured above rather than asserted.

### 5.1 ~~The two primitives every receiver number rests on have no direct test~~

~~None of the trio had a direct C test.~~ **CLOSED — each primitive now has a
test of its own**, known-answer and proven by mutation:

| primitive             | own test                |
| --------------------- | ----------------------- |
| `dp_ber_align_detect` | `test_ber_meter_core.c` |
| `dp_ber_evm_db`       | `test_ber_core.c`       |
| `dp_snr_m2m4_db`      | `test_snr_core.c`       |

Until then all three were exercised only through consumers (the harness
headers and a few receiver tests) — the shape in which a broken primitive
returns a plausible number and every downstream test still passes — and the
`snr` module had no C test at all. Writing them found that the
self-referenced EVM reads better than `-Es/N0` at low Es/N0; the measured
table, and why, is in `test_ber_core.c`'s claim 1.

### 5.2 ~~Five of seven harness headers have no test of their own~~

~~Five of seven have no test of their own.~~ **CLOSED — all of them do now**,
and `dp_test.h`, the foundation the whole family rests on, which the original
table did not even list:

| header            | own test                                             |
| ----------------- | ---------------------------------------------------- |
| `dp_ber_test.h`   | `test_dp_ber.c`                                      |
| `dp_rng_test.h`   | `test_dp_rng.c`                                      |
| `dp_tx_test.h`    | `test_dp_tx.c`                                       |
| `dp_test.h`       | `test_dp_test.c` + `test_dp_test_end.c`              |
| `dp_sym_test.h`   | `test_dp_sym.c`                                      |
| `dp_dsss_test.h`  | `test_dp_dsss.c`                                     |
| `dp_mf_test.h`    | `test_dp_mf.c`                                       |
| `dp_state_test.h` | `test_dp_state.c`                                    |
| `dp_frame_test.h` | `test_dp_frame.c`                                    |
| `dp_rx_test.h`    | **none** — the instrument, exercised only end to end |

`dp_tx_test.h` and `dp_sym_test.h` were called out here as "the two that
silently shape every measurement", and that was right — but the header the
list omitted turned out to matter more. **`dp_test.h` is the assertion
foundation nearly every C test file includes** (`grep -l dp_test.h native/tests/*.c`), and its failure mode is not a red suite but a green one: a
`DP_CHECK` that stops recording failures turns all of them into programs that
run to completion and report success.

**What writing them found**, none of which a review had:

- `DP_STATE_ROUNDTRIP_TEST` — called by **31 files** — asserted what
    `set_state` RETURNS and never that the restored object CARRIES the state,
    so a `set_state` that validated the envelope and restored nothing passed
    everywhere. Closed generically (restore, re-serialize, compare); no object
    was cheating.
- `dp_sym_test.h`'s back-half forms guard on `n_syms < 20` and then score
    `ceil(n_syms/2)`, so the real short-stream floor is **39**, not 20.
- `dp_test.h` called component-wise comparison "the stricter of the two"; it
    is the looser — a square of side `2*tol` against a disc of radius `tol`
    inside it.
- `dp_dsss_test.h`'s documented 3.01 dB defect (#689) was held in place by
    prose; it is now a characterization that goes red if the `/sqrt(2)` is
    removed without the receiver investigation the issue asks for.

`dp_rx_test.h` is the one left, and deliberately: it is in flight, and its
only exercise is `validate_rx_battery`, whose gates were measured to go
vacuous under sabotage (#796).

### 5.3 The framed generator and the frame-aware measurer have never met

`dp_ber_marker_t` models a preamble (`period == 0`) and a periodic marker, and
`dp_ber_sync()` consumes one to produce a *detected* alignment with a Pfa and
an `ok` flag. But the only thing in the tree that can emit a frame is the DSSS
spreader (§1.3), and the test-layer stimulus cannot emit one at all (§1.5).

The measurement side was built expecting structured stimulus that the
generation side does not produce for unspread waveforms.

### 5.4 The stimulus SSOT is exempt from the stimulus rule

`check_stimulus_sources.py` requires every test, validation harness and
example to source stimulus from the library. `dp_tx_test.h` *is* the test
layer's stimulus and builds its own — it is the one place the rule does not
reach.

### 5.5 The gate cannot see exploratory work

`SCAN_DIRS = ("native/tests", "native/validation", "src/doppler")`. Work done
outside the tree — a scratchpad prototype — escapes every check above. That is
where this document's originating failures happened: the discipline exists and
is enforced, and exploration simply sits outside it, which is precisely where
conclusions are formed and then acted on.

______________________________________________________________________

## 6. Open questions the inventory raises, to be measured not decided

- **~~Sync length.~~ MEASURED — and the answer depends entirely on whether the
    word REPEATS.** Barker maxes at 13 symbols; `dp_ber_test.h`'s default
    marker is `DP_BER_SYNC_SYMS = 256`. That is a ~13x processing-gain
    shortfall, and at a 4 dB Es/N0 floor a 13-symbol sync may not clear the
    Šidák-corrected threshold. `validate_rx_frame_fer` now measures it
    at the SER = 1e-3 anchor (Es/N0 6.8 dB, BPSK) as a **per-frame sync miss
    rate** over 640 frames, against `RX_FRAME_CONT`'s PN-127 as the control:

    | sync      | per-frame miss rate | 99% interval  |
    | --------- | ------------------- | ------------- |
    | Barker-13 | **0.845**           | 0.755 - 0.942 |
    | PN-127    | **0**               | 0 - 0.038     |

    So a 13-symbol word confirms roughly one frame in seven, and 127 symbols
    misses none of 120 — a decisive answer, and exactly the pair
    `RX_FRAME_BURST` vs `RX_FRAME_CONT` exists to produce.

    *Note, 2026-10-19 (doppler#2496).* That miss rate was measured at a
    per-frame false-alarm rate the confirmation did not state. It asked for
    `DP_BER_SYNC_PFA` (1e-6), and at BPSK the alignment gate thresholded as
    if the null were circular. BPSK's null is rank-one, so the gate actually
    ran a frame at about 9e-4. Thresholded on the true null at 1e-6, the
    Barker-13 word confirms no frame here. The confirmation now asks for
    `DP_RX_SYNC_PFA` (1e-3, `native/tests/dp_rx_test.h`), the rate it had
    been running at, stated. It also counts a frame as confirmed only at
    lag 0, where the frame is due, so a peak elsewhere in the window no
    longer counts. There the Barker-13 word misses **0.836** (0.746 - 0.932)
    of the same 640 frames, PN-127 still none. The finding stands: a short
    sync word is an acquisition aid, not a per-frame confirmation.

    **But the same Barker-13 acquires the RECORD without difficulty**, because
    there it is a *periodic* marker: `dp_ber_sync()` combines ~130 occurrences
    non-coherently, and the record alignment detects at 5 of 7 bursts. The
    processing gain is `sqrt(2*K*L)`, so `K` buys what `L` cannot. That is the
    real finding, and it is not "13 is too short": it is that a short sync word
    is an ACQUISITION aid and not a per-frame confirmation, so a receiver that
    validates each frame independently needs the longer one. Nothing here
    argues for changing the Barker-13 convention — it argues for knowing which
    of the two jobs a sync word is being asked to do.

- **Where the frame primitive belongs** — settled by §7. The frame is a
    description, and `dp_wfm_dsss_desc_chips()` spreads whatever description
    it is given, so unspread BPSK/QPSK and DSSS share one layout.

- **~~An output-rate invariant~~ — the observed `steps()`/`bits()`
    disagreement at high oversampling.** Resolved in two halves, and they go to
    different places (§8.5). As a HARNESS gate the invariant is not needed:
    `BerMeter.align()` already refuses a stream at half, double or `m_out`
    times the rate it should carry, measured at -2.5 / -inf / -5.6 dB of
    detection margin against +10.5 dB healthy. What remains is a claim about
    the RECEIVER — that its two output faces agree — and that belongs in the
    receiver's own tests, where `bits()` is actually called. The harness never
    calls it, so no gate here would ever have seen it.

- **Whether the trio should be reported together, always.** Reporting one of
    BER / EVM / M2M4 alone is what makes a false lock invisible (§2.4), so the
    harness reporting all three by default — and flagging when they disagree —
    is cheap and removes a whole class of wrong conclusion. The disagreement
    itself is the signal: healthy EVM and M2M4 beside a chance BER is the
    signature of a stable false lock, and is otherwise easy to misread as a
    broken demodulator.

- **Where frame statistics live.** The accumulator (§2.5) could be a component
    beside `ber_meter`, or read-backs on the receiver that already produces
    frames. The `ber_meter` precedent argues for the former — it keeps the
    measurement out of the object under test, which is what lets one harness
    measure every receiver the same way. Worth deciding before it is written,
    because `burst_demod` already carries per-frame read-backs in its own state
    and a second home would be a convention, not just code.

______________________________________________________________________

## 7. The frame descriptor

**Built, then generalised.** The four-field struct this section designed was
the first configuration of a general frame *description* — fields plus the
stages that cover them — and was deleted once every caller read the
description instead ([A Frame as a Description](frame-description.md) §R).
The common frame below is now `dp_wfm_frame_fixed()`, read by field name;
the reasoning here still holds. See §7.6 for what landed. One struct describing a frame's *bit layout*, read
by the generator that builds it and by the measurer that scores it. The
existing DSSS assembler already states the reason it must be shared — it is
"assembled in one place so TX and RX can never drift" — and this generalises
that from one waveform to all of them.

### 7.1 What it describes, and what it deliberately does not

It describes **bits**. Not chips, not samples, not levels. Spreading, pulse
shaping, oversampling, carrier and SNR all layer above it and stay
`wfm_synth`'s job. That boundary is what lets one descriptor serve an unspread
BPSK stream and a two-code DSSS burst alike: DSSS becomes *assemble the frame
bits, then spread them*, rather than a second copy of the layout.

The CRC is **the one we already have** — `dp_crc16_ccitt()`, over the payload
only, MSB-first — carried as the `int crc` flag of
`dp_wfm_frame_fixed()`. No enum, no variants: a second CRC is
a wire-format decision, and there is nothing asking for one.

**Every field is a sequence, and we already ship three generators.** Rather
than inline one generator's parameters, the frame is built from a small
sequence descriptor reused for the preamble, the sync word and the payload
alike. That makes "a Gold-code sync" a configuration rather than a feature,
and it keeps `dp_pn_create()` / `dp_gold_create()` as the only implementations.

<!-- docs-snippet: skip=a DECLARATION SKETCH with `…` elisions, not a translation unit; the real headers are native/inc/doppler/wfm/wfm_frame.h, native/inc/doppler/wfm/wfm_dsp.h and native/tests/dp_ber_test.h, each compiled and tested where it lives -->

```c
/** Where a run of bits comes from. */
typedef enum
{
  DP_WFM_SEQ_LITERAL = 0, /**< a 0/1 array the caller owns                     */
  DP_WFM_SEQ_PN      = 1, /**< dp_pn_create()   — m-sequence, one LFSR           */
  DP_WFM_SEQ_GOLD    = 2, /**< dp_gold_create() — two LFSRs, a Gold family       */
  DP_WFM_SEQ_DOTTED  = 3, /**< alternating 1010...; a line at Rs/2 to settle on */
  DP_WFM_SEQ_DATA    = 4  /**< LEN bits per frame from the frame's data source */
} dp_wfm_seq_kind_t;

/**
 * @brief A run of bits, however it is produced.
 *
 * `len` is always the OUTPUT length in bits. For the generated kinds it is
 * independent of the register width -- dp_pn_create()'s `length` argument is the
 * register width (period 2^n-1), while `dp_pn_generate(state, n, ...)` decides
 * how many bits come out. Conflating the two is easy and wrong, so they are
 * named apart here.
 */
typedef struct
{
  dp_wfm_seq_kind_t kind;
  size_t         len;   /**< output bits; 0 means the field is absent       */

  const uint8_t *bits;  /**< LITERAL only; NULL otherwise                   */

  /* PN: dp_pn_create (poly, seed, reg_bits, lfsr) */
  uint64_t poly;
  uint64_t seed;
  uint32_t reg_bits;    /**< register width 1..64; period 2^reg_bits - 1    */
  int      lfsr;        /**< DP_PN_GALOIS (0) or DP_PN_FIBONACCI (1)              */

  /* GOLD: dp_gold_create (taps_a, seed_a, taps_b, seed_b, reg_bits) */
  uint64_t taps_a, seed_a, taps_b, seed_b;
} dp_wfm_seq_t;

/**
 * @brief Describe the common frame: [preamble x reps | sync | payload | crc].
 *
 * The preamble sits OUTSIDE the sync/payload/CRC group, matching the existing
 * DSSS contract: it is unmodulated, it is not covered by the CRC, and in the
 * spread case it is not spread. It is the coherent-integration target. The
 * CRC is a stage over the payload and the trailer it derives.
 */
int dp_wfm_frame_fixed (dp_wfm_frame_desc_t *d, const dp_wfm_seq_t *preamble,
                        size_t reps, const dp_wfm_seq_t *sync,
                        const dp_wfm_seq_t *payload, int crc);
```

**Why generated kinds matter more than literal ones.** A literal array is what
a caller with real data has. A PN or Gold descriptor is a handful of numbers a
receiver can *regenerate*, which is what makes a long-record BER practical —
truth for a million-symbol run without a million-symbol array, and a capture
reproducible from its metadata alone. `dp_pn_create()` and `dp_gold_create()` both
already exist (§1.4), so this references them rather than adding a generator.

**Why Gold is in from the start.** A Gold family gives many sequences with
bounded cross-correlation, so distinct frames, users or channels get distinct
sync words that do not alias onto each other — which is exactly the property
`dp_ber_sync()`'s `runner_db` ambiguity check is measuring. With `gold_core`
already shipped and serializable, excluding it would have been an arbitrary
restriction.

### 7.2 The derived geometry — one answer, not a computation each caller redoes

Both directions need to know where each field sits. `dp_wfm_frame_desc_layout()`
answers it once, and `dp_wfm_dsss_desc_nchips()` reads that answer rather than
restating it, so a transmitter and a receiver scoring its frames cannot drift.

<!-- docs-snippet: skip=a DECLARATION SKETCH with `…` elisions, not a translation unit; the real headers are native/inc/doppler/wfm/wfm_frame.h, native/inc/doppler/wfm/wfm_dsp.h and native/tests/dp_ber_test.h, each compiled and tested where it lives -->

```c
/** @brief Every field's offset and length, every stage's span. */
int dp_wfm_frame_desc_layout (const dp_wfm_frame_desc_t *d,
                              dp_wfm_frame_desc_layout_t *out);

/** @brief The field called @p name, or -1 -- how a caller finds "payload". */
int dp_wfm_frame_field_index (const dp_wfm_frame_desc_t *d, const char *name);

/** @brief Materialise the frame as one flat 0/1 bit array.
 *  @return bits written, or 0 if refused or @p max_out is too small. */
size_t dp_wfm_frame_assemble (const dp_wfm_frame_desc_t *d,
                              const dp_wfm_frame_ops_t *ops, uint8_t *out,
                              size_t max_out);

/** @brief Check a received frame's CRC in place.
 *  @return 1 pass, 0 fail, -1 if the description carries no CRC. */
int dp_wfm_frame_desc_crc_ok (const dp_wfm_frame_desc_t *d,
                              const uint8_t *rx_bits);
```

`dp_wfm_frame_desc_crc_ok()` is what makes the truth-free FER of §2.5 possible: it
needs the layout and the received bits, and no payload truth at all.

### 7.3 The DSSS path

`dp_wfm_dsss_desc_chips()` assembles the description with
`dp_wfm_frame_assemble()`, spreads it, and prepends the repeated preamble. The
layout is expressed once. `dp_wfm_dsss_desc_nchips()` is
`acq_len × acq_reps + out_bits × data_len`, where `out_bits` is what leaves the
description's last emitting stage. A common DSSS burst is this spreader with a
description from `dp_wfm_frame_fixed()`, and the DSSS round-trip tests are the
regression test for the primitive.

### 7.4 The starter set — **built**, `native/tests/dp_frame_test.h`

A frame is arbitrary by construction — that is the point of the descriptor.
But an arbitrary frame per test is how a convention goes wrong silently, so
the harness ships **a handful of named ones** and a test says which it used.
Four cover what is currently being asked of the receivers:

| name             | preamble     | sync                | payload    | crc | for                                                                            |
| ---------------- | ------------ | ------------------- | ---------- | --- | ------------------------------------------------------------------------------ |
| `RX_FRAME_NONE`  | —            | —                   | PN         | no  | today's unframed PRBS; the comparison baseline                                 |
| `RX_FRAME_BURST` | dotted x 64  | Barker-13 (literal) | PN, short  | yes | the burst flavor; matches what `--sync` already means                          |
| `RX_FRAME_CONT`  | dotted x 256 | **PN, 127**         | PN, long   | yes | the continuous flavor at an Es/N0 floor, where 13 bits will not do             |
| `RX_FRAME_GOLD`  | dotted x 256 | **Gold, 127**       | Gold, long | yes | distinct, bounded-cross-correlation sync per frame/user/channel                |
| `RX_FRAME_ACQ`   | dotted x 256 | —                   | —          | no  | preamble only: settling, AGC and coarse acquisition with nothing to demodulate |

Every one of these is the *same struct* with different `dp_wfm_seq_t` values —
the set is a handful of named configurations, not five code paths. Sync and
payload draw from the same generators independently, so a Gold sync with a PN
payload, or a literal sync with a Gold payload, is a config the set simply
does not happen to name yet.

`RX_FRAME_NONE` earns its place by being the null case: it is what every
receiver test uses today, so it is what makes "the frame helped" a measured
claim rather than an assumption. `RX_FRAME_GOLD` earns its place against
`RX_FRAME_CONT` by isolating one variable — same lengths, same geometry, only
the sequence family differs — which is what makes the cross-correlation
argument measurable via `runner_db` rather than asserted.

A multi-frame record is still *not* here: it belongs to the accumulator
(§2.5), not the descriptor. In practice the generator supplies it — each
frame carries the next chunk of the source's data, so one frame description
fills a record as long as its data and the repeat count never enters the
struct.

**The named set stays in `native/tests/`, deliberately.** Goal 9 argues that
anything reachable only from there is exercised by nobody but us, and that is
the right test for a *capability*. This is a convention: five arbitrary lengths
that exist so two of OUR measurements are comparable. Shipping them would make
those lengths an API to keep stable, and a caller describing their own frame
needs a description of their own, not our choice of 1024. The description ships; the set does
not.

The sync length of 127 is a **placeholder pending the §6 measurement**, not a
recommendation: it is one register period (`reg_bits = 7`) long enough to be
plausible at 4 dB, and `dp_ber_sync()`'s `margin_db` is what should actually
choose it. §6 has since measured it, and 127 stands.

**What building it changed.** Three things the table above did not say, each
found by having to write the values down:

- **A dotted preamble is `len = 2` repeated N times, not `len = 2N` once.** The
    period is what a coherent integration across repetitions depends on, so the
    descriptor states the period and the repeat count rather than a length with
    the period left to be inferred. It is also the only place in the set that
    exercises `preamble_reps`, which is the field the DSSS acquisition contract
    uses.
- **`RX_FRAME_GOLD`'s registers are 10 bits wide against `RX_FRAME_CONT`'s 7.**
    A Gold family is only a Gold family when its two m-sequences are a genuine
    **preferred pair**, and doppler ships verified taps for exactly one — the
    CCSDS length-10 polynomials whose three-valued correlation set
    `test_gold_core.c` checks. `dp_wfm_seq_t` names the output length apart from
    the register width precisely so this is expressible: both syncs are 127
    bits *out*, which is the quantity the comparison holds equal.
- **A generated field's `poly = 0` was silently emitting a constant**, and the
    set is what surfaced it — see §7.6.

`test_dp_frame.c` gates the claims rather than the code: the stated bit counts,
that `RX_FRAME_NONE` carries `RX_FRAME_CONT`'s payload bit for bit, that
`RX_FRAME_CONT` and `RX_FRAME_GOLD` share a layout byte for byte while their
sync words differ in ~half their positions, that no sync word recurs inside its
own payload, and that Barker-13 matches the literal every caller types.

### 7.6 What landed

`native/inc/doppler/wfm/wfm_frame.h` + `native/src/wfm/wfm_frame.c`: the structs of
§7.1, the geometry of §7.2 (`dp_wfm_frame_desc_layout` /
`dp_wfm_frame_assemble` / `dp_wfm_frame_desc_crc_ok`), all four sequence
kinds, and the §7.3 spreader — `dp_wfm_dsss_desc_chips()` assembles the frame
and spreads it, with the
existing DSSS round-trips passing unchanged, which is the regression check
§7.3 promised. `native/tests/test_wfm_frame.c` pins the layout against the
bits it writes, the repeated preamble, PN regeneration against `dp_pn_generate`
directly, and the CRC's truth-free reject.

One thing the design did not anticipate, found by building it: **the frame
layer's dependencies are not the DSSS core's.** The generated kinds call
`dp_pn_create`/`dp_gold_create`, and folding the frame into `wfm_dsp_core` — the
"spreading + RRC taps" library every receiver links for a matched filter —
put `dp_gold_create` into eight link targets, four of them jm-generated. So the
DSSS burst assembler MOVED to `wfm_frame.c`: assembling a frame is what it
does, and the split follows the function rather than the file.

**A defect the named set found, which the descriptor's own test could not.**
`DP_WFM_SEQ_PN` passed its `poly` straight to `dp_pn_create()`, which takes the tap
mask verbatim — so `poly = 0`, the natural "default" and the value
`wfm_synth`'s `--pn-poly` already resolves, meant a register with **no
feedback**: it shifts the seed out and then emits zeros for ever. Measured, a
127-bit PN field at `reg_bits = 7` carried **2 ones**. Every generated PN
field in the tree was a constant that still looked like a field.

`test_wfm_frame.c` did not catch it because its check was a **consistency**
test: it compared the frame's bits (then `wfm_frame_bits()`, today
`dp_wfm_frame_assemble()`) against `dp_pn_generate()` with `poly = 0` on both
sides, and the two agreed perfectly — on two all-zero sequences. The gate
that catches it is a property no agreement between two halves can establish:
one period of a length-n MLS carries exactly `2^(n-1)` ones, so a **balance
check** over `2^n - 1` bits says the descriptor resolved a real polynomial. It
reads 1 against 256 when it did not, and it fires even with the old
mutually-consistent comparison restored.

The fix applies the resolution the project already had
(`poly ? poly : dp_pn_mls_poly (reg_bits)`), and the table moved from
`wfm_synth_core.h` to **`pn_core.h`** where the convention belongs — it is
`dp_pn_create()`'s tap mask, not the synth's. `dp_wfm_synth_mls_poly()` remains as a
forwarder so no call site changed and no second table exists.

**Built since:** the §7.4 named starter set, and the frame-statistics
accumulator of §2.5. §8.7 is the run that ties them to a receiver.

### 7.5 Open

- **Bit packing.** Everything above is *unpacked* bits, one per `uint8_t`,
    because `dp_crc16_ccitt()` and `dp_wfm_dsss_desc_chips()` work that way. A packed form is a separate concern and should not leak in here.
- **Multi-frame records.** The descriptor is one frame. A record is a repeat
    count and an inter-frame gap, which belongs with the frame-statistics
    accumulator (§2.5) rather than in this struct.
- **Whether `sync_len == 0` should be allowed at all.** It is the current
    unspread default and it is what forces BER back onto a correlation search.
    Permitting it keeps existing behaviour expressible; defaulting to it is
    what produced the failures in §0.

______________________________________________________________________

## 8. The sequence, and where it breaks

A receiver measurement is ten stages. Drawing them out is what turns "the
harness should be trustworthy" into a list of specific things that can go
wrong, each attached to a stage.

```mermaid
flowchart TB
    D["1 DESCRIBE — frame + rates + Es/N0 + seeds"]
    G["2 GENERATE — wfm_synth: bits, symbols, pulse, oversample"]
    I["3 IMPAIR — carrier, clock, Doppler, level, AWGN"]
    R["4 RUN — receiver steps() / bits()"]
    INV{"outputs == m_out x symbols?"}
    S["5 SETTLE — ber_settle_from(budget, timing lock, carrier lock)"]
    A["6 ALIGN — BerMeter.align: lag, phase"]
    AOK{"align_ok?<br/>margin_db, runner_db"}
    SC["7 SCORE — BER/SER, EVM, M2M4, FER"]
    EN{"enough?<br/>target_errors, interval"}
    TH["9 ANCHOR — vs ber_theory_ser at the stated Es/N0"]
    REP["10 REPORT — trio + FER + diagnostics + window"]
    NO(["REFUSE — no number reported"])

    D --> G --> I --> R --> INV
    INV -->|no| NO
    INV -->|yes| S --> A --> AOK
    AOK -->|no| NO
    AOK -->|yes| SC --> EN
    EN -->|no, extend the record| R
    EN -->|yes| TH --> REP
```

The two diamonds that lead to REFUSE are goal 1 made concrete: an output-rate
invariant and an alignment that must *detect*, not merely return its best
guess. Both were violated in the work that prompted this document, and each
produced a number that looked like a receiver result.

### 8.1 What today's sequence actually is

`src/doppler/track/tests/_mpsk_rx_harness.py` is the de-facto
receiver harness, and it already implements most of the flow — so the gaps are
concrete rather than hypothetical. It **delegates** to the library for
`ber_lock_symbol`, `ber_settle_syms`, `ber_settle_from`,
`ber_evm_scatter_floor_db` and `BerMeter`, which is the right shape. What it
does not delegate is the map of what remains:

| stage      | today                                        | gap                                                                                   |
| ---------- | -------------------------------------------- | ------------------------------------------------------------------------------------- |
| 1 describe | function arguments                           | no frame descriptor; no named operating points                                        |
| 2 generate | `make_signal()` -> `wfm.Synth(type=symbols)` | ~~not `wfm_synth`~~ **closed, §8.4**; still unframed by construction                  |
| 3 impair   | `Synth`'s own `lo` + `awgn`                  | carrier and AWGN come with the generator now; `doppler_channel` still unused here     |
| 4 run      | direct calls                                 | no output-rate invariant — and none is wanted, §8.5                                   |
| 5 settle   | `ber_settle_from` + `ber_lock_symbol`        | needs per-symbol lock flags, which come from telemetry rather than the receiver's API |
| 6 align    | `BerMeter` everywhere                        | closed, §8.5 — `symbol_metrics` searched its own lag until then                       |
| 7 score    | SER + EVM + M2M4, one record                 | closed for the trio, §8.6; no FER until the frame layer                               |
| 8 enough   | `ser_confidence()` -> `BerMeter.interval()`  | none — correct, and correct for the right reason (below)                              |
| 9 anchor   | partial                                      | `ber_theory_ser` available; not applied uniformly                                     |
| 10 report  | test assertions                              | no standard record                                                                    |

**Stage 8 is worth reading rather than counting.** A BER run stopped on an
error count is **inverse binomial** sampling: the errors are fixed and the
trial count `N` is the random variable, negative-binomially distributed. Two
consequences the fixed-`N` habit misses — the naive `r/N` is *biased* (the
unbiased estimator is `(r-1)/(N-1)`), and the relative standard error is
`1/sqrt(r)`, depending **only on the error count**. That is precisely why
stopping on errors gives a consistent measurement and stopping on symbols does
not: 20 000 symbols at SER 1e-3 yields ~20 errors and ~22% relative error,
which reads as seed-to-seed variation in the receiver rather than as sampling
noise.

doppler already gets this right on both sides. `dp_ber_confidence()` is
documented as the "exact confidence interval for a run stopped on an ERROR
count", built from the chi-square/gamma relation via doppler's own inverse
regularized incomplete gamma — **no normal approximation anywhere**, so it
stays honest at the small error counts where a Wald interval is worst, and at
`r = 0` it still returns the exact one-sided upper limit `-ln(alpha)/N`, which
is the honest way to report "no errors in N symbols". `ser_confidence()` is a
thin wrapper that delegates to `BerMeter.interval()` and accepts-and-ignores
its legacy `z` argument, because the exact interval is not symmetric and a
two-sided z-score has nothing to multiply.

So the one gap at stage 7 was **M2M4, simply absent**, which left the
harness unable to see the disagreement §2.4 relies on; §8.6 closed it.

### 8.2 Why the stimulus gate does not catch stage 2

It is not an oversight in the harness, and not a hole in the allowlist (which
has three entries, none of them this file). It is a coverage boundary worth
recording:

- `check_stimulus_sources.py` detects three signatures — a private **pulse**,
    a **peak** level normalisation, and a private **EVM**.
- `make_signal()` built rectangular NRZ (`np.repeat` of constellation points,
    before §8.4 converged it). There was no RRC formula, so the `pulse`
    detector correctly did not fire.
- `agc()` normalises to unit **average power**, deliberately and with the
    reasoning written out. The `level` detector looks for peak normalisation,
    so it correctly does not fire either.

So the gate catches a private *pulse*; it does not catch a private
*stimulus*.

The obvious repair — teach it a fourth marker for hand-rolled noise — is one
its own docstring already argues against, and the argument holds: measured,
`standard_normal`/Box-Muller occurs in 72 files, most of them legitimately
(an expected array, inert plumbing, a deliberate noise-only H0 input), and a
72-entry ratchet is a gate people switch off. **The recurrence gate for this
class is behavioural instead**: §8.4's `test_rx_stimulus.py` measures the Es/N0
the stimulus actually carries, whoever generated it. A future private
re-implementation with an invented convention fails it; one that reproduces
the convention exactly is not the failure mode this is about.

### 8.3 The plan the sequence implies

Ordered so that nothing depends on an unpinned measurement:

1. ~~**Pin the trio**~~ **DONE** (§5.1). `dp_ber_align_detect`,
    `dp_ber_evm_db`, `dp_snr_m2m4_db` — known-answer tests plus sabotage, and
    `native/tests/snr/test_snr_core.c` for the module that had none.
1. ~~**Test the five untested harness headers**~~ **DONE** (§5.2) — all five,
    plus `dp_test.h`, the foundation the original list did not include and the
    one that mattered most. `dp_rx_test.h` is the only member still without a
    self-test, and it is deliberate: the instrument is in flight.
1. ~~**Add the two refusal points**~~ **DONE, and they turned out to be one**
    (§8.5). `align_ok` is now load-bearing for every metric; the stage-4
    invariant is not wanted, because the detection it would have preceded
    already refuses the cases it was for.
1. **Lift the frame out of DSSS** (§1.3, §7) — **done for the library**:
    `dp_wfm_frame_*` over `dp_wfm_seq_t`, the DSSS spreader
    (`dp_wfm_dsss_desc_chips()`) built on it (DSSS round-trips bit-identical, as promised), and the named set of
    §7.4. A framed unspread waveform reaches `dp_wfm_synth_set_bits()` by
    materialising the frame first. **Since closed on the generation side**:
    `--sync`/`--acq-*`/`--crc` now reach the samples for `--type bits` on all
    three faces (the CLI, `Synth`, and `Segment`/`Composer`), and `--record`
    carries them so `--from-file` rebuilds the framed waveform byte for byte.
    They had been ACCEPTED and dropped on every unspread face — exit 0, no
    warning, an unframed waveform, and the sync word readable back as if it had
    been used ([#755](https://github.com/doppler-dsp/doppler/issues/755)). What
    remains open there is the generated PN/Gold sequence kinds: `dp_wfm_seq_t`
    supports them and no face can spell one, so a long capture is still
    reproducible only from a stored array.
1. ~~**Frame statistics** (§2.5) beside `ber_meter`~~ **DONE** — `frame_meter`
    / `doppler.ber.FrameMeter`, reusing `dp_ber_confidence` for the interval and
    therefore its stopping rule. This is what makes FER, and therefore the
    false-lock detector, available.
1. **Converge the harness onto the library** — ~~stage 2 to `wfm_synth`~~
    (**done, §8.4**, and the generator verified with it), stage 8 to
    `dp_ber_confidence` (already there — §8.1), ~~stage 7 gaining M2M4 and FER~~
    (**done**: M2M4 in §8.6, FER in **§8.7**, which is the whole sequence run
    on `MpskReceiver`). The convergence is held from reversing by the
    stimulus's own measurements (§8.2), not by a provenance marker.
1. **Only then** resume the measurements this document interrupted: the tap
    comparison at Fs = 10 MSa/s / Rs = 1 kSps, the receiver decision it feeds,
    and a re-examination of the issue filed from the unpinned harness.

Steps 1–3 are what make any number defensible; 4–6 are what make it
*reproducible and external*; 7 is the work that was actually wanted.

______________________________________________________________________

### 8.4 Stage 2, closed: the generator is the library's, and it is checked

`make_signal()` now asks `wfm.Synth(type="symbols")` for the waveform — the
same `lo`, `awgn` and sample-and-hold the receiver under test is built
against, and the same generator `wfmgen` ships. What the harness still owns is
the truth sequence (deliberately: `idx` is what the metrics score against, and
it must not come from the thing being scored), the M-PSK mapping that defines
it, and the level convention in `agc()`.

Two facts made this more than a substitution:

- **`Synth` references its SNR to a unit-power source.** The constellation is
    therefore unit-modulus by requirement, not by taste; scaling it would scale
    the delivered Es/N0 with it and nothing would say so. The old `AMPL`
    constant is gone rather than left at 1.0 as a trap.
- **The real path is generated 3 dB hot**
    (`_mpsk_rx_harness.REAL_ESNO_OFFSET_DB`). Taking `Re{}` halves the signal
    energy *and* the noise variance, so a literal projection preserves Es/N0 —
    but the real path's convention counts the real noise against the halved
    `Es` (`var = Es/(2*Es/N0)`), which is 3 dB less noise. Asking the complex
    generator for 3 dB more delivers exactly that, and as a bonus the two paths
    now share one noise realisation (scaled by `1/sqrt(2)`) rather than two
    draws of "the same" random signal.

**And the generator itself was verified, which nobody had done.** `snr_mode = "esno"` is a claim about a ratio of energies at the symbol decision, so it is
only readable after a matched filter; read at the sample stream it appears
`10log10(sps)` low, which is what would make a wrong answer look plausible.
Integrate-and-dump over `sps`, then `snr.snr_data_aided_db` against the known
signs — the library's own estimator, so an error would have to live in both
places to hide — gives **within 0.04 dB** of the requested value across
`m` 2/4/8, `sps` 1..16, Es/N0 0..20 dB, and unchanged on an fs/4 carrier. An
independent subtraction reading (noisy minus the same-seed clean run *is* the
noise) agrees to the same 0.04 dB, and the new stimulus reproduces the old
hand-rolled one's noise variance to within 0.06 dB on both paths.

Three gates now hold it, and each was proved by sabotage (zeroing the real-path
offset; and mutating the C `mode == 3` branch to skip the `sps` term, rebuilt):

- `wfm/tests/test_wfm_synth.py::test_esno_mode_delivers_esno_at_the_matched_filter`
    and `::test_esno_holds_on_a_carrier` — the generator's claim;
- `wfm/tests/test_wfm_synth.py::test_bpsk_payload_regenerates_from_its_descriptor`
    — a `type="bpsk"` payload is reproducible from `(poly, seed, length)`
    alone, so a BER can be scored against the descriptor rather than against
    the transmitter;
- `track/tests/test_rx_stimulus.py` — the harness's own stimulus: the Es/N0
    both paths carry, its independence from `m`, the shared waveform and noise
    draw, and that a clean request is actually clean.

### 8.5 The two refusals turned out to be one

Goal 1 asks the harness never to report a plausible number from an
untrustworthy state, and §8's storyboard drew that as two REFUSE diamonds: an
output-rate invariant at stage 4, and `align_ok` at stage 6. Building them
found that the first is the second.

**Stage 6 was the real gap, and it was not "not load-bearing" — it was
absent.** `coherent_errors` already gated on `BerMeter.align()`, whose return
IS `align_ok` (`ber_meter_core.c:289`: detected, unambiguous by ≥ 3 dB over
the runner-up, and unsaturated). But `symbol_metrics` — the function seven of
the eight M-PSK call sites actually use — ran its own ±200 minimum-over-lag
search and returned the winning lag so the caller could check for saturation
itself. Two of seven did, by hand, with a literal `abs(lag) < 190`. A refusal
implemented five times in five places is not implemented. Both scorers now go
through one `detect_alignment()`, and `symbol_metrics` raises rather than
returning a number when nothing detects.

**Stage 4 should not be built.** The instinct is a count invariant — outputs
must be `len(x)/sps`, not `m_out` times it, not half of it — and it is wrong
for a specific reason: the detection at stage 6 already refuses every case it
would catch. Measured, at `sps = 16`, QPSK, 4000 symbols:

| stream                               | detection margin |
| ------------------------------------ | ---------------- |
| healthy                              | **+10.5 dB**     |
| half rate (told `sps = 8`)           | −2.5 dB          |
| double rate (told `sps = 32`)        | −inf             |
| `m_out` outputs mistaken for symbols | −5.6 dB          |
| truth from a different draw          | refused          |

A second gate would need its own tolerance, and that tolerance would be a
second convention for a question `ber` already answers — the failure mode this
whole document exists to stop. §2.2's point applies to us as much as to an
external caller: the alignment decision is shipped, so use it.

What the §6 open question raised alongside it — an observed disagreement
between `steps()` and `bits()` at high oversampling — is NOT answered by this
and stays open. It is a claim about the receiver, not about the harness, and
the harness never calls `bits()`.

The same reading retired a smaller duplicate: `coherent_errors` was computing
a scoring window past the marker by hand, and `BerMeter.score()` excludes
marker symbols itself and reports the count in `skipped`.

### 8.6 The trio, and the false lock that proves why

Stage 7 reported SER and EVM; M2M4 was never computed, so the "trio" was two.
`symbol_metrics` now returns a `SymbolMetrics` record — `evm_db`, `ser`,
`lag`, `m2m4_db` — from the library's own estimators (`ber_evm_db`,
`snr_m2m4_db`) over the SAME window, and the seven call sites name the field
they mean. Two duplicates died on the way: the harness had been recomputing
EVM in numpy (it agreed with `ber_evm_db` to four decimals, which is what a
duplicate looks like right up until one of them changes), and the private EVM
was invisible to `check_stimulus_sources.py` for the same reason the private
stimulus was — the marker looks for a FUNCTION, and this was inline.

**§2.4's complementarity claim is now a test rather than a paragraph.** A
stable false lock at `df = k*Rs/M` — the M-th power discriminator sees
`M*df = k*Rs`, which aliases to zero, so the loop parks — measured at
Es/N0 15 dB, k = 1:

| M   | alias | EVM honest | EVM false | penalty | M2M4 honest / false | truth-referenced |
| --- | ----- | ---------- | --------- | ------- | ------------------- | ---------------- |
| 2   | Rs/2  | -13.43 dB  | -9.88 dB  | 3.56 dB | 12.97 / 11.32       | **refused**      |
| 4   | Rs/4  | -13.57 dB  | -12.52 dB | 1.05 dB | 13.77 / 12.93       | **refused**      |
| 8   | Rs/8  | -14.83 dB  | -14.61 dB | 0.21 dB | 14.70 / 14.46       | **refused**      |

The receiver DECLARES LOCK at every order. The alignment refuses at every
order. And the penalty the truth-free pair does show **shrinks as M rises**,
because the alias is `Rs/M` and a smaller offset costs less in the front end —
so the metric that can half-see this at BPSK goes blind exactly where §2.4
measures the margin already collapsing (5.4 / 3.3 / 2.8 dB between "on the
bound" and "completely broken"). That is goal 4 in one measurement.

### 8.6b The lock flag's DETECTION side, which nothing had measured

The standard record carries `lock_duty` and `lock_stat_duty` — the share of
the scored window where the receiver asserted `locked`, and where its lock
STATISTIC was merely positive. They are printed with every row.

`DP_MPSK_RX_LOCK_THRESH_DEFAULT` is derived as `sigma_H0 * eta(Pfa)`: a
false-alarm threshold, sized entirely against the no-signal distribution. The
other half of a detector's sizing — how often the statistic clears it when the
receiver IS locked — is a function of Es/N0, and the header's claim that the
statistic "reads ~1.0 at lock" carried no Es/N0 with it. Now measured:

| Es/N0 (BPSK)       | `locked` duty | statistic > 0 |
| ------------------ | ------------- | ------------- |
| 6.79 dB (SER 1e-3) | **100 %**     | 100 %         |
| +1 dB              | 69 %          | 100 %         |
| 0 dB               | **24 %**      | 100 %         |
| −3 dB              | 0.2 %         | 95 %          |

At 0 dB the loops are tracking and a concatenated link over that same record
delivers error-free frames ([The FEC Receive Half](fec-receive.md) §8); what
refuses is the threshold. So the default is an **uncoded-link indicator**, and
`docs/design/lock-detect.md`'s sizing chain has a missing rung here rather
than a wrong number — [#835](https://github.com/doppler-dsp/doppler/issues/835).

**It is reported and not gated, and that is a decision rather than an
omission.** A `lock_duty >= 0.9` gate was written into `dp_rx_check` and
removed after sabotage: `dp_ber_settle` already requires the flag to hold
90 % over 200 symbols before a window opens, so raising the threshold and
dropping lock mid-record both redden the tally gate first and neither could
make the duty gate fire on its own. The claim at the design point is
therefore already enforced — by settling, which every named point must pass —
and what was missing was the NUMBER and the statement of scope.

### 8.7 All four metrics, on a receiver, from one record

`native/validation/rx_frame_fer.c` (`make test` → `validate_rx_frame_fer`) is
the sequence of §8 end to end: a **named frame** → `dp_wfm_frame_assemble()` →
`wfm_synth` → `MpskReceiver` → `ber` + `snr` + `frame_meter`. It is the first
FER measured on a receiver rather than on synthetic outcomes, and the first run
to produce all four metrics together (goal 4). It owns no pulse, no estimator,
no level convention — and **no random number generator at all**: the noise is
`wfm_synth`'s AWGN at a requested Es/N0.

BPSK, RRC β = 0.35 span 8, sps = 8, at the SER = 1e-3 anchor (Es/N0 6.79 dB),
stopping on error counts at both levels:

| frame            | SER      | EVM      | M2M4    | FER         | sync miss | loss  |
| ---------------- | -------- | -------- | ------- | ----------- | --------- | ----- |
| `RX_FRAME_NONE`  | 9.99e-04 | -7.33 dB | 6.68 dB | **n/a**     | n/a       | -0.00 |
| `RX_FRAME_BURST` | 1.14e-03 | -7.33 dB | 6.65 dB | 0.870       | 0.845     | 0.11  |
| `RX_FRAME_CONT`  | 1.19e-03 | -7.31 dB | 6.68 dB | 0.706       | 0         | 0.15  |
| `RX_FRAME_GOLD`  | 1.15e-03 | -7.33 dB | 6.69 dB | 0.773       | 0         | 0.12  |
| `RX_FRAME_ACQ`   | —        | —        | —       | **refused** | —         | —     |

*Note, 2026-10-19 (doppler#2496).* The `RX_FRAME_BURST` sync miss above was
measured at an unstated per-frame false-alarm rate, about 9e-4 at BPSK (§6's
note). The per-frame confirmation now asks for `DP_RX_SYNC_PFA`, 1e-3. At the
#2496 fix, on the same frames, `RX_FRAME_BURST` reads FER 0.864 with sync miss
0.836, against 0.870 and 0.845 from the same harness just before it. Nothing
else in that harness's output moved: the other frames and every record
alignment printed byte-identically before and after.

Five things worth reading off it.

**§5.3 is closed.** `dp_ber_marker_t` has modelled a *periodic* marker since it
was written, and nothing in the tree had ever supplied one — the only thing
that could emit a frame was the DSSS spreader. The record alignment here is the
sync word repeating at the frame period, which is what the field was for.

**A periodic marker costs no leading block.** With an unframed stimulus the 256
symbols that fix the alignment must be given up, because scoring them would
flatter the rate with symbols that had no chance of being wrong. With a
periodic sync word every occurrence is excluded uniformly and scoring starts at
the first one.

**Two refusals, and they are the feature.** `RX_FRAME_ACQ` is refused before a
single burst runs — a preamble has no payload, so there is no BER, no EVM
window and no CRC, and 60 bursts would have ended in a *settling* verdict,
which is the wrong diagnosis for a frame that was never going to be
demodulated. `RX_FRAME_NONE` is measured for the trio and reports FER as
**n/a**, not 0.0: an unprotected stream having no truth-free error detector is
the gap the frame closes, and printing a zero would hide the only thing the
baseline has to say.

**FER is anchored, not just reported.** If payload bit errors were independent,
a frame protecting `L` bits fails with probability `1-(1-p)^L`; clustered errors
hit fewer frames for the same `p`, so that is an upper bound and the gate is
one-sided, asserted on `frame_meter`'s own **lower** limit. Measured against
prediction: 0.706 vs 0.710 (CONT), 0.773 vs 0.698 (GOLD), 0.162 vs 0.152
(BURST, CRC term). The tolerance is 1.15 rather than 1.5 because at 1.5 the
gate was measured to still PASS with the CRC check sabotaged to always fail.

**Two of the gates would otherwise have been vacuous, and both were found by
sabotage rather than by review.** Hard-wiring `sync_ok = 1` — a harness that
stops asking the detector — left every gate green, because an invented miss
rate is still self-consistent with the FER computed from it; the run therefore
asserts the detector was observed both to accept and to refuse. And with 85% of
BURST's frames undetected, the FER anchor is comparing against a number the
harness measured and handed to itself, so it is **skipped with the reason
printed** rather than passed.

## 9. Related

- [Object Validation](../dev/contributing/validation.md) — the certification process this
    harness feeds
- [MPSK Receiver](mpsk.md) — §3.3 (the discriminator tap) and §8 (the
    construction surface)
- [Measurement Suite](measurement-suite.md) — the ADC/spectral metric objects
