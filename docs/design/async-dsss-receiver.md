---
description: "continuous DSSS, from spec to object: the CCSDS 415.1-B-1 specification point (3,000 sym/s at a 4 dB floor), the derived code period, the acquisition hand-off, the asynchronous despreader, the receiver's states, its tracking stage, hand-over and error-rate window at the specification point, the pool's one search, what it costs and the status record"
---

# AsyncDsssReceiver and AsyncDsssPool — continuous DSSS, from spec to object

*`AsyncDsssReceiver` is one C object that searches for a continuous DSSS
emitter, refines the detection, and tracks it until its own lock detectors
say it is gone. `AsyncDsssPool` holds up to ten such signals on one code: N
receivers that refine and track, and **one search, owned by the controller**,
run while any receiver is idle (§5). This page is the design of record for
both: the specification, the CCSDS 415.1-B-1 point with its stimulus and
its one case (§1), the acquisition engine's hand-off (§2), the
asynchronous despreader (§3), the receiver's states, its results at the
specification point, the conclusions, the open findings and next steps,
the tracking stage, the hand-over and the error-rate window (§4), the pool (§5–§9), the release (§10) and what a
holder reads (§11). Bursts are [`burst-bank.md`](burst-bank.md)'s. The runs
behind the numbers here are
[the measurement record](async-dsss-receiver-measurements.md), under the same
section numbers, and a cost is a [published benchmark](../benchmarks.md)
row.*

<a id="designed-and-not-built-yet"></a>

> [!IMPORTANT]
> **Designed, and not built yet**
> ([#982](https://github.com/doppler-dsp/doppler/issues/982)). This page states the
> whole design. These parts of it are not in the code, and each leaves this list
> with the change that builds it:
>
> - **The mark, the trial, the refine in place, the longer clock before the first lock,
>     `handovers`, and the 0.3 s default**:
>     [§10](#10-the-release-the-lock-flags-decide-gone). Today the receiver coasts
>     while its flags are down and lets go by `lost_confirm_s`, which `fade_hold_s`
>     will be the new name of.
> - **The runs of [§4.15](#415-the-certification-of-the-two-links).**

______________________________________________________________________

## 1. The specification

The receiver is specified at the forward link of CCSDS 415.1-B-1, the
command channel alone, with no ranging. The rule is the owner's: the
standard rules unless the owner sets otherwise, and no number is picked.
Every row names its source. A row that neither sets is **NOT SET**, and is
not invented.

| quantity                                | value                                                                                                                                                           | source                                                                                     |
| --------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------ |
| link                                    | forward (network to user), the command (I) channel only                                                                                                         | owner; 415.1-B-1 §4.2                                                                      |
| modulation                              | BPSK: with no range channel, the I channel's parameters apply to BPSK                                                                                           | 415.1-B-1 table 4-1, note 1                                                                |
| carrier suppression                     | 30 dB minimum                                                                                                                                                   | 415.1-B-1 table 4-1                                                                        |
| code                                    | Gold, 2^10 − 1 = 1,023 chips, the generator of figure 4-1, a user-unique initial condition                                                                      | 415.1-B-1 table 4-1, §4.4                                                                  |
| chip rate                               | F_fwd × 31 / (221 × 96)                                                                                                                                         | 415.1-B-1 table 4-1                                                                        |
| chip-rate coherence with the carrier    | peak chip-rate error at most 0.01 chips/s, relative to absolute coherence with the carrier rate                                                                 | 415.1-B-1 table 4-2                                                                        |
| data on the code                        | modulo-2 added, asynchronously                                                                                                                                  | 415.1-B-1 table 4-1                                                                        |
| symbol rate                             | 3,000 sym/s; the standard allows 0.1 to 300 ks/s                                                                                                                | owner: "the use case: 3kbps >= 4dB Es/N0"; the range, 415.1-B-1 table 4-1                  |
| symbol clock                            | within 1 ppm of nominal, on no relation to the code or the carrier; its stability is NOT SET                                                                    | owner: no link standard sets it (415.1, 232.0, 231.0 and 401.0 give no figure)             |
| carrier frequency F_fwd                 | 2.2 to 2.8 GHz                                                                                                                                                  | owner                                                                                      |
| chip rate, epoch rate                   | 3.2146 to 4.0913 Mcps; 3,142.3 to 3,999.3 Hz                                                                                                                    | derived from the two rows above                                                            |
| frequency uncertainty                   | Doppler pre-compensated; the received signal within ±1,500 Hz of best lock                                                                                      | owner-adopted: the owner sets it, taking 415.1-B-1 §7.4.1's figure; pre-compensation, §6.1 |
| frequency rate                          | 400 Hz/s selects which passes are in scope; the pre-compensated residual's rate, 11 Hz/s (`R_env`, §1.8), is the one the tracking loops are sized and judged at | owner; the 11 Hz/s decided as the governing rate, 2026-11-21                               |
| acquisition                             | short-code PN lock with probability at least 90% within 20 s of arrival, the signal within ±1,500 Hz of best lock                                               | 415.1-B-1 §7.4.1                                                                           |
| sensitivity floor                       | Es/N0 = 4 dB: C/N0 38.8 dB-Hz; the BPSK bound there is a symbol error rate of 1.25%                                                                             | owner, the same decision                                                                   |
| the receiver's design C/N0 (`cn0_dbhz`) | the floor's, 38.77 dB-Hz, at every level: a receiver is built once, for its weakest signal                                                                      | owner, 2026-11-21                                                                          |
| capture                                 | the caller's rate, complex; 11 MSa/s by default, where every figure here is measured                                                                            | owner                                                                                      |
| data                                    | the stimulus of §1.4: one CCSDS TC transfer frame a period, 8 to 1,024 octets, with its error control field; no SDLS                                            | owner; 232.0-B-4 §4.1, each field's section in §1.4                                        |
| coding                                  | none in this certification; the link will be coded later                                                                                                        | owner                                                                                      |
| between frames                          | all-zero data: code alone, no symbol transitions                                                                                                                | owner; 415.1-B-1 §6.1                                                                      |

Carrier and code come from one timebase, the chip rate a fixed fraction of
the carrier, and Doppler moves them together; the data clock belongs to
neither ([§1.6](#16-code-and-carrier-are-coherent-the-data-is-not)). The point is one case, a symbol at least a code period
long ([§1.5](#15-the-case-a-symbol-is-at-least-a-code-period)). What is not yet decided is [§1.7](#17-open-decisions). The receiver at this
point is [§4.10](#410-the-tracking-stage) to [§4.12](#412-the-error-rate-window), its runs [the record](async-dsss-receiver-measurements.md). A number in [§2](#2-acquisition), [§3](#3-the-asynchronous-despreader) or [§5](#5-the-pool-n-receivers-one-search)–[§11](#11-what-a-holder-needs-from-the-receiver) names the point it is
measured at. Two of those points are not this one, and their numbers say
nothing about the receiver here: the retired 3.069 Mcps point, and the
pool's 5 Mcps sizing point ([§5](#5-the-pool-n-receivers-one-search)). The page is to be rewritten on this point
alone ([#3993](https://github.com/doppler-dsp/doppler/issues/3993)).

The point's numbers are installed once, in [`doppler/ccsds/ccsds_415.h`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/inc/doppler/ccsds/ccsds_415.h):
the table's rows as constants, what a signal at the point is built from as one
record, at a carrier and a capture rate (`dp_ccsds_415_point()`, in Python
`doppler.ccsds.ccsds415_point()`), a scene's derived rates
(`dp_ccsds_415_scene()`, `ccsds415_scene()`, computed with fast math off so a
C program and its Python twin read the same bits), and the receiver and pool built
there (`Ccsds415Receiver`, `Ccsds415Pool`) from one table of arguments
(`dp_ccsds_415_rx()`). The C harnesses and benches, the 415 demo pair and
`ccsds415_receiver.py` read them there. `R_env` is a constant that
`test_async_dsss_receiver_core.c` holds equal to the pass model it comes
from (`dp_s415_r_env()`, [`native/tests/dp_s415_test.h`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/tests/dp_s415_test.h)).

**What the certification covers.** The receiver's
[certification record](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md)
asserts five limits at each of three points: the 4 dB Es/N0 floor at 2.2 and
2.8 GHz, and 7 dB at 2.8 GHz. The error rate is a sound measurement, it is
not below the BPSK bound, its data symbols are within 1 dB of that bound, no
burst slips, and every burst is handed over inside the carrier loop's pull-in.
At 7 dB that run has too few errors to show the 1 dB, and asserts that the
loss is not shown to pass it. A sixth holds the committed sweep to the same
1 dB, from 4 to 7 dB at both carriers, in an 11 MSa/s capture, and one more
holds it at 12 MSa/s. Those two are the certified capture rates.
Four more are about false detections. On noise alone, at 2.8 GHz,
none is tracked on the seed's own Doppler; at each carrier the share the fine
check passes is not shown to exceed its design. At 2.8 GHz and the 4 dB floor
the share of real signals refused is not shown to pass 1%.

**The 1 dB is on data symbols.** The window opens when every lock flag
is up and the polarity is declared, the carrier moves at R_env, and a burst
that slipped is counted and left out. The 275 symbols that open a frame carry
the code alone and read close to the bound, so they are scored apart and their
loss is printed beside the data's. The figure is the upper end of each
point's own 99% interval on the loss: the Es/N0 applied, less the Es/N0 at
which the BPSK bound gives the measured error rate. How often and how soon
the receiver locks, and how often it slips, are separate measurements.
`validate_async_dsss_receiver_ber` asserts the 1 dB, and shows on every run
that it can be missed.

- **Asserted outside the record:** 415.1-B-1 §7.4.1's acquisition
    requirement, 90% within 20 s, by `validate_async_dsss_receiver_pullin`
    ([`check_acq()`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/validation/async_dsss_receiver_pullin.c)).
    Its full sweep asserts that the probability is demonstrated in every
    cell. Its `--check`, which is what CI runs, asserts only that it is not
    refuted.
- **Measured and printed, not asserted:** the time symbol lock takes to drop
    when the signal goes
    ([#3157](https://github.com/doppler-dsp/doppler/issues/3157)).
- **Not measured at this point:** where the loss goes, stage by stage. The
    record's [table, §2.7](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md#27-where-the-loss-goes-dataloss_sweeptxt) is the 3.069 Mcps point's
    ([#3156](https://github.com/doppler-dsp/doppler/issues/3156)).
- **No limit set:** false locks on noise
    ([#3143](https://github.com/doppler-dsp/doppler/issues/3143)).

### 1.1 The signals

M out of N ($\leq 10$) possible signals are on air at once, with at least
differing code phase and carrier phase trajectory. Each may go off air and
be replaced by a new signal at any moment. All share a common, periodic,
simultaneous data-free block lasting many code epochs. **A signal changes
only after a data-free block**: one goes off air, or a new one comes on, at a
frame boundary, never inside a frame.

This is the pool's premise, from the 5 Mcps point (§5). Whether the single
receiver is certified at the 415.1-B-1 point with other emitters of its code
present is open (§1.7).

### 1.2 The sample rate is derived, not chosen

The caller states its capture's `sample_rate` (11 MSa/s here, and the default of
`Ccsds415Receiver`, `Ccsds415Pool` and `dp_ccsds_415_rx()`); neither the
receiver nor the pool takes a samples-per-chip. The **search** derives $N$,
the samples in one code period, as the smallest power of two of at least
two samples a chip: 2,048 for a 1,023-chip code, a rate of
$5\,\text{Mcps} \times 2048/1023 = 10.0098$ MSa/s. A search tile is one bin
of the $N$-point transform, $1/T_E$ wide, whatever $N$ is. At the
415.1-B-1 point $N$ is still 2,048, a rate of 6.4354 to 8.1905 MSa/s from
the 11 MSa/s capture across 2.2 to 2.8 GHz.

**Only the search is resampled.** The receiver builds a resampler for its
search and for nothing else (`dp_async_dsss_receiver_create()`), and skips
it when the caller's code period is already a whole number of samples.
Refining and tracking run at the caller's rate, in blocks of
`floor(code_len · sample_rate / chip_rate)` samples, 3,500 at 2.2 GHz and
2,750 at 2.8 GHz, where a code period is 3,500.64 and 2,750.50; the
partials close on the code NCO's phase, so a block need not be a whole
period. A pool has no front end of its own: its one search resamples
inside its own receiver, and every pooled receiver reads the caller's
capture as it arrives (§5).

**Why a power of two.** Every search transform is one code period long. At
two samples a chip that is $2 \times 1023 = 2 \cdot 3 \cdot 11 \cdot 31$,
and pocketfft has no radix-31 or fast radix-11 pass: profiling one total dwell of
the one-tile search put about 83% of it in FFT passes and 62% in the
generic radix-31 and the radix-11 passes, and a 2,046-point transform takes
9.89 µs against 1.99 µs at 2,048 (record §9.4). `Acquisition`, `AsyncDsssReceiver` and `AsyncDsssPool`
take no `spc`; the burst objects (`DsssBurstReceiver`, `BurstDemod`)
do.

### 1.3 The loop SNR rule

**The code loop and the demodulator's carrier loop are sized to a loop SNR
of at least 20 dB at the floor.** `rho(dB) = Es/N0(dB) − 10·log10(2·bn)`,
with `bn` normalized to the loop's own update rate so the rate cancels. At
the 4 dB floor that asks for `bn ≤ 0.0126`. The Dll ships at `bn` 0.002
(`DP_ASYNC_DSSS_RX_DLL_BN`) and MpskReceiver's carrier loop at 0.01. The code
loop's per-epoch SNR is Es/N0 over `epochs_per_symbol`, 1.05 to 1.33 at
this point (§1.5), inside the same bound. The carrier loop (correction
before despreading, error formed after) is sized by the same rule, the
20 dB counting the M = 2 detector's squaring loss (owner): its per-update
SNR at the floor is `ρ = C/N0·T`, the loss is
`S_L = 1 / (1 + 1/(2ρ))`, so `bn = ρ·S_L/200`, 0.00993 at 2.2 GHz and
0.00744 at 2.8 GHz (`dp_async_dsss_receiver_carrier_bn()`, held by
`_test_carrier_bn_follows_the_loop_snr_rule`; `validate_async_dsss_receiver_pullin --design`
prints it). `create()` sizes the carrier loop with it at `cn0_dbhz`, no
wider than 0.04 (`DP_ASYNC_DSSS_RX_BN_CARRIER`). Its acquisition bound,
`DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ` at that bandwidth, is 15.59 Hz at
2.2 GHz and 14.89 Hz at 2.8 GHz (the pull-in rows' `base_pullin_hz`):
the empirical offset inside which the loop locks in its normal `5/bn`
updates ("Its bandwidth"). The two carriers differ only through the
squaring loss at each update SNR, so at the 415.1-B-1 floor the rule gives
about 30 Hz of loop bandwidth and a 15 Hz acquisition bound at both. The
step the loop pulls in from without slipping is §4.10's no-slip edge,
11.9 and 11.4 Hz. There is no FLL. Pulling a loop in from a coarse estimate is the hand-over's
problem (§4.4), not the bandwidth's.

### 1.4 The stimulus, one period

The stimulus repeats one period: a gap, an acquisition sequence, a start
sequence, then one CCSDS TC transfer frame of 232.0-B-4 with a data field
of random length. There is no coding and no SDLS.

| part                 | content                                                                                                                | source                                                       |
| -------------------- | ---------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------ |
| gap                  | `G` symbols of all-zero data: code alone                                                                               | owner; 415.1-B-1 §6.1                                        |
| acquisition sequence | alternating ones and zeros, 128 bits                                                                                   | 231.0-B-4 §7.2.2 (16 octets is its preferred minimum length) |
| start sequence       | `1110 1011 1001 0000` (EB90), 16 bits, bit 0 first: it marks where the frame starts, so an error count needs no search | 231.0-B-4 §5.2.2.2                                           |
| transfer frame       | a 5-octet primary header, a data field of 1 to 1,017 octets, a 2-octet error control field: 8 to 1,024 octets in all   | owner; 232.0-B-4 §4.1.1, the fields below                    |

The frame, field by field, in transmission order:

| field                      | bits       | value in the stimulus                                                                | source                                      |
| -------------------------- | ---------- | ------------------------------------------------------------------------------------ | ------------------------------------------- |
| transfer frame version     | 2          | `00`                                                                                 | 232.0-B-4 §4.1.2.2.2                        |
| bypass flag                | 1          | `1`, Type-B \*                                                                       | 232.0-B-4 §4.1.2.3.1                        |
| control command flag       | 1          | `0`, Type-D: the data field is a frame data unit \*                                  | 232.0-B-4 §4.1.2.3.2, table 4-1 (Type-BD)   |
| reserved spare             | 2          | `00`                                                                                 | 232.0-B-4 §4.1.2.4.2                        |
| spacecraft identifier      | 10         | 42 \*                                                                                | 232.0-B-4 §4.1.2.5                          |
| virtual channel identifier | 6          | 1 \*                                                                                 | 232.0-B-4 §4.1.2.6                          |
| frame length               | 10         | the frame's total octets minus one: 7 to 1,023                                       | 232.0-B-4 §4.1.2.7.2, §4.1.2.7.3            |
| frame sequence number      | 8          | 0 * (the value the COP sets on a Type-B frame)                                       | 232.0-B-4 §4.1.2.8, note 3                  |
| data field                 | 8 to 8,136 | random octets, a whole number drawn per frame from 1 to 1,017; no segment header     | owner; 232.0-B-4 §4.1.3.1.2, §4.1.3.2.2.1.2 |
| frame error control (FECF) | 16         | CRC over the header and data field, G(X) = X^16 + X^12 + X^5 + 1, preset to all ones | 232.0-B-4 §4.1.4.1.2, §4.1.4.2              |

\* Arbitrary stimulus content, not the specification: a receiver at this
point makes no use of the field, and any value would do.

**The 1,024-octet maximum is normative from three sections**, not from the
frame-length field: a 5-octet header (§4.1.1), a data field of at most 1,017
octets when the error control field is present (§4.1.3.1.2), and that field's
2 octets (§4.1.4.1.2). §4.1.2.7's note 2 says the 10-bit length field limits
a frame to 1,024 octets; it is a note, and it agrees. The minimum, 1 octet of
data, is the smallest whole number the mandatory data field can hold
(§4.1.1 b, §4.1.3.1.2).

Dropped from 231.0-B-4's coding layer: the BCH codeblocks, the tail
sequence and the randomizer. A frame of 64 to 8,192 bits lasts 21 ms to
2.73 s at 3,000 sym/s.

**The gap is twice what the search needs.** The need is the search model's,
read from the receiver's own search sizing at the worst corner: the 2.2 GHz
end, a design C/N0 of 36.34 dB-Hz (the 4 dB floor, 38.77 dB-Hz, less the
edge's 2.43 dB of loss beyond the band average), R_env (11 Hz/s, §1.8), Pd 0.999 at the
receiver's `pfa` of 1e-3, and the whole total dwell inside the gap wherever it
starts, a gap of at least 2·K·D − 1 epochs
([#3082](https://github.com/doppler-dsp/doppler/issues/3082)):

| D   | K   | the need            | twice it, the gap G              |
| --- | --- | ------------------- | -------------------------------- |
| 72  | 1   | 144 epochs, 45.8 ms | 288 epochs, 91.7 ms, 275 symbols |

These are the model's numbers, not a detection measured at the band edge,
and the gap's length is open (§1.7). The search does not hold its total dwell
`K·D` inside a gap (#3082).

**72 is the model's need, not the depth the search runs.** Given this gap
the engine takes the deepest coherent dwell §2.1's rule allows. At the residual's
rate R_env (11 Hz/s, §1.8, `dp_s415_r_env()`), the drift bound
`f_epoch/√(2·R_env)` is far past the window, so the window's half binds:
`coherent_bins` reads 144 at 2.2 GHz and 180 at 2.8 GHz (⌊(287 + 1)/2⌋ and
⌊(366 + 1)/2⌋, 7-smooth), with a non-coherent count of 1 (`n_noncoh` 1), a total dwell of 45.8 and
45.0 ms. A whole coherent dwell of that depth lands inside the gap wherever it
starts once the gap holds 2·D − 1 code periods, 287 and 359; the 275-symbol
gap holds 287 and 365 whole ones. So the gap holds one whole coherent dwell at the depth run, and is
twice the need only at the model's depth.

**It is installed as a frame description**, built from shipped tools:
`dp_ccsds_415_frame_desc()` (`doppler/ccsds/ccsds_415_frame.h`) describes
one period with every field above named (`gap`, `acq`, `start`, the
header's eight, `data`, `fecf`), the acquisition sequence as the dotted
kind, and the FECF as the description's CRC stage over `version` through
`data`, the same CRC-16 (`dp_crc16_ccitt()`). `test_ccsds_415_frame.c`
holds it to this table at 1, 17 and 1,017 data octets, the FECF to an
independent CRC, and the round trip through `crc_ok()` and the
description's check. Field 0 is the gap, so a receiver finds the frame by
searching for the start sequence, not through `dp_wfm_frame_desc_rx()`,
which takes its sync word from field 0 and refuses this description. From
Python each frame is one `FrameDesc`: the header and data field by
`add_field`, the error control field by `add_derived` and
`add_stage_over(STAGE_CRC16, "header", "fecf")`.
`FrameDesc` has no stage that fills a length count, so the frame-length
field cannot be a derived field; it needs none, because each description
is one frame of one known length, and the caller writes the count into the
header's bits. Checked against main's build at 1, 17 and 1,017 data
octets: the length field reads the total minus one, the FECF matches
232.0-B-4 §4.1.4.2 computed independently, and `crc_ok()` passes.
`FrameDesc` does not bound the data field at 1,017 octets; the stimulus
does. The frame door assembles each period as a bit stream, a continuous
DSSS source takes that stream as its `data=`, the composer's Doppler
channel moves it, and a `RateConverter` takes it to 11 MSa/s. Two
shorter spellings drop a part without saying so: `frame=` on a continuous
DSSS source
([#3083](https://github.com/doppler-dsp/doppler/issues/3083)), and
`Synth.steps()`, which skips the Doppler channel
([#3091](https://github.com/doppler-dsp/doppler/issues/3091)).

### 1.5 The case: a symbol is at least a code period

One ratio sets the physics: the epochs a symbol spans, `E = Re / Rs`, the
epoch rate over the symbol rate. At 3,000 sym/s, across 2.2 to 2.8 GHz,
from the standard's chip rate:

|                                         | 2.2 GHz                                                                                                 | 2.8 GHz  |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------- | -------- |
| epochs a symbol                         | 1.047: a symbol spans more than an epoch                                                                | 1.333    |
| symbol boundaries an epoch              | 0.95: at most one                                                                                       | 0.75     |
| one epoch's correlation in data         | full with no transition in it; with one at fraction f, reduced by the factor 2f − 1 in magnitude (§3.2) | the same |
| partials a symbol at `K` = 4, `P = K·E` | 4.2                                                                                                     | 5.3      |
| 500 symbols, in epochs                  | 524                                                                                                     | 667      |

The floor's C/N0 is 38.8 dB-Hz at both carriers.

What follows, by reasoning:

- **An epoch holds at most one transition**, so a code-period window that
    avoids it is always available: the look-back (§3.6) finds one. The
    carrier detector (§4.4, §4.10) rests on that, and holds only while a
    symbol is at least a code period, which is the case here.
- **2.2 GHz is the near-one end.** A symbol is 1.047 epochs, so
    the symbol boundary creeps through the epoch at the difference of the
    two rates, 142 Hz: almost every epoch holds a transition, and where it
    falls moves slowly.
- **Symbol timing.** The timing detector must hold through the gap,
    hundreds of symbols with no transition. It is DTTL on the in-phase
    rail, in `MpskReceiver`, from create: its error is zero on equal
    decisions, so the loop carries its state through the gap
    ([the demodulator's loops](#the-demodulators-loops)), and the next
    frame's acquisition sequence pulls it back
    ([measurements D9 §3](async-dsss-receiver-measurements.md)).

**The edge of the search's roll.** ±1,500 Hz is inside one epoch's span,
`±1/(2·T_E)`, at both carrier ends, so the search runs one roll (§2.3).
Two things follow, from the code's formulas:

- **The edge's loss.** One roll de-rotates at 0 Hz, so a signal at offset
    `f` loses `sinc(f / Re)` in every epoch: 3.5 dB at ±1,500 Hz at 2.2 GHz
    and 2.1 dB at 2.8 GHz. The search's predicted Pd charges the loss
    averaged over the band, not the edge's.
- **The fold.** One roll's Doppler axis repeats every epoch rate. At
    2.2 GHz the band edge is 71 Hz inside the fold (500 Hz at 2.8 GHz), so a
    signal near the edge can be reported one epoch rate away, and a one-roll
    search cannot tell which side it came from. That error is far outside
    the carrier loop's pull-in.

**Above one symbol a code period**, a symbol rate over the epoch rate
(3,142 to 3,999 sym/s across the band), no code-period window is free of a
transition, and the code loop's symbol-scale coherent dwell shrinks toward one
partial. `create()` refuses it, because the carrier loop's code-period window
(§4.4) needs a symbol of at least a code period.

### 1.6 Code and carrier are coherent; the data is not

The coherency is two statements:

- **Carrier and code come from one timebase.** The chip rate is the carrier
    times 31 / 21,216 (415.1-B-1 table 4-1), so code Doppler is carrier
    Doppler times 31 / 21,216, exactly: ±1,500 Hz is ±2.19 chips/s at any
    carrier. The channel dilates everything it carries by one factor.
- **The data clock is not part of that timebase.** It has no phase relation
    to the code and no fixed rate ratio to it; its rate is whatever its own
    source gives, within 1 ppm of nominal (§1). The receiver may assume
    nothing about symbol timing from the code or the carrier, before or
    after Doppler, so the symbol timing loop is the only thing that knows
    the data clock, and it acquires and holds it with no aid.

415.1-B-1 §2.1 offers BPSK for the forward data "when RF and PN coherency
is not required". That coherency is the turn-around kind, for ranging,
which this point does not do: §1's link is DSSS BPSK with no ranging. It
does not release the chip rate from table 4-1's
ratio or from table 4-2's 0.01 chips/s, and §1's row stands as written.

The code at `edea9c649` models the first as coherent at the source and
dilated in flight. The code-rate offset is `chip_rate · fd / fc` wherever it
is used: the search's hand-off phase (§2.2), the hand-over and both code
loops. The tracking code loop is aided every code period from the tracked
carrier (§4.1); the refine's code loop gets a one-time aid from the seed.
The model does not depend on the chip rate being on the standard's ratio,
and nothing checks that it is. With `carrier_freq_hz` 0 all of it is off.
At this point the harnesses build the receiver with the carrier on (the
`Ccsds415Receiver` and `Ccsds415Pool` views, `doppler/ccsds/ccsds_415.h`), so
every harness this page cites at this point runs the coupling. The library's Doppler channel dilates the whole stream by one
factor (code, data symbols and the gap) and offsets the carrier to match:
the same model. It cannot render a source whose code clock is off its
carrier, so table 4-2's 0.01 chips/s has no stimulus.

### 1.7 Open decisions

Not yet decided:

1. **Where Es/N0 is defined**: at the source, or in the capture. The
    11 MSa/s capture reads 0.06 to 0.17 dB under the source's, mostly from
    its bandwidth; [the record](async-dsss-receiver-measurements.md)'s runs (§4.2) set it at the source.
1. **The gap's length.** Twice the search model's need (§1.4) is the rule
    proposed, not decided.
1. **Keeping the EB90 start sequence** (§1.4).
1. **`refine`**, the knob §4.4 describes: its name, or its retirement.
1. **What must hold at the floor**: how soon after arrival the receiver
    must be decoding. With the dropout time and the lock budget, these are
    the figures the certification's unasserted rows wait on
    ([#3157](https://github.com/doppler-dsp/doppler/issues/3157)).
1. **Whether the link resolves half-cycle flips** (differential coding, or
    a phase-resolving word) or the carrier loop must not flip
    ([#3993](https://github.com/doppler-dsp/doppler/issues/3993)). The
    detector of §4.4 cuts them from 146 to 8 at the floor; it does not
    remove them.
1. **Alone or in company**: whether the single receiver is certified with
    other emitters of its code present, or alone, with company left to the
    pool.
1. **The data clock's stability**: how fast it may wander inside its 1 ppm.
1. **The stages with no certification on record.** The
    [validation log](../dev/contributing/validation-log.md) has no record
    for the code loop (`Dll`), the carrier loop, the Doppler refine
    (`CarrierAcquisition`) or `RateConverter`. Whether each is certified
    before the receiver is a decision of its own.

______________________________________________________________________

### 1.8 The dynamics the receiver is specified for

**The geometry.** The emitter is on a LEO satellite in a circular orbit,
and the receiver is a fixed point on a spherical Earth with a 10°
elevation mask. Earth rotation is left out, and its worst case is a factor
below.

**What 400 Hz/s is.** The specification's 400 Hz/s is the RAW pass's peak
Doppler rate. It fixes which passes are in scope; it is not a rate the
receiver meets.

- **Which passes:** a pass is in scope where its raw peak rate is exactly
    400 Hz/s. On a 50 km altitude grid from 350 km, with the maximum
    elevation solved at each altitude, that is 25 passes across the two
    carriers.
    - Examples: 550 km at 31° (2.2 GHz) or 22° (2.8 GHz); 800 km at 60°
        or 41°.
    - An altitude where even the lowest pass above the mask exceeds
        400 Hz/s, or even an overhead pass stays under it, has no pass in
        scope.
- **Raw figures:** on these passes the raw rate of change of rate peaks at
    2.70 Hz/s².

**Pre-compensation.** The link is steered from an ephemeris, and the
receiver sees what the steering leaves. The specification bounds that
residual offset at ±1,500 Hz.

**The ephemeris error model: an along-track timing error.** The pass
arrives `dt` early or late against the prediction.

- **Residual:** `f(t) − f(t − dt)`, about `f'(t)·dt`; its rate is about
    `f''(t)·dt`.
- **The range of `dt`:** up to the value that makes the residual reach
    1,500 Hz, 3.74 s on these passes.

**The envelope.** The largest |residual rate| at each |residual offset|,
over the 25 passes, every `dt` up to that bound, and both branches of the
pass:

| \|offset\|, Hz | 0-100 | 200-300 | 400-500 | 600-700 | 800-900 | 1000-1100 | 1200-1300 | 1400-1500 |
| -------------- | ----- | ------- | ------- | ------- | ------- | --------- | --------- | --------- |
| envelope, Hz/s | 1.20  | 3.59    | 5.99    | 8.13    | 9.63    | 10.10     | 9.71      | 6.69      |

- **Maximum:** 10.10 Hz/s, at |offset| about 1,050 Hz.
- **Small near zero offset:** under a timing error, zero residual offset is
    where the curve's slope is crossed, not where its rate peaks.
- **Sampled, not continuous:** the envelope is the maximum over a sampled
    grid. Halving the grid to 25 km (50 passes) moves the maximum to
    10.13 Hz/s, and the validator prints both.

**The cross-check: a proportional residual.** The steering removes all but
a fraction `ε` of the curve, so the residual is `ε·f(t)` and its rate is
largest at zero residual offset.

- **What `ε` means:** `ε = 1,500 Hz` over the pass's visible peak offset.
    That is a 3 to 6% error in the satellite's velocity.
- **Largest value:** 18.7 Hz/s on the 50 km grid, driven by the 400 km,
    13.0° pass at 2.8 GHz (`ε = 0.047`). On the 25 km grid it is 24.3 Hz/s,
    from 375 km at 11.6°.
- **It does not converge:** it grows toward the altitude where the
    400 Hz/s pass grazes the mask, where the visible arc and its peak
    offset are smallest.
- **Its role:** it is reported as the bound's cross-check and does not set
    it.

**The link without pre-compensation** (owner, 2026-12-25). The receiver then
meets the pass itself. The scope is altitudes from 350 km, every pass above
10° elevation, any inclination, and the Earth turning. Altitude is the input;
the span and the rate are results (`dp_pass_limits()` over
`dp_s415_scope_all()`):

|                             | 2.2 GHz    | 2.8 GHz    | of the carrier |
| --------------------------- | ---------- | ---------- | -------------- |
| largest offset, at the mask | 56.1 kHz   | 71.4 kHz   | 25.51 ppm      |
| largest rate, overhead      | 1,334 Hz/s | 1,697 Hz/s | 0.607 ppm/s    |
| largest change of that rate | 26 Hz/s²   | 33 Hz/s²   |                |

The third column is what the receiver is built from, rounded up, so one pair of
constants serves every carrier; a test holds them to the pass model, as
`R_env`'s does.

**No oscillator error is in the 25.51 ppm**, at either end. A signal pushed past the
span by one is not searched for, so it is found late in the pass or not at all. A
caller with such an error builds an `AsyncDsssReceiver` and adds it to
`doppler_uncertainty`, the argument that widens the search. The receiver's own oscillator
moves the carrier and not the code, so the rate aid is then wrong by that error times
`chip_rate/fc`. The header says both.

**A caller makes one choice.** `Ccsds415Receiver` and `dp_ccsds_415_rx()` take
`precompensated`, true by default. It sets `doppler_uncertainty` and
`doppler_rate`, and the receiver derives the rest from those two: the search's
depth and span, the refine's rate axis, and the carrier loop's order
([§4.9](#49-the-carrier-loops-order)). There is no argument for an order, a
bandwidth or an averaging time. `AsyncDsssReceiver` gains no argument.

|                               | pre-compensated (default) | not pre-compensated                 |
| ----------------------------- | ------------------------- | ----------------------------------- |
| `doppler_uncertainty`         | 1,500 Hz                  | 25.51 ppm of the carrier            |
| `doppler_rate`                | 11 Hz/s                   | 0.607 ppm of it a second            |
| coherent depth, 2.2 / 2.8 GHz | 144 / 180 code periods    | 60 / 64                             |
| the refine's rate axis        | off                       | on                                  |
| the refine's dwell            | 219 / 235 ms              | 261 / 283 ms                        |
| carrier loop                  | third order, from rate 0  | third order, from the refine's rate |

The default link's search, refine and loop bandwidth are the ones certified for
the two-loop receiver, this one's predecessor, which had a second-order carrier loop here and
another in the demodulator. This one's loop is third order, so its output is
not the same bit for bit; [§4.15](#415-the-certification-of-the-two-links) holds it to being no worse.

**What a draw is (conservative).**

- **Offset at arrival:** uniform in ±1,500 Hz.
- **Rate:** held constant over the 60 s draw at `R_env = 11 Hz/s`, sign
    drawn.
- **A drawn run can pass 11 Hz/s.** `R_env` bounds a prediction that stays
    in the span from rise to set. The certified draw (`dp_s415_draw()`)
    bounds its prediction's age over the run alone, so the age can be older:
    `test_dp_s415_draw` prints, over 300 draws of 60 s (seeds 1 to 300), a
    largest rate with a median of 5.1 Hz/s and a 99th percentile of 16.4, and
    12 % that pass 11.
- **The conservatism, in one line:** `R_env` is the timing envelope's
    maximum over every offset (10.10 Hz/s), times the one effect the model
    leaves out, Earth rotation at its worst,
    `1 + ω_E / ω_orbit = 1.074` (10.84), rounded up to
    the whole Hz/s. Against the envelope at a given offset, that is 1.1×
    at 1,050 Hz and about 9× near zero.
- **In bounds:** a constant 11 Hz/s moves the offset 660 Hz over 60 s.
    When `|f0| > 1,500 − 660 = 840 Hz`, the rate's sign is drawn toward
    zero, so the offset never leaves ±1,500 Hz.
- **Static draws:** a fixed offset at zero rate is the limit of a pass far
    from closest approach.
- **Not a use-case cell:** a constant rate at the specification's 400 Hz/s
    sweeps 6 to 24 kHz over a draw, far outside the span. It is a
    diagnostic only, never scored as the use case (owner, 11-17: "We don't
    want to test what will never happen").

**What the loops meet on the pre-compensated link**, at the owner's rule (§1.3; `bn = ρ_floor·S_L/200`,
0.00993 at 2.2 GHz and 0.00744 at 2.8 GHz), the larger of the carriers':

|                                                          | at R_env (11 Hz/s)        | at the cross-check's largest           |
| -------------------------------------------------------- | ------------------------- | -------------------------------------- |
| order-2 lag                                              | 1.27°                     | 2.15° (18.7 Hz/s) to 2.80° (24.3 Hz/s) |
| hand-over error from drift over the refine's total dwell | 11 Hz/s × 0.045 s, 0.5 Hz |                                        |

The hand-over figure compares with 7 to 8 Hz static.

The numbers on this section come from
`validate_async_dsss_receiver_pullin --design`, the `# pass` section, and
`--dynamics pass` draws them.

**The carrier-to-code rate aid.** Code and carrier are coupled at the
source and in the channel (owner, 2026-11-21): one timebase at the
emitter, and one dilation factor in flight (§1.6). A steering that
pre-compensates acts on the two together, so what it leaves is a residual
of the coupled pair: a residual carrier offset `δf` comes with a residual
code-rate offset of `δf · chip_rate / fc`, exactly. The receiver adds the
carrier loop's frequency, scaled by `chip_rate / carrier_freq_hz`, to the
code NCO's rate every code period (`adr_track_period()`, through
`dp_dll_set_rate_aid()`). That is this residual's code part, so the aid
stays on.

What the code loop carries is therefore the aided residual, not the
residual itself:

| at the specification point                                                   | unaided               | aided, what the code loop carries                        |
| ---------------------------------------------------------------------------- | --------------------- | -------------------------------------------------------- |
| offset, the carrier's ±1,500 Hz                                              | ±2.19 chips/s         | the carrier loop's frequency error × 1.461 × 10⁻³        |
| rate, `R_env` (11 Hz/s)                                                      | 0.0161 chips/s²       | one code period's hold of the aid: 4 to 5 × 10⁻⁶ chips/s |
| a hand-over error at the carrier loop's no-slip edge (11.9 / 11.4 Hz, §4.10) | inside the offset row | 0.017 chips/s while the carrier loop pulls in            |
| the source's own chip-rate error, table 4-2                                  | 0.01 chips/s at most  | the same; no aid sees it, and no stimulus renders it     |

`1.461 × 10⁻³` is 31 / 21,216. The hold is `R_env · T_E · 31/21,216`, with
`T_E` 0.318 ms at 2.2 GHz and 0.250 ms at 2.8.

So the code loop's stress is the carrier loop's own frequency error, the
hand-over's transient while the carrier pulls in, and table 4-2's
0.01 chips/s. None of the four rows reaches the code-lock sizing (§4.10): over
one code period the largest, 0.046 chips/s, moves the code 1.5 × 10⁻⁵ of
a chip, so the coherent dwell's derates are the replica and the placement alone.

## 2. Acquisition

### 2.1 Two searches, one engine

The continuous and burst searches are two flavors of one Python class,
`Correlator`, picked by `framing="continuous"` or `framing="burst"`, over
one `dp_correlator_state_t`
(`native/inc/doppler/correlator/correlator_core.h`). The one class refuses a knob its flavor would not honor instead of
carrying "ignored here" caveats
([the correlator's constructor](correlator.md#3-one-constructor)). State, auto-sizing,
`push()` and serialization are shared. The continuous search takes the code
(as NRZ chips), `sample_rate`, `chip_rate`, `symbol_rate`, a design
`cn0_dbhz`, a one-sided `doppler_uncertainty`, `pfa`, `pd`, a CFAR
`noise_mode`, and the two inputs that size its coherent depth, `code_only_epochs` and `doppler_rate`.
Everything else it derives; there is no `doppler_resolution` and no
`max_noncoh`.

**`doppler_bins` is the whole Doppler grid** a hit's `doppler_bin` indexes:
the coherent depth `coherent_bins` times the frequency windows the engine
rolls one epoch's spectrum across when the uncertainty is wider than one
epoch's span ([`acq-surface.md`](acq-surface.md) §3).
The non-coherent count is a separate axis. On the continuous door `n_noncoh`
is auto-selected to meet `pd` at `pfa` and read-only, bounded only by a
safety valve (`DP_CORRELATOR_N_NONCOH_SAFETY_CEILING`, a count of 256) because the
semi-analytical `pd_predicted` model turns non-monotonic past it. A burst
engine never adds to its non-coherent count: it sizes on the burst and reports `underpowered`.

**Two inputs size the coherent depth `D`: `code_only_epochs` and
`doppler_rate`.** It is the smaller of `⌊(code_only_epochs + 1)/2⌋`, so a
whole coherent dwell always fits inside the pure-code window, and
`f_epoch/√(2·doppler_rate)`, which is `f_epoch/√1000` at 500 Hz/s and
`f_epoch/√22` at the 415.1-B-1 point's residual rate R_env (11 Hz/s), so the
drift over one coherent dwell stays inside half a slow-time bin, rounded down to a
7-smooth length (`dp_fft_smooth_floor()`): `D` is a slow-time FFT length,
and a prime factor of 13 or more costs the FFT its slow path, so 94 epochs
run as 90. `code_only_epochs`
counts the **whole** epochs a window holds at any chip phase: the window is
`W` symbols on the data clock, with no fixed relation to the code clock, so
a partial epoch is lost at each edge and
`code_only_epochs = ⌊W · cps / L⌋ − 1`. It defaults to 1, which is `D = 1`:
the epoch-by-epoch search. `AsyncDsssReceiver` takes the window as a time,
`code_only_s`, and derives `code_only_epochs` from it (§2.3).

### 2.2 A detection is a physical record, never a grid index

`dp_correlator_handoff_t` (`native/inc/doppler/correlator/correlator_core.h`) is the data; the
*hand-off* is the action that turns a raw `push()` hit into it and gives it
to the next stage. The record crosses a thread or process boundary, so it
cannot be the grid-relative `(doppler_bin, code_phase)`, which mean nothing
without also shipping the emitting engine's `spc` and `doppler_res_hz`.
Every field is in a physical unit and the record is a flat, pointer-free
POD. `dp_correlator_build_handoff()` builds one from each hit of a continuous
engine. `AsyncDsssReceiver`'s `seed()` takes three of its fields,
`chip_phase`, `doppler_hz_est` and `cn0_dbhz_est`, and the receiver's own
hit takes that same path. A hit whose Doppler is at or past half the sample
rate is outside the seed domain (`dp_async_dsss_receiver_seed_ok()`): it is
refused as a seed and counted in `refused_hits`, and the search goes on.

| Field              | Type       | Description                                                                                      |
| ------------------ | ---------- | ------------------------------------------------------------------------------------------------ |
| `samples_consumed` | `uint64_t` | Sample offset since this engine's stream start that the detection's epoch ended at — replay-safe |
| `chip_phase`       | `double`   | Code phase in CHIPS, the code-tracking seed for the next stage                                   |
| `doppler_hz_est`   | `double`   | Coarse Doppler in Hz, already folded, signed and scaled from the raw bin index                   |
| `doppler_res_hz`   | `double`   | Width of that estimate — the ±`doppler_res_hz`/2 a refine or tracking stage still has to close   |
| `cn0_dbhz_est`     | `double`   | C/N0 estimate, dB-Hz — sizes downstream loop bandwidth and dwell                                 |
| `peak_mag`         | `float`    | Raw CFAR peak magnitude — observability passthrough                                              |
| `noise_est`        | `float`    | Raw CFAR noise-floor estimate — observability passthrough                                        |
| `test_stat`        | `float`    | Raw CFAR gating statistic — observability passthrough                                            |

**The record carries no timestamp.** The engines are pure sample-domain,
with no I/O; whatever feeds them samples owns the clock and stamps a record
at its `samples_consumed` (§11.3). The field list is the header's own.

**`chip_phase` is where the code will be, not where it was.** A hit is
decided at its total dwell's end and the seed is wanted at the next sample, so
`dp_correlator_build_handoff()` advances the phase by the drift over half the
total dwell on the hit's own Doppler. **Neither constructor takes a
`carrier_freq`**: the engine works in baseband Doppler Hz, and a
baseband-only caller never has to name one. A caller that knows the carrier
tells the engine afterwards (`dp_correlator_set_carrier_freq_hz()` /
`set_carrier_freq_hz`), which turns on that advance and, inside a
coherent dwell of `D > 1` epochs, aligns the coherent dwell's epochs on the dilated code
clock. `AsyncDsssReceiver` passes its own `carrier_freq_hz` on.

### 2.3 The receiver's search: a slow-time depth from the code-only window, total dwells on the shared sample count

**The receiver's search** is the continuous door, sized from two physical
create parameters: `code_only_s`, the code-only window in seconds, which
the receiver turns into `code_only_epochs = ⌊code_only_s · chip_rate / L⌋ − 1`, and `doppler_rate` in Hz/s, passed through. Both default to 0, which is
`D = 1`: one-epoch coherent dwells over its one-sided `doppler_uncertainty`. The
depth it runs is the read-only `coherent_bins`. `n_noncoh` is sized to `pd`
at `pfa` for its `cn0_dbhz`. The engine reports up to 16 peaks a total dwell
(`max_peaks`); the receiver drops those within a chip of an excluded code
phase (`set_exclusions()`) or of a stronger peak, and takes the survivor at
its rank (`set_rank()`, 0 = the strongest, the default), or nothing that
total dwell. With no exclusions at rank 0 that is the one-peak detector's pick.
An uncertainty wider than one epoch's span, `±1/(2·T_E)`,
is covered by the engine's roll across frequency windows, which it fans
across up to four threads, or the online cores when there are fewer, unless
`set_threads()` says otherwise. The hand-over's fine estimate runs on the same
count, where it searches chirp rates
([#4037](https://github.com/doppler-dsp/doppler/issues/4037)): at `D = 1`
it wakes its workers at the end of every code period, and a wider default takes
cores from whatever runs beside the receiver. Four is a choice, not a measurement. A
pool's one search takes the pool's own thread count (§5), and a standalone
`Correlator` every online core.
The search is
bit-identical at any thread count. What
searching costs is §9.

**Every total dwell starts on the coherent-dwell grid of the receiver's own input count.**
The receiver counts every sample fed since create; in a pool the one search
counts the pool's samples the same way. A search restarted by `reset()`, a release, a refused hand-over or
`configure_search_raw()` first discards input up to the next multiple of
`D · N` samples, at most one coherent dwell (30 ms at `D = 90`), so searchers
re-armed at different times still sum the same coherent dwells. The count and
the alignment owed travel in the state blob. At `D = 1` the grid is one
code epoch.

**The slow-time depth `D > 1` is safe only inside a pure-code window.**
Coherent combining across data aliases the data's own spectrum across the
Doppler axis and mislocks structurally
([`acq-surface.md`](acq-surface.md) §9). Inside a window of code
alone there is nothing to alias. The engine does not know any emitter's
window phase, so it sums **non-overlapping coherent dwells of `D` epochs**, one
coherent surface per coherent dwell, detected per coherent dwell. A whole coherent dwell always lands
inside a window once `W ≥ 2D − 1`, and `⌊W/D⌋` land in a row for
`n_noncoh` to accumulate. A `D`-point slow-time FFT at the epoch rate
subdivides one epoch's span into `D` Doppler bins; it never widens it. At the
3.069 Mcps geometry a 450-symbol code-only window holds 499 whole
epochs, and the 500 Hz/s bound gives 94, which the engine runs at the
7-smooth `D = 90` (a slow-time FFT length, #1247): a 33.3 Hz Doppler bin and 19.5 dB
of coherent gain. A coherent dwell that straddles data spreads its emitter over the `D`
Doppler bins, about `10·log10 D` down **at its own code phase**: a weaker copy, not
a mislock. Pinned by `native/validation/acq_block_coherent.c`. The receiver
runs this depth when given its window: at 32 dB-Hz, `D = 90` finds a signal
inside one 170-symbol window that `D = 1`, needing a non-coherent count of 256, cannot decide
there (`test_async_dsss_receiver_core.c`,
`_test_depth_finds_what_one_epoch_misses`).

**At the 415.1-B-1 point** the 275-symbol gap and the residual's rate R_env
(11 Hz/s, §1.8: the receiver is told the rate it meets, `doppler_rate`,
and the raw pass's 400 Hz/s only selects which passes are in scope) give
`coherent_bins` 144 at 2.2 GHz and 180 at 2.8 GHz (the window's half, the
drift bound far past it), a non-coherent count of 1, and one frequency window, since
±1,500 Hz is inside one epoch's span. A Doppler bin is 21.8 and 22.2 Hz, and the
surface the peak is picked on is interpolated to twice that density
(`DP_CORRELATOR_DOPPLER_INTERP`). A coherent dwell's Doppler is its mean over the
coherent dwell, so at the coherent dwell's end it is half a coherent dwell old, about 23 ms: 0.25 Hz
at R_env. That is what a hit hands on: one of the two Doppler bins bracketing
the truth, not always the nearer, since at a near tie noise decides. So
it is within one Doppler bin, 21.8 / 22.2 Hz, plus the age, and within half one,
10.9 / 11.1 Hz, only when the nearer Doppler bin wins.
`validate_async_dsss_receiver_lock`'s ramp asserts the first on every draw
(a hand-over two Doppler bins off is its failing case) and prints how many land on
the far Doppler bin. At `f4d885343` its `--check` put one of six there, from the
start whose truth sits 0.9 Hz from the two Doppler bins' midpoint (+10.21 and
−12.01 Hz, one Doppler bin apart). The refine then hands the carrier loop its fine
estimate ("The hand-over: the M-th power of the refine's partial
dumps").

**With the refine off, the far Doppler bin is outside the carrier loop's edge.**
The no-slip edge is 11.9 and 11.4 Hz ("Its bandwidth"), so a hand-over on the far
Doppler bin starts the loop past it, and that draw's lock time is the loop's
pull-in law's, not the budget's. That is the fallback's pull-in time. Its
value is not derived on this page: it waits on the pull-in law's paper.

**The engine's windowing ships.** Its roll of one epoch's spectrum across
frequency windows, the alias check a pick near a window's edge gets
(`dp_search_resolve_tile_alias`), and the roll per thread on persistent workers
are current engine behavior, and the pool's search runs on them. Their design text is §2.3 at
[`4a4c437d0`](https://github.com/doppler-dsp/doppler/blob/4a4c437d0/docs/design/async-dsss-receiver.md)
until it moves to [`acq-surface.md`](acq-surface.md)
([#2500](https://github.com/doppler-dsp/doppler/issues/2500)).

### 2.4 The searcher is watched, not trusted

A hit says where a peak was and nothing about what else stood on the
surface, how close the gate came on the total dwells that fired nothing, or
whether one emitter's splatter was about to be listed as two. So the engine
carries its own instruments, attach-on-demand: detached, a decided total dwell
costs three predicted-not-taken branches, and nothing rides in a state
blob. `AsyncDsssReceiver.set_telemetry` forwards them as `<prefix>.acq`.

- **Ten probes per decided total dwell**, `set_telemetry(tlm, prefix, decim)`:
    the test statistic and the gate it was held to (plotted together they
    show where a hit fired and how close the misses came), the CFAR
    reference, the strongest cell's value and its native Doppler bin and lag,
    the picks in the total dwell and how many were held as same-code-phase twins,
    the strongest pick's concentration, and whether the gate fired.
- **The surface and the complex intermediates under it.** `keep_surface`
    then `surface(out)` gives every cell divided by the reference the gate
    used, so a cell reads as its own test statistic and the gate is a flat
    plane on a plot, with `surface_doppler_hz()`/`surface_chip_phase()` as
    its axes, from the same mapping a `dp_correlator_handoff_t` carries.
    `dp_correlator_set_surface_sink(fn, ctx, decim)` hands every `decim`-th
    total dwell's surface to a callback on the pushing thread. Underneath,
    `surface_complex(out)` is the coherent dump the last total dwell was decided
    on, `block_prompt(tile, col, out)` one cell's `D` per-epoch correlations
    (the despread stream at epoch rate), and `block_raw(out)` the coherent dwell's
    epochs as pushed, for a re-correlation at any phase, rate or symbol
    boundary the grid lacks.
- **The concentration is the splatter discriminator.** One emitter does
    not make one peak, and every extra copy sits at its **own code phase**,
    while a second emitter is a second column. So the probe is the
    strongest pick's main-lobe power (its Doppler bin and one either side, the
    exclusion zone's width) over the total power of its whole column: near
    1 for one clean emitter, about 0.5 when a data transition splits it
    into twins at other Doppler, lower for a coherent dwell that straddles data.

______________________________________________________________________

## 3. The asynchronous despreader

The receive-side despreader when the **data-symbol rate is on the order of the
code-epoch rate but asynchronous** to it. Its shipped form is
`track.Dll(..., segments=K)` (§3.4).

### 3.1 An independent symbol clock slides through the epoch

A DSSS receiver despreads by integrating early/prompt/late correlations over one
**code epoch** (`TE = sf·sps` samples) — an integrate-and-dump locked to the
*code* clock. That works when the symbol clock is locked to it at an integer
ratio (GPS C/A: 20 epochs per bit, edges on epoch edges). It breaks when the
symbol clock is independent: with `T_sym = TE · (1 + delta)`, an independent
symbol phase and `T_sym ≈ TE`, there is about one symbol per epoch, a transition
roughly every epoch, and `delta ≠ 0` slides the symbol boundary continuously
through the epoch at the beat rate `delta / TE`.

### 3.2 Per-epoch despreading cancels itself half the time

The coherent prompt over an epoch whose data flips at fraction `f ∈ [0,1]` is
`P(f) = A·[f·d1 + (1−f)·d2] = A·d1·(2f−1)`: full despread at an epoch edge, and
**zero** for a flip mid-epoch. Because `f` sweeps through every value, about half
of all epochs straddle a transition and their prompts collapse. Both
consequences follow from `P(f)` alone. Per-epoch data decisions floor, because
`P(f)` near `f = 1/2` is near zero at any Es/N0, and `(|E|−|L|)/(|E|+|L|)`
collapses to `0/0` on those epochs, starving the DLL. At one prompt per epoch
the symbol clock is **unobservable**, and the integration window is forced to
straddle transitions. And the failure has a fingerprint: the flip's fraction
`f` advances by `delta` each epoch, so the envelope `A·|2f−1|` of the
prompt-magnitude stream `|P[n]|` repeats every `1/|delta|` epochs and its
spectrum carries a **tone at `|delta|` cycles per epoch** — what to look for
when a DSSS link shows unexplained despread fades.

### 3.3 Partials give the symbol clock its own observability

Each code epoch is split into `K` sub-epoch **partial** prompt correlations of
`TE/K` samples at known code phase — `K` despread samples per epoch, so the
symbol clock is observable. The full-symbol despread the epoch-locked window
could not form is then a matched filter over the partial stream, run on the
symbol clock instead of the code clock. In `AsyncDsssReceiver` that is
`MpskReceiver`'s integrate-and-dump matched filter (`DP_MPSK_RX_PULSE_IANDD`, the
rectangular symbol's own), reached through a `RateConverter` that takes the
partial rate to `sps` samples a symbol ([§3.4](#34-the-despreader-removes-the-code-and-outputs-samples)), with `MpskReceiver`'s timing
loop placing the dump on the symbol boundaries. Without a matched filter a
rectangular symbol is sampled at one partial, which carries about `1/P` of
its energy, `P` the partials a symbol spans (4.44 at the 3.069 Mcps
point's geometry, [§3.7](#37-the-symbol-period-lifts-the-code-locks-coherent-dwell-to-symbol-scale)).

**At the 415.1-B-1 point** the BER of a receiver that has settled, on data
symbols, sits 0.76 to 0.87 dB from the bound, `Q(sqrt(2 Es/N0))`, from 4 to
7 dB at both carriers, in an 11 or 12 MSa/s capture, at 4,000 errors a point:
0.93 dB at most at 99% confidence, inside the 1 dB limit
([§1](#1-the-specification)). All 1,283 bursts settled and none slipped. The rows, and how the loss spreads from burst to burst, are section
2.6 of the
[certification record](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md);
`make validate-async-receiver-ber` records them again.

**At the retired 3.069 Mcps point**, which says nothing about the one above:

- `_test_awgn_esn0_floor`
    ([`native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c))
    holds the BER under 5% at 4, 5, 6, 8 and 10 dB.
- Where the loss goes is [the record's §2.7](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md#27-where-the-loss-goes-dataloss_sweeptxt), measured by
    `validate_async_dsss_receiver_loss`
    ([`native/validation/async_dsss_receiver_loss.c`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/validation/async_dsss_receiver_loss.c)): that point's stimulus
    at known truth, through more and more of the shipped chain, each stage
    scored as a BER-equivalent loss. The same measurement at the 415.1-B-1
    point is not made
    ([#3156](https://github.com/doppler-dsp/doppler/issues/3156)). At 5 dB,
    over 16 bursts:

| stage                                                                                                                                 | its cost at 5 dB           |
| ------------------------------------------------------------------------------------------------------------------------------------- | -------------------------- |
| the cut into `K` = 4 partials a code period                                                                                           | 0.41 dB                    |
| the `Dll`'s output, held at truth                                                                                                     | none measurable (−0.00 dB) |
| the `RateConverter`                                                                                                                   | none measurable (+0.01 dB) |
| the demodulator's timing and carrier loops                                                                                            | 0.07 dB                    |
| the front end's tracking: the carrier loop (correction before despreading, error formed after), the code loop and the refine hand-off | 0.04 dB                    |

**The cut is geometry.** At 4.44 partials a symbol a partial straddles a
symbol edge, and the matched filter cannot weigh its two halves apart; ideal
sums at known timing lose the same. Against `K`, the ideal sums' loss on the
same bursts (the cut above is that less S0's 0.02 dB): 3.79 dB at 1, 1.17 at
2, 0.43 at 4, 0.18 at 8, 0.09 at 16. The receiver does not
run at `K` = 8
([#2506](https://github.com/doppler-dsp/doppler/issues/2506)).

**The code path sums the partials coherently** over a one-period window and
takes the powers of the sums. A data flip changes the sign of every partial after
it, so a window across a flip cancels in part ([§3.2](#32-per-epoch-despreading-cancels-itself-half-the-time)); the look-back ([§3.6](#36-the-look-back-window-finds-the-transition-free-epoch)) picks,
each period, the one-period window with the most prompt power, the one with the
least of a flip in it, and the discriminator runs on that window's sums. It needs
no symbol timing, so it works from cold start: the bootstrap order is code
(the DLL) → symbol timing → data. Given the symbol period, [§3.7](#37-the-symbol-period-lifts-the-code-locks-coherent-dwell-to-symbol-scale) lifts the same
search to the symbol scale.
`K` sets two things: the output rate, `K` despread samples per period, and the
look-back's grain, since a candidate window starts only on a partial boundary.

### 3.4 The despreader removes the code and outputs samples

Its one job is to remove the PN code and emit samples. The asynchronous symbol
clock is merely *why* it despreads in `K` partials; symbol extraction is
downstream, in separate objects fed from its output. This is
`track.Dll(..., segments=K)` and no new object: `segments=1` is the classic
coherent full-epoch DLL, `segments=K>1` is the streaming async despreader, and
what follows it is symbol timing, then bits.

**The carrier is wiped before it.** The code loop's sums are coherent over a
code period (§3.3), so it is blind to the carrier's phase but not to a residual
frequency: a residual `Δf` costs a window of `T` seconds `sinc²(Δf·T)` of its
power, **−3.9 dB** at half a `1/T` bin, and a whole cycle per period nulls it
(`native/tests/dll/test_dll_core.c` §6d). So the receiver runs its carrier loop
upstream: `carrier_nda` at M = 2 wipes the carrier from the input once a
sample, takes one update a code period on the coherent sum over the window
the Dll's look-back picks, and hands the same estimate to the code loop as
its rate aid, `carrier_offset / carrier_freq`, because the motion that
shifts the carrier dilates the code (§4.10). Each emitted partial is a `TE/K`-sample integrate-and-dump, so
whatever residual the carrier loop has not yet nulled barely dents the output:
`sinc(Δφ/2)` with `Δφ = π/K` at half a bin, **−0.2 dB** at `K = 4`. That
residual rides out to the demodulator's own carrier loop.

**This is the carrier loop: correction before despreading, error formed
after.** Its error is the M = 2 error `Im(w²)` on one code period's
coherent window sum `w`, over the unit denominator: the square removes the
data's sign with no decision. Its bandwidth is §1.3's rule, a loop SNR of
20 dB at the floor counting the squaring loss, which at the 415.1-B-1 floor
is about 30 Hz of loop bandwidth at both carriers ("Its
bandwidth").

**Its one job also forbids coupling `segments` to a demodulator's `sps`.** The
partial rate is `K·chip_rate/SF`, chosen for the code loop's own variance and
nothing else; a demodulator's `sps` is chosen for its own reasons, and
`doppler.resample.RateConverter` bridges them. Picking `K` so that
`round(K·T_sym/T_epoch)` lands on an integer makes a perfectly good `Dll`
tuning look downstream-broken.

### 3.5 Code lock reuses acquisition's own statistic

A tracking channel must always answer *am I locked?*, so the DLL carries an
always-on lock detector built on **acquisition's** non-coherent test
statistic — acquire and track then agree on what "detected" means. Each coherent
dwell contributes its prompt power: a partial in `segments` mode, the full-epoch
prompt at `segments=1`, and the symbol window once the symbol period is
given (§3.7). `N = n_looks` consecutive coherent dwells give
`R = sqrt(2·Σ|P_k|² / E|O|²)`, which under H0 has
`P(R > η) = marcum_q(N, 0, η)`, exactly the acquisition tail; a caller sizes
`η = det_threshold_noncoherent(pfa, N)` and `N = det_n_noncoh(snr, …)` for a
target `(Pfa, Pd)`.

**The noise reference is an off-peak tap, not a second channel.** Each coherent
dwell is correlated a second time at a random whole-chip offset, re-drawn every
epoch and kept `noise_guard` chips, the spacing plus two, clear of the
prompt/early/late lobe; for a low-sidelobe code that correlation is
signal-free, so `|O_k|²` samples the per-coherent-dwell noise power. **The test depth
and the noise-averaging length are decoupled**: `N` sets the χ²(2N)
threshold, but the reference must average many more cells or its own
variance inflates Pfa. `dp_dll_configure_lock()` sizes the reference's EMA
for an estimator SNR (`dp_det_ema_alpha()`); left to derive it from `N`, it
holds the reference's spread to an eighth of the statistic's own
`1/sqrt(N)`, floored at about 33 dB, which is `1/α = max(1024, 32·N)`
(`native/tests/dll/test_dll_core.c` §7). It is a cumulative-mean bootstrap until
`1/α` coherent dwells have accrued and a fixed-α EMA after, so the floor is unbiased
from the first coherent dwell rather than seed-dominated through a warm-up of `1/α`
coherent dwells. The decision is verify-counted (`lockdet`): declared after
`det_verify_count(pfa, pfa·1e-3)` consecutive decisions over the gate, two
at 1e-3, and dropped after two under it. On noise its realized
per-decision rate runs above the configured `pfa` (the record's §12.15
measured about twice it;
[#2503](https://github.com/doppler-dsp/doppler/issues/2503)).
`Dll.locked`, `Dll.lock_stat` and `Dll.noise_est` read
it back, inside the normal `steps()`, with no opt-in.

### 3.6 The look-back window finds the transition-free epoch

The code loop's error comes from the one-epoch window with the **most prompt
power**, found per epoch across the current and the previous epoch, on the
assumption of at most one data transition per epoch.
`native/inc/doppler/dll/dll_core.h` is the C port of this design and names
its artifacts after it, so the two can be read against each other.

```mermaid
flowchart LR
RX["RX SAMPLES<br/>carrier wiped"] --> COR
NCO["U32 CODE NCO<br/>2^32 = ONE CODE PERIOD"] -->|"PHASE WORD + TAP WORDS"| GRID["× 2·sf<br/>GRID POINT i, WEIGHT μ"]
GRID -->|"i + μ"| REP["LOCAL CODE<br/>2 SAMPLES/CHIP, INTERPOLATED"]
REP -->|"E / P / L"| COR["PARTIAL SUMS<br/>K PER EPOCH"]
COR --> LB["LOOK-BACK<br/>MOST-POWER WINDOW"]
LB --> TED["TED<br/>0.5·(Ep − Lp) / Pp"]
TED --> LF["LOOP FILTER"]
LF --> SCALE["SCALE TO<br/>CYCLES / SAMPLE"]
SCALE --> SH["SAMPLE<br/>AND HOLD"]
AID["RATE AID"] --> SH
SH -->|"PHASE INCREMENT"| NCO
```

The epoch is cut into `windows` = `segments` partials, each closing when
the code phase crosses the next `sf/segments` chips, so the count need not
divide the epoch's samples: the receiver's tracking `Dll` takes 4, partials
of 511.5 samples on average at the 3.069 Mcps point's 2046 (§3.4, §4.1). A
count can also be derived from a tolerable async correlation loss
`max_error_db`: `dp_dll_lookback_segments()` takes the fewest partials
whose share of the epoch is within it, `⌈1 / (1 − 10^(−max_error_db/10))⌉`:
10 at 0.5 dB, at every sample rate, which is how the receiver sizes its
refine-stage `Dll` (`refine_max_error_db`). Per epoch, over the
prompt product `x`, schematically (the `reshape` is exact only when
`windows` divides the epoch's samples):

```text
partial_sums    = x.reshape(windows, window_size).sum(axis=1)
sums            = partial_sums.cumsum()         # this epoch, forward
backward_sums   = partial_sums[::-1].cumsum()   # this epoch, reversed
correlations[k] = |sums[k] + last_backward_sums[::-1][k+1]| / (sf·spc)
correlations[-1]= |sums[-1]| / (sf·spc)
max_window      = argmax(correlations)
window_index    = (windows − 1 − max_window) · window_size
```

`max_window` is the transition-free window, `window_index` its start measured
back from the end of the previous correlation, and `correlations[max_window]²`
the signal-plus-noise power the discriminator normalizes by. Early and late are
summed over the same window, and the error is the **power-domain**,
prompt-normalized form
`0.5 · (early_power − late_power) / signal_plus_noise_power` — not a
magnitude-domain `(|E|−|L|)/(|E|+|L|)` ratio.

The partial sums double as the integrate-and-dump output, each divided by
the samples it spans and by a **slowly tracked level**: the running mean of
the winner's magnitude, `max_abs` = `correlations[max_window]`, over
`DP_DLL_OUT_LEVEL_PERIODS` = 32 periods, its plain mean until 32 have accrued. The output then sits near unit amplitude at any input gain,
which the timing detectors downstream assume. Not by the period's own
`max_abs`: that divisor carries the period's own noise, so it compresses the
in-phase error against the quadrature and couples the symbols that share a
period, measured at 0.2 dB of error rate while the EVM reads better than the
error rate allows
([#2495](https://github.com/doppler-dsp/doppler/issues/2495)). The header
(`dll_core.h`) sets the length inside a band, 16 to 40: at least 16 holds
the compression, measured, under 0.15 dB, and at most 40 settles a step in
level to 1% inside a third of the data-free block. At 32 the settle is 146
periods, 49 ms at the 3.069 Mcps point, and the output's scale follows a step
until then. Over the first periods after create or reset the level is their
plain mean, so it is not yet slow.

The first period has no previous one to borrow partials from, so its winner is
the plain sum `S`, and a data transition inside the period can cancel that to
nearly nothing. Divided by it, the period's output left up to thousands of
times too large ([#4044](https://github.com/doppler-dsp/doppler/issues/4044)).
Its level is therefore the largest of `|S|` and `|2 S_k − S|` over `k`, with
`S_k` the first `k` partials' sum: the period with its sign turned after
partial `k`. One of those `k` lies within half a partial of the transition,
so without noise the level is at least `1 − 1/K` of the signal's, `K` the
partials a period, wherever the transition falls. For any input, neighbors
among those sums differ by twice a partial, so no partial exceeds the level
and none leaves over `K`, the ratio of the two divisors. The loop still
steers on the plain sum.

The replica the loop steers is the code held at **2 samples per chip and
linearly interpolated** at any fractional position, sampled at
chip-relative `{0.25, 0.75}` rather than `{0, 0.5}`, which centers the
interpolation transition zone symmetrically on each chip boundary and keeps
early and late symmetric about prompt. Every tap is read at a **phase
word**: the code NCO's 32-bit phase, in which `2^32` is one code period,
taken at the sample's dwell center and moved to the grid's quarter-chip
origin, plus one constant word per tap — the spacing either side for early
and late, the offset for §3.5's noise tap. One 32×32→64-bit multiply by
`2·sf` gives the grid point and the interpolation weight, the weight
truncated to 24 bits, so a tap costs no division, no `fmod` and no double,
and the period's wrap is the word's own overflow (`dp_dll_replica_word()`,
`dp_dll_tap_base()`; `dp_nco_word_to_grid()` and `dp_nco_frac_to_weight()` in
`nco_core.h`). The loop filter's output is scaled to cycles per sample,
summed with the nominal rate and the rate aid, and **sampled and held** into
the NCO's increment, never kicked into its phase.

**The interpolated replica costs a correlation loss wherever the samples
fall between its grid points.** Each chip boundary where the code changes
sign becomes a ramp half a chip wide, so the replica is a trapezoid. Over
chip phases spread uniformly, its correlation with the transmitted chips
is ρ = 1 − p/4 and its energy is κ = 1 − p/3, where p is the code's
fraction of sign-changing boundaries. Every correlation through it, the
prompt's and the lock statistic's alike, gives up ρ²/κ: 0.39 dB for the
415.1 Gold code (p = 544/1023). `native/tests/dll/test_dll_core.c`,
`replica_terms_follow_transitions`, holds both terms on the replica
itself, and the lock harness's `# code_lock_terms` reads them at the
receiver (#3134). The certification's stage-by-stage loss table
(`async_dsss_receiver_loss.c`) shows no loss from the Dll, held at
truth, over ideal sums at the same `K`. That table is at the 3.069 Mcps point, which ran exactly 2
samples per chip: there every sample lands on one of the replica's own
grid points, where the trapezoid equals the chip, so ρ = κ = 1 and nothing
is lost. At 415.1 (2.69 and 3.42 samples per chip) the samples sweep every
chip phase, and the loss is ρ²/κ. The error rate measured
at 415.1 ([§3.3](#33-partials-give-the-symbol-clock-its-own-observability)) contains it.

**The loop can be held** (`dp_dll_set_coast()`). On entry the filter
returns to the last `dp_dll_hold_here()`, the point the caller marked while
the loop was on its signal, and the NCO runs at that filter's integrator
alone: the proportional term is a phase correction meant for one interval,
and held as a rate it walks the phase off at chips per second. Held, the
discriminator still reads (`dp_dll_take_error()` sums it), the filter takes
no update, the lock detector keeps looking, a new rate aid takes effect at
once, and `code_rate`, the `.rate` probe and every status record that
carries it report the rate the held NCO runs at
(`native/tests/dll/test_dll_core.c`, `coast_reports_the_held_rate`, at one and
four segments). When the receiver holds it is §10's.

### 3.7 The symbol period lifts the code lock's coherent dwell to symbol scale

The partial form of §3.3 is forced by the data: a full-epoch coherent dwell
collapses on a transition, so the code-lock detector's coherent dwell is the
quarter-epoch partial — the smallest integration the asynchronous data
allows when nothing is known about where its transitions fall, and
therefore the weakest. At the 3.069 Mcps geometry a symbol spans 4.44
partials, so at the 5 dB floor one partial carries −1.5 dB per coherent dwell.

§3.6's search already finds a transition-free window; what it does not know
is the symbol *period*, and the receiver does —
`P = segments · chip_rate / (sf · symbol_rate)` partials, 4.44 at the
3.069 Mcps geometry (6.52 at the 5 Mcps point; at the 415.1-B-1 point,
§1.5). With the period the same search lifts to the
symbol scale: `ceil(P)` boundary-phase hypotheses, five at the 3.069 Mcps
point and seven at the 5 Mcps point, each placing a
boundary every `P` partials and owning a window of
`L = min(floor(P) − 1, 4 · segments)` partials after it — short enough to
sit inside one symbol under the hypothesis's quantization, capped so a slow
data clock never asks for coherence across more carrier than the wipe-off
holds. Each hypothesis sums its window coherently and keeps an EMA of its
power over about 32 symbols; the one with the most power **is** the symbol
timing, and its windows are the detector's coherent dwells. One then integrates
`L` partials coherently and never straddles a transition: three instead of
one at the 3.069 Mcps point, 4.8 dB more per coherent dwell, so `det_n_noncoh`
sizes the detector at a non-coherent count of 17 for Pd 0.99 at Pfa 1e-3 at the floor, against 92 one-partial coherent dwells.
The search needs no decision and no external timing, so it costs nothing at
cold start and follows a drifting symbol clock by itself. A coherent
dwell that overlaps the previous one is not counted: overlapping
coherent dwells read the same noise several times, and on noise they returned the
code flag about once a second after a departure, restarting §10's clock
(`native/tests/dll/test_dll_core.c` §6b′; the record's §12.15).

**The code discriminator runs on the same window**, steering once per
symbol on the early/prompt/late sums over the winner, its filter re-timed to
the symbol interval so `bn` keeps its per-epoch meaning and the tracked rate
is continuous whether the aid is on or off (`native/tests/dll/test_dll_core.c`
§6c). Against the per-epoch loop it pulls in faster and is tighter at high
C/N0, and at the 40 dB-Hz floor, where the noise sets the jitter and the
window's unused partials cost more than its coherence buys, it costs a
little more — hundredths of a chip either way (the record's §12.5). CI holds
the relation: `validate_dll_aid_jitter --check` keeps the aided jitter
within 1.25× the per-epoch loop's at 45 dB-Hz and 1.6× at 40, and its
pull-in no slower than 1.1× (`native/validation/dll_aid_jitter.c`). The
emitted partial stream is untouched by the aid: the look-back still
supplies, averaged slowly, the output's level (§3.6).

The receiver applies it at chain build: `dp_dll_set_symbol_period` from its
configuration, `n_looks` from `det_n_noncoh` for Pd 0.99 at Pfa 1e-3 over
the window at its `cn0_dbhz`, and the drop count from
`det_verify_count(0.01, 1e-6)` — three consecutive misses against the DLL's
fixed two — so the verify hysteresis is a budget rather than a constant.
Pinned by `native/tests/dll/test_dll_core.c` §6b (the default per-partial
detector up under half the time, the aided one over 95%, the chosen phase
within one partial of the truth) and §6c (the loop steers on the window,
the two modes' step transients agree, the rate is continuous across the
switch).

______________________________________________________________________

## 4. The receiver is one object with five states

`AsyncDsssReceiver`
(`native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h`) is
the composed continuous receiver, one C object, read back through the
`get_*()` family, the `lifecycle` property and §11.3's status record. A
receiver in a pool is §6, where it has a fifth state, idle; this section is
the chain under both.

[![Block diagram of the receiver: search, refine, track, demodulate, hold and release](../assets/async_dsss_receiver_415_blocks.svg)](../assets/async_dsss_receiver_415_blocks.svg)

*The receiver on its own at the CCSDS 415.1-B-1 point. Click it for full
size. Only one of search, refine and track runs at a time, and each reads the
capture itself.*

- **searching** — on its own, samples feed an embedded continuous
    search (§2)
    over `±doppler_uncertainty`, at the coherent depth `D` its code-only
    window sizes (§2.3; `D = 1`, a one-epoch coherent dwell, without one). A hit becomes
    a seed through `dp_correlator_build_handoff()` and `seed()`, and the
    unconsumed tail of the same call goes straight on. A hit at or past
    half the sample rate is outside the seed domain: it is refused, counted
    in `refused_hits`, and the search goes on over its tail. In a pool the
    receiver has no search: it is **idle** until the controller seeds it
    (§6).
- **refining** — a derotation by an LO set to the coarse estimate, with no loop
    (`refine_lo`, run by `dp_lo_mix_down()`), feeds a collection
    `Dll` whose look-back segments oversample each epoch. Oversampling is
    required rather than tidy: the
    asynchronous data's residual carrier rides a spectrum about
    `symbol_rate` wide, which one dump per epoch aliases. At its dwell the
    refine runs the fine estimate once on the dumps' squared sums ([§4.11](#411-the-hand-over)).
    Where there is none (M other than 2, or no design fits), the dumps go
    instead through a `RateConverter` to a `CarrierAcquisition`, which
    reports ready or gives up. Then the live chain is built **fresh**
    from the seed's chip phase, advanced by the clock dilation over the
    refine (doppler#1249) — not wherever the refine `Dll` drifted to — and
    the refined Doppler. It starts at the
    refine's estimate of where it stopped, `ceil(k · period)` samples from
    the hand-off (k whole code periods, the fraction carried in its phase),
    on the same input sample at any chunking. With the fine estimate the
    start is known before the decision: the dwell is counted in whole code
    periods of `floor(period)` samples, so the start lies past the last of
    them (430 samples at 2.2 GHz and 473 at 2.8, `_test_fine_start_sample`)
    and is waited for, the receiver still refining. `CarrierAcquisition`
    decides up to its chain's lag past its start, and a ring of the last
    samples, sized for that lag, holds it (the hand-over ring, below).
    A refined Doppler outside the seed domain is refused like
    a hit, and the receiver searches again. So is a seed whose fine estimate
    does not pass its check
    ([doppler#3791](https://github.com/doppler-dsp/doppler/issues/3791)).
    A receiver without the fine estimate tracks the seed's own Doppler
    there.
- **tracking** — the refined carrier seeds the live carrier loop
    (correction before despreading, error formed after) → `Dll` (§3) →
    `RateConverter` → `MpskReceiver`.
    The carrier loop takes one update a code period on a **non-data-aided**
    M = 2 error over the period's window sum, which removes the data's sign
    with no decision. Its bandwidth is §1.3's rule at the design C/N0, no
    wider than `DP_ASYNC_DSSS_RX_BN_CARRIER` (0.04), and at third order it
    follows a steady rate with no lag, so despreading is coherent. It is the
    receiver's only carrier loop: `MpskReceiver`'s is turned off (§4.10). It is a **pure PLL**:
    no FLL is exposed.
- **lost** — the release verdict without `reacquire` (§10). The loops stop
    updating and samples are discarded until `reset()`. With `reacquire` a
    release returns the receiver to searching, and it never reads lost.

**The hand-over ring** (doppler#2974). It serves `CarrierAcquisition`'s
refine: the fine estimate's start is never behind the call by more than the
call's own block. That refine's estimate counts its
blocks and ignores its chain's lag, so the refine decides at `D`, past the
estimate `S` by up to that lag. A caller feeding a few samples a call has
already passed `S` when the refine decides. The receiver keeps the last
`refine_hist_cap` refine samples so the live chain starts at `S` at any
chunking. The cap is derived at create from the configuration: how far
the refine `RateConverter`'s output count can trail its input
(`dp_RateConverter_get_count_lag()`, about one output a stage, in partials
of `period / refine_segments` samples), plus one partial of `Dll` framing,
one code period of the estimate's round-up and one `tsamps` block. It is
checked against measurements:

| sweep (CODE7 unless noted)                                | geometries | largest `D − S`           | smallest margin (cap − (`D − S`)) |
| --------------------------------------------------------- | ---------- | ------------------------- | --------------------------------- |
| signal, 90 dB-Hz, 2–7.25 samples a chip, 3000–35714 sym/s | 108        | 299 samples (5.9 periods) | 44 samples (3.1 periods)          |

The cap ranges over 44–1225 samples on the signal sweep, and is 4847
(2.4 periods, 38 KiB) for Gold-1023 at 2 samples a chip and 1136 chips a
symbol. A start older than the ring holds starts the live chain at the
first `ceil(k · period)` at or past `D − cap`, the oldest sample held at
every chunking, so the start is the same at any chunking
(`_test_fallback_is_chunk_invariant`). Only noise reaches it: on noise
(CODE7, seeded, 2–7.25 samples a chip, 3000–35714 sym/s, three
`refine_max_error_db`, 11 seeds: 1,320 geometries with each estimator, 1,089 of them
decided), 29 refines start at the fallback's sample with `CarrierAcquisition`, and none with
the fine estimate, which has no lag
([`validate_async_dsss_receiver_refine --fallback-sweep`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/validation/async_dsss_receiver_refine.c)).
[An older
record](async-dsss-receiver-measurements/fallback-454049484/read_fallback.py)
reads 0; the difference is not explained
([doppler#3393](https://github.com/doppler-dsp/doppler/issues/3393)).

Two lock detectors run while tracking: the `Dll`'s CFAR-based **code lock**
(§3.5) and the demodulator's **symbol lock**, a test on blocks of symbols
sized at the design C/N0 ([§4.10](#410-the-tracking-stage), "The symbol
lock"). The release acts on these two alone. The carrier's coast also acts on the
carrier loop's own flag ([§10](#10-the-release-the-lock-flags-decide-gone)).
The statistic certifies that the symbols are clean, not that they are
the right symbols: `cos(2φ)` is the same after a half-cycle carrier slip,
and every symbol after a whole-symbol timing slip is still a clean ±1, so
the symbol lock stays up through both. A slip shows in the data, and the
validator scores it there (`slipped`), up to the end marker, about 0.2 s
before each draw's end: a timing slip after it is not scored
(doppler#3294).
`reset()` returns the receiver to searching: a receiver that has locked
cannot be reset back onto the same signal.
The receiver carries the standard `state_bytes`/`get_state`/`set_state`
triplet (`native/inc/doppler/dp_state.h`), every child included. The blob's
layout key is `segments`/`sps`/`n`/`refine_segments`, and a `reacquire`
receiver refuses a blob in the lost state.

`DsssReceiver` is the composition without a refine: a hit's coarse Doppler
goes straight to tracking, its carrier loop is the
decision-directed, FLL-assisted one, and it has no symbol lock and no
release. A coarse-only hand-off leaves a pull-in gap at low Es/N0 and large
static Doppler, and the refine is what closes it when the search runs one
epoch deep (`D = 1`), where a hit's Doppler is known only to a whole
epoch's span. With a deep coherent dwell the search's own Doppler bin is already inside the
carrier loop's pull-in (§2.3), and at the 415.1-B-1 point the refine's
estimate measures worse than the search's ([the record](async-dsss-receiver-measurements.md), §4.2).

### 4.1 The parts

- **The despreader** is `Dll(..., segments=K)`, validated carrier-present:
    code lock holds with a residual carrier on the samples, and the partial
    output is losslessly recoverable by a downstream carrier wipe and symbol
    despread. Its `bn` is 0.002 per epoch, whatever the steer rate (§3.7),
    not `dp_dll_create()`'s 0.01 default, and its early-late spacing is
    0.5 chips, so the normalized power discriminator reads
    `2 − spacing = 1.5` units per chip of offset.
- **Around it**: the carrier loop, `carrier_nda` at M = 2, whose
    correction is applied before despreading and whose error is formed after
    it, wipes the carrier ahead of the Dll (§4.10), and `RateConverter` → `MpskReceiver`
    follow it, whose timing loop is RateSync's. The `RateConverter` bridges the partial rate
    to the demodulator's `sps` and never couples the two (§3.4): `K = 4` is
    the code loop's choice, while a downstream demodulator wants a much
    larger `K` for coherent gain.
- **`carrier_freq_hz` couples the code rate to the carrier.** The coupled
    code-rate Doppler `carrier_offset/carrier_freq` is fed to the tracking
    `Dll` through `dp_dll_set_rate_aid()` and refreshed every code period
    from the live carrier loop, so the code loop rides a dilated clock the
    discriminator alone cannot pull in at low SNR. `0.0` turns it off.
- **The escape hatches are separate knobs**: `configure_search_raw` pins
    the embedded search grid, `configure_lock_raw` re-tunes the live
    `Dll`'s code detector, `configure_chain_raw` re-pins
    `segments`/`sps`/`n` (allocating every replacement before adopting it,
    so a refused grid leaves the receiver usable on its prior grid; an `n`
    outside `dp_ratesync_m_ok()` is refused
    ([doppler#2421](https://github.com/doppler-dsp/doppler/issues/2421)),
    and only an allocation failure still aborts
    ([#2112](https://github.com/doppler-dsp/doppler/issues/2112))), and
    `set_refine_min_blocks` floors the refine's total dwell. That floor is not
    cosmetic where there is no fine estimate: `CarrierAcquisition`'s total dwell is sized for *detection* at the
    derated C/N0, so it shortens as C/N0 rises while the noise of the
    estimate it hands the tracking chain does not, and too short a total dwell
    hands the chain an estimate it cannot pull in. The default, seven
    blocks (42 ms at 2,700 sym/s), is the floor the record measured
    (§12.10, §12.16); `_test_refine_dwell_floor` pins that it binds.
- **Telemetry** is attached on demand: `set_telemetry` in
    `async_dsss_receiver_core.h`. Telemetry is single-producer, so each
    receiver steps on one thread with its own context (§8).
    `<prefix>.sym.t` places each emitted symbol's strobe on the input
    clock ([#3177](https://github.com/doppler-dsp/doppler/issues/3177)):
    the demodulator's strobe, back through the rate converter's group
    delay, then between the code loop's partials, each placed between its
    NCO's wraps. It is what a timing-loop measurement compares against the
    scene's truth; the header states its contract and
    `_test_sym_t_on_the_truth` holds it (0.002 symbol rms, the mean to one
    input sample, noiseless). It is read-only, and not in the blob.
- **What it costs**: tracking is the published row
    `async_dsss_receiver::steps[track,sf=1023,3.069Mcps]` in
    [the benchmarks](../benchmarks.md), at the 3.069 Mcps point, and searching
    is the `search` row beside it. The search at the 5 Mcps point is §9.
- **Steady tracking allocates nothing, and a seed makes no object**
    (§11.5).

Every part is pinned in `native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c`,
`src/doppler/dsss/tests/test_async_dsss_receiver.py`,
`native/tests/dll/test_dll_core.c` and `src/doppler/track/tests/test_dll.py`.

### 4.2 Results at the specification point

The use case's results are the cells of
`validate_async_dsss_receiver_pullin --emit --dynamics pass` (§1.8),
scored with `record_415.py acq`: a draw works when all five lock
indicators are up at the end with none changing over the data, it is not
a false lock, and its data does not slip. They come onto this page once
they are run under carrier-only pre-compensation
([#3135](https://github.com/doppler-dsp/doppler/issues/3135)). The runs
that led here, with scratch patches or at 400 Hz/s, are [the record](async-dsss-receiver-measurements.md), §4.

### 4.3 Conclusions

What the runs established is stated where it is built: the hand-over and
the carrier window in §4.4, the carrier loop's bandwidth in §4.8 and its
order in §4.9. The runs themselves are [the record](async-dsss-receiver-measurements.md), §4.3.

### 4.4 The hand-over and the carrier window

**The carrier error's integration window is the code period.** `segments`
only divides it into partials. With no data the despread signal is a
tone, so the gap holds the loop on any window; the data is where the
window matters.

The carrier loop forms its error, once a code period, from one coherent
sum: the prompt over the code-period window the Dll's look-back picks
(find_max_power's winner, `dp_dll_get_window_sum()`): the M = 2 error
`Im(w²)` over the unit denominator (§4.10).
The look-back picks that window every period, whether or not the
symbol-period aid steers the code loop. It holds only while a symbol is at
least a code period (`symbol_rate · code_len ≤ chip_rate`), so a window
free of transitions exists. The specification's case is one (§1.5), and
create refuses a shorter symbol. `K` is the existing `segments`, default 4
([#3095](https://github.com/doppler-dsp/doppler/issues/3095) on 8). It
is the one mode: there is no `carrier_window` argument.
The measurement it rests on, the partials window against this one at the
4 dB floor, is [the record](async-dsss-receiver-measurements.md), §12.30.

`refine` is a constructor knob (bool, default true); its name is a
placeholder (§1.7). False skips the refine: the search's Doppler is the
hand-over, the refine's total dwell is not spent, tracking starts at the seed's
sample, and the `refine_*` settings are unused.

`refine` false skips the refining state: a seed builds the tracking chain
at the seed's own sample, from its code phase and Doppler, and the
receiver goes from searching (or idle) to tracking. The pool passes it to
every receiver. It holds only while half the search's Doppler bin is
inside the carrier loop's acquisition bound,
`DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`, which a deep coherent dwell gives (half
a Doppler bin of 21.8 / 22.2 Hz against 15.59 / 14.89 Hz at the 415.1-B-1 floor,
§2.3 and §4.10) and a one-epoch search does not. The Doppler bin is
`chip_rate / (code_len · D)` and the bound `bn · chip_rate / (2 · code_len)`,
so the rule is `D ≥ 1 / bn` at any chip rate
(`DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS`): `1/bn` is 100.7 and 134.4 at the
rule's `bn`. Create refuses `refine` false below
it, and `set_state()` refuses a blob in the refining state, a state such a
receiver cannot reach. Without a refine the loop is second order
([§4.9](#49-the-carrier-loops-order)), and create also refuses `refine` false at a
`doppler_rate` that loop cannot follow.

### 4.5 Open findings

- The code lock's non-coherent count: from which C/N0, and its loss term
    ([#3134](https://github.com/doppler-dsp/doppler/issues/3134)).
- Half-cycle flips at the floor
    ([#3993](https://github.com/doppler-dsp/doppler/issues/3993)).
- `segments` 8 slips symbols
    ([#3095](https://github.com/doppler-dsp/doppler/issues/3095)).
- **The code lock holds over the data at 10 dB**
    ([#3134](https://github.com/doppler-dsp/doppler/issues/3134)). Sized at
    a cell's own C/N0 (a non-coherent count of 3 at 2.8 GHz, 10 dB) it changed after it
    sustained on 16 of 60 static draws, the other flags never. The receiver
    sizes it at its design C/N0, the floor's (a count of 20 there).
    `validate_async_dsss_receiver_pullin --check` pins the sizing: the
    10 dB draw's receiver carries the floor's count, and a receiver built at
    the cell's C/N0, which reads 3, is its failing case ("#3134: the 10 dB
    cell's code lock is sized at the design C/N0, not the cell's own").
    Seed 5, the draw that changed earliest at the cell's own sizing, is a
    regression row: it changes 0 times over the data.
- **The certification report asserts 6 limits while it moves to the
    415.1 point**, pinned exactly in `test_validation_limits.py`
    (`ENVELOPE_EXACT`), and each harness's move sets its new count. Before
    release it returns to the shared floor of 15 or justifies its count.
- The stage-by-stage loss decomposition is not held at the 415.1 point: its
    harness retires with the 3.069 Mcps point and is rebuilt inside the floor
    brief ([#3156](https://github.com/doppler-dsp/doppler/issues/3156)).

### 4.6 Next steps

1. The use-case cells under carrier-only pre-compensation
    ([#3135](https://github.com/doppler-dsp/doppler/issues/3135)).
1. Order 3's pull-in with this discriminator
    ([#3123](https://github.com/doppler-dsp/doppler/issues/3123)).
1. A one-tile deep search fans its coherent dwell across the workers
    ([#3055](https://github.com/doppler-dsp/doppler/issues/3055)).

### 4.7 The refine without a fine estimate: the data template's estimator

Where the fine estimate ([§4.11](#411-the-hand-over)) cannot be designed (no `K` covers the seed's error, or no dwell fits under the cap), the refine is one `CarrierAcquisition` estimator on the despread stream of a seed (`ca`), and only there is it built: the data spectrum's template, `sinc²` over `symbol_rate`, against a block of the despread stream, and a detection when the statistic passes its threshold. That threshold is `CARRIER_ACQ_KAPPA`'s rule, which is fitted, not derived. The hand-over takes its estimate when it decides, and the seed's own Doppler when the total dwell reaches its cap (`get_handover_source()`). Not sequential, it tests once, at its total dwell target, so its per-total-dwell false-alarm rate is its `pfa`.

**Why not beside the fine estimate** ([doppler#4006](https://github.com/doppler-dsp/doppler/issues/4006)). Until #4006 it ran beside the fine estimate at M = 2 and was handed over when the fine check failed. On the search's own hits the fine check does not fail where the receiver is designed to work: of 8,000 dwells at 4 dB it was right on all, and `CarrierAcquisition` was never handed over. Where it was, it was mostly wrong: 198 times in 800 at 0 dB, right on 14 ([read_both.py](https://github.com/doppler-dsp/doppler/blob/c636da502/docs/design/async-dsss-receiver-measurements/estimators-c833269b0/read_both.py)). A refused seed is searched again; a wrong one is tracked and may never lock.

### 4.8 The carrier loop's bandwidth

The bandwidth's rule is §1.3's: a loop SNR of 20 dB at the floor, counting
the M = 2 detector's squaring loss, `bn = ρ · S_L / 200`. `create()` sizes
the carrier loop by it at the design C/N0, no wider than
`DP_ASYNC_DSSS_RX_BN_CARRIER` (0.04). "Its bandwidth" states the
figures it gives, the acquisition bound and the no-slip edge.

- **Update:** once a code period, `T = code_len / chip_rate`: 318.2 and
    250.0 µs at 2.2 and 2.8 GHz.
- **Detector:** `carrier_nda`'s M = 2 error over the unit denominator, its
    slope divided out before the filter (§4.10).
- **Filter:** `dp_state_filter` at third order, `dp_loop_filter` at second. The
    second is at `t = 1`, `ωn·T = 8ζ·bn / (4ζ² + 1)`
    (1.886 `bn` at ζ 0.707), with bilinear `kp` and `ki`, its command spread
    over the update's samples.
- **Noise:** the unit form's phase variance, `bn (1 + 1/(2γ)) / γ`, which is
    1/200 rad² at the rule's `bn` (§4.10).
- **Dynamic stress, from the residual's rate.** A third-order loop has none on a
    steady rate. It lags a changing one by `J·T³/kr`: 0.19° and 0.27° at the
    largest change of §1.8's second link. A second-order loop lags a ramp by `x/ki`, `x = R·T²`. At the use case's `R_env` and the rule's
    `bn` that is the `o2_lag_at_r_env_deg` column of
    `validate_async_dsss_receiver_pullin --design`'s `# pass` section (§1.8).
- **Transient stress, from the hand-over.** The tracking chain starts the
    loop at the hand-over's frequency, so only the estimate's error steps
    it: inside the no-slip edge it crosses fewer than two lock points, and
    inside the acquisition bound it locks in about `5/bn` updates (§4.10).

### 4.9 The carrier loop's order

The carrier loop is second or third order, and `create()` picks. There is no
argument for it.

**The rule.** A receiver told a `doppler_rate` above 0 is third order. At 0, or where
there is no refine to start from (`refine` false, or M other than 2), it is
second.

| link                | `doppler_rate`     | order | starts from                     |
| ------------------- | ------------------ | ----- | ------------------------------- |
| pre-compensated     | 11 Hz/s            | third | the refine's frequency, rate 0  |
| not pre-compensated | 1,335 / 1,700 Hz/s | third | the refine's frequency and rate |

- **Why third on both.** On a steady rate it has no lag, where a second-order
    loop at this bandwidth has 1.3° at 11 Hz/s and at 1,335 Hz/s cannot follow at
    all: the squared detector has no point to rest at past 28.65°. Widened to the
    0.04 the receiver allows, second order lost 12 of 20 arrivals near the peak at
    4 dB. On the gentler link third order matched the second-order receiver at 11 and
    29.4 Hz/s, in 10 and 12 runs of 60 s ([#982](https://github.com/doppler-dsp/doppler/issues/982)).
- **What third order costs.** At one bandwidth it takes over twice as long to settle:
    `5.58/bn` updates against `2.59/bn`. And it has a lower gain edge, below.
- **It has to be coasted through a fade.** Left running through half a second
    without a signal it loses 41 to 43 of 1,000, against 4 for second order;
    coasted, none (`carrier_nda_fade.c fade 1000`). When the receiver coasts is
    [§10](#10-the-release-the-lock-flags-decide-gone)'s.
- **An `AsyncDsssReceiver` that names a `doppler_rate`** is third order,
    where the two-loop receiver was second.
- **A pool's receivers stay second order**, whatever its `doppler_rate`, until the pool has
    rules of its own ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)). The marks and the trial do not carry
    over: they take the code flag as the signal's, and in a pool it can be a
    stronger neighbor's sidelobe. Without them a third-order loop would run through
    each fade.
- **The loop is `CarrierNda`'s third order** ([carrier-nda.md](carrier-nda.md)),
    certified by itself. The receiver sets the order, and an averaging time for the
    held rate of 0.3 s. Its bandwidth is [§4.8](#48-the-carrier-loops-bandwidth)'s.

**The rate a second-order receiver takes.** The loop follows a rate `R` from a phase
that is off by `asin(2·R·T² / (g·ki)) / 2`, with `g` the detector's slope. Past
`g·ki/2` there is no such phase. With noise it slips sooner, and before that the
receiver's symbol lock starts to drop its flag. So `create()` refuses a
`doppler_rate` over a share of that, for a pool's receiver and for one with no
refine alike (`dp_async_dsss_receiver_max_doppler_rate()`):

`R·T² ≤ 0.625 · 0.5 · 0.8 · ki / 2`, and half of it with no refine

| Es/N0 | 2.2 GHz    | 2.8 GHz    |
| ----- | ---------- | ---------- |
| 4 dB  | 67.9 Hz/s  | 62.1 Hz/s  |
| 7 dB  | 318.6 Hz/s | 304.8 Hz/s |

- **The 0.5 is the loop's** (`dp_carrier_nda_max_norm_rate()`): by itself it
    holds half its ceiling, with no slip in 300 runs of 600 s and no start lost
    of 4,000 within 0.1 `bn` (`carrier_nda_fade.c hold 300`).
- **The 0.625 is the receiver's**, and it is the symbol flag's. At the limit and 4 dB,
    1,200 runs of 20 s over both carriers lost no start, slipped nowhere and
    dropped no flag (`async_dsss_receiver_rate.c hold 600`): at most 0.25 % of
    such runs would, at 95 %.
- **The half without a refine is the start's.** The search hands over a Doppler that is half
    a dwell old and up to a row off, further out than the 0.1 `bn` above. At the
    full limit the receiver lost 43 of 400 starts from its own search at 4 dB, and at half of it none of
    2,400, over both carriers and 20 s each (`async_dsss_receiver_rate.c past`
    and `search`): at most 0.12 % of such starts would be lost, at 95 %. It is not
    zero: 2,400 more from other seeds lost one, at 2.8 GHz.
    A lost start does not recover by itself. It holds the code flag, so
    only `reacquire` ends it, with a new search.
    A refine whose design has no fine estimate is given the half too; its
    starts have not been measured.
- **What gives first past the limit** is a flag, with a refine: at 1.6 times it 59 of
    400 runs drop one, and none of the 400 lost its start. A start can be lost there
    too: one of 600 was, from other seeds.
- **The 0.8 is the detector's slope here**, against the 1 its loop is designed for.
    The least read is 0.81, at 2.8 GHz and 4 dB, and it rises with the SNR
    (`async_dsss_receiver_rate.c slope`). It is read at four segments, at those
    two carriers and 4, 7 and 10 dB, and nowhere else: at another point the
    limit rests on a slope nobody has read.
- **The lock blocks are sized for the angle the loop rests at.** A phase that is off
    by `a` costs both lock detectors `cos 2a` of their mean, so at the limit
    and the floor the carrier's block is 39 updates and not 34 at 2.2 GHz, and 50
    and not 43 at 2.8; the symbol's is 44 and not 38, and 45 and not 39. At the pre-compensated link's
    11 Hz/s, 0.16 and 0.18 of the limit, the blocks are what they are with no rate.
- **A refused design is told what to do**: the most its loop holds, and that
    the refine, or an `AsyncDsssReceiver` in a pool's place, follows more.

**When the refine may leave the rate out.** The loop then starts with two errors at
once: the whole rate `R`, and the frequency the carrier drifted from the
middle of the dwell to its end. They share one budget. Inside it a start pulls
in; it may still slip a cycle on the way, before any lock is declared:

`R·T² / (0.1·bn²) + (R·D/2 + 3·sd) / edge ≤ 1`

- **The first share** is the rate against the largest the loop pulls in from alone. Its
    form follows from the loop: a rate `x`, in cycles an update squared, moves its phase
    by a peak in proportion to `x/bn²`. At this point 0.1 is 97 and 89 Hz/s.
- **The second** is the frequency against the loop's no-slip edge ("Its bandwidth"), with
    three standard deviations of the estimate, `sd` being the design's own
    (0.1 Hz at the floor).
- **The 0.1 and the sum are measured** on `CarrierNda` alone, at the receiver's bandwidths,
    at 0.02 and at the 0.04 cap, each at the SNR that gives the same phase
    variance (`carrier_nda_fade.c norate 1000`). Starts lost, of 1,000, the most over
    both carriers:

| rate, of `bn²` | frequency, of the edge | the sum | receiver's `bn` | 0.02 | 0.04 |
| -------------- | ---------------------- | ------- | --------------- | ---- | ---- |
| 0.1            | 0                      | 1       | 0               | 0    | 0    |
| 0.075          | 0.25                   | 1       | 0               | 0    | 0    |
| 0.05           | 0.5                    | 1       | 0               | 0    | 0    |
| 0.025          | 0.75                   | 1       | 0               | 0    | 0    |
| 0              | 1                      | 1       | 0               | 0    | 0    |
| 0.1            | 0.5                    | 1.5     | 10              | 11   | 49   |
| 0.1            | 1                      | 2       | 105             | 141  | 455  |
| 0.15           | 0                      | 1.5     | 25              | 32   | 128  |

Each limit alone is not enough: the row at 2 is inside both. Where the sum
passes 1 the refine searches the rate, whatever the dwells say. At 11 Hz/s it is
about 0.27, and at this point it reaches 1 near 55 Hz/s. A caller who names 55 to
100 gets the rate search: some 13 to 33 rates, and a dwell 5 to 11 ms longer. A strong design point needs the
rule too, although its loop is wider and its edge with it: at 1,335 Hz/s, 2.2 GHz and 5.5 dB
above the floor the shorter dwell alone chooses no rate search at a sum of 1.39,
and at 1,700 Hz/s, 2.8 GHz and 5.75 dB at 1.61. At 400 Hz/s, 2.8 GHz and 4 dB
the sum is 0.95, and it stays without one
([#4130](https://github.com/doppler-dsp/doppler/issues/4130)). The sum is one function,
which create() and the validator both call.

**One line is handed over.** The frequency and the rate are the same estimate's: the
frequency at the dwell's end is carried there by the *refined* rate, the one the loop
starts from. The grid's nearest rate, used for the frequency alone, would
describe another line.

**The rate it starts from.** The refine's own rate error at 4 dB was 8.1 Hz/s at the
most in 60 hand-overs. The certification locates the edge between 100 and
300 Hz/s ([§4.15](#415-the-certification-of-the-two-links)). A signal whose rate is past
`doppler_rate` is outside the refine's axis, and nothing is claimed for it.

**The loop's margins, at the delay it has here.** An error is half an update old for
the average it is taken over, up to one more for where the code period closes
inside the block of samples, and up to 3/4 for the look-back window. That is 2.25
updates at most. The largest single readings are 2.44 and 2.49: the code's
own correlation noise adds up to a quarter.

| third order, delay 2.25 | stable for gains of | phase margin | delay margin |
| ----------------------- | ------------------- | ------------ | ------------ |
| 2.2 GHz                 | 0.255 to 24         | 57.0°        | 42 updates   |
| 2.8 GHz                 | 0.254 to 32         | 57.8°        | 56 updates   |

The readings past 2.25 are nothing against a delay margin of 42. The lower edge is
the one that matters: a fade lowers the gain, which is why the loop is coasted
([carrier-nda.md §10](carrier-nda.md#10-stability-analysis-and-design)). Closing
the block on the code period would take up to one update off the delay. It is not
built: the margins do not need it.

### 4.10 The tracking stage

The tracking chain is the receiver's state after the hand-over: the
pre-despread carrier loop, the Dll and its lock, the resampler to the
demodulator's rate, and `MpskReceiver`'s carrier and timing loops.
`adr_build_track_chain()` builds it at `create()` and
`configure_chain_raw()`, `adr_seed_track_chain()` starts it at every
hand-over and `reset()`, and `adr_track_period()` runs it a code period
at a time. Every size in it follows from arguments
`dp_async_dsss_receiver_create()` takes: `chip_rate`, `symbol_rate`,
`sample_rate`, `segments` (K), `cn0_dbhz` (the design C/N0), `pfa`, `pd`
and the code. The receiver sizes for the C/N0 the caller states, whatever
the link delivers.

The cells: 2.2 and 2.8 GHz at Es/N0 4 dB (the floor) and 10 dB, 11 MSa/s, K = 4.

|                                                                | 2.2 GHz                | 2.8 GHz                |
| -------------------------------------------------------------- | ---------------------- | ---------------------- |
| chip rate, code period `T`                                     | 3.2146 Mcps, 318.24 µs | 4.0913 Mcps, 250.05 µs |
| samples a code period `N`                                      | 3,501                  | 2,751                  |
| partials a symbol `P` (`K · chip_rate / (1023 · symbol_rate)`) | 4.190                  | 5.332                  |
| a code period's coherent SNR `ρ = C/N0 · T`, 4 / 10 dB         | 3.80 / 9.80 dB         | 2.75 / 8.75 dB         |

#### The pre-despread carrier loop

The loop that corrects the carrier before despreading is `carrier_nda` at
M = 2 (`carrier_nda_core.h`), started for each hand-over by
`adr_seed_track_chain()` and run by `adr_track_period()`.

- **Wipe-off once a sample, update once a code period.** The loop's NCO
    rotates every input sample, a period in one call
    (`dp_carrier_nda_wipeoff_block()`, which is `dp_lo_mix_down()`). When the Dll
    closes an epoch, the loop takes one update on the coherent sum over the
    one-code-period window the Dll's look-back picked,
    `dp_dll_get_window_sum()`, with the Dll's noise power on that sum,
    `dp_dll_get_window_noise()` (`dp_carrier_nda_update()`). The update period
    is one code period in samples (`dp_carrier_nda_set_update_period()`), so
    `bn` is per update. A period in which no epoch closes, and every period
    of a coast, runs the NCO on the loop's estimate alone, which at third
    order moves by the rate
    (`dp_carrier_nda_hold()`).
- **The loop can be held, as the Dll can.** `dp_carrier_nda_hold_here()` marks
    it while it is on its signal, and `dp_carrier_nda_set_coast()` goes back to
    that mark: its frequency, its averages and its lock block, with the
    oscillator's phase left where it is. Held, it takes no update and its lock
    is down (`native/tests/carrier_nda/test_carrier_nda_core.c`,
    `test_hold_here_and_coast`). When the receiver holds it is
    [§10](#10-the-release-the-lock-flags-decide-gone)'s.
- **The error is non-data-aided.** `Im(w²)` over the denominator removes
    the BPSK data (`d² = 1`) with no sign decision. The error, its
    denominator and the carrier lock are all formed on the despread window
    sum. The one operation before despreading is the wipe-off, which
    measures nothing.
- **The denominator is the unit form.** `dp_carrier_nda_set_denominator()`
    takes `alpha` = `DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA` (1/256 updates) and
    `gamma_d` = `car_gamma`, the update SNR `C/N0 · T` at the design C/N0
    (`cn0_dbhz`). The error is divided by the running average of `abs(w)²`
    less the Dll's window noise, clamped between `avg · γ_d / (γ_d + 1)` and
    the average itself. Its gain is 1 while the noise estimate holds; the
    clamp keeps it at most 1 at the design point and keeps the average's
    sign at boot.
- **The denominator's floor.** The denominator is never under the
    update's own `abs(z)²` over `DP_CARRIER_NDA_DEN_STEP`, `−ln(10⁻⁶)` =
    13.8, so the discriminator's error is never past 13.8 in magnitude
    (6.9 rad after the slope is divided out). The constant is derived from
    a chosen rate: on noise alone `abs(z)²` over its mean is exponential,
    so the floor engages on one update in 10⁶; with a signal at the
    415.1-B-1 floor the unit form engages on 2.6 × 10⁻⁹ of updates at
    2.2 GHz and 1.3 × 10⁻⁷ at 2.8 GHz. Otherwise it engages only on a level
    step the running average has not followed. `test_carrier_nda_core.c`
    section 17c prints those rates through `dp_marcum_q()` and holds them
    under 10⁻⁶, and a 40 dB step reads the floor exactly.
- **The filter sees a slope of 1.** The discriminator's slope at lock is 2
    (`DP_CARRIER_NDA_DISC_SLOPE`), and `dp_carrier_nda_loop_error()` divides it out
    before the loop filter, so `bn` and ζ are the closed loop's.
    `test_carrier_nda_core.c` section 18 (`test_bn_is_the_loops`) holds it:
    the measured noise bandwidth is 1.00 to 1.04 of `bn` at every M and
    every denominator.
- **No FLL at either order** ([§4.9](#49-the-carrier-loops-order)). At second order, ζ 0.707, a ramp
    leaves a constant phase lag,
    `2π R T² / (ω_n T)²` with `ω_n T = 8ζ bn / (4ζ² + 1)`.
    `validate_async_dsss_receiver_pullin --design` prints it at each cell.

#### Its bandwidth

- **`bn` is §1.3's rule.** `dp_async_dsss_receiver_carrier_bn()` gives
    `ρ · S_L / 200` at the design C/N0, no wider than
    `DP_ASYNC_DSSS_RX_BN_CARRIER` (0.04): 0.00993 at 2.2 GHz and 0.00744 at
    2.8 GHz, held by `_test_carrier_bn_follows_the_loop_snr_rule`. The loop
    bandwidth `B_L = bn / T` is 31.18 and 29.78 Hz, and the loop's phase
    jitter at the floor is 4.05° at both carriers
    (`validate_costas_pullin --design`, `# design_sweep`, the `unit` rows;
    committed at
    [sweep-1b7312b09/design.txt](async-dsss-receiver-measurements/sweep-1b7312b09/design.txt)).
    The jitter is the rule's own: the unit form's phase variance,
    `bn (1 + 1/(2γ)) / γ`, is 1/200 rad² wherever `bn` is the rule's.

- **Why the two carriers differ at all.** `B_L = C/N0 · S_L / 200`, and
    the C/N0 is the same at both carriers; only the squaring loss differs,
    `S_L` 0.827 at 2.2 GHz and 0.790 at 2.8 GHz at each one's update SNR. So
    the rule gives about 30 Hz of loop bandwidth and a 15 Hz acquisition
    bound at the 415.1-B-1 floor. The receiver sizes `bn` from the design
    C/N0 it is given, so another design point gets other figures.

- **The acquisition bound.** The term is the vocabulary's ([#3274](https://github.com/doppler-dsp/doppler/pull/3274)): the
    offset inside which the loop locks in its normal lock time.
    `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ` is it, `bn / (2T)` in hertz: 15.59 Hz
    at 2.2 GHz and 14.89 Hz at 2.8 GHz at the rule's `bn` (the
    `base_pullin_hz` column of
    [d-6fc84cc80/pullin_rows.csv](async-dsss-receiver-measurements/d-6fc84cc80/pullin_rows.csv)),
    with the normal lock time about `5 / B_L`, 0.16 and 0.17 s at the floor.
    Two readings hold it:

    - **`carrier_nda` as a general object.** Its validation report
        (`src/doppler/track/tests/validation/carrier_nda/results.md`, §2.5
        and §2.10, held by `make validate-check`) runs the object at one
        update a sample on its default denominator, against the ideal loop.

    - **The receiver's configuration.** The committed sweep runs the loop
        as the receiver builds it, unit denominator, one update a code
        period. At the floor, 120 draws a step, the median and worst times
        to sustained lock are:

        | step, `B_L` | 2.2 GHz, median / worst | 2.8 GHz, median / worst |
        | ----------- | ----------------------- | ----------------------- |
        | 0.25        | 0.062 / 0.115 s         | 0.064 / 0.182 s         |
        | 0.5         | 0.153 / 0.268 s         | 0.159 / 0.279 s         |
        | 1.0         | 0.568 / 0.864 s         | 0.568 / 0.944 s         |
        | 2.0         | 2.316 / 3.358 s         | 2.271 / 3.654 s         |

        At the bound, half the loop bandwidth, the median is `5 / B_L`; at
        twice the loop bandwidth it is about 14 times that. Printed by
        `python3 -I read_sweep.py .` in
        [sweep-1b7312b09](async-dsss-receiver-measurements/sweep-1b7312b09/read_sweep.py),
        "Lock time by hand-over error". Inside the bound a draw may slip on
        the way in (76 and 79 of 120 at 0.5 `B_L`, the same reader's
        "Slips"); slips before the declared lock are printed and never
        gated ("Slips").

- **The no-slip edge.** The term is the vocabulary's ([#3274](https://github.com/doppler-dsp/doppler/pull/3274)). On the mean
    loop a step up to 0.382 `B_L` at 2.2 GHz and 0.383 `B_L`
    at 2.8 GHz (11.9 and 11.4 Hz, about 11 to 12 Hz) crosses fewer than two
    lock points from every start phase, and up to 0.459 and 0.460 `B_L`
    crosses none from a start at 0 (the same `# design_sweep` rows,
    `edge_worst` and `edge_start0`). The hand-over is held to this edge
    ("The hand-over: `CarrierAcquisition`'s dwell", below), and the error-rate
    window's settle budget is checked only inside it (§4.12). The
    acquisition bound is what the no-refine search depth below is sized
    to.

- **A receiver without the refine needs a deep search.** Its hand-over is
    the search's Doppler, so half a search Doppler bin must lie inside the
    acquisition bound: `coherent_bins` must be at least `1/bn`
    (`DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)`). `create()` refuses a
    shallower search
    (`_test_no_refine_needs_a_deep_search`). The search's depth at the
    415.1-B-1 point is the `coherent_bins` column of
    `validate_async_dsss_receiver_pullin`'s `# search` section.

#### The rate aid

With `carrier_freq_hz` set, the carrier loop steers the code NCO's rate.
The tracking chain is built with the hand-over's Doppler over the carrier
as the Dll's rate aid (`dp_dll_set_rate_aid()`), and after every carrier
update the aid is refreshed to the loop's frequency over the carrier. The code
loop then follows any constant code rate the carrier implies; only an unseeded
step's acquisition is bounded.

**The aid follows a coasted carrier too.** The receiver passes the loop's frequency
to the code every period, after an `update()` or a `hold()` alike. In a coast at third
order that frequency moves at the held rate. An aid left where the last update put
it lets the code drift by `½·R·T²·chip_rate/fc`: 0.31 chip after 0.5 s at
1,697 Hz/s, and 1.24 after 1 s. That lost 3 of 90 fades of 12 dB and 0.5 s,
against none with the aid following ([#982](https://github.com/doppler-dsp/doppler/issues/982)). The failing case is that fade with the
aid frozen. At second order the coasted frequency is constant, and so is the aid.

**The aid closes no loop of its own.** The carrier moves the code, and the code
does not move the carrier: its error only lowers the carrier detector's slope, by the
correlation it costs. So the two stand or fall one after the other. The code
loop is a second-order loop with its own margins, and the aid is an input to it,
like the signal's own code rate. What the aid gets wrong is the carrier loop's
frequency error times `chip_rate/fc`, 0.0015 chips/s a hertz, which the code loop
tracks out. What the carrier must have in return is a slope inside its
gain edges, and a code half a chip off still leaves half the amplitude, a quarter of the
power. That is at the lower edge, so a code error of half a chip is where the
pair fails, and it is why the code loop is held only when both flags are down
([§10](#10-the-release-the-lock-flags-decide-gone)).

#### The carrier lock

- **The statistic.** The ratio of sums `R = Σ(I² − Q²) / Σ(I² + Q²)` over
    `car_blk` updates of the window sum, decided once per `car_blk`
    updates (`dp_carrier_nda_set_block_lock()`). On noise alone `(R + 1)/2`
    is exactly `Beta(car_blk/2, car_blk/2)`: the sums' own total power is the
    noise reference, so the threshold, that law's upper point at
    `DP_ASYNC_DSSS_RX_CAR_LOCK_PFA` (10⁻³ a decision), needs no noise estimate.

- **Its length, from the detection module.**
    `dp_det_ratio_block_len()` gives the least number of updates whose
    decision detects at `DP_ASYNC_DSSS_RX_CAR_LOCK_PD` (0.99) against that
    threshold, at the design update SNR `car_gamma` and the loop's jitter
    there, `B_d (1 + 1/(2γ)) / γ`
    (`dp_async_dsss_receiver_carrier_phase_var()`), through one public
    function, `dp_async_dsss_receiver_carrier_lock_n_noncoh()`, which
    `create()` calls. `B_d` is the bandwidth the loop delivers at its
    detector delay, `DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(segments)` = `2 − 1/segments`
    updates (the window's age at the update, under one, plus the look-back's
    borrow, at most `(segments − 1)/segments`; a worst case), 1.059 / 1.044
    times the rule's `bn` at 4 segments. Designing the loop so it delivers
    the rule's `bn` at that delay instead is
    [#3285](https://github.com/doppler-dsp/doppler/issues/3285).
    The count is never under 34, the least whose threshold is no higher than
    the symbol lock's 0.5 (`dp_det_ratio_lock_len()` holds both). Two looks detect a strong signal, but their
    threshold is 0.998, and the few degrees a Doppler ramp leaves in the
    loop would hold the flag down for good.
    At the floor that is 34 updates at 2.2 GHz and 43 at 2.8 GHz: the
    function, the built receiver's
    `dp_async_dsss_receiver_get_carrier_lock_n_noncoh()` and its status
    record's `carrier_lock_n_noncoh` all read it
    (`_test_unsized_carrier_lock_is_refused`), and so does the `car` row's
    `looks` column of `validate_async_dsss_receiver_pullin --emit`'s rule
    rows. The
    detection module computes the same at that jitter (5.295 and 5.219 ×
    10⁻³ rad², `validate_async_dsss_receiver_pullin --design`'s
    `# carrier_lock` rows) and the floor's update SNR:

    ```pycon
    >>> from doppler.detection import det_ratio_block_len
    >>> [det_ratio_block_len(g, v, 1e-3, 0.99, 10**7)
    ...  for g, v in ((2.397, 0.005295), (1.884, 0.005219))]
    [34, 43]
    ```

    Where no length up to `DP_CARRIER_NDA_BLOCK_MAX_LEN` reaches the detection
    probability at the design C/N0, the receiver is not built: `create()`
    refuses the design before the search is sized, and the Python face
    raises `ValueError` (`_test_unsized_carrier_lock_is_refused`, and
    `test_an_unsizable_carrier_lock_is_refused` for the receiver and the
    pool). At the 415.1-B-1 point that is below about 5 to 10 dB-Hz.

- **The declare time it implies.** A decision sums the count's updates,
    one a code period, and the flag declares after
    3 decisions in a row ("Its counts", below): at the floor
    at least 3 × 34 × 318.2 µs = 32.5 ms at 2.2 GHz and 3 × 43 × 250.0 µs =
    32.3 ms at 2.8 GHz, which the application holds against its 20 s
    lock allocation (§4.12).

- **Its counts.** 3 decisions above the threshold declare and 7 below it
    drop, at the 415.1 point: its share of `locked`'s budget, as the code
    lock's.

- **Who decides what.** The detection module holds the statistical model
    and sizes the length; LockDet holds the threshold and the counts; the
    receiver chooses the rates, and its header carries them
    (`DP_ASYNC_DSSS_RX_CAR_LOCK_PFA`, `DP_ASYNC_DSSS_RX_CAR_LOCK_PD`).
    `_test_carrier_bn_follows_the_loop_snr_rule` holds that the loop the
    receiver builds has the length the public count gives.

#### The code loop and its lock

The Dll (`dll_core.h`) is built at `DP_ASYNC_DSSS_RX_DLL_BN` (0.002), ζ
`DP_ASYNC_DSSS_RX_DLL_ZETA` (0.707) and early-late spacing
`DP_ASYNC_DSSS_RX_DLL_SPACING` (0.5 chip), with K = `segments` partial
correlations a code period.

- **The symbol-period aid.** Where a symbol is at least two partials,
    `dp_dll_set_symbol_period()` (§3.7) sets `Q = ⌈P⌉` boundary hypotheses,
    boundary `n` of hypothesis `h` at `⌊h + nP + ½⌋`. Each hypothesis's
    window power is averaged by an EMA over 32 symbols
    (`DLL_AID_EMA_SYMBOLS`), and the hypothesis with the most power is the
    symbol timing. The loop steers once a symbol on the coherent early,
    prompt and late sums over the winner's window, `L = ⌊P⌋ − 1` partials,
    and the code lock takes one coherent dwell a symbol from the same window
    (`aid_look()`). The choice is read on the window being summed, so under
    noise a coherent dwell reads the power that chose it.
- **The lock statistic.** `R = sqrt(2 Σ abs(P)² / E abs(O)²)` over a
    non-coherent count of `n` coherent dwells, with `E abs(O)²` the offset tap's noise
    power, an EMA of weight 1/1024. Under noise `R²/2` is chi-square with
    `2n` degrees of freedom, and the threshold is
    `det_threshold_noncoherent(10⁻³, n)`.
- **Its count, from the detection module.** `adr_build_track_chain()`
    takes the coherent dwell, the aid's window in samples, and the
    per-sample SNR at the design C/N0, and asks
    `dp_det_n_noncoh(…, Pd 0.99, Pfa 10⁻³)` for the count. At the
    415.1-B-1 floor that is n = 22 at 2.2 GHz and 20 at 2.8 GHz, with
    thresholds 8.874 and 8.567: the `code` row of the committed rule rows,
    `validate_async_dsss_receiver_pullin --emit`, at `2bb1a6c8f`
    (for example
    [G-never-2.2-4-3](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/captures/G-never-2.2-4-3/pullin_2.2GHz_4dB_0Hzs_s3.rules.csv);
    every capture at the same carrier reads the same `code` row). The
    sizing code is unchanged from that commit to this page's. A receiver
    designed at the floor keeps that count on a stronger link: the 10 dB
    captures read the same rows.
- **Its counts.** 3 decisions above the threshold declare and 6 below it
    drop, at the 415.1 point. They are the share of one budget that `locked`
    gives this lock ("`locked`: one answer from the five").
- **Overrides.** `dp_dll_configure_lock()` and `dp_dll_set_lock_verify()`
    on the Dll, and the receiver's `configure_lock_raw()`, which retunes the
    Dll it holds now; every chain build replaces that Dll with a freshly
    sized one.

#### The code loop's correlate

`dll_taps()` (`dll_core.c`) takes the late, prompt, early and noise taps as
the four lanes of one vector. The replica is a table of the code's signs on
a half-chip grid, and a tap interpolates between the two points around it.
At this receiver's spacing of half a chip, early and late are the prompt's
neighbors in that table, so the three are one read at one weight. Any other
spacing reads each tap at its own phase word. Which of the two runs is read
from the stored spacing on each call, so it is not state.

There is one kernel and one running sum a tap. The sample that closes a
partial is the same kernel over one sample, and samples are added in stream
order, so the output is the same bits however the stream is cut into calls.

The tests are `_test_correlate_against_an_integer_model`,
`_test_taps_are_exact_at_every_grid_point` and
`_test_correlate_is_one_answer_by_every_split` (`test_dll_core.c`). The
cost is the benchmark row `dll::steps`.

#### The carrier wipe-off

The carrier's command changes once a code period, so the wipe-off is one
call a period: `dp_lo_mix_down()` ([nco](nco.md)). It lands on the
per-sample path's phase word. Its last bits depend on where a call starts;
here a call is always one whole period, so the receiver's output does not
depend on how it is fed. `carrier_nda`'s own `steps()` updates every sample
and keeps the per-sample form. The cost is the rows `lo::mix_down[n=3500]` and
`async_dsss_receiver::steps[track,415.1,*]`.

#### The demodulator's loops

`MpskReceiver` takes the despread, resampled stream at `sps` samples a
symbol.

- **Carrier: off** (`bn_carrier` 0, [mpsk.md](mpsk.md)). The loop ahead of the
    despreader has removed the carrier, phase included, and leaves BPSK on the real
    axis, where the demodulator decides. A second loop tracks the same phase
    again and adds its own noise. With it off the symbol errors at 4 dB fell by about 1 %, on the
    same bursts, and nothing got worse
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)). Its lock detector still
    runs: it is the symbol lock, below.

- **The two objects stay separate.** `CarrierNda` works on code periods ahead of
    the despreader, `MpskReceiver` on symbols after it. The second is configured, not
    changed.

- **BPSK only.** `create()` refuses any `m` but 2 and names it; QPSK and 8PSK are not
    supported yet. The receiver sets the loop up for BPSK, with an averaged
    denominator and a ratio-of-sums lock derived at M = 2 only. That is this setup and not a limit of
    `CarrierNda`, which runs at M = 4 and 8 itself
    ([#4159](https://github.com/doppler-dsp/doppler/issues/4159),
    [#4162](https://github.com/doppler-dsp/doppler/issues/4162)).

- **AGC:** its bandwidth is a fraction of the slowest loop it feeds. The timing
    loop, at 0.005, was already slower than the carrier loop at 0.01, so turning
    that one off leaves the AGC's bandwidth the same number. One assertion holds it.

- **Timing:** `RateSync`'s loop at bn `DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING`
    (0.005 a symbol) on `DP_RATESYNC_TED_DTTL_INPHASE`: for BPSK behind a
    carrier loop the other rail holds only noise
    ([the detectors](ratesync-timing.md#92-the-detectors)). At the 4 dB
    floor the detector's noise is `S_e(0)/Kd²` = 0.0954
    ([DTTL at the receiver's plan](ratesync-timing.md)), so the strobe
    jitters by `sqrt (2 bn · 0.0954)` = 0.031 symbol rms. The strobe's
    input-sample time is the telemetry probe `<prefix>.sym.t`
    ([§4.1](#41-the-parts)).

- **Through the code-only window the strobe runs on the rate the loop
    holds.** The window has no transitions, so the detector reads nothing
    there. What the integrator holds is noise and whatever the pull-in left,
    so a window that comes before the loop has settled can carry the strobe
    into the next symbol. A slip then is part of acquiring; one after the
    loop has settled is a lost symbol count. Settled is the receiver's own
    figure, `settle_time`: the carrier loop's, then the timing loop's, which
    has nothing to work on until the carrier is on its rail. Each loop answers for
    itself: `dp_carrier_nda_settle_time()` at its order and delay, `5.58/bn` updates,
    and the timing loop's 518 symbols. Together about 1,060 symbols at 2.2 GHz and
    1,080 at 2.8, or 0.36 s. A test holds it against a settling that is measured.
    The two-loop receiver reported 778, which is the demodulator's two loops alone. With the loop ahead
    of the despreader its sum was about 1,025 and 1,040, so third order adds some 30 and
    40 symbols, 10 to 15 ms.

- **What the timing loop does over the 415.1-B-1 frame at 4 dB**, 24,000
    starts of 30 frames a loop, about 65 hours of signal, measured by
    `validate_mpsk_receiver_dttl` and recorded in
    [MpskReceiver's report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/track/tests/validation/mpsk_receiver/results.md):

    | timing loop          | slips | after the settle time | after twice it | after both locks | drift over the window, symbol rms | jitter in data, symbol rms |
    | -------------------- | ----- | --------------------- | -------------- | ---------------- | --------------------------------- | -------------------------- |
    | DTTL on both rails   | 914   | 201                   | 63             | 111              | 0.077                             | 0.040                      |
    | **in-phase** (built) | 686   | 159                   | 6              | 14               | 0.037                             | 0.028                      |

    - The 201 and 159 slips after the settle time are not shown to
        differ: the report compares the same starts under both loops. The
        gain shown is after both locks.
    - The jitter here is measured, over the last half of each frame's data.
        The 0.031 above is the formula's: the design bn and the detector's
        open-loop noise.
    - The in-phase loop's last slip comes 1,184 symbols (0.4 s) after the
        settle time. On both rails the last is 29,157 after it, near the end
        of its run.
    - The locks here are `MpskReceiver`'s carrier and timing locks. The
        timing lock says the strobe is centered, not that the rate has
        settled, so a slip can still follow it
        ([#4040](https://github.com/doppler-dsp/doppler/issues/4040)).
    - **The cost is time to settle from a wrong carrier phase.** The
        detector reads noise until the carrier loop has turned the signal
        onto its rail. From a quarter turn, on data, 90% settle by 346
        symbols (0.12 s) against 109 on both rails.

- Both are `MpskReceiver`'s create arguments, passed by the track-chain
    build; neither has a setter on this receiver.

#### Slips

A BPSK carrier loop has a lock point every π, so a slip is a reversal of
every later symbol, and no lock flag sees it: the symbol and demodulator
carrier statistics are `cos 2φ`-type, the sync statistic an eye ratio,
and the code and pre-despread carrier statistics magnitudes.

- **Before the declared lock**, reversals are the pull-in's: printed
    (`slips_pre`) and never gated.
- **After it**, the net reversal count is gated at zero:
    `validate_async_dsss_receiver_pullin`'s sweep and `--check` fail any
    draw whose `net_rev_post` is not 0. Its failing case is constructed in
    every run: a π slip spliced in a second after the first draw's declared
    lock must read one net reversal (`pi_forced_slip()`), and a run in which
    no draw qualified for it fails.
- **Read:** 0 net reversals after lock in all 720 draws of the `d-6fc84cc80` run
    at `6fc84cc80`, both carriers, 4, 5 and 10 dB, static and ±R_env
    ([d-6fc84cc80/read_d.py](async-dsss-receiver-measurements/d-6fc84cc80/read_d.py),
    `python -I read_d.py`, the "net rev post (draws)" column).

#### The five lock flags

Five flags report the tracking chain's health. A working link holds all
five after they settle: the pull-in validator's per-draw `works` verdict
(`pi_works()`) requires every flag sustained, no change of any flag over
the data, and every flag up at the end. The rule rows of
`validate_async_dsss_receiver_pullin --emit` print each flag's thresholds,
counts and length (the `.rules.csv` beside each capture).

| flag                             | statistic, per decision                                                                                                                                          | threshold, and where it comes from                                              | counts (up / down)                    | sized at the design C/N0?                                 |
| -------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- | ------------------------------------- | --------------------------------------------------------- |
| `code.locked`                    | `R = sqrt(2 Σ abs(P)² / E abs(O)²)` over a non-coherent count of n = 22 / 20 coherent dwells, one a symbol, each the aid's window ("The code loop and its lock") | `det_threshold_noncoherent(10⁻³, n)`, 8.874 / 8.567: H0 at a stated Pfa         | 3 / 6, its share of `locked`'s budget | yes: n from `dp_det_n_noncoh()` at Pd 0.99                |
| `car.locked`                     | `Σ(I² − Q²) / Σ(I² + Q²)` over `car_blk` = 34 / 43 window sums, one a code period ("The carrier lock")                                                           | the exact `Beta(car_blk/2, car_blk/2)` point at Pfa 10⁻³                        | 3 / 7, its share of `locked`'s budget | yes: `car_blk` from `dp_det_ratio_block_len()` at Pd 0.99 |
| `sym.locked`, `demod.car.locked` | one test, two names: `Σ(I² − Q²) / Σ(I² + Q²)` = `cos 2φ` over a block of the demodulator's symbols ("The symbol lock")                                          | the exact `Beta(n/2, n/2)` point at Pfa 0.03 (`DP_ASYNC_DSSS_RX_SYM_LOCK_PFA`)  | from the declare and drop budgets     | yes: the block and both counts at create                  |
| `demod.sync.locked`              | `2(I_on² − I_mid²)/(I_on² + I_mid²)` on the in-phase rail, averaged over 66 symbols that change sign                                                             | 0.88: noise passes it under 1 in 1,000, counted with the same choice of symbols | 3 / 6                                 | the counts, from its miss rate at the floor               |

The values are the 415.1-B-1 point's at 2.2 / 2.8 GHz. `code.locked`'s
length and thresholds are the committed rule rows' at `2bb1a6c8f`,
`car.locked`'s length is "The carrier lock"'s, and the counts are the ones
`create()` sizes.

- **Every test decides on disjoint blocks.** `demod.sync.locked`'s block is
    66 symbols that change sign, so its decisions come more slowly where the
    data changes less, and stop where it does not change.
- **No flag sees a carrier slip.** The symbol and demodulator statistics
    are `cos 2φ`, blind to π, the sync statistic an eye ratio, and the code
    and carrier statistics magnitudes ("Slips").
- **The code lock false-declares above its stated rate.** On noise alone
    it declares 1.66 to 2.19 × 10⁻³ a decision against the 10⁻³ its
    threshold is set for, at both carriers and both design points; the same
    statistic with its coherent dwell held at one timing hypothesis reads 0.86 to 1.22 × 10⁻³ (`# code_lock_noise`
    of `validate_async_dsss_receiver_lock`, committed at `edea9c649` in
    `src/doppler/dsss/tests/validation/async_dsss_receiver/data/sweep.txt`).
    The aid's choice reads the window being summed ("The code loop and its
    lock"), which is the difference.

#### The symbol lock

`symbol_locked` and `demod_carrier_locked` are the demodulator's one carrier
lock read under two names, so they are always equal, a coast included, and
`locked` is four independent tests in five fields.

The test is the pre-despread lock's (`dp_carrier_nda_block_step()`): the ratio of
sums of `I² − Q²` over `I² + Q²` on a block of symbols, against the level noise
passes 3 times in 100 blocks. `create()` sizes it at the design C/N0, less the
part of a rectangular chip's power outside the sampled band (0.24 and 0.38 dB at
the 415.1 point, 2.2 and 2.8 GHz) and the demodulator's own loss (0.6 dB,
`DP_ASYNC_DSSS_RX_DEMOD_LOSS_DB`, no less than the count shows: of 79,568 and
77,536 blocks at 4 dB, 77 and 42 were under the level this model puts one in
1,000 under). It takes the shortest block whose misses, two in a row, keep false
drops to a quarter of 1 in 1,000 over 600 s. Misses in a row came 1.75 times as
often as one at a time would give, so the size allows for twice.
`validate_async_dsss_receiver_lock --one-test` counts the loss and the runs, and
its `--check` holds them.

A signal can end anywhere in a block, and that block can still pass, so a loss
is reported within three blocks: 39 ms at the 415.1 point. In about 6 losses in
100 a block of noise passes too, and the report waits for two new misses:
13 of 160 measured, the longest 59 ms (`--one-test`'s fades). The declare count holds one flag to 1 false declare in 100 over 600 s of noise.

The block is never so short that its level passes 0.5
(`DP_ASYNC_DSSS_RX_LOCK_UP`): a strong signal would otherwise be asked for more
than a Doppler ramp's steady phase lag leaves.

**The phase error it is sized for is the carrier loop's.** The symbols carry the
phase of the loop ahead of the despreader and no other, so the variance is that
loop's own, asked of it at its order and delay
(`dp_async_dsss_receiver_carrier_phase_var()`): `B (1 + 1/(2γ)) / γ`, with `B` the
bandwidth the third-order loop delivers, 1.045 and 1.033 times `bn`.

|                                 | 2.2 GHz     | 2.8 GHz     |
| ------------------------------- | ----------- | ----------- |
| phase variance                  | 0.0052 rad² | 0.0052 rad² |
| lag at the largest rate change  | 0.19°       | 0.27°       |
| block                           | 38 symbols  | 39 symbols  |
| its level                       | 0.300       | 0.296       |
| a block of noise passes         | 3 in 100    | 3 in 100    |
| a block misses at 4 dB, derived | 4.0 · 10⁻⁵  | 3.8 · 10⁻⁵  |

- **No credit is taken** for the averaging of a symbol over several updates.
    The variance is therefore an upper one, and the lag is too small to count.
- **The block, its level and its false alarm rate are what they were** with
    the demodulator's loop on, whose variance was 0.0060 and 0.0061.
- `validate_async_dsss_receiver_lock` prints the size and counts the misses and the
    false alarms at 4 dB, both carriers. The failing case is a block sized for a
    variance of 0.

#### `locked`: one answer from the five

`locked` is a guide to how reliable the delivered symbols are, and it lags them
both ways
([#4040](https://github.com/doppler-dsp/doppler/issues/4040)). It is 1 when all
five flags are up, read through `dp_lock_combine()`. It is a statement about
signals at or above `cn0_dbhz`: every flag's test is sized there, and a weaker
signal can decode with a flag down.

- **`symbol_locked` is the symbol detector's own flag.** The
    release and re-acquisition act on it and on the code flag, and the carrier's
    coast on the carrier flag too, as "The release" says. `locked` is reported and acts on nothing, so it can wait
    for the slowest flag without delaying them.
- **In a coast of the carrier its flag reads 0**
    ([#3505](https://github.com/doppler-dsp/doppler/issues/3505)). Its detector
    gets no new look there, and an old decision is not one.
- **One budget, four tests.** On a good signal `locked` may drop falsely
    with a chance of 1 in 1,000 over 600 s. The five flags are four tests
    ("The symbol lock"), and each gets a quarter. The symbol lock sizes its own
    block to it. For the code, carrier and timing locks
    `dp_lock_combine_size()` sets the runs of decisions, from how often each
    decides and how often one decision misses.

**How long `locked` can be wrong.** Whatever goes wrong, one flag has to fall. The
slowest that must see a wrong carrier is the carrier loop's own. A false lock at half the
symbol rate shows in no other: the symbol flag stayed up 87 to 92 % of the time.

- It drops on 7 misses in a row, and the carrier can go wrong inside a block, so it takes
    8 blocks: 86 ms at both carriers.
- A block that passes by chance starts the count again, so the bound depends on how often a
    wrong carrier passes. At 1 block in 1,000 the flag is still up after 15 blocks,
    162 ms, in fewer than 1 case in 1,000. At 1 in 100 that is 19 blocks, 206 ms.
- **The rate that counts is the worst wrong carrier's**, not an average one's.
    `validate_async_dsss_receiver_lock` counts it over the wrong carriers, half
    the symbol rate among them, and prints the bound at the worst. Until it has, neither this page
    nor the header gives a figure. The longest stretch seen so far, over frequency jumps of 25 Hz and up, is 176 ms.

| lock    | a decision at 2.2 / 2.8 GHz | misses, 2.2 / 2.8 GHz | sized for | declares / drops after | a loss shows after |
| ------- | --------------------------- | --------------------- | --------- | ---------------------- | ------------------ |
| symbol  | 12.7 / 13 ms                | 1 block in 22,000     | its block | 5 / 2 blocks           | 30 ms              |
| code    | 7.3 / 6.7 ms                | 1.3 / 1.9 %           | 2 %       | 3 / 6                  | about 45 ms        |
| carrier | 10.8 ms                     | 5.2 / 5.4 %           | 6 %       | 3 / 7                  | about 75 ms        |
| timing  | 44 ms                       | 4.2 / 4.4 %           | 5 %       | 3 / 6                  | 260 ms             |

`validate_async_dsss_receiver_lock --one-test 200 63` counts the misses, at
4 dB. Its `misses`, `*_looks`, `*_misses` and `*_pairs` columns are the
evidence that a miss says little of the next, which the sizing takes for granted:
after a miss the next decision misses 2.0 % of the time against 1.9 % for the
code lock, 6.2 against 5.4 for the carrier, and 3.5 against 4.4 for timing.

**What was counted.** 400 draws of 63 s at 4 dB, half at each carrier: none of
the flags dropped, and `locked` did not. Counting alone, 0 drops in 25,200 s
says fewer than 0.07 in 600 s (95 %). The rest of the way to 1 in 1,000 rests
on the counted miss rates. The chance of a run of `n` misses is
`looks · p · q^(n−1)`, `p` a decision's miss rate and `q` the larger of `p` and
the rate after a miss. Over 600 s at 2.8 GHz, the worse carrier, that is
6·10⁻⁶ for the code, 1.8·10⁻⁴ for the carrier, 6.8·10⁻⁵ for timing and
1.9·10⁻⁴ for the symbol lock (runs taken twice as often as chance), together
4.4·10⁻⁴: under 1 in 1,000 without assuming that misses are independent.

**The timing lock looks at transitions only.** A symbol with the last one's
sign carries no timing. Averaged in, the 275 symbols that open a 415.1 frame
read as a shut eye, and 40 % of the decisions missed. So for BPSK the detector
takes a look only where the in-phase rail changes sign, 66 looks a decision.
Choosing by the sign change biases the looks upward on noise, so the level is
0.88 and not the 0.311 of a detector that looks at every symbol:
`validate_mpsk_receiver_dttl --noise` counts the declares on noise with that
same choice, against 1 in 1,000 allowed. Over 11 runs of 300,000 decisions
(`--seed0` 1, 1001 to 10001) it is 0.40 in 1,000 for the root-raised cosine and
0.04 for the rectangular pulse. The runs differ by more than chance, 0.24 to
0.90 in 1,000 for the root-raised cosine, so decisions in one run are not
independent and one run's interval is too narrow. In a stretch without transitions
the flag holds its last answer.

**It is the slow one.** It comes up 408 ms after the hand-over at 4 dB (median;
the longest of 80 draws took 892 ms) and 307 ms at 10 dB, so it decides when
`locked` first reads 1. Symbols come out from the hand-over on, and most of
those before it are good: `locked` confirms them. Its detector drops 260 ms after the signal goes, at most 312 ms. `locked` does not wait for it to report a
loss: it falls with the first flag, 30 ms after the signal goes (median, at most
47 ms). The `*_up_ms` and `*_fall_ms` columns of the same run print these.

**`sync_locked` also waits for the timing rate to settle.** The eye opens
before the timing loop's integrator has the right rate. Data hide the error by
correcting it every transition; a window with no transitions does not, and the
strobe drifts by the rate error times the window. If it ends more than half a
symbol off, the loop settles on the next symbol: a slip under a good flag.

The rate held at the start of an `L`-symbol window must be under

`r_max = (0.5 − 3.72·sqrt(0.29·bn + 0.036²)) / (L + 1.05/bn)`

for a timing loop of bandwidth `bn`. The half symbol, `L` and the scaling with
`bn` are derived; the coefficients are measured, each the worst of 4 to 10 dB and
of bandwidths 0.0025 to 0.01: `validate_mpsk_receiver_dttl --settle N` prints
them, and its `--check` holds that none understates what it measures. The rule
and the count are the timing loop's own (`dp_ratesync_settle_rule()`,
`dp_ratesync_loop_settle()`); the receiver gives it the window and says when it
coasts.

| term      | what it is                                                            |
| --------- | --------------------------------------------------------------------- |
| `0.29·bn` | the strobe's jitter, squared, in symbols                              |
| `0.036`   | the scatter of the error the window opens with, in symbols            |
| `1.05/bn` | the error a wrong rate has already made, and how much sooner it slips |
| `3.72`    | the normal quantile of 10⁻⁴: one window in 10,000 slips               |

It is about a rate error, so it is read against the nominal rate: a clock that
is itself off by more than `r_max` holds the flag down.

**How long it must hold.** After a bad window the strobe can be half a symbol
off with the rate back inside. The loop forgets an error as `exp(−ζ·ωn·k)`, so
it needs `ln(0.5·bn/(0.73·r_max)) / (ζ·ωn)` symbols of correction to be back at
the error the bound assumes. Only a symbol with a transition corrects, and half
of random data does, so the count is of transitions and is half that number. It
restarts when the rate leaves the bound.

**A coast ends the hold.** In a dropout the timing loop runs on noise, which
moves its rate, and its detector takes 260 ms to notice. The code and symbol
flags are both down about 45 ms in, so the coast that begins there clears the
hold, and the rate settles again on the signal that returns. Counted on 1,600
fades with `validate_async_dsss_receiver_lock --fades 80` (both carriers, 160
draws a fade length at 4 dB and 160 at 10):

| fade    | `locked` back over the bound, without / with | back after, 4 dB (median), without / with | 10 dB, without / with |
| ------- | -------------------------------------------- | ----------------------------------------- | --------------------- |
| 50 ms   | 0 / 0 of 320                                 | 109 / 194 ms                              | 74 / 194 ms           |
| 100 ms  | 28 / 1 of 320                                | 94 / 198 ms                               | 80 / 194 ms           |
| 200 ms  | 66 / 0 of 320                                | 189 / 384 ms                              | 79 / 154 ms           |
| 250 ms  | 9 / 0 of 320                                 | 386 / 414 ms                              | 325 / 324 ms          |
| 1000 ms | 0 / 0 of 320                                 | 571 / 577 ms                              | 339 / 368 ms          |

The first of each pair is from before the coast kept the carrier's phase
([§10](#10-the-release-the-lock-flags-decide-gone)), which moves `locked`'s
return little: `locked` waits for the timing rate, not for the carrier.
Without it 2 of the 1,600 slipped a symbol while `locked` was up, both after
100 ms; with it none did. What is left is rare and only at 4 dB: 11 of 4,800
with `--fades 240`, all after 50 or 100 ms, and no slip in any of them.

### 4.11 The hand-over

The fine estimate is the carrier the tracking chain starts from, handed over when its check passes. When it does not, or the refined Doppler is outside the seed domain, the seed is refused like a hit: the receiver returns to its search, or to idle when pooled, and counts it in `refused_hits`. `get_handover_source()` and the `.ho_src` probe say which was handed over: the fine estimate (`DP_ASYNC_DSSS_RX_HO_FINE`); `CarrierAcquisition`'s (`DP_ASYNC_DSSS_RX_HO_DATA`) or, where that gave up, the bare seed (`DP_ASYNC_DSSS_RX_HO_SEED`), both only without a fine estimate ([§4.7](#47-the-refine-without-a-fine-estimate-the-data-templates-estimator)); the bare seed also with `refine` false.

#### The dwell

**With the fine estimate** the dwell is its design's, in refine blocks of `refine_n_fft / refine_samples_per_symbol` symbols (16, 5.33 ms at the 415.1-B-1 point), no less than the floor `refine_min_blocks` (`DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS`, 7; `set_refine_min_blocks()`) and capped by `refine_max_n_blocks`. The refine counts it in whole code periods, rounded up: 688 at 2.2 GHz and 939 at 2.8 (`_test_fine_start_sample`). The count and the dwell are in the state blob.

**Without it** the refine runs `CarrierAcquisition` (`carrier_acq_core.h`), the
frequency-domain matched filter: a Welch-averaged power spectrum of the
despread stream, correlated against the `sinc²` spectrum of
random rectangular BPSK, its argmax refined by a three-point parabola.
`adr_new_carrier_acq()` builds it from the receiver's arguments:

- the stream at `refine_samples_per_symbol` (4) samples a symbol;
- blocks of `refine_n_fft` (64) samples, zero-padded × `refine_zero_pad` (8), Hann window;
- its detection sized at the design C/N0 less `refine_design_margin_db`
    (14 dB), at the receiver's `pfa` and `pd`;
- `refine_sequential` false: it decides once, at its total dwell target, not on
    a first crossing.

Its dwell is the larger of the detection sizing's, `det_n_noncoh` at the
derated C/N0, and the same floor, which holds the estimate the loop must pull
in from where the detection sizing alone would stop short (#1265).

**Against the loop's requirement.** The hand-over must land inside the
carrier loop's no-slip edge, 11.9 Hz at 2.2 GHz and 11.4 Hz at 2.8 GHz at
the floor ("Its bandwidth"). In the 720 draws of the `d-6fc84cc80` run
every hand-over is the fine estimate (`ho_src` 3), and the worst error is
1.68 Hz
([d-6fc84cc80/read_d.py](async-dsss-receiver-measurements/d-6fc84cc80/read_d.py),
the `fine_err med/max Hz` column).

#### The hand-over: the M-th power of the refine's partial dumps

The receiver hands over this estimate: `dp_async_dsss_receiver_fine_design()` derives it at create, and the refine's decision runs it. The `d-6fc84cc80` run, below, measures it.

**The owner, 2026-11-22.**

- "Agreed in principle, the I\*Q is the Mth power loop for BPSK and it collapses the modulation, yielding a tone".
- "However, the sample-rate may need to be sufficient oversampling to avoid-aliasing".
- "The oversampling simply outputs the summation's intermediate results every N samples - likely good enough".
- "Right, you get decimation for free".

**The design.** The M-th power of a despread sum collapses the modulation to a tone at `M·Δf`. The pre-despread loop tracks that tone closed-loop (`carrier_nda`, above). The hand-over locates it open-loop, once, at the end of the refine's dwell.

**The sums are the refine `Dll`'s partial dumps.** They are disjoint sub-sums that add up to the window sum. Running-accumulator readings are not used: successive readings are cumulative, so their noise is correlated, and their differences are the dumps anyway.

- **What the code emits.** `dp_dll_steps()` on the refine `Dll` (`adr_refine_period()`, into `refine_dll_out_buf`) emits `refine_segments` dumps a code period. `dp_dll_lookback_segments(tsamps, refine_max_error_db = 0.5)` sets that count to 10, whatever the sample rate. At 11 MSa/s:
    - 2.2 GHz: dumps of 350 of the period's 3,500 samples;
    - 2.8 GHz: dumps of 275 of 2,750.
- **The estimate sums them in pairs:** `K = 5` sums a period, `N` = 700 / 550 samples each.
- **Decimation for free.** The summation is the anti-alias filter (a `sinc` with its first null at the dump rate `K/T`) and the dump is the decimator. Nothing else is added.
- **What feeds the refine `Dll`.**
    - The carrier is mixed down by an LO set to the search's seed (`refine_lo`), with no loop, so the residual is the seed's error `e`.
    - The code is aligned by the seed's code phase, with the `Dll` closed on it and rate-aided from the seed's Doppler.
- **No dump straddles the code epoch.** A dump closes on the code phase (§3.6), and the code is periodic.
- **A dump can straddle a symbol edge.** The data is asynchronous, so a sum of `T/K` holds an edge with probability `q = T/(K·Ts)`, and half of those edges change sign.
    - Squaring removes the sign. A sign change at a fraction `x` of the sum leaves `(1 − 2x)²` of the squared amplitude.
    - The squared tone's mean amplitude is `c = 1 − q/3`. The spread about that mean, `v = (1 − 0.4q) − c²`, is counted as noise.

**Their SNR during the refine.** It is not the tracking `Dll`'s γ. One sum's SNR is

`g = (γ/K) · ρ²/κ · (1 − ε)² · sinc²(e·T/K)`, with `γ_sq = c²g² / (4g + 2 + v·g²)` once squared (M = 2).

- `γ = C/N0 · T`, the window sum's SNR.
- `ρ²/κ` is the replica's 0.39 dB (§3.6).
- `ε` is the code error in chips.
    - The search's grid places the seed within half a sample, 0.25 chip (`base_half_sample_chip`).
    - The `run415` rows read more than that: `seed_code_chip` has a median of 0.11 to 0.15 and a worst of 0.40, and the tracking `Dll`'s first error after the hand-over (`ho_code_chip`) is as high as 0.39. That excess is not explained here.
    - The refine `Dll`'s own error during the total dwell is in no row.
- `e` is the seed's error in Hz.
    - Its design bound is `min(2 · doppler_uncertainty, Rs + b)`, `b` one Doppler bin of the search. At the certified point the span's arm binds, 2 × 1,500 = 3,000 Hz, against `Rs + b` = 3,021.8 / 3,022.2 Hz (below, "The seed's error bound").
    - The `run415` rows' worst seed errors are 371, 936, 1,235 and 1,498 Hz at the four cells.

**The seed's error bound.** The bound the design covers is the right emitter's seed error, `min(2 · doppler_uncertainty, Rs + b)`.

- **The span's worst pair** (the seed and the truth each inside `±doppler_uncertainty`) bounds any peak the search returns. It is kept as the cap. It is not a bound on the mechanism: a wide span asks for a `K` no divisor of `refine_segments` covers, and the fine hand-over goes off exactly where the coarse seed is worst.
- **Doppler ambiguities.** A carrier estimate from squared one-code-period
    sums (the M = 2 carrier loop's update, and the fine hand-over's sums at
    `K = 1`) measures the Doppler only modulo the ambiguity interval,
    `1/(2T)`: 1,571 Hz at 2.2 GHz and 2,000 Hz at 2.8 GHz at the certified
    point. Doppler ambiguity and ambiguity interval are the library's
    vocabulary's ([#3274](https://github.com/doppler-dsp/doppler/pull/3274)).
- **The right emitter's seed lands inside the data spectrum's main lobe.** A search coherent dwell partly in data smears the peak (§2.3) to anywhere inside `±Rs`, the first nulls, and the search's Doppler bin adds its resolution. The `d-6fc84cc80` run's 720 draws (`async-dsss-receiver-measurements/d-6fc84cc80/`, `seed_err_hz`) read:

| carrier | Doppler bin | ambiguity interval `1/(2T)` | median abs | p90    | p99      | max      | past 3 Doppler bins | nearest whole ambiguity interval |
| ------- | ----------- | --------------------------- | ---------- | ------ | -------- | -------- | ------------------- | -------------------------------- |
| 2.2 GHz | 21.8 Hz     | 1,571 Hz                    | 9.2 Hz     | 607 Hz | 1,219 Hz | 1,260 Hz | 114 of 360          | 0: 336, ±1: 24                   |
| 2.8 GHz | 22.2 Hz     | 2,000 Hz                    | 9.0 Hz     | 573 Hz | 1,004 Hz | 1,252 Hz | 74 of 360           | 0: 356, ±1: 4                    |

- **Not Doppler ambiguities.** The errors past three Doppler bins form a continuum at 0.4 to 0.8 of an ambiguity interval, not on a Doppler ambiguity: the ±1 counts are their rounding, not Doppler ambiguities. The largest is 0.42 of `Rs + b`. `Rs / 2` is not taken: the rows reach 0.84 of it.
- **At the certified point the span's arm binds:** `e` is 3,000 Hz, and the other arm, 3,022 Hz, designs the same `K = 5` and 41 / 44 blocks (`_test_fine_seed_bound`).
- **Where the span would turn it off:** a 5 Mcps, 1,023-chip search one period deep (Doppler bin 4,888 Hz) told a 20 ppm span at 2.5 GHz (±60 kHz). The span asks for `K > 98` sums a period, no divisor of `refine_segments` (10) covers it, and the receiver falls back. At 40 dB-Hz two of four seeds were handed over 1,124 and 273 Hz off by the fallback and never locked inside 20 s. At `Rs + row` (7,588 Hz) the design is `K = 10`, 42 blocks (`_test_fine_seed_bound`; the row `_test_clock_offset_decodes_inside_the_allocation` is its use).
- **A seed further off than the bound** (a wrong peak: a Doppler ambiguity or another emitter's) aliases by `K / (M T)`. The tone check passes an aliased tone, the carrier loop never locks there, and only a loss release (`fade_hold_s > 0`) frees the receiver. The standalone receiver's default, 0, never releases it, and neither does the fallback, `CarrierAcquisition`'s estimate or the seed, at such a seed. The guard that would refuse it, comparing the fine estimate with CarrierAcquisition's within `K / (2 M T)`, is not built ([#3262](https://github.com/doppler-dsp/doppler/issues/3262)).

**K, by rule.** `K` is the smallest divisor of `refine_segments` with `K/(2MT)` above the seed's design bound. At M = 2 that needs `K > 4T · 3,000 Hz` = 3.82 at 2.2 GHz and 3.00 at 2.8 GHz, so `K = 5` at both: four does not divide 10. The sample rate does not enter: `refine_segments` is 10 at all of them, and a block of 3,182 samples (10 MSa/s at 2.2 GHz) closes dumps of 318 or 319 on the code phase (§1.2). `_test_fine_every_rate` holds `K`, the dwell and the estimate's size at both carriers from 7 to 20 MSa/s, periods of a prime number of samples included ([#3785](https://github.com/doppler-dsp/doppler/issues/3785)). `K = 1` is shown beside it.

Losses at `ε` 0.13 with the replica's 0.39 dB. The roll-off is `sinc²(e·T/K)` on `g`, and the squaring loss is `1 + 1/(2g)` at the reduced `g`. They add to give the squared sum's SNR against a clean sum's `γ/(4K)`.

| cell   | K   | range `±K/(4T)` | at the design bound, 3,000 Hz: roll-off + squaring | at the cell's worst seed: roll-off + squaring | symbol edges |
| ------ | --- | --------------- | -------------------------------------------------- | --------------------------------------------- | ------------ |
| 2.2/4  | 1   | ±786 Hz         | 26.5 + 21.3 = 47.8 dB                              | 371 Hz: 0.2 + 1.2 = 1.4 dB                    | 3.3 dB       |
| 2.2/4  | 5   | ±3,928 Hz       | 0.5 + 4.3 = 4.8 dB                                 | 0.0 + 4.0 = 4.0 dB                            | 0.6 dB       |
| 2.8/4  | 1   | ±1,000 Hz       | 10.5 + 7.2 = 17.7 dB                               | 936 Hz: 0.8 + 1.7 = 2.4 dB                    | 2.5 dB       |
| 2.8/4  | 5   | ±4,999 Hz       | 0.3 + 4.9 = 5.2 dB                                 | 0.0 + 4.7 = 4.7 dB                            | 0.5 dB       |
| 2.2/10 | 1   | ±786 Hz         | 26.5 + 15.4 = 41.9 dB                              | 1,235 Hz: 2.3 + 0.5 = 2.9 dB                  | 3.3 dB       |
| 2.2/10 | 5   | ±3,928 Hz       | 0.5 + 1.6 = 2.1 dB                                 | 0.1 + 1.4 = 1.5 dB                            | 0.6 dB       |
| 2.8/10 | 1   | ±1,000 Hz       | 10.5 + 3.2 = 13.6 dB                               | 1,498 Hz: 2.1 + 0.6 = 2.7 dB                  | 2.5 dB       |
| 2.8/10 | 5   | ±4,999 Hz       | 0.3 + 1.8 = 2.1 dB                                 | 0.1 + 1.7 = 1.8 dB                            | 0.5 dB       |

- **`K = 1` cannot hand over at the design bound.** At 2.2 GHz a 3,000 Hz error is 0.95 of a cycle across the period, at the sum's own null. At the `run415` rows' worst seeds it costs 2.4 to 2.9 dB, and it still needs the spectral estimate to resolve the ambiguity.
    - That pick fails when the coarse error passes `1/(4T)`, 786 / 1,000 Hz. The coarse sd is 92 Hz, so that is `2Q(8.6)`, about 10⁻¹⁷. The rows' worst coarse error is 403 Hz.
    - `K = 1` also pays 2.5 to 3.3 dB on symbol edges.
- **`K = 5` stands alone.** Its range covers the design bound with 928 / 1,999 Hz to spare. At the floor it pays about 3 dB more squaring loss than `K = 1` at the rows' seeds, and gets most of it back on symbol edges.
- **Where more `K` stops paying.** Past the smallest `K` that covers the bound, a larger `K` only adds squaring loss. The dumps unpaired (`K = 10`) cost a further 1.8 to 2.0 dB at the floor and buy range nobody needs.

**Locating the tone: reused, not new.** `PolynomialPhaseEstimator` (`dp_ppe_estimate()`, `ppe_core.h`) is a coherent transform:

- a Kaiser window at `dp_kaiser_beta_for_sidelobe(50)`, β = 6.85, 4× zero padding, and the peak refined by `spectral_core`'s `dp_find_peaks_f32()` parabola;
- a chirp-rate axis when `max_rate > 0`;
- its header names this use: raise to the M-th power, then divide the result by M.

**The rate axis, decided by the design at `doppler_rate`.** A carrier changing at `R` Hz/s puts a chirp of `M·R·(T/K)²` cycles a sum, squared, on the tone. The hand-over designs to `doppler_rate`, the one rate the receiver is told (the owner, 2026-11-22), with no new argument. The design compares the two ways to meet `P_ho` under it, and the shorter total dwell is the design; a tie keeps the axis off:

- the axis off (`max_rate` 0), the window's chirp loss taken at each candidate length;
- the axis on, with `PolynomialPhaseEstimator`'s own rate hypotheses, its half-span joining the noise's count in the wrong peak and the check.

The frequency handed over is the tone's at the buffer's end, `f + r(n − 1)`. At the 415.1-B-1 floor, `P_ho` 0.99, `_test_fine_design` prints:

| carrier | rate            | chirp loss at `max_rate` 0 | axis                    | total dwell                           |
| ------- | --------------- | -------------------------- | ----------------------- | ------------------------------------- |
| 2.2 GHz | 11 Hz/s (R_env) | 0.07 dB                    | off                     | 41 blocks (one past the rate-free 40) |
| 2.8 GHz | 11 Hz/s         | 0.09 dB                    | off                     | 44 blocks (one past the rate-free 43) |
| 2.2 GHz | 400 Hz/s        | 9.06 dB                    | on, 193 rate hypotheses | 46 blocks                             |
| 2.8 GHz | 400 Hz/s        | 9.68 dB                    | on, 229 rate hypotheses | 50 blocks                             |

The receiver meets R_env (§1.8), so at the spec point the axis is off. 41 blocks at 2.2 GHz leave 0.0083 of the 0.01 that `P_ho` allows, and 44 at 2.8 GHz 0.0094. The 400 Hz/s rows are the stress the design still answers.

**The rate is handed over with it.** With the axis on, the loop starts at the
estimate's rate as well as its frequency ([§4.9](#49-the-carrier-loops-order)). The code phase at the
hand-over is advanced by the refined Doppler's dilation, and that Doppler is the one at
the *end* of the dwell. On a ramp the mean over the dwell is `R·D/2` lower, so
the phase is corrected by `½·R·D²·chip_rate/fc`: 0.10 chip at 1,697 Hz/s over
283 ms.

**What the rate axis costs.** The estimator searches in two passes: every rate at a
quarter of the length, then only the rates that could still win in full. At the
limits of the link without pre-compensation it covers 701 and 1,087 rates
(`validate_async_dsss_receiver_pullin --refine-scan`). On noise it
needed at most 95 and 102 of them in full, which is not the most an estimate can take:
that is "What an estimate may cost", below. It runs inside the call that decides,
so that call takes as long, once a hand-over, and a caller fed in real time must
buffer for it.

**What an estimate may cost.** The estimator says, in transform points and before it is built (`dp_ppe_cost()`, [its page, §2](ppe.md)), and the estimate runs inside one call: 16,384 at 2.2 GHz and 32,768 at 2.8 GHz with the axis off, under a millisecond on an x86 core. The points grow as the cube of the dwell with the axis on. A design past `DP_ASYNC_DSSS_RX_FINE_MAX_POINTS` (2 × 10^8) would stall its caller, so create refuses it when the refine is on (`too_costly`), before anything is allocated (`_test_fine_too_costly`). The limit is a chosen time, about 2 s on that core at 10 ns a point. That holds up to transforms of 2^17 points, where a point took 8 to 12 ns on two such cores when a pulse made the search transform every rate in full. A longer transform takes more, 17 to 20 ns a point at 2^23, so the longest estimates at the limit take about 4 s.

That is the most, and a signal takes far less, as most rates get a short transform alone. At 2.2 GHz and 400 Hz/s, 17 partials ask for 859 rates over 25,808 sums, 1.57 × 10^8 points at most, so the design is accepted. `validate_ppe_screen --size 25808 859` takes 0.23 s over its longest draw of noise on one x86-64 thread, under the 517 ms the dwell lasts, and with `--pulse` 1.4 to 1.9 s, which is longer: a pulse in the dwell holds up the caller once.

- **New code:** the pair sums, their M-th power (one multiply a sum at M = 2), a buffer of `N_s` sums, and the check.
- **M is 2: the receiver takes BPSK only**, as `AsyncDsssPool` and `DsssReceiver` do, and `create()` names any other order it refuses ([#4159](https://github.com/doppler-dsp/doppler/issues/4159)). QPSK and 8PSK are not supported yet. `CarrierNda` itself runs at M = 4 and 8; this receiver sets it up for BPSK, with an averaged denominator and a ratio-of-sums lock that are derived at M = 2 only, and the loss law above is M = 2's too.
- **Not reused: `CarrierAcquisition`'s detector.** It correlates a spectrum against a template, and against a tone's template that reduces to the periodogram peak `PolynomialPhaseEstimator` already takes.
- **Not reused: a squared-stream estimator** (`79fa50cfe`): the 12 kSa/s stream after the `RateConverter` squared, at −2.0 dB a sample, and tested with a fitted κ.

**The estimate's error, derived.**

- **Output SNR:** `ρ = N_s · γ_sq`, with `N_s = K·D/T` sums in the total dwell `D`.
- **sd:** `sd(Δf) = (1/M) · √(6η) / (2π D √ρ)`.
    - `η` = 2.36 is the Kaiser window's variance over the rectangular bound, from the estimator's own window (β 6.85): `Σw²m² · (N³/12) / (Σwm²)²`.
- **A wrong peak:** `P_w ≈ (cells/2) · exp(−p·ρ/2)`, the cells the count of [the estimator's design page, §6](ppe.md#6-what-noise-alone-reads), at the peak's own level, about `p·ρ/4 + 1/4` bin means: about `1.3·N_s` here.
    - `p` = 0.643 is the window's peak-bin share, `(Σw)² / (N Σw²)`, at the same β.
    - It runs over the whole band, since `PolynomialPhaseEstimator` searches it all.
    - A squared sum's noise is not Gaussian at `g` below 0 dB. A bin sums `N_s` of them, so it is.
- **The sums are independent.** The dumps are disjoint, so their noise is independent and there is no overlap term.
    - The look-back window sums overlap, wherever the window borrows the previous period, so they are not the sums.
- **At 85.3 ms, `CarrierAcquisition`'s dwell at that configuration, `K = 5`, the floor.** `ρ` is 15.9 / 15.4 dB at the rows' median conditions (`P_w` 2.5 × 10⁻³ / 1.2 × 10⁻²). At the design bound it is 12.9 / 12.6 dB, where the union bound reads past 1 (1.3 / 2.4). **85.3 ms is too short at the floor.**

**The check.**

- **The rule.** The fine peak is handed over if its peak-to-mean clears what noise alone passes at the receiver's `pfa`: `PolynomialPhaseEstimator`'s `noise_threshold_db()`, derived on [its design page, §6](ppe.md#6-what-noise-alone-reads). At `pfa` 10⁻³ that is 14.45 dB at 2.2 GHz and 14.55 dB at 2.8.
- **What it delivers.** On squared noise, which is what the check sees, the estimator's certification shows the rate under 10⁻³ at both lengths ([its report, §2.9](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/estimation/tests/validation/ppe/results.md)). The receiver's own runs, 96,000 noise dwells a carrier, are a regression check on the same number ([§2.4](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md#24-false-detections-noise-alone); `make validate-async-receiver-noise`).
- **A refusal refuses the seed**, and the receiver searches again, so a false seed costs a user on the air the refine's time and the wait for the search's next block boundary, and not the acquisition ([the header](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h)'s `seed()` states what is promised). A real signal the check misses is refused the same way; `1 − P_ho` below is the design's bound on that at the design C/N0, and [§2.4 of the validation report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md#24-false-detections-noise-alone) counts it.
- **A new source:** `ho_src` 3, the fine estimate.

**The total dwell, derived.** It is the smallest whole number of refine blocks (5.33 ms each) with `P_w + P_miss ≤ 1 − P_ho`. Here `P_ho` is the agreed 0.99, and `P_miss` is the check's (non-central χ², Marcum Q). It is evaluated at the design C/N0, `e` 3,000 Hz and `ε` 0.25. The design point's columns are `_test_fine_design`'s printout; the median columns are this section's formulas at the same `N_s`.

| carrier | blocks, `D`  | `N_s` | at the design bound: `ρ`, `P_w`, `P_miss`, sd | at the rows' median (`ε` 0.13, `e` 0): `ρ`, sd |
| ------- | ------------ | ----- | --------------------------------------------- | ---------------------------------------------- |
| 2.2 GHz | 40, 213.3 ms | 3,352 | 16.9 dB, 3.5 × 10⁻⁴, 8.8 × 10⁻³, 0.20 Hz      | 19.9 dB, 0.14 Hz                               |
| 2.8 GHz | 43, 229.3 ms | 4,586 | 16.9 dB, 4.2 × 10⁻⁴, 9.1 × 10⁻³, 0.19 Hz      | 19.7 dB, 0.14 Hz                               |

At 10 dB the same total dwell gives `ρ` 26 to 29 dB and sd 0.05 to 0.07 Hz. At 11 Hz/s the total dwells are 41 blocks (218.7 ms) and 44 (234.7 ms), the rate rule's one block each.

**A strong signal's short dwell.** The check divides the peak by the mean of the whole spectrum, in dB, and the tone's own main lobe is in that mean ([#4006](https://github.com/doppler-dsp/doppler/issues/4006)).

- **The lift.** A bin where the tone's power is `x` times the noise's reads `ln x + E₁(x) + γ` above the noise's mean log. Averaged over the band, that raises the level the check divides by. The lobe is a few `1/N_s` wide, so the lift goes as `1/N_s`: 0.03 dB at 1,342 sums and 4 dB at 12.
- **The scatter.** The mean is of about `N_s` bins, so it varies, with variance `2.83/N_s` nats squared. The 2.83 is `N_s` times the integral of `Li₂(|R(f)|²)`, `R` the correlation of two of the window's bins `f` apart.
- **What the design counts.** `P_miss` is the Marcum Q at the lifted level, averaged over the scatter, for a dwell one code period of sums short: the refine `Dll`'s first dump can fall outside it.
- **What holds it.** `_test_fine_short_dwells` measures the refusals at the design's dwell, of a plain tone and of asynchronous BPSK from 70 down to 45 dB-Hz, against the dwell the formula without the two terms took, and `_test_fine_short_dwell_hands_over` runs the shortest block through the receiver.

**What `P_ho` costs**, the same design at the other two values (`_test_fine_design`):

| `P_ho` | 2.2 GHz            | 2.8 GHz     |
| ------ | ------------------ | ----------- |
| 0.9    | 30 blocks (160 ms) | 33 (176 ms) |
| 0.99   | 40 (213 ms)        | 43 (229 ms) |
| 0.999  | 49 (261 ms)        | 52 (277 ms) |

- **The estimate's age.** At 11 Hz/s, `R·D/2` is 1.17 / 1.29 Hz. With the sd, the hand-over sits well inside the no-slip edge (11.4 Hz at 2.8 GHz, the narrower; §4.10) whenever the right peak is taken. So the edge's probability is `1 − P_w − P_miss`.
- **If `ε`'s bound is the rows' 0.40, not 0.25,** the total dwell is longer, and the rate rule above may turn the axis on there. Its length at β 6.85 is not printed yet. No committed row reads `ε` (the `d-6fc84cc80` rows have no column for it), so this is open.
- **A candidate cause of the 0.40, not established.** The refine `Dll` runs at bn 0.002, and a closed-loop reading of the `Dll` at the receiver's configuration (Gold-1023, 2 samples a chip, segments 4 and 10, the aid on and off; #3234) measures its loop about 19 times wider than that. A loop that wide has about 4.4 times the code jitter sd its bn predicts. That could be the rows' 0.40 chip against the grid's 0.25. The reading was at 3.069 Mcps; the one at 415.1-B-1's rates is owed, and a row with the refine `Dll`'s code error over the total dwell would decide; none is committed.

**What the run measured.** The `d-6fc84cc80` run: `validate_async_dsss_receiver_pullin --emit --dynamics pass` at `6fc84cc80` on a clean tree, 2.2 and 2.8 GHz × 4, 5 and 10 dB × 0 and ±R_env, 60 draws a cell, and `--fine-k1` on the eight draws whose seed error in the `run415` rows was past `±1/(4T)` (listed in [the record](async-dsss-receiver-measurements.md)'s copy of the test row). Its rows, and `read_d.py`, the reader that prints every number below, are in `docs/design/async-dsss-receiver-measurements/d-6fc84cc80/`.

- **The hand-over.** `ho_src` 3 on all 720 draws, no refusal. The median `|fine_err|` at 0 Hz/s is 0.10 / 0.06 Hz at the floor (2.2 / 2.8 GHz) and 0.04 / 0.02 Hz at 10 dB, the derivation's 0.10 / 0.09 Hz and 0.03 to 0.05 Hz. At ±11 Hz/s it is 1.10 to 1.27 Hz, the age. The worst of the 720 is 1.68 Hz, against the no-slip edge, 11.9 / 11.4 Hz (§4.10).
- **The check's `snr_db`** reads above the prediction: medians 21.6 / 21.9 dB at the floor and 30.2 / 30.8 dB at 10 dB, against 20.4 / 20.2 and 28.9 / 29.0. So the SNR model is conservative by 1.1 to 1.8 dB. The refine `Dll`'s code error over the total dwell (`ε`) is in no column, so which loss is over-counted is not read.
- **The ambiguity control discriminates at 2.2 GHz only.** The deeper search moved the seeds, and 2 of those 8 draws seed past `±1/(4T)` this run: 2.2 GHz seeds 13 and 5 (+1,031 / −1,037 Hz). There `K = 1` hands over +1,571.06 / −1,571.18 Hz, one ambiguity interval off, and `K = 5` hands over −0.01 / +0.04 Hz. **The 2.8 GHz ambiguity claim is untested**: no 2.8 GHz draw seeded past 1,000 Hz. A row that forces the seed's offset past it is owed.
- **Lock inside 20 s:** every draw of every cell. The worst is 3.49 s at the floor; the medians are 0.70 / 0.76 s at 4 dB, 0.57 to 0.66 s at 5 dB and 0.41 to 0.54 s at 10 dB.
- **The first detection** (`seed_t_s`) at 10 dB is 0.092 / 0.090 s on every draw: two total dwells after arrival (2 × 45.8 / 45.0 ms), the partly filled one and a whole one. At the floor the median is 0.138 / 0.135 s, three total dwells. The search's predicted Pd at the design C/N0 (`pd_predicted`, the `# search` section of `--design`) reads 1.000000 at both carriers, so the design Pd has no margin left in which a depth's gain could show. What the R_env sizing buys is the hand-over's frequency error, through the narrower row (§2.3), not detection.
- **No phase reversal after the declared lock.** The fold crossings after it (`slips_post`) and the net π reversals (`net_rev_post`) are 0 in all 12 cells, over 33,000 s of on-code tracking after the declared lock. The crossings before it (`slips_pre`, 0 to 9 a cell) are printed, never gated. The design reason is the loop SNR: Lindsey's first-order mean time to a slip, `π ρ′ I₀(ρ′)² / (2 B_L)`, at the agreed `ρ_L` of 20 dB, gives about 10²⁰ s at `B_L` 31.1 / 29.6 Hz. `ρ_L` already counts the squaring loss. The further `ρ′ = ρ_L / 4` is the M = 2 loop's phase process, `2φ` (a factor of M² on the phase), not the squaring loss a second time.
- **The error rate** of the aligned, unslipped draws, pooled: 2.0 × 10⁻² / 1.1 × 10⁻² / 3.3 × 10⁻⁵ at 4 / 5 / 10 dB, against BPSK's 1.25 × 10⁻² / 6.0 × 10⁻³ / 3.9 × 10⁻⁶. As an Es/N0 loss that is 0.76 / 0.78 / 1.0 dB, the same at both carriers. It counts every symbol, the code-only opening's included, so the data's own is larger ([§1](#1-the-specification)). The derived part is the replica's 0.39 dB (§3.6); the rest is open.
    - The loss grows with Es/N0, and thermal timing jitter falls with it even in a loop wider than its stated bn. So the remainder points at something deterministic: the timing detector's pattern self-noise, or the replica and interpolation geometry.
    - Not the `Dll` increment's truncation (#3249). The release's final run, `final-9ce208250` (`read_final.py`), has the carried remainder in, and its 10 dB rate reads 3.26 to 3.57 × 10⁻⁵, the same 1.0 dB. The open remainder is doppler#3292.
    - The draws are not the cause: leaving out the ones that do not work, the 10 dB pooled rate is unchanged, and the per-draw median is 3.1 / 3.4 × 10⁻⁵.
- **At 10 dB static "every draw's link works" is red** on 1 to 3 draws a cell, where the error-rate meter is unaligned at the start or unsynced at the end. The receiver shows no carrier crossing and no flag change on those draws, and they carry 3 to 8 errors in 178,000 symbols. The `run415` rows show the same at that cell; `d-6fc84cc80` has 57 (2.2 GHz) and 58 (2.8 GHz) of 60 working at 10 dB static, against 40 and 53 in `run415`. It is the meter, not a symbol-timing slip. A capture of 2.2 GHz seed 43 (`--telemetry --draw 2.2,10,0,43`) re-detects the alignment 113 times from 3.6 to 59.6 s (`err.sym_lag`) and reads a lag of 0 every time, with 6 errors to the end (`err.count`). So the end check's refusal (`dp_ber_sync` placing no marker near the end) is the meter's own, as the validator's comment already records at 20 dB. The end marker the noiseless replay resolves sat 0.26 dB under the noisy threshold, at the right lag. The validator judges an end the sync cannot place on its tail: the start's alignment over the last 1,000 symbols, in 100-symbol blocks, each refused past the midpoint between the contract's rate and a slip's 0.5 (`pi_end_verdict`). Seed 43 works under it; a symbol dropped 500 before the end is refused, with the end sync and without it (the `--check` controls).

**What the receiver does.**

- **The refine period.** After `dp_dll_steps()`, the dumps are summed in groups to `fine.k` sums a period, squared, and appended to the fine buffer. The buffer holds the total dwell and a period, and slides if the refine runs longer, so the estimate is always the latest total dwell's.
- **At the refine's decision.** It counts code periods to the dwell (`adr_refine_decided`), then `dp_ppe_estimate()` runs once, the check is applied, and the result divided by M is handed over against the seed's reference (`DP_ASYNC_DSSS_RX_HO_FINE`, 3). Refused, the seed is refused. No `CarrierAcquisition` and no `RateConverter` to its rate are built.
- **Probes:** `rx.ref_fine.hz`, `.snr_db`, `.n`, once at the decision, whether or not the check passed.
- **Configuration.** The design is derived at create from `cn0_dbhz`, `m`, the code's flips, `refine_segments`, `doppler_uncertainty`, `doppler_rate`, the search's half sample, the refine block, `pfa` and `refine_max_n_blocks`, plus one constant, `DP_ASYNC_DSSS_RX_FINE_P_HO` (0.99, agreed). The caller passes no new argument, and no mutator reaches any of them. It is off where the design refuses (M other than 2).
- **State.** The `PolynomialPhaseEstimator` child is stateless and outside the blob. The buffer and its count go in, after the hand-over ring: `DP_ASYNC_DSSS_RECEIVER_STATE_VERSION` 23. The buffer's size, `fine_cap`, follows from create's C/N0, so a blob from a receiver built at another C/N0 is refused on size.
- **`ho_src`** is refused past 3.
- **Its near-far tolerance is about 23 dB at every lag (at K 5),** below tracking's 60.2 dB on three quarters of the lags: a stronger emitter's partial-period leak can carry the hand-over a whole ambiguity interval onto its own lines. Declared in §8.2, with the measurement and doppler#3263.
- **Pins, each with its sabotage** (`test_async_dsss_receiver_core.c`):
    - `_test_fine_design`: the six total dwells of the cost table, `K` 5, the rate hypotheses, M 4 and an uncovered `e` refused, and a Monte Carlo through `PolynomialPhaseEstimator` itself (400 draws, 3 failed against a designed 8.1 × 10⁻³). Sabotage: a β of 4.55 gives 32 / 35 and fails the Monte Carlo at that total dwell.
    - `_test_fine_hands_over`: Gold-1023, 50 dB-Hz, the carrier 500 Hz off and seeded 1,200 Hz off, past a whole-period sum's 781 Hz: hands over at 499.41 Hz with `ho_src` 3; noise alone refuses the check (9.9 dB) and the seed with it, and without a fine estimate it still tracks the seed. Sabotage: `K` forced to 1 lands one ambiguity interval off, at 2,063.41 Hz.
    - The hand-over's domain test hands the fine estimate over past fs/2 and is refused.
- **Unchanged:** `PolynomialPhaseEstimator`, the search.

### 4.12 The error-rate window

Every harness that scores the receiver's errors scores them in one window,
which opens at the observed lock. The 415.1-B-1 allocation gives a signal
20 s to lock (§7.4.1, `DP_CCSDS_415_LOCK_S`), and the requirement is that a link
at 4 and 5 dB locks inside it (agreed;
`validate_async_dsss_receiver_pullin`'s `check_acq()` holds it per cell).

- **The start** is the latest of the five flags' sustained times
    (`dp_ber_lock_all()`, `doppler/ber/ber_core.h`): symbol, code,
    carrier, demodulator carrier and sync, the five lock flags of the
    receiver's status record, each up only while it tracks. Every harness
    reads them through one reader, `dp_s415_lock_flags()`
    (`native/tests/dp_s415_test.h`), which reads `status()`. A flag is
    sustained at the first of 200 decisions up in a row after which it is up
    for 90% of the rest (`dp_ber_lock_symbol()`).
- **A link whose latest flag has not sustained 20 s after arrival has not
    locked.** It is counted as not locked in 20 s and never scored.
- **The meter aligns once, at that start.** A failure to align is its own
    verdict, `unaligned_lock`, never a score of 0.
- **The settle budget is a check, used only on hand-overs inside the
    carrier loop's no-slip edge**, where the loop's path is predictable:
    `hb_edge_hz()` (`native/validation/carrier_edge.h`), the unit-form
    detector's mean-loop edge at the draw's Es/N0 and the loop's own `bn`
    ("Its bandwidth"). A window that opens before the hand-over plus
    the budget is a flag that declared before its loops settled, printed as
    `early_lock`; the window stays the observed one. Outside the edge the
    budget is not computed.

**Where it is used:**

| harness                                                                    | flags in                | scored                                                                                                                                   | its verdicts                                                                                                                                |
| -------------------------------------------------------------------------- | ----------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| pull-in, every draw (`async_dsss_receiver_pullin.c`)                       | blocks of 4,096 samples | from the start to the draw's end; the 90% test over the whole draw                                                                       | columns `t_lock_s`, `lock20`, `unaligned_lock`, `edge_hz`, `budget_s`, `early_lock`; `works` (`pi_works()`) requires `lock20` and `aligned` |
| error rate, a burst (`async_dsss_receiver_ber.c`)                          | symbols                 | `DP_S415_SCORE_S`, 5 s. The burst runs until all five have been up 200 in a row, then 5 s more, stopping at 20 s with none: at most 25 s | columns `lock_at`, `lock20`, `unaligned_lock`, `early_lock`; a burst that did not lock or align is unsettled                                |
| error rate, the pool rows (same file, `spec_draw()`)                       | symbols, per receiver   | 5 s per held receiver. The draw runs until three receivers have scored, or 20 s with none still filling: at most 25 s                    | `unlocked` (not locked in 20 s), `unaligned`; `--check` asserts every emitter held, locked and aligned                                      |
| the decode floor, 3.069 Mcps (`_test_awgn_esn0_floor`)                     | symbols                 | from the start to the record's end, 5,400 symbols (2 s)                                                                                  | the floor's error rate at 4 to 10 dB                                                                                                        |
| the hand-over under the clock offset (`_test_handover_under_clock_offset`) | symbols                 | one second from the start, which must come inside `DP_CCSDS_415_LOCK_S`                                                                  | `decoded == 4` of the four seeds                                                                                                            |

**The pins**, each red under its sabotage:

- `test_dp_ber.c`'s `test_settle`, on `dp_ber_lock_all()` with three
    flags: the latest of three differing flags decides; the 20 s limit is
    inclusive (a start at the limit is locked, one sample past is not); a
    flag that never sustains is not locked, whatever the others do.
- The pull-in `--check`'s `check_cell()`: a working draw with `lock20`
    cleared, or with `aligned` cleared, must not work, so dropping either term
    from `pi_works()` fails its own line.
- The pull-in validator's controls, receivers broken by construction:
    `--no-emitter` (the emitter 400 dB under the noise) asserts that no flag
    sustains; `--expect-broken` with the carrier loop opened (`--bn-carrier 0`), and `--carrier-null`, assert that no draw works.

### 4.13 The code-only reference: the polarity from the window

A carrier lock is known only up to a half turn: the loop can settle on the
upright constellation or on its negative. The 415 frame opens with a
code-only window, bits of data 0 with no payload behind them, so the
receiver has a known bit pattern to read its own lock against.

**The rule.** `configure_reference(window_len)` keeps the most recent
`min(window_len, 126)` raw outputs in a ring. A window is declared when the
ring is full, its transition count is below the threshold from
`dp_det_transition_threshold` at Pe 0.019 and target 5e-4, and the summed
real parts carry at least half their total magnitude
(`DP_ASYNC_DSSS_RX_REF_SIGN_FRAC`). Its polarity is the sign of that sum, and
every output from the declaring sample on is multiplied by it.

**The convention.** The library maps bit `b` to `1 - 2b` (`dp_bin_to_nrz`,
`mpsk_core.h`): bit 0 is +1, bit 1 is -1. The code-only window is bit 0, so
an upright lock reads it positive, and a window that sums negative is an
inverted lock. The payload harness scores under the same map.

**The window contract.** Every window of 43 or more is taken; 1 is always
refused; a window is refused when no transition count meets the target at
its span. Windows below 43 are whatever the threshold returns and carry no
promise. The 415 frame passes `DP_CCSDS_415_CODE_ONLY_SYM` (275).

**Before the first window.** `polarity_known` is 0 and `polarity` is +1.
Outputs are not flipped; the ones already emitted are not revised when a
window later appears. A window that is too short for its threshold, or one
whose sum is below the sign fraction, declares nothing, and the receiver
keeps the previous answer.

**Between windows.** Each later window that passes the same test replaces
the polarity. A window that disagrees with the earlier one changes the sign
mid-stream: `polarity_known` stays 1 and `polarity` changes. A run of
identical decisions can pass the transition test; the payload is then
mis-read as a window. That is the case the all-ones pin exercises, and it is
a stated bound, not a guarantee.

**Where the first declaration lands (measured).** In the rpm consumer's
415 capture at 2.2 GHz, the first passing push is the ring of outputs
3779 to 3904: 126 raw decisions, 37 of them the tail of period 0's data and
89 the code-only gap of period 1, with 16 transitions (under 17) and a sum
fraction of 0.69. The ring holds the raw outputs one to one, so the output
index is the decision index with no delay, and 37 is the count: an earlier
estimate of 41 used a step-start index that is up to four symbols early.
The declaring step starts at output 3901 and includes 3904. The edge falls 85 symbols
into the gap (stimulus 4648 to 4651, 190 symbols before the payload); at
2.8 GHz it is 86 into the gap. The rule re-declares on later pushes that
still pass, and the first one fixes the edge. The declaration lands as soon
as the ring's transitions fall under the threshold, so it can come before
the ring is all gap; 126 symbols into the gap is the latest it can land.

The tail is not transition-free: its 37 symbols carry 16 transitions. The
1.7e-18 pass rate in the derivation above is for a ring of random data. A
ring that holds part of a code-only gap is not random, because the gap adds
no transitions, so it passes once its data part has fewer than 17. That is
the intent: the gap is what the detector finds. The consumer checks that the
declaration lies in a code-only gap of the stimulus, and fails if it lies in
a frame.

**What the reference does not do.** It does not gate on lock flags, and it
does not read the carrier loop. A low lock flag does not discard a resolved
polarity: a silent stretch that drops the symbol lock leaves `polarity` and
`polarity_known` as they were (`_test_reference_a_low_lock_keeps_the_polarity`).

### 4.14 What the receiver shows of itself

`set_telemetry()` publishes every stage: the search's decision, the refine's
sums, the carrier loop, the code loop, the symbol timing, the locks and
the release clock. The header lists each probe with its unit and its rate.

**They share one axis, the code epoch**
([#4079](https://github.com/doppler-dsp/doppler/issues/4079)). The stages
report at their own rates, once a dwell, a sum, a code period or a symbol, so
time alone does not say which records belong together. The code period is the
receiver's own unit of work: the despreader sums over one, the loops update
once in one. `.epoch.n` numbers them from the attach and `.epoch.t` says where
each closed.

- **While it searches** there is no code to count, so the count runs on the
    nominal period.
- **While it refines or tracks** an epoch closes where the running despreader's
    code NCO wraps (`dp_dll_get_code_wraps()`), so the number follows the emitter's code, its Doppler
    included.
- **The pair comes last in its group.** Every record of the code loop, the
    carrier loop, the refine's sums and the loop control since the last pair is
    that epoch's. Symbols are asynchronous to the code, so they are placed by
    their time, `.sym.t`.

**It costs a receiver that is not watched nothing it would notice**: the count
and the time are worked out only with a probe attached, are not in the blob, and
change no symbol.

`scripts/plot_capture.py --epoch` draws any capture on that axis. The record's
[§12.35](async-dsss-receiver-measurements.md#1235-what-was-measured-2026-12-24-a-signals-life-on-the-code-epoch)
is one signal's life drawn so, every probe on a figure or listed as not drawn.
The report's section 2.12 holds the closes to the emitter's truth.

### 4.15 The certification of the two links

*Designed, and not built yet: [what the code does today](#designed-and-not-built-yet).*

Every cell runs at 11 and 12 MSa/s and at 2.2 and 2.8 GHz, on the shipped stimulus of
[§1.4](#14-the-stimulus-one-period), with passes from the pass model of [§1.8](#18-the-dynamics-the-receiver-is-specified-for). It is
`validate_async_dsss_receiver_pullin`'s, and its short run is CI's.

| what runs                                                                                                                                           | asserted                                                                                                                                                                        | its failing case                                                                      |
| --------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| not pre-compensated: arrivals at rise, at random and 1 to 6 s before the peak, 60 s each, 4 and 10 dB                                               | every one locks inside 20 s and is held, with the good 4 dB starts let go counted beside the lock times; no slip after lock; the error rate is within 1 dB of the bound at 4 dB | second order at the same bandwidth, near the peak                                     |
| the error rate at 4, 5, 6 and 7 dB, both links, 4,000 errors a point                                                                                | within 1 dB of the bound at 99% confidence, as the two-loop receiver                                                                                                            | the run's own control, which misses the 1 dB                                          |
| the same bursts through the two-loop receiver, 11 and 29.4 Hz/s, 4 and 10 dB                                                                        | errors no more than 1.06 times that receiver's (99% on 4,000 each, 0.09 dB); no slip; the median lock no more than 0.1 s later                                                  | the demodulator's carrier loop turned on again, for the loss                          |
| the rate search left out: design points 0 to 6 dB over the floor, up to each link's own rate; 400 Hz/s at 4 dB stays without one                    | every start pulls in, and the sum of [§4.9](#49-the-carrier-loops-order) is at most 1                                                                                           | the shorter dwell choosing alone, at 5.5 dB over and 2.2 GHz, and 5.75 dB and 2.8 GHz |
| a whole signal at 4 dB and 2 and 3 dB under, with data and code only                                                                                | the count of false starts, and no symbol lost to one at 4 dB                                                                                                                    | a coast with no trial, which waits for the flag                                       |
| a wrong carrier: jumps of 25 and 100 Hz, half the symbol rate                                                                                       | `locked` falls within the bound of [§4.10](#410-the-tracking-stage), and the carrier is found again                                                                             | the coast started by the symbol flag alone                                            |
| a hand-over started half the symbol rate off, code and symbol flags up                                                                              | let go inside the first-lock clock, and locked on the true carrier after                                                                                                        | the clock that the symbol flag alone stops                                            |
| a hand-over whose rate is 0, 50, 100, 150, 200 and 300 Hz/s wrong, both signs                                                                       | every start pulls in up to 100                                                                                                                                                  | 300, which must lose some                                                             |
| fades of 0.1, 0.2, 0.3, 0.5 and 1 s, of 6, 8, 10 and 12 dB and total, near the largest rate and the largest change of rate, both links, release off | held at up to 0.5 s; the 1 s rows are printed                                                                                                                                   | the aid frozen in the coast, 12 dB and 0.5 s; third order left running                |
| a fade in which the symbol flag comes back once                                                                                                     | held, and the second coast is on the first one's line                                                                                                                           | the second coast begun from what the loop then holds                                  |
| code only for 1, 10 and 60 s, after data and from the arrival                                                                                       | no release, no new search, and the carrier held at the end                                                                                                                      | the symbol flag alone starting the clock, on a run whose flag is dropped              |
| the carrier thrown off with the code held                                                                                                           | the code never let go; the carrier refined in place and symbols good again                                                                                                      | the refine in place turned off                                                        |
| a second emitter's code crosses a live one slowly                                                                                                   | the receiver keeps its own emitter, code and carrier                                                                                                                            | the code loop held on one flag                                                        |
| the signal leaves; another arrives 0, 0.3 and 1 s later, 20 Hz and kilohertz away                                                                   | let go once, and locked on the new one                                                                                                                                          | `fade_hold_s` of 0, which never reaches it                                            |

- **Every cell starts from the refine's own estimate**, its frequency and its
    rate, never the true ones. A third-order loop given no rate does not pull in
    on an overhead pass at all ([carrier-nda.md §4](carrier-nda.md#4-where-the-averaged-rate-starts)), so
    a cell started from the truth would prove nothing about the receiver. The row
    of wrong rates is the exception: it adds its error to the refine's.
- **The lock may come later than the two-loop receiver's.** The loop ahead of the despreader settles in
    `5.58/bn` updates and not `2.59/bn`, 0.1 s longer at either carrier. That is the
    difference allowed, and the measured one is printed.
- **Every fade is counted by when its coast began.** The loop's own
    certification runs on noise for 86 ms before it coasts. A fade whose coast began later
    than that, or never, is counted in rows of its own, with its losses. They are not
    averaged into the others, so a flag that falls late shows.
- **Lost locks are counted beside the fades.** The loop's own sweep has one
    lock lost in 1,000 where the order is second, no coast is made and the
    delay is 2.25 updates (2.2 GHz, 29.4 Hz/s). It is in the table as it is.
- **Every signal goes through `dp_doppler_channel`**, so that the code moves with the carrier. A
    carrier offset alone sends the rate aid the wrong way, and the code is
    lost to the test signal.
- **A row of `n` runs with no loss allows `3/n`** (95%). Each cell has at least 60
    runs, 5%, and the row's total over cells is printed beside it.
- **Not covered:** two signals at once, an oscillator's error, Es/N0 below 4 dB, and a pool
    on a link without pre-compensation ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)).

______________________________________________________________________

## 5. The pool: N receivers, one search

`AsyncDsssPool` (`native/inc/doppler/async_dsss_pool/async_dsss_pool_core.h`)
holds the signals of §1.1 on one code.

**The pool's sizing point** is 5 Mcps:

| quantity                 | value                                                                      |
| ------------------------ | -------------------------------------------------------------------------- |
| nominal frequency        | 2.5 GHz, uncertainty ±50 kHz                                               |
| frequency rate of change | < 500 Hz/s                                                                 |
| waveform                 | continuous DSSS BPSK, asynchronous rectangular data                        |
| code                     | CCSDS command-link Gold code, 1,023 chips, at 5 Mcps                       |
| capture                  | complex samples at 11 MSa/s                                                |
| data rate                | 3 kbps (3,000 sym/s), on no fixed relation to the chip clock               |
| data-free block          | periodic and long, common to every signal: 500 all-zero symbols by default |
| signals                  | up to 10 on the one code at once                                           |
| sensitivity              | Es/N0 ≥ 5 dB                                                               |
| deliverable              | one C receiver and one pool in `libdoppler.{a,so}`, the same via Python    |

In numbers: one code epoch $T_E$ is 1,023 chips at 5 Mcps, 204.6 µs, so
$1/T_E$ is 4,887.6 Hz, one search tile's width, and ±50 kHz is 21 tiles.
A symbol spans 1.63 epochs. Es/N0 ≥ 5 dB at 3,000 sym/s is C/N0 ≥ 39.8
dB-Hz. The default data-free block is 167 ms, 814 whole epochs. **500 Hz/s**
is set against the LEO nadir-pass figure `f_dot_max = (f_c/c)·(v²/h)`,
about 579 Hz/s at 2.5 GHz and 800 km; the engine's coherent depth is sized
from the bound (§2.1).

- **No shared front end.** The pool hands every code period of the
    caller's capture, as it arrives, to the search and to each receiver.
    The search resamples it to $N$ samples a code period inside its own
    receiver (§1.2); each tracking receiver wipes the carrier and
    correlates over the capture's own samples, so N trackers do that work
    N times.
- **One search, owned by the controller.** Code phase across the whole
    carrier range, ±50 kHz, with the slow-time Doppler search of §2.3, on
    the one acquisition kernel. It runs **only while at least one receiver
    is idle**: with every receiver holding a signal there is nobody to hand
    a detection to, so it stops, and it starts again on the next sample a
    receiver is free. Each total dwell's peak list goes through the pick of §7.2
    once, and the controller seeds the survivors into the idle receivers
    in rank order (§8).
- **N receivers, each refining and tracking.** A pooled receiver has no
    search of its own (§6). One receiver holds one signal, so N bounds how
    many are held: 3 for the proof of concept, up to 10.
- **The controller steps once a group of M code periods**
    (`DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN`, 16), on a grid counted from create
    or reset, so how the stream is cut into pushes changes nothing. In each
    group the search runs first, one call a period, while any receiver is
    idle at the group's start; then every receiver takes the group's M
    periods, one call a period, across the workers when two or more hold a
    signal, each worker writing its own receiver's ghost history after
    each period; then the controller reads the statuses once. The workers
    are joined once a group, not once a period: a join costs about as much
    as a receiver's period on WSL2. What moves for a caller: a pushed
    sample reaches the receivers when its group is whole, and the lost,
    duplicate and ghost releases and the seeds land up to M − 1 periods
    later than once a period would. The ghost rule still reads one ring
    row a period, written by the workers, and decides at the group's end:
    on identical streams a real ghost is released on the same draws'
    counts at M = 1 and 16 (25 of 30), a median 3 to 8 ms later, and a
    weak true emitter (44 to 52 dB-Hz, 90 draws) is kept in both. The search carries its exclusions and
    its picks by the sample each names, and a signal picked again in a
    later total dwell of one group replaces its earlier pick. The search runs on
    the pool's thread count, at most one worker a Doppler tile, so a
    one-tile search is serial
    ([#3055](https://github.com/doppler-dsp/doppler/issues/3055)). It fans the
    stages that run once a coherent dwell, and only when a coherent dwell is
    more than one epoch; the stages that run once an epoch run inline, where a wake-up
    hands out one lag inverse a tile. On bare metal that takes a full-span
    total dwell to 0.52-0.68 of the serial time at 2 workers to all cores, on
    WSL2 to 0.47-0.66, and every one-epoch row ties serial on both. A
    standalone `acq` keeps its per-epoch fan, which pays on bare metal
    (async-dsss-receiver-measurements.md §9.8). The result does not depend
    on the thread count or on how a caller blocks its pushes.
- **Each receiver makes its code phase and carrier estimate available**,
    through `status()` (§11.3).

```mermaid
flowchart LR
    IN["capture at sample_rate<br/>cut into code periods"]
    subgraph POOL["AsyncDsssPool"]
        IN --> S["the search<br/>(resamples for itself; runs while any receiver is idle)"]
        IN --> R1["receiver 1<br/>idle or holding"]
        IN --> R2["receiver 2"]
        IN --> RN["receiver N"]
        S -->|"each total dwell's peak list"| C["controller<br/>(the bookkeeper)"]
        R1 -->|"status: state, code phase, carrier"| C
        R2 --> C
        RN --> C
        C -->|"seed rank k's peak"| R1
        C --> R2
        C --> RN
    end
    C --> OUT["reports"]
```

**Why the controller owns the search.** Every searching receiver would
build the same surface: the same samples, the same code, the same grid,
total dwells on the same coherent-dwell grid (the ranks depend on it). N idle receivers
searching each for itself cost N searches, and the pinned bench measured
3.4 to 4.0 searches for four (§9). One search costs one, whatever N is.
One search is not enough on its own: a search that **never stops** costs
more than real time (§9). This one stops whenever no receiver can take a
hit.

## 6. A receiver in the pool

A pooled `AsyncDsssReceiver` has three states: **idle**, refining and
tracking (§4). Idle is state value 3 (`DP_ASYNC_DSSS_RX_IDLE`,
§11.1). A seed from the controller (`seed()`, §2.2's three fields) starts the
refine at the seed's sample; a release returns the receiver to idle, and
the controller's search picks the next signal for it. At the manifest's
default, `reacquire` false (`objects/async_dsss_pool.toml`), the release is
§10's both-flags rule: the receiver enters lost and the controller frees it
(`released_lost`).
A standalone `AsyncDsssReceiver` keeps its own search, unchanged.

- **The search covers the whole carrier range**, in coherent dwells of D epochs back
    to back, with D at most half the data-free block. At least one coherent dwell
    then lands wholly inside every data-free block with no frame timing at
    all, and a coherent dwell partly in data gives only a weaker, smeared peak. A
    coherent dwell of D epochs resolves the carrier to $1/(D T_E)$ across
    the whole range: the only fine frequency search, and nothing commands
    it. At the 5 Mcps point the 500 Hz/s rate allows D = 154, run at the
    7-smooth 150 (§9).
- **Tracking ends on §10's rule:** both flags down for `fade_hold_s` at
    the manifest's default, symbol lock alone with `reacquire`.
    A signal changes only after a data-free block, so a loss there is
    normally its signal leaving, and symbol lock lets go of a signal gone
    for good well inside one data-free block. Inside a frame it is less
    forgiving: a fade it does not ride out costs a re-search, and at the
    5 dB floor a 20 ms one nearly always does.

Symbol lock through a fade, of the draws that held lock before it, at the
3.069 Mcps point (record §6.1):

<!-- async-dsss-pool:design-fade:start -->

| Es/N0 | draws not settled, excluded | rides out 5 ms       | rides out 10 ms      | rides out 20 ms      | lets go after a loss, the slowest |
| ----- | --------------------------- | -------------------- | -------------------- | -------------------- | --------------------------------- |
| 10 dB | 0 of 20                     | 19 of 20 (0.76–0.99) | 18 of 20 (0.70–0.97) | 15 of 20 (0.53–0.89) | 34.6 ms                           |
| 5 dB  | 0 of 20                     | 17 of 20 (0.64–0.95) | 16 of 20 (0.58–0.92) | 2 of 20 (0.03–0.30)  | 42.4 ms                           |

<!-- async-dsss-pool:design-fade:end -->

**Arrival to tracking.** A new signal is found by the next total dwell that
decides it, without waiting for a receiver to be freed if one is idle.
Measured at the 3.069 Mcps point with each receiver searching ±1/T_E for
itself, a signal arriving at any time, code phase and carrier in range
(record §6.3):

<!-- async-dsss-pool:design-arrival:start -->

| Es/N0 | tracking (the state), median | symbol lock, median of those that lock | locked 2 s after arrival |
| ----- | ---------------------------- | -------------------------------------- | ------------------------ |
| 10 dB | 45 ms (slowest 47)           | 77 ms (slowest 219)                    | 20 of 20 (0.84–1.00)     |
| 5 dB  | 86 ms (slowest 101)          | 289 ms (slowest 1640)                  | 20 of 20 (0.84–1.00)     |

<!-- async-dsss-pool:design-arrival:end -->

At 10 dB the median arrival locks inside one data-free block, though not
every draw does. At the 5 dB floor the search is not what is slow: the state
reads tracking on every draw, and it is symbol lock that lags, on some draws
for more than a second. What decides it is the carrier the refine stage
hands the carrier loop, by how far it lands from the truth (record §6.3):

<!-- async-dsss-pool:design-seed:start -->

| refine seed error | locked, 10 dB                      | locked, 5 dB                        |
| ----------------- | ---------------------------------- | ----------------------------------- |
| 0–100 Hz          | 16 of 16 (0.81–1.00), median 74 ms | 10 of 10 (0.72–1.00), median 157 ms |
| 100–200 Hz        | 4 of 4 (0.51–1.00), median 165 ms  | 8 of 8 (0.68–1.00), median 482 ms   |
| 200–300 Hz        | —                                  | 2 of 2 (0.34–1.00), median 1424 ms  |
| ≥ 300 Hz          | —                                  | —                                   |

<!-- async-dsss-pool:design-seed:end -->

Lock is slower as the seed error grows, and the receiver still locked
draws in the 200–300 Hz row. These runs are at the 3.069 Mcps point, on the
carrier loop of that run (record §6.3); §4.10 and §4.11 state the loop and
the hand-over at the 415.1-B-1 point. Since tracking is symbol lock, a
receiver at the floor that misses it lets go and is searched for again, so
the refine's residual is a design input (doppler#2409).

## 7. The peak list, and the pick

### 7.1 The peak list

`Correlator.set_max_peaks`, on either search, lists every
peak above the total dwell's gate, strongest first, with an exclusion zone of one
Doppler bin by one chip around each and the two-epoch rule for a peak at an
already-listed code phase. The receiver's searcher widens the zone to every
Doppler bin of every roll (`Correlator.set_peak_zone`), half a chip
(`DP_CORRELATOR_SAME_PHASE_CHIPS / 2`) either side across the lags, so one
emitter is about one listed peak and cannot take the list's slots from
another ([#3067](https://github.com/doppler-dsp/doppler/issues/3067)). Half,
not the whole of §7.2's rule-1 width: the zone is a lag at the middle of the
total dwell, and with a carrier set the rule's key is a code phase carried to
the total dwell's end at the hit's own Doppler, off the lag grid, so a zone as wide
as the key would mask pairs the key keeps. Inside it, the zone removes only what
the pick drops anyway (doppler#3060); two emitters crossing one lag are picked at most a total dwell apart. An
emitter off the grid by half a lag lists its shoulder once a total dwell; the twin
rule, which keeps the mainlobe's width, holds that shoulder a total dwell, and rule
1 drops it either way. `dp_det_peak_list`
(`native/inc/doppler/correlator/correlator_private.h`) is the one primitive under
both detectors, and §7.2's pick reads it. Its design is §7.1 at
[`4a4c437d0`](https://github.com/doppler-dsp/doppler/blob/4a4c437d0/docs/design/async-dsss-receiver.md)
until it moves to [`acq-surface.md`](acq-surface.md)
([#2500](https://github.com/doppler-dsp/doppler/issues/2500)).

### 7.2 The pick

One function turns a total dwell's list into the signals it may seed, in order;
a standalone receiver applies it to its own search's list, and the pool's
controller to the one search's. The engine is asked for 16 peaks a total dwell.

1. **Duplicates.** A peak within a chip of a stronger one, circularly, is
    the same signal (a neighbouring cell, or its copy in a neighbouring
    tile): it does not take a second place.
1. **Sidelobes.** A strong signal's own Doppler-offset sidelobes are not a
    second signal. One emitter's list also holds its code's ambiguity at
    the offset between the emitter and each tile it is not in, up to
    $-16.95$ dB below it for the Gold-1023 search, hundreds of chips from
    its phase, total dwell after total dwell (`acq-surface.md` §8, doppler#2526). A
    peak counts as a second signal only if its statistic exceeds what the
    stronger signals' sidelobes can read **at its own cell** by more than
    the detector's own gate. Each stronger signal contributes its
    statistic on its own lag (`test_stat_peak`: a straddle between two lag
    columns put back, since its sidelobes keep their level) times the
    code's ambiguity from it to that cell (`dp_correlator_sidelobe_ratio()`,
    computed the way the surface is made, over what the hits leave
    unknown). That is the worst sidelobe level only at the worst cells;
    bounded by it everywhere, a signal at the design floor would never be
    taken beside any stronger one its sidelobes could reach. The
    contributions combine so: the strongest one;
    on a deep coherent dwell, the sum over the stronger signals on the peak's own
    Doppler bin (modulo the epoch rate) and its neighbours when that is
    larger, because two signals on one Doppler bin can stack their sidelobes on
    one cell (doppler#2554, doppler#2556). A deep coherent dwell keeps the worst
    sidelobe level (`dp_correlator_dsl_db()`, read at create) as a floor under
    each ratio: with data inside the coherent dwell a strong signal's own data
    splatter adds to a cell beyond its ambiguity, and is not modelled yet
    (doppler#2730). Noise riding on a sidelobe lifts it by no more than
    the noise's own magnitude, so a sidelobe passes only when that noise
    alone would have cleared the gate: the false-alarm rate the search
    already runs at. **One epoch deep, the model is one clean code
    period**, and a data transition falls inside the stronger signal's
    epoch in 55% of epochs at 1.8 epochs a symbol.
    Then its sidelobes read far above the model at some cells: 20.4 dB at
    one, measured (`native/validation/acq_emitter_floor.c`; a clean
    emitter's cells all sit under it, by 0.61 dB at least). Only the gate
    stands between such a cell and a false second signal. Over the
    operating range the gate holds the pick to a small rate: the sidelobe
    bound is per cell and the search takes the maximum over cells, so it
    can take a sidelobe with the stronger emitter alone: 3 of 1,783
    one-period searches, 0.17% (Wilson 95% 0.06% to 0.49%,
    `near-far-alone-9de3b8120`), which `validate_async_dsss_near_far`
    holds under 0.49%. The effective cell count behind it is
    doppler#3293's. Past the range the pick is not bounded
    (doppler#2734).
1. **Exclusions.** A peak within a chip of a code phase another receiver
    holds, refining or tracking, at any Doppler, is that receiver's signal.
    Keying on carrier as well seeded duplicate receivers (record §12.14).
    It still counts in rule 2's bound.

The survivors seed the idle receivers, the strongest first, so k signals
arriving together are held by k receivers after one total dwell; a standalone
receiver takes the first. The rule lives once, in the receiver's core, and
the controller calls it (`async_dsss_receiver_core.h`).

That sets the **near-far limit**: a second signal is taken while a stronger
one is on the air only if it clears what the stronger one's sidelobes reach
at its cell by the gate. The operating range is the 3.069 Mcps point's floor
(Es/N0 5 dB) to 20 dB above it, so the case that bounds it is the weaker signal at the
floor, where its statistic is closest to the gate. Measured at the 3.069
Mcps point with the weaker signal there and the stronger one above it,
both carrying data, at random code phases and carriers
(`native/validation/async_dsss_near_far.c`): the share of streams whose
rank-1 search takes the second signal. A stream whose two signals landed
within 50 chips of each other is dropped as invalid (it tests the zone,
not rule 2), so a row's count is of the valid streams. At +0 dB "taken"
includes a swap, the rank-1 search taking the nominally stronger signal
because the weaker read stronger (14 of 32 at $D = 1$, 9 of 15 at
$D = 90$); from +4 dB there are none, and the validator gates that.

<!-- async-dsss-pool:design-near-far:start -->

| stronger, above the weaker | $D = 1$, weaker taken | $D = 90$, weaker taken |
| -------------------------- | --------------------- | ---------------------- |
| +0 dB                      | 32 of 32 (0.89–1.00)  | 15 of 15 (0.80–1.00)   |
| +4 dB                      | 39 of 39 (0.91–1.00)  | 20 of 20 (0.84–1.00)   |
| +8 dB                      | 37 of 37 (0.91–1.00)  | 18 of 18 (0.82–1.00)   |
| +10 dB                     | 37 of 37 (0.91–1.00)  | 19 of 19 (0.83–1.00)   |
| +12 dB                     | 34 of 35 (0.85–0.99)  | 17 of 17 (0.82–1.00)   |
| +14 dB                     | 36 of 40 (0.77–0.96)  | 12 of 20 (0.39–0.78)   |
| +16 dB                     | 28 of 36 (0.62–0.88)  | 8 of 18 (0.25–0.66)    |
| +18 dB                     | 13 of 32 (0.26–0.58)  | 0 of 17 (0.00–0.18)    |
| +20 dB                     | 7 of 34 (0.10–0.37)   | 0 of 17 (0.00–0.18)    |

Sidelobes taken, with or without the weaker emitter, over every row: 0. Run `validate_async_dsss_near_far --emit` at `b15233152`, 2026-11-01 20:05 UTC, 1343.6 s. b15233152 is a pre-squash commit of #2731, not an ancestor of the merged head; its rule-2 code (adr_pick, adr_sidelobe_bound, the sidelobe ratio, which the tree names dp_correlator_sidelobe_ratio, acq_sidelobe_row, acq_peak_on_lag) is byte-identical to the squashed commit's, so the data stands (doppler#2735).

<!-- async-dsss-pool:design-near-far:end -->

A signal below the limit is found once the stronger one leaves. Removing
the stronger one's replica before the search (cancellation) is what would
move the limit, and is not built (doppler#2531).

## 8. The controller

The bookkeeper of §5. It owns the search and runs once a group of M code
periods (§5). It:

- **reads each receiver's `status()`** (state, chip phase, carrier, code and
    symbol lock) and keeps the table of who holds what, never the
    demodulator's timing flag, which outlives the signal (record §6.2);
- **seeds the idle receivers** from the total dwell's pick (§7.2), the strongest
    survivor into the lowest-numbered idle receiver;
- **resolves duplicates**: two receivers holding the same code phase (within
    a chip, the exclusions' key) hold the same signal; the one that keeps it
    is the one tracking over the one refining, then the first to lock, then
    the higher C/N0 its seed was estimated at (`status().cn0_dbhz_est`, the
    search's estimate at the seed; a receiver keeps no running one), then the
    lower index, and the other goes idle;
- **releases ghosts** (below);
- **runs the receivers in parallel** between its steps, one per worker,
    with a serial path when there is one CPU; the results do not depend on
    the thread count;
- **reports**.

Telemetry is single-producer, so each receiver attaches its own context,
and one context must not be shared across the workers. The controller
refuses a context shared across its receivers
(`dp_async_dsss_pool_set_telemetry()`).

**Ghosts.** The code-phase key does not catch every duplicate. A receiver
seeded on a strong emitter's Doppler-offset sidelobe holds a phase hundreds
of chips from the emitter's and despreads the emitter's own data, so it
tracks a copy no exclusion names. The controller releases such a ghost on
two of its traits together, each over the same trailing 0.2 s (doppler#2529):

- **its carrier moves in lockstep with a stronger holder's** (stronger as
    each was estimated at its seed, `status().cn0_dbhz_est`), a whole nonzero
    number of ambiguity intervals, $1/(2T_E)$, away: the sidelobe sits on its parent's
    carrier a tile off, and the carrier loop, updating once a code period
    from a squaring combine, reads that modulo half the epoch rate;
- **its Dll rarely holds code lock**, since a sidelobe is not the code's
    triangle.

Neither alone will do. A distinct emitter can co-move with another an
ambiguity interval away, but it usually holds code lock; a true track near the floor loses
code lock, but its carrier is its own. Measured at the 3.069 Mcps point on
the reviewer's populations, the pair caught all 416 Doppler-offset ghosts in
a median 0.20 s and released 23 of 2050 true emitters, all 20 dB below a
60 dB-Hz partner they co-move with (doppler#2550). A ghost on its parent's
own carrier (k = 0) is left alone: allowing it releases most true emitters
that share a stronger one's Doppler (doppler#2551). The constants are
`DP_ASYNC_DSSS_POOL_GHOST_*` in `async_dsss_pool_core.h`, and the measurements
behind them are on doppler#2529.

### 8.1 The holder owns the clock; events are SigMF annotations

Whatever feeds the samples owns the clock: one `dp_sample_clock_t` per
stream (`native/inc/doppler/timing/timing_core.h`) stamps a record as
`dp_sample_clock_stamp_at(n)`. A run's events are SigMF annotations,
appended live and finalized at close (`dp_event_log`,
`native/inc/doppler/dp_event_log/dp_event_log_core.h`), while telemetry stays
a flat record file the sidecar points at, each in the format that suits its
rate. The clock rule the receiver obeys is §11.3.

### 8.2 The near-far limit, declared

Two emitters on one code, one stronger than the other, are told apart at
two places, and each has its own tolerance. The exact figures come first.
They are printed from the code by `_test_near_far_levels`
(`test_async_dsss_receiver_core.c`).
The dense-pass scene that tests the cross lines is designed in
[`pool-constellation-scene.md`](pool-constellation-scene.md).

| where                                  | what the weaker one meets                                                          | tolerance                                                                      | on which lags                                                             |
| -------------------------------------- | ---------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ | ------------------------------------------------------------------------- |
| tracking, a full code period           | the stronger one's autocorrelation at their offset: +63, −65 or −1 of 1023         | 24.2, 23.9, 60.2 dB                                                            | +63 and −65 on 136 lags each (a quarter of the 1022), −1 on the other 750 |
| the fine hand-over, a K-th of a period | the stronger one's partial-period correlation, about K / N of its power on any lag | 10 log10(N / K): 22.9 dB at K 5 (derived 23.1), 19.9 dB at K 10 (derived 20.1) | every lag                                                                 |
| the fine hand-over, carriers apart     | the cross term of the two emitters' squared sum, at (f_s + f_w + k / T) / 2        | 10 log10(N / (4K)): 17.1 dB at K 5, 14.1 dB at K 10                            | every lag                                                                 |

**In practice, 20 dB on one carrier; on different carriers, the cross
lines' bound.** An emitter within 20 dB of the strongest one in the fine
estimator's range (Rs plus the search's row), on the stronger one's
carrier, is handed over, held and decoded. On different carriers the
limit is the cross lines' (below), `10 log10(N / (4K))`: 17.1 dB at K 5
and 14.1 dB at K 10 (doppler#3295). At the certified point (K 5) the leak
is 22.9 dB, so 20 dB leaves about 3 dB in hand for estimate bias and
uncertainty. At K 10, which the fine hand-over's seed bound,
`min(2 × doppler_uncertainty, symbol_rate + row)`, picks at a 5 Mcps,
±60 kHz configuration, the leak is itself 19.9 dB, with nothing in hand.
That figure is computed from the code and not measured in a receiver. For
any other code length N and sum count K, the exact figure is
10 log10(N / K).

**What 20 dB looks like, measured.** B at 50 dB-Hz under a 70 dB-Hz A on
A's carrier:

- **Held on B, not A.** Its carrier cannot say which: B sits within 5 Hz
    of A by construction. Its code phase can. On both of its draws the
    receiver ends 0.14 to 0.19 chip from B's code phase, 111 chips from
    A's, with code lock up 99.6 and 99.7% of the time over 4 s
    (`run-ho-74185cf38`, `handover.csv`'s `end_b_chips`, `end_a_chips` and
    `code_frac`).
- **Seldom released by the ghost rule.** 1 of 40 draws (the pool's
    [validation report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_pool/results.md),
    section 2.2).
- **Decoded.** B's error rate is 1 × 10⁻⁴ (median) on a −1 lag, and 7 × 10⁻⁴
    to 3 × 10⁻³ on the +63 and −65 lags (`run-cen-0373a01d5`, `read_cen.py`).

**Past it, the fine hand-over is where the limit bites.** The estimator
squares K partial-period sums. A stronger emitter's partial-period leak is
periodic in the code period, so it puts lines at that emitter's carrier
plus whole ambiguity intervals, 1 / (2 T_period). More than about 23 dB stronger
(at K 5), one of those lines beats the weaker emitter's own, and the
hand-over lands on it. Tracking tolerates 60.2 dB on three quarters of the
lags; the hand-over tolerates about 23 dB on all of them.

- **Measured:** B seeded at its own truth under a 70 dB-Hz A, seeds 4 and
    5, both carriers. With the fine hand-over, 6 of 17 scored draws are
    handed over a whole ambiguity interval or more off B (−2 at 42 and 44 dB-Hz,
    +1 at 44 and 46). The ghost rule then releases 3 of them, correctly: by
    then they track a Doppler ambiguity of A, not B. Without the fine hand-over, at
    `b1b1090d5`, none and none: every draw is handed over within 230 Hz and
    held (`run-ho-74185cf38`, `read_ho.py`).
- **Why no guard closes it.** A refusal keyed on "a whole ambiguity
    interval off the seed" cannot be used: a correct search seed is itself off
    by up to 0.8 of an ambiguity interval (the `d-6fc84cc80` run's 720 draws reach 1,260 Hz
    against the 1,571 Hz spacing, on the data-smeared peak). Full-period sums
    cannot resolve k at all, because the ambiguity interval is
    exactly their ambiguity.

**Cross lines.** The estimator squares the sum of the two emitters'
partial sums, w + s (w the weaker emitter's, s the stronger one's leak),
and the square is w² + 2ws + s². Beside the stronger emitter's own lines
(s²), the cross term carries both carriers. The leak repeats every code
period T, so the cross term's lines sit at f_s + f_w + k / T for whole k,
and the estimator, which halves, reads them at (f_s + f_w + k / T) / 2:
the midpoint of the two carriers plus whole steps of 1 / (2T), with no
whole-interval relation to either carrier. The squared sums are sampled
at K / T, so a cross line is in the estimator's band when
|f_s + f_w + k / T − 2f̂| < K / (2T), f̂ the seed, and the band holds K
of them. Against the wanted line w², the cross term's power is 4ρK / N, ρ
the stronger emitter's lead as a power ratio: the leak's K / N, times the
4 of the cross term's factor 2. If it falls in one line, that line beats
the wanted one from ρ = N / (4K), 10 log10(N / (4K)): 17.1 dB at K 5 and
14.1 dB at K 10, 6 dB under the stronger emitter's own lines. At 20 dB,
K 5, it is 2.9 dB over the wanted line; spread evenly over the K lines,
4.1 dB under it. The fine check cannot tell a cross line from the wanted
one: it is a real tone, and it clears the check as the wanted line does.
Where the two carriers coincide (the scenes measured above), the k = 0
cross line falls on the wanted line and adds to it, which is why they
show no cross-line hand-over. Whether the hand-over can reject or avoid
cross lines, rather than declare this bound, is doppler#3295.

**What the pool does with one.** Its duplicate rule orders two holders
by state, then time in state, then C/N0, before any lock reading
(`keeps()`, `async_dsss_pool_core.c`), so a receiver handed over on a
cross line can be kept over a correct, locked one on the same code phase
until it is itself released (doppler#3263).

**The pool: a ghost on its parent's carrier.** A receiver on a strong
emitter's code sidelobe and a weak emitter within about 24 dB on the same
carrier cannot be separated by power, code phase or data without also
releasing usable tracks. The fine hand-over moves most ghosts onto their
parent's carrier (k = 0), where the ghost rule leaves them (§8,
doppler#2551): every one forced at k = −1, 0, +1 and +2, at both carriers.
At k = −2, 7 of 20 at 2.8 GHz and 1 of 20 at 2.2 GHz end 1 or 2 ambiguity
intervals off instead, and the ghost rule releases each (the pool's
[validation report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_pool/results.md),
section 2.1).

**The pool holds such a ghost for as long as its parent is on the air.** The
loss release frees a receiver only when its code and symbol flags are both
down for `fade_hold_s` without a break ([§10](#10-the-release-the-lock-flags-decide-gone)).
On this ghost one of them is always up again sooner: it looks like a weak
emitter to every flag but the code lock, and a weak emitter keeps its
receiver.

- **Held:** 10 s after the seed, 99 of 100 at 2.2 GHz and 93 of 100 at
    2.8 GHz. The other 8 ended an ambiguity interval or more off their
    parent's carrier, where the ghost rule released them; the loss release
    freed none (the pool's
    [validation report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_pool/results.md),
    section 2.1). At k = 2 and 2.8 GHz, 100 of 100 for the 20 s allocation
    (`test_async_dsss_pool_core --seeds 1 100`).
- **Freed when the parent ends:** in the same 100 draws both receivers were
    free 2.03 to 2.06 s after it, with `fade_hold_s` at 2.0 s.
- **Only forcing produced one.** In all of these a receiver was seeded on the
    sidelobe by hand. Left to its own search, a pool of four took a ghost by
    itself in 0 of 120 runs, so in at most 3% (95% Wilson; the report's
    section 2.3).

The rule that would tell the two apart is
[#3263](https://github.com/doppler-dsp/doppler/issues/3263); the change that
made the hold this sure is the record's
[§12.34](async-dsss-receiver-measurements.md#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds).

- **The evidence is of an older pool,** the one of 2026-11-22 and 23, and is
    not measured on today's: `run-b-34cfdce9b` (`read_b.py`),
    `run-pc-8df79b4cc` (`read_pc.py`: the prompt ratio and the phase spread
    both fail), `run-cen-0373a01d5` (`read_cen.py`) and `final-9ce208250`
    (`read_ghosts.py`). The pool round
    ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)) measures it
    again.
- **The closest candidate** on that pool, the centered data-copy test, caught
    27 of 27 held ghosts but released 13 of 180 distinct emitters that
    decoded.
- **The pin.** `_test_shipped_pool_holds_a_ghost_while_its_emitter_stays`
    asserts both halves: the ghost is held to the end of the allocation, and
    both receivers are free once its emitter has gone.

**What the evidence is, and is not.** The limit is measured in static
scenes: a strong emitter with a second one pinned within 5 Hz of its
carrier for 20 s. That is the bounding case, and one the use case produces
only in passing, as two tracks cross. The gallery scene as it was at the
3.069 Mcps point (ten moving emitters within 16 dB at 2.2 GHz,
`scene-ghosts`, `read_scene.py`), run on that older pool, showed no ghost,
with the fine hand-over and without it alike. Today's scene has not been read
for ghosts; the pool round measures it:

- 0 ghost and 0 duplicate releases;
- tracking with no emitter matched only as one pull-in transient (0.025 s
    and 0.017 s).

The pool's real test has not been run: a dense LEO constellation of
emitters rising and setting on differing pass tracks, with a spread past
20 dB. The rule that would close the limit, its acceptance scene and the
candidates are doppler#3263.

## 9. What it costs

**The rows below are the record's, at the 5 Mcps point.** The bench no longer
times that point: #3737 retired its rows, and the benchmarks page
(docs/benchmarks.md) shows the 415.1-B-1 set (one receiver and the pool, at
2.2 and 2.8 GHz) from the next published set on.

**The pool bench the record took** (`native/benchmarks/async_dsss_pool/bench_async_dsss_pool_core.c`,
its `async_dsss_pool::push[...]` rows, retired by #3737): the 5 Mcps point (§5) at 11 MSa/s
through the front end, D = 150, noise alone so every receiver is idle and
the controller searches, one push a total dwell. ns an input sample, with a search in every receiver
("before", record §9.3) and with the controller's one search ("now",
record §9.5); the load is CPU time per
second of signal, 1 being exactly real time:

<!-- async-dsss-pool:design-pool-bench:start -->

| search span, receivers, threads | ns a sample, before | ns a sample, now | load now |
| ------------------------------- | ------------------- | ---------------- | -------- |
| one tile (±2,444 Hz), 1, 1      | 37.1                | 27.3             | 0.30     |
| one tile, 4, 1                  | 126.8               | 27.4             | 0.30     |
| one tile, 4, 4                  | 101.8               | 27.4             | 0.30     |
| ±50 kHz, 1, 1                   | 317.2               | 174.9            | 1.92     |
| ±50 kHz, 4, 1                   | 1264.0              | 174.9            | 1.92     |

<!-- async-dsss-pool:design-pool-bench:end -->

With a search in every receiver, four receivers cost 3.4 to 4.0 searches,
and four threads buy little back: every receiver builds the same surface,
and the workers join once a code period. A cost argument that every state
fits one CPU, so every receiver can search the whole range itself, prices
one receiver and never multiplies by N. Two things set the pool's cost:

1. **The controller owns one search** (§5): a pool of N idle receivers
    costs one search, so the cost does not scale with N.
1. **The search reads its lag axis on a padded power-of-two grid** (§1.2),
    and the decision pass's peak scan skips the parts of the surface that
    cannot move the pick. On the 2,046-point period's own grid the one-tile
    search is about 83% FFT passes, 62% of it in the radix-31 and radix-11
    passes (record §9.4).

**A searcher that never stops costs more than real time.** A pool whose
push is one receiver's plus a central searcher's that runs continuously,
because a new emitter may appear at any time, runs at ±50 kHz several times
slower than real time on one thread, and threads bring it down only in wall
time (record §9.2, the pool before the controller's one search):

<!-- async-dsss-pool:design-pool:start -->

| per push                                   | timed at | × real time (wall) |
| ------------------------------------------ | -------- | ------------------ |
| one receiver, tracking                     | 10 MSa/s | 0.11               |
| the pool, 12 slots, one emitter tracked    | 10 MSa/s | 1.04               |
| the same, across the machine's cores       | 10 MSa/s | 1.07               |
| its searcher at ±50 kHz, 21 tiles, D = 154 | 10 MSa/s | 5.30               |
| the same, eight threads                    | 10 MSa/s | 1.41               |
| its searcher at ±50 kHz, 53 tiles, D = 61  | 4 MSa/s  | 8.60               |
| the same, four threads                     | 4 MSa/s  | 2.42               |

<!-- async-dsss-pool:design-pool:end -->

So the one search runs only while a receiver is idle (§5). Each receiver
state at the 3.069 Mcps point, one thread (record §9.1):

<!-- async-dsss-pool:design-cost:start -->

| receiver state                                        | × real time, one thread |
| ----------------------------------------------------- | ----------------------- |
| tracking                                              | 0.07                    |
| searching one tile, one-epoch coherent dwells         | 0.14                    |
| searching ±1/T_E (3 tiles), one-epoch coherent dwells | 0.22                    |
| searching ±1/T_E, slow time over D = 154              | 0.54                    |

<!-- async-dsss-pool:design-cost:end -->

<a id="the-first-dwell"></a>

**The first dwell costs what the later ones do.** The system maps fresh
memory when it is first written, and the push that ends a dwell is the one
that writes most of the search's. Left to itself, that push takes 1.2 to
1.3 ms longer in a new receiver's first dwell, at the moment a live stream
starts ([#4048](https://github.com/doppler-dsp/doppler/issues/4048)). So
`create()` runs the search once on zeros and resets it. One x86-64 machine,
the 415.1-B-1 point, one thread, each figure the median of ten new
processes (`bench_async_dsss_receiver_core`, its `create` and `first-dwell`
rows):

| carrier | slowest push of the first dwell, without | with   | `create()`, without | with  |
| ------- | ---------------------------------------- | ------ | ------------------- | ----- |
| 2.2 GHz | 2.8 ms                                   | 1.6 ms | 39 ms               | 47 ms |
| 2.8 GHz | 3.2 ms                                   | 1.9 ms | 45 ms               | 56 ms |

The push that starts tracking had the same cost, in the fine estimator's
memory, so `create()` also runs one estimate on zeros. On the same machine
that push (the `first-track` rows) goes from 0.6 to 0.46 ms at 2.2 GHz and
from 1.0 to 0.66 ms at 2.8 GHz, and `create()` takes at most 0.5 ms longer.

- **The search's own path, not a list of buffers.** It touches what this
    configuration uses and nothing else. Writing the pages alone would take
    about 60% of the time, and needs a list that goes stale unseen.
- **No worker starts.** `create()` builds the planned workers' scratch and
    writes it from the calling thread.
- **A receiver that will not search is not warmed.** The pool's N receivers
    are built without it (`dp__async_dsss_receiver_create_cold()`); its one
    search receiver is built with it. They do hand over, so their fine
    estimator is warmed.
- **It leaves no trace.** The state blob and every output are those of a
    receiver never warmed, on one thread and on four
    (`_test_create_warms_the_search`).

______________________________________________________________________

## 10. The release — the lock flags decide "gone"

*Designed, and built in part: [what the code does today](#designed-and-not-built-yet).*

`AsyncDsssReceiver` carries two de-chattered lock flags, each a `lockdet`
(`native/inc/doppler/lockdet/lockdet_core.h`: level hysteresis between a
declare and a drop threshold, time hysteresis of consecutive decisions either
way, a NaN decision's statistic counted as a miss). **Code lock** (`get_code_locked()`) is
the live `Dll`'s CFAR-based, verify-counted detector — "am I despreading" —
and, sized for the C/N0 and coherent over a symbol (§3.7), it is the
presence flag: an emitter that leaves takes its code with it. **Symbol
lock** (`get_locked()`) is the BPSK `cos(2φ)` statistic over the emitted
symbols, the health of the *carrier* leg: a cycle slip or a deep fade drops
it while the code is still being despread.

**The code says whether the signal is there. The symbol flag and the carrier loop's
own flag say whether the carrier is held**: either one down means it may not be. The receiver
lets go only when the code and the symbol flag are both down (owner).

| code | symbol | carrier | it means                                     | what it leads to, if the flags stay so                                                 | by                   |
| ---- | ------ | ------- | -------------------------------------------- | -------------------------------------------------------------------------------------- | -------------------- |
| up   | up     | up      | the signal, with data or without             | tracks                                                                                 | the trial's pass     |
| up   | up     | down    | a wrong carrier, half the symbol rate        | trial, refine in place, trial again, for as long as the code is up (owner)             | each turn 0.5 s      |
| up   | down   | up      | the symbols are lost, or a chance fall       | the same                                                                               | each turn 0.5 s      |
| up   | down   | down    | the carrier is lost                          | the same                                                                               | each turn 0.5 s      |
| down | up     | up      | a crossing, or an upset of the code          | tracks, marks nothing, and reports the code flag; two flags say it is there            | the trial's pass     |
| down | up     | down    | no signal makes this last                    | trial, coast, let go: a failed trial with the code down counts the symbol flag as down | 0.23 s and the clock |
| down | down   | up      | the signal has gone, and this flag is slower | coast, let go                                                                          | the clock            |
| down | down   | down    | the signal is gone, or faded                 | coast, let go                                                                          | the clock            |

**What moves it from phase to phase**, whichever way the flags change:

| phase                     | the loops                                    | leaves for | when                                                                          | at the latest        |
| ------------------------- | -------------------------------------------- | ---------- | ----------------------------------------------------------------------------- | -------------------- |
| **before the first lock** | both run, pulling in                         | track      | all three flags are up together: the first mark                               | the clock above      |
|                           |                                              | let go     | its clock is up                                                               |                      |
| **track**                 | both run; marks while all three flags are up | trial      | the symbol or the carrier flag falls, code or symbol still up                 | -                    |
|                           |                                              | coast      | the code and symbol flags are both down                                       |                      |
| **trial**                 | both run, the carrier's rate held            | track      | the symbol and carrier flags are both up                                      | 0.23 s               |
|                           |                                              | coast      | the code and symbol flags are both down, or its time is up with the code down |                      |
|                           |                                              | refine     | its time is up with the code up                                               |                      |
| **coast**                 | both held on the mark's line                 | trial      | the code or the symbol flag rises                                             | `fade_hold_s` of it  |
|                           |                                              | let go     | the clock reaches `fade_hold_s`                                               |                      |
| **refine**                | the code runs, the carrier is held           | trial      | an estimate passes its check, or the symbol flag rises                        | the code flag's fall |
|                           |                                              | coast      | the code flag falls                                                           |                      |

- **After the first lock the clock** runs in a coast and nowhere else, and only track sets it to 0. So flags that
    come and go do not hold a dead receiver: each loss has 0.3 s of coasting in all, however it
    is broken up.
- **Every way ends**: in track, in letting go, or, while the code flag is up, in one more
    estimate. The last has no limit, because the owner's rule is never to let go
    of a code that is held.
- **One test walks it**: each of the eight combinations is forced from each of the five
    phases and held, and the end and its time are read off. It has two failing cases, neither of which
    ends: the rule without its clause for code down and symbol up, and a
    first-lock clock that the symbol flag alone stops.

The table is for a receiver on its own, after its first lock.

- **A code-only period never lets go** (owner). With the code flag up the release
    clock does not run, whatever the other flags do.
- **The symbol count across a long one is not promised** (owner). Symbol
    timing is read from the data's sign changes, and there are none, so more or
    fewer symbols can come out than were sent, and the timing flag, and
    `locked` with it, may drop. The code and the carrier are held
    ([#4138](https://github.com/doppler-dsp/doppler/issues/4138)). A caller
    finds the frame again by its marker.
- **A longer gap is followed by a transient of symbol errors** (owner),
    while the timing pulls in again. `locked` has latency, so it can be up for
    part of it. At 4 dB most gaps have none; the worst of 60 runs each was
    0.31 s after a 1 s gap, 0.42 s after 10 s and 0.60 s after 60 s
    ([#4095](https://github.com/doppler-dsp/doppler/issues/4095)).
- **Letting go** needs the code and symbol flags both down, the symbol flag counted as
    down once a trial has failed without the code, for longer than `fade_hold_s` over one
    loss. With `reacquire` the receiver then resets itself to
    searching, and nobody calls `reset()`; without it, it enters lost and waits
    for one. `reacquire` says only what follows, not when.
- **Until the first lock** the clock runs from the hand-over, until all three flags have been up
    together, and no single flag stops it. It allows `fade_hold_s`, the carrier loop's settling
    time and the slower flag's declare run: 0.3 + 0.18 + 0.07 s at 2.2 GHz, 0.3 + 0.19 + 0.07 at 2.8. A shorter one would
    let go of good weak starts. The arrivals at 4 dB count how many this one does, and the
    count is printed beside the lock times, since each costs a new search.
- **Why a clock there, and no trial or refine in place.** Those two trust the code flag, and
    before a first lock it has not been earned: a hit on a code sidelobe raises it, and
    would be refined for good. A new search looks at every code phase and Doppler again.
    It also ends a hand-over onto a false carrier half the symbol rate off, which holds the code and
    symbol flags up and only the carrier flag down.
- **In a pool nothing of this section changes**, and its receivers stay second order
    ([§4.9](#49-the-carrier-loops-order)), until the pool's own release rule is built
    ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)): with `reacquire` the
    symbol flag alone releases, and there is no refine in place. There a code
    flag that is up can be a stronger neighbor's sidelobe, which only the
    controller can tell from a signal.

**The 415.1 default is 0.3 s, with `reacquire` on**, on both links. A
new signal waits for the old one to be let go, so the time is short, and it rides out
a total fade of up to about 0.28 s: the code flag is down for the fade's own length and
at most 3 ms more. The prototype's 240 changes of signal all ended locked on the new
one, and its 240 short fades would have let go of none
([#4095](https://github.com/doppler-dsp/doppler/issues/4095)). A caller who expects longer fades sets
`fade_hold_s`. 0 disables the clock and `reacquire` with it, and a
third-order loop then coasts away from where the next signal arrives. With 0 there is
no first-lock clock either, so a start on a false carrier stays there until
`reset()`; the header of `fade_hold_s` says so too. The
pool's default stays 2 s, without `reacquire`.

**That default is a breaking change.** `Ccsds415Receiver` and `dp_ccsds_415_rx()` now let go and search
again by themselves, where they did not unless asked. It has a Breaking entry of
its own in the changelog, with the arguments that give the earlier behavior.

**A caller learns that it is another signal** from `handovers` in the status record: the
hand-overs since create. A release can come and go inside one call, so the state
alone can miss it. A refine in place is the same signal and does not count.

#### The coast, the trial and the mark

*Designed, and not built yet: [what the code does today](#designed-and-not-built-yet).*

After the first lock, on a receiver of its own. Five rules, each with one fast test
that is red without it:

| rule                                                                                                        | what it is for                                                           | red without it                                                                     |
| ----------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------------------------- |
| **Either flag starts it**: the symbol flag or the carrier's own falls, and the loop goes to the mark's line | a false lock at half the symbol rate, which the symbol flag does not see | the symbol flag alone: the false lock stands for as long as the code is up         |
| **Two marks in turn, the older one taken**                                                                  | the newest was made after the signal went and before a flag fell         | the newest mark, on a sudden fade: 3.9 Hz off at the end of a 0.3 s coast, not 1.1 |
| **Every return is on trial**: the loop tracks with its rate held, and marks nothing                         | a flag that rises on noise or on a signal still too weak                 | marks taken in the trial: 3 and 2 of 1,000 lost in 100 ms flicker, not 0           |
| **A failed trial is the same loss**: same line, same release clock                                          | a signal that never quite returns must still be let go                   | the clock set to 0 by each return: flicker holds a dead receiver for good          |
| **While the code is up, a failed trial is followed by the refine in place**                                 | a carrier too far off to pull in, under a code that is held              | no refine: a 100 Hz jump is never found again, 0 of 20                             |

- **The marks.** One is made each flag delay, over the older of the two, and only while
    all three flags are up and no trial runs. The one taken is thus one to two
    delays old. The delay is the lock detector's to give: its look times one more than
    its down count. Nothing is copied from its settings here.
- **The first mark fills both places.** It is made as the last of the three flags rises, on
    blocks that have just passed, so the signal was there. A loss before the second
    mark goes back to it. Before the first there is no lock yet: nothing coasts, the loops
    pull in, and "Until the first lock" above decides. One test loses the signal
    right after the first lock; its failing case is a second place left at zero.
- **An older mark costs where the rate changes.** At the largest change of rate on top of the
    largest rate, which no pass has at once, the median error at the end of a coast
    grows from 1.9 to 3.7 Hz at 2.2 GHz and from 2.5 to 5.1 at 2.8. The loop pulls in
    from either.
- **The mark's line runs on by itself**, at the marked rate, through the trial and
    a second coast, so a loss broken into pieces ends on one line.
- **A trial begins** when the code or the symbol flag is up. **It is passed** when the symbol and
    carrier flags are both up: marking begins again. **It has failed** when they are
    not after `5/bn` updates, the loop's own limit on a held rate, and the slower flag's
    declare run: 0.23 s. It also ends when the code and symbol flags are both down.
- **A sudden fade** takes the symbol flag 15 ms before the code flag. In between the loop
    is on trial, on noise. That costs nothing: the coast that follows takes the mark's
    line, not where the trial left the loop.

**What a false start costs.** A flag that falls on a whole signal sends the loop to the mark's
line, a hertz or two away, with its phase kept, and the trial begins at once, since the
code flag is up. The loop never stops, so no symbol should be lost;
[§4.15](#415-the-certification-of-the-two-links) counts them. How often:

| signal     | the symbol flag falls | the carrier flag falls |
| ---------- | --------------------- | ---------------------- |
| at 4 dB    | once in 37 days       | once in 39 days        |
| 2 dB under | every 70 s            | every 11 to 21 s       |
| 3 dB under | every 3 s             | about every second     |

The 4 dB row is from counted misses, 2.8 GHz. The rows under it are derived. The carrier
flag's counted misses at 4 dB are those its formula gives for a signal 1 dB weaker, so
that 1 dB is taken off in its column. `validate_async_dsss_receiver_lock` is to count both
flags in all three rows and in a code-only period, with the symbols each start
costs. Below 4 dB nothing else is claimed.

**The code loop coasts only when the code and symbol flags are both down.** Holding it on one
flag fails, below.

#### Refining the carrier in place

*Designed, and not built yet: [what the code does today](#designed-and-not-built-yet).*

When a trial has failed and the code flag is up, the carrier goes back to coasting and the
refine collects again, on the signal the receiver is already despreading. From a
wrong carrier to a new estimate takes up to about 0.65 s: 0.16 for a flag to fall, 0.23 for
the trial and up to 0.26 for the dwell.

- **What it reads.** The tracking `Dll`'s own `segments` partials, squared, into the fine
    estimate's buffer. They are already derotated by the coasting carrier, whose path is
    known: a frequency and a rate. So the estimate is of what the coast has *wrong*, and is
    added to it. There is no second oscillator, `Dll` or copy of the samples, and the code loop
    is not touched. At 4 segments the range is ±3.1 kHz at 2.2 GHz and ±4.0 at 2.8.
- **How long.** The hand-over's own design at that count of sums
    (`dp_async_dsss_receiver_fine_design()`), 0.21 to 0.26 s. It needs no wait before it starts: a symbol
    flag that rises first ends it, and nothing was changed.
- **What it does with the answer.** An estimate that passes the check gives the carrier
    loop its frequency and rate, the oscillator's phase running on, and the coast ends.
    One that does not pass is thrown away, and the next begins, for as long as the code
    flag is up.
- **Which rates it covers.** First those the loop pulls in from alone ([§4.9](#49-the-carrier-loops-order)), either side
    of the held one: about 50 rates, ±100 Hz/s at this point. The held rate goes stale by at most
    33 Hz/s a second, so this covers the first 2 s. After a dwell that does not pass, the next
    covers all of `doppler_rate`, at the hand-over's cost. On the pre-compensated link
    the axis is off, as at the hand-over.
- **Its answer goes on trial too**, like any return.
- **When the code flag falls**, it stops, and the buffer is dropped.

Its buffer, its count and which of the two grids it is on travel in the blob, so a split
inside it resumes bit for bit. Its records are the fine estimate's probes, with one more
that says it ran in place.

Neither flag the rule reads depends on data transitions: the symbol lock is
a power-weighted `cos 2φ` of the symbols, a carrier-phase lock, and the code
lock is the Dll's. So a transition-free stretch of any length, such as each
frame's code-only opening, does not run the clock. The demodulator's own
sync lock (RateSync's), which does read transitions, is report-only on this
receiver.
`_test_reacquire_is_symbol_lock_alone` holds the pool's rule, and the same case on
a receiver of its own is its control: the code is held, and nothing is let go.
Pinned by
`native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c`
(`_test_lost_after_switch_off`, `_test_reacquire_after_switch_off`,
`_test_reacquire_clock_restarts_on_lock`,
`_test_a_handoff_that_never_locks_is_released`,
`_test_release_clock_ignores_constant_runs`).

The drop times after a switch-off, the flags through a fade and through a
phase step are the record's §12.3. CI's
`validate_async_dsss_receiver_release --check` holds both drops under
0.5 s and the flags to at most two returns on noise.

**While both flags are down after the first lock, both loops hold**: the
carrier loop on the mark's line, the code loop at the rate that carrier gives it or, without `carrier_freq_hz`, at its own last rate
(both below). Their lock detectors still look at
the held replica (§3.6). Left running on noise, a departed receiver's code
loop free-runs at whatever its filter holds, sweeps its phase through every
live emitter's and can capture one crossing slowly enough (the record's
§12.19). Held, the receiver dead-reckons from where its emitter left it,
at the code rate its carrier gives, and a genuine return within about 0.6 chip
of the replica lands on it, lights a flag, and the loops run again on it.
That is a feature for fades; no fade duration is required of it.

**With the carrier's aid on, the code loop holds no rate of its own**
([#4086](https://github.com/doppler-dsp/doppler/issues/4086)). The aid is the
code's whole Doppler: 415.1-B-1 table 4-2 allows the chip rate to be at most
0.01 chips/s off the carrier's ratio, 0.01 chip over a second. What the
integrator holds besides is the loop's own swing or noise, and in a dropout
that walks the replica off. So the hold point stays the seed's, a filter with
no rate in it, and a return is pulled in from there. One-second dropouts at the
4 dB floor, cut 5 s after the hand-over, plain and with an 11 Hz/s ramp or
the 0.01 chips/s, either sign, 100 draws each:

| held                        | back, 2.2 GHz | back, 2.8 GHz | drift, chip rms |
| --------------------------- | ------------- | ------------- | --------------- |
| the aid alone (**shipped**) | 500 of 500    | 500 of 500    | 0.01 to 0.03    |
| the aid and the loop's rate | 496 of 500    | 431 of 500    | 0.13 to 0.28    |

The hold starts once both lock flags are down, and until then the loops run
on noise.

The aid follows the coasted carrier every period ([§4.10](#410-the-tracking-stage), "The rate
aid"). At second order that carrier stands still, so a ramp moves the code by what
the aid misses, with the square of the time: 0.008 chip after 1 s at 11 Hz/s.
The measurement, and the claim, is for a dropout of 1 s. Below the design C/N0
nothing is claimed.

**Without the aid the loop's own rate is held, from the first period with both
flags up** ([#4090](https://github.com/doppler-dsp/doppler/issues/4090)). Only
the integrator knows the clock then. Both flags are up within tens of
milliseconds of a hand-over, while the loop still pulls in the hand-over's
error, up to a quarter of a chip of search grid. A second-order loop does that
by swinging its integrator, past a chip a second here, so a dropout in the
first half second after a lock holds the swing and often does not come back.
The same goes for a second dropout soon after a return. Give the carrier if it
is known.

Waiting for the loop to settle before it holds the rate, and holding the
seed's until then, is worse: the seed's rate is off by all of the clock's
offset, for the 1 to 2 s the settling takes. It wins only where the clock is
nearly nominal. Both rules, a cell for each time from the hand-over to the
cut, are the record's
[§12.34](async-dsss-receiver-measurements.md#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds).

The carrier loop's own mark moves whenever its flags are up, aid or
not: it was within 0.6 Hz of the truth at every cut of the test below, and
1 Hz at 2.8 GHz is 0.0015 chips/s of aid. It gives the coast its frequency,
and at third order its rate, not its phase: the oscillator runs on from the phase it has when the coast
begins ([#4091](https://github.com/doppler-dsp/doppler/issues/4091)). The held
phase is tens of milliseconds old by then, and going back to it was a jump to a
phase drawn at random, which the loop had to pull in again after a dropout too
short for the carrier to have drifted. A 50 ms dropout is over 13 to 39 ms
sooner for it, by the median return at 4 and 10 dB; at 1 s nothing is gained.

Pinned by `_test_what_a_hold_keeps`: with the aid, an early cut either way, a
second dropout soon after a return and a settled loop; without it, a clock
0.5 ppm off either way, cut after the loop has settled and before. Every row
also holds the oscillator's phase continuous through the coast.

A neighbor passing through lights the code flag for the crossing, steers
for the blip, and is dropped on re-entry, because the hold point is marked
with both flags up. Holding the code loop on **one** flag down fails:
two live emitters crossing each other's code phase degrade both symbol
flags, and a code loop held through that cannot re-center on its own
emitter afterwards, while a running one rides the crossing out. Before the
first lock the loops must run — that is the pull-in. The hold is the same
with or without `reacquire`; with it, the release ends the hold. Pinned by
the release validator's `--check`, the crossing and the live crossing
included.

A strong neighbor that crosses slowly enough is, to a receiver on its own, a
return. At the 415.1-B-1 point, once its own emitter had left, a receiver
followed a second one with the same code and the same C/N0, 10 dB, in every
trial at 1.5 and at 2 kHz off (2.2 and 2.9 chips/s) and in none of 107 at
3 kHz (4.4 chips/s). At the 4 dB floor it followed 3 of 124 at 1.5 kHz and none
at 2 or 3 kHz
([§12.34](async-dsss-receiver-measurements.md#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds)).
The pool's controller, which knows every receiver's code phase, is where it is
told apart ([#1275](https://github.com/doppler-dsp/doppler/issues/1275)).

______________________________________________________________________

## 11. What a holder needs from the receiver

### 11.1 Idle is the receiver with no search of its own

A pooled receiver is seeded from outside (§6), and while it holds nothing
it is idle, state value 3. The values are persisted, so 3 means idle in every blob.

### 11.2 Lost is a state of the receiver

Without `reacquire` the receiver enters **lost** on §10's rule.
In it the loops stop updating, samples are consumed and discarded, and
`get_lost()` reports it until `reset()`. `fade_hold_s = 0` never enters
it. With `reacquire` the receiver releases itself back to searching and is
never lost. The pool's manifest default is `reacquire` false
(`objects/async_dsss_pool.toml`), so a pooled receiver is released through
lost; whether that default becomes `reacquire` is the owner's
([#3092](https://github.com/doppler-dsp/doppler/issues/3092)).

### 11.3 The status record is one consistent picture, by value

The receiver's getters are one call each, so a reader on another thread
cannot assemble a consistent picture across a `steps()` call. `status()`
returns that picture as one record by value, a jm-generated structseq whose
fields are the header's (`dp_async_dsss_receiver_status_t` in
`native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h`). It is
allocation-free: every field is a read of live state. The pool's
controller keys its table and its exclusions on it, never on the seed (§8).

**It carries no timestamp.** The receiver, its engine and every record they
produce are sample-domain: each carries a stream position, never a time.
Whatever feeds the samples owns the clock, one `dp_sample_clock_t` per
stream (`native/inc/doppler/timing/timing_core.h`), and stamps a record as
`dp_sample_clock_stamp_at(n)`; telemetry takes the same stamp through
`dp_tlm_set_now()`. And it is **not `get_state()`**: the bytes triplet
resumes the receiver elsewhere, this record describes it here.

### 11.4 The replica output is not built

No replica output exists; cancelling a strong emitter's replica is
not designed (§8.2's near-far limit, doppler#2531).

### 11.5 Nothing grows with time

Steady tracking allocates nothing: `steps()` with no transition runs on
scratch sized at the last chain build, grow-only, never in the hot path
(#1192).

**A seed makes no object.** `create()` makes both chains, the refine's
(`Dll`, and without a fine estimate `RateConverter` and
`CarrierAcquisition`) and the live one's (`Dll`,
`RateConverter`, `MpskReceiver`), and runs each converter once so that its
buffers have their size
([#2504](https://github.com/doppler-dsp/doppler/issues/2504)). A seed, the
hand-over and `reset()` restart the chain that is there: every object is
reset, and what the seed decides (the code phase, the Doppler, the refine's
floor) is set again. `create()` starts its chains with the same function
(`adr_seed_refine_chain()`, `adr_seed_track_chain()`), and a receiver that
has tracked, coasted and been retuned gives for a second seed what a new
receiver gives, bit for bit
(`_test_a_second_seed_is_a_new_receiver`,
[#3972](https://github.com/doppler-dsp/doppler/issues/3972)). Only
`configure_chain_raw()`, which changes the live chain's shape, builds
another.

What a push can still allocate is scratch for its samples:

- the search resampler's output, when a push is longer than any before it;
- the symbol times, likewise, with telemetry attached;
- at a hit or a hand-over whose first sample lies behind the push, one
    buffer joining the samples kept from before to the push's own, freed
    before it returns.

The status record is returned by value.

______________________________________________________________________

## What this is not

- **Not a burst receiver.** No preamble, no `reps`, no capture ring, no
    frame demodulator. The data-free block is a coherence opportunity, not a
    preamble, and the search's product is a `dp_correlator_handoff_t`. Bursts are
    [`burst-bank.md`](burst-bank.md)'s and
    [`dsss-burst-receiver.md`](dsss-burst-receiver.md)'s.
- **No clock inside.** No engine, receiver or record here reads a time;
    every one carries a stream position (§2.2, §11.3).
- **No carrier recovery or symbol extraction inside the despreader**, and
    no coupling of `segments` to a demodulator's `sps` (§3.4).
- **The frame epoch is not recovered.** Nothing in the receiver finds where
    a data-free block starts, and its search needs no frame timing (§6).

______________________________________________________________________

## See also

- [the measurement record](async-dsss-receiver-measurements.md) — every run
    behind the numbers here, under the same section numbers, the pool's
    included.
- [the certification record](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md)
    — what is asserted of the receiver, and where ([§1](#1-the-specification)); the
    [validation log](../dev/contributing/validation-log.md) holds the stages
    under it.
- [`acq-surface.md`](acq-surface.md) — the acquisition engine
    under §2: the windowing, the CFAR gate, what is open.
- [`dsss-burst-receiver.md`](dsss-burst-receiver.md) — the burst chain,
    which shares §2.2's `dp_correlator_handoff_t`.
- [`burst-bank.md`](burst-bank.md) — the burst bank this page's continuous
    case was split from.
- [AsyncDsssReceiver: the CCSDS 415.1-B-1 forward link](../gallery/async-dsss-receiver-415.md)
    and [Streaming Async Despreader](../gallery/async-despread.md) — the
    gallery demonstrations of §4 and §3.
