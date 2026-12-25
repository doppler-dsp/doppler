# DTTL frames delivered and payload-bit errors, 20 s trials, 4/6/8/10 dB (plan, rev 4)

Status: rev 4 (12-07). The acceptance is frames delivered, by owner
direction (12-07): "slips that don't affect the payload - i.e. sync-word
found, payload extracted - don't matter". The run is ONE arm, undisturbed,
20 s trials (owner-approved for this run, sharded across two boxes); the
file keeps its rev 1 name. Not citable until the run is on the assembled
train's head (#3582, #3583, #3584): DTTL as the declared detector and
polarity resolved. DTTL only: the Gardner arm is dropped by owner direction
(12-06). Harness: `payload_ber_trial.c`, summary:
`lock_trials/summarize_payload_ber.py`, launcher:
`lock_trials/run_payload_ber_shard.sh`.

**The trial's frame.** It is the 415.1-B-1 period a user sends, built by
`dp_ccsds_415_period()`: the 275-symbol gap, the 128-symbol acquisition
sequence (the dot pattern), the 16-bit start sequence, then one TC transfer
frame of 1 to 1,017 data octets, its length and data drawn per period from
the seed (`dp_s415_draw_period()`, the realistic draw's own streams). A
period runs 1,315 to 8,451 symbols, 4,547 on average (1.52 s). The scored
bits are the TC frame's, header, data field and FECF; the gap, acquisition
and start sequences are not scored. The link's data is coded, so every
figure here is the channel-symbol error rate the decoder sees, not a
delivered-data BER.

Records written before the builder frame (the provisional sweep, seeds
980000-099, and the 3b-ii acceptance run) scored a 1000-symbol frame of
275 gap symbols and 725 random ones, with no acquisition sequence. Their
first-N figure measures coasting through the gap with nothing to pull the
loop back before the data, and is not this plan's frame.

## 1. Channel parameters (drawn per trial from the trial RNG)

| parameter              | range                                                   | source                                                        |
| ---------------------- | ------------------------------------------------------- | ------------------------------------------------------------- |
| Doppler offset f0      | uniform, +/-1500 Hz                                     | DP_CCSDS_415_SPAN_HZ, native/inc/doppler/ccsds/ccsds_415.h:77 |
| Doppler rate magnitude | uniform, [0, 11] Hz/s                                   | DP_CCSDS_415_R_ENV_HZ_S, ccsds_415.h:83                       |
| Doppler rate sign      | +/- equal probability                                   | trial RNG                                                     |
| Carrier fc             | 2.2 or 2.8 GHz, 50/50                                   | block design                                                  |
| Start offset           | frame_off uniform over the first period, chip-quantised | native/tests/dp_air_test.h:337                                |

Clock offset: no separate parameter. The Doppler channel scales every clock
by 1 + d(t), with d = f0/fc (doppler_channel_core.h:178-180), and the carrier
is fc * excess(t) (:202). The clock offset comes through f0 and the rate.

Start offset: quantised to whole chips (ceil in dp_air_test.h:337). Accepted:
the channel's 1 + d(t) drifts timing continuously, so sub-chip phases are
swept wherever the drift is above one chip (item 9).

## 2. SNR and noise

Es/N0 in dB (dp_ccsds_415_cn0, ccsds_415.h:113). Rows 4, 6, 8, 10 dB. 4 dB is
DP_CCSDS_415_FLOOR_ESN0_DB (ccsds_415.h:84), the floor row.

Noise: COMMON RANDOM NUMBERS. Trial k uses one noise realisation (one
seed) at every SNR, scaled to that SNR, so differences between SNRs carry
less noise. The noise seed is recorded on every row.

## 3. Scored set (defined from the truth, not the receiver)

T0 is MEASURED, not proposed (reviewer amendment A). The 5 s DTTL lock-up
runs at 4 dB (the worst row, both carriers, seeds 970000-099) give the
first-sync time, the `first_up_s` of rx.demod.sync.locked:

- 95th percentile over the 100 trials: 1.167 s (linear interpolation).
- Median 0.711 s; maximum 1.238 s.
- Rounded up to a frame boundary (1000 / 3000 = 0.333 s): 4 frames = 1.333 s.
- Sources: dttl5s/2p2/lock_trials_dttl5-2p2.csv and
    dttl5s/2p8/lock_trials_dttl5-2p8.csv, in the scratchpad; the percentile is
    linear interpolation over the 100 first_up_s values of both files. T0 = 1.333 s for ALL SNRs, so the scored set is identical across
    the paired rows.
    Provenance of T0 (reviewer request):
- sha256 dttl5s/2p2/lock_trials_dttl5-2p2.csv = 8cb63d638affc2b0d5e91ba8b10b9e3efefc549106820f9d0005ebfd8799ae31
- sha256 dttl5s/2p8/lock_trials_dttl5-2p8.csv = ebbc61f23faaea1696f3f65659bc2b2aa73889f37cddbcd812b4d8f778dd5d54
- 2026-12-21 (#3776): the two hashes above are of the tracked copies in
    `native/validation/lock_trials/data/dttl5s/`, after their `box`, `bin`
    and `command` columns changed from a hostname and a home path to the
    machine's type and a repo-relative path. Every other column, `first_up_s`
    included, is as measured (they were af38bfa8 and 02149939), and
    `src/doppler/tests/test_dttl5s_t0.py` holds both hashes and re-derives
    T0 from the files.
- command: v = first_up_s of rx.demod.sync.locked over both CSVs (100 rows,
    non-empty); p95 by linear interpolation at (n-1)\*0.95 -> 1.167 s; T0 = 4
    frames = 1.333 s. The provisional DTTL sweep (seeds 980000-099, 12-06)
    had no trial sync after T0: the latest sync was well inside it.

T0 does not bound sync on the 415.1 period. It was measured on the
pull-in validator's waveform, not on 415.1 periods, and on
rx.demod.sync.locked, not the trial's `dp_async_dsss_receiver_get_locked`.
On the builder frame at 4 dB, 8 of 100 trials sync after it (p95 1.46 s,
max 2.08 s; the run at e7400a980, `data/dttl20s/`), with DTTL and with
Gardner alike (the eight seeds' sync times agree within 13 ms). The
follow-up is #3591.

**The acceptance rule changed after the first data** (owner decision,
12-07): scoring opens at the later of T0 and the trial's own sync, and a
frame that starts before the receiver has synced is not lost. The
reason is the run at eba4d0ee9: it lost 4 frames at 4 dB (seeds 980010,
980032, 980043 and 980070), each its trial's first scored frame, and all
four start before that trial's sync. None is lost after sync. At 4 dB,
sync is at 0.591 / 1.460 / 2.075 s (p50 / p95 / max), and 8 of 100
trials sync after T0. The verdict is code: `summarize_payload_ber.py`
prints it in its second table, beside the count under T0 alone, and
exits 1 on FAIL. `--judge` gives the same table from the committed
per-trial CSV.

A frame is SCORED only if it is complete (amendment B):

- truth start >= T0 AND truth end \<= trial end (5 s).
- A frame cut off by the trial end is unscored with reason "truncated".

After T0 (amendment C), the receiver's sync flag does not choose the set:

- Every complete post-T0 frame for which the receiver delivered output
    mapped to it is scored, whatever its sync flag says.
- sync_flag_frac is recorded per frame: the fraction of the frame's symbols
    with rx.demod.sync.locked high. It is a column, not a filter.
- A frame with NO mapped output has reason "no_output". It is never
    written as errors = 0, and the headline counts its payload bits as
    errors (amendment D).
- Pre-T0 frames are unscored with reason "pre-T0".
- Sync time per trial is recorded beside the set. Trials that never sync are
    counted, and kept in the CSV.

**Amendment D (12-06): the headline.** The headline set is every complete
post-T0 frame, `scored` or `no_output`. Every payload bit in it counts: a
delivered bit is scored as delivered, and a bit with no output mapped to it
(a no_output frame, or a gap inside a scored frame) is an error. A trial
that never syncs therefore contributes all its post-T0 bits as errors. A
lost frame is the worst payload outcome, and a BER that left it out would
overstate the receiver. Rev 2's reading (delivered bits in scored frames)
stays beside it as `ber_delivered`.

Pre-T0 frames are acquisition, not tracking, and stay out of the headline.
Inside a frame nothing is trimmed: the TC frame's first symbols count like
any other. That is the owner's recovery criterion
(12-06: the loop carries its state through the gap, which has no
transitions and so no timing feedback, and the next frame's opening pulls
it back), and it is measured directly:

- Per frame, the record holds the bits, errors and mapped count of the
    first N symbols of its TC frame, and of its acquisition sequence. N is
    one decay time of the demodulator's timing loop:
    `dp_loop_filter_settle_time(bn, zeta, 1/e)` at
    DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING and \_ZETA, 59 symbols.

- The summary prints the acquisition sequence's error rate, the first-N
    rate and the rest of the frame's, each with an interval over trials,
    each read as delivered (§6). The acquisition sequence is where
    the loop re-converges after the gap, so its column shows the pull-back
    itself. The criterion holds when the first N is no worse than the rest.

- A trial's recovery is one of four verdicts, in precedence order:

    - **slipped**: a whole-symbol slip in a scored period. The count is the
        receiver's strobe-time probe `rx.sym.t` read against the truth
        (`n_slips`, `slip_net` per period; `--tau-trace FILE` writes the
        trace): consecutive strobes in consecutive transmitted symbols, a
        step of 0 a symbol emitted twice, a step of 2 one skipped. A slip
        wins over everything, a pair that nets to zero included: the
        symbols between are lost.
    - **destroyed**: the rest of the TC frames over the sound bound, the
        BPSK bound 2 dB below the trial's Es/N0 (the certified receiver sits
        0.60 to 0.77 dB from it).
    - **degraded**: the first N symbols over 1.5 times the rest.
    - **recovered**: none of these.

- The gates, on one 20 s, 4 dB trial at 2.2 GHz (seed 980004), with the
    timing integrator offset over symbols 20-255 of each post-T0 period's
    gap by a drift of 0.2 symbol the DTTL cannot see (`--gap-kick 0.2`;
    0.1 before the in-phase detector,
    [#3132](https://github.com/doppler-dsp/doppler/issues/3132)):
    `payload_ber_recovery` asserts recovered, and its failing case
    `payload_ber_gap_kick`, the same trial with the acquisition sequence
    sent as zeros (`--no-acq`), asserts it does not recover. The slip count's own pin:
    one period's gap pushed a whole symbol (`--gap-kick 1 --kick-periods   1`, 10 dB) reads one slip, and the same trial undisturbed none
    (`payload_ber_slip_count`, `payload_ber_slip_none`).

- Measured on the DTTL build, seeds 980003-007
    (`validate_payload_ber_trial --fc 2.2 --esn0 4 --secs 20 --gap-kick D   [--no-acq]`, cachyos-x8664-ai465, 2026-12-07), verdicts of five:

    | gap kick   | with the acquisition sequence   | without it                                      |
    | ---------- | ------------------------------- | ----------------------------------------------- |
    | 0          | 5 recovered                     | 3 recovered, 1 degraded, 1 slipped (980006)     |
    | 0.1 symbol | 5 recovered (0.56 to 0.93)      | 1 recovered, 3 degraded (1.5 to 2.1), 1 slipped |
    | 0.2 symbol | 4 recovered, 1 slipped (980006) | 5 slipped                                       |
    | 0.3 symbol | 5 slipped                       | 5 slipped                                       |

    The gates' seed reads 0.66 and 2.1, first N over rest. That is the DTTL
    on both rails; the in-phase one's counts, which set the gates' 0.2, are
    beside `PBT_POS_RATIO` in `payload_ber_trial.c`. The kick gates
    are the recovery meter's failing case and nothing more: the run has no
    kicked arm. Undisturbed, the link itself puts 0.09 symbol rms and up to
    0.28 on the loop across a gap at 4 dB (the `gap_drift` column, D9 §3).

- **Frames delivered (rev 4, the acceptance).** Per scored frame, the owner's
    "sync word found, payload extracted": the frame is read at its own lag
    (§4) and DELIVERED when its payload, read as §6 says with undelivered
    bits as errors, holds at most k(n) errors: the frame's own
    bound from its length n, the smallest count a sound frame at the sound
    bound's rate exceeds with probability under `PBT_FALSE_LOSS` (1e-7). At
    4 dB that is 13 of 64 bits, 72 of 1,000 and 401 of 8,192; a frame read
    off its place holds k(n) or fewer with 9.4e-7 at 64 bits and under
    1e-189 from 1,000. Each trial prints n, k(n) and both tails for the
    shortest and longest TC frame on its `frame bound` lines, and each
    frame's k(n) in its record (`loss_bound`). It is a different statistic from the pooled sound
    bound the recovery verdict uses. A scored frame not delivered is LOST.
    The run reports frames sent, delivered, the error rate over delivered
    frames, and the start sequence read at each frame's lag (exact, within
    2 bit errors) against the binomial's expectation at the trial's own
    delivered rate. A slip in the gap or the dot pattern costs no frame; a
    slip inside a payload loses that frame once it leaves more than about
    a tenth of a long payload misaligned (`payload_ber_mapping_late_slip`:
    about 14 %, 554 errors against 11). Slipped and `gap_drift` are diagnostics, not verdicts.

- **The acceptance is five zeros at every Es/N0**, with each trial's
    scoring opened at the later of T0 and its own sync (§3): never-synced
    trials 0 (such a trial has no scoring window, and it fails rather than
    passing on zero frames), `no_output` frames after sync 0 (a frame with
    no output at all is not scored, so it is neither sent nor lost in the
    frames count), no trial that never declares, no frame inverted after
    the declaration (§6), and lost frames after sync 0, which
    is the expectation with the bound's false-loss tail (1e-7 a frame,
    under 4.4e-4 over the run's ~4,400 frames). A sixth count, the finder's
    misses, is held to its predicted number (§4). A nonzero lost count is a finding: each lost frame is printed
    on its trial's stderr (`lost:` with seed, period, start time, lag and
    whether it moved, errors of bits, slips and their net), and its record
    row carries the same columns, so it is read, not rerun.

## 4. Mapping (defined, not left to the receiver)

- Receiver output index j carries truth symbol j + lag. Each frame is read
    at its OWN lag, detected on its start sequence and TC frame by
    `dp_ber_align_at()` (`dp_ber_test.h`) or refused (#3978). The best of a
    set of lags is never taken.
- The search is 64 symbols either side of a prediction, the truth at the end
    of the push that delivered the output, so a slip of any size moves both
    together (`payload_ber_align_slip`, `payload_ber_align_long_slip`). A
    detected lag that puts the output outside 0 to 8 symbols behind its
    prediction is refused (`payload_ber_align_off_time`); the receiver reads
    3 to 6. The constants' measurements are beside them in the trial.
- A frame too short to be detected, some of those under 160 bits, is read at
    the lag of the frames either side when both were detected at one lag
    (`payload_ber_align_between`), and never when they differ
    (`payload_ber_align_between_slip`).
- A frame with neither lag is read where the finder below put it
    (`payload_ber_align_by_finder`), and the summary counts these on a line
    of their own. That place comes from the known bits, at the finder's own
    false-frame rate, and never from the FECF or the truth. Leaving the
    frame out would leave its bit errors out of the error rate.
- A frame the finder did not place either (`payload_ber_align_random_out`)
    is refused. A refused frame is `unaligned`: lost, and in no error rate, since nothing
    says where its bits are (`payload_ber_align_missing`). A frame whose lag moved is flagged
    (`lag_flag`).
- The recorded runs before #3978 took the best lag of +-4 about the last
    placed frame's instead.
- **Whether a receiver finds its frames is asked separately.** The bit
    errors above are read where the truth places each frame, so they measure
    this receiver and not its frame sync. From the lock on,
    `dp_s415_find_frame()` (`native/tests/dp_s415_test.h`) also searches the
    decisions alone, for the 166 bits known beforehand: the acquisition and
    start sequences and the header up to its virtual channel. The 16-bit
    start sequence alone would not do: at 4 dB it is exact on
    (1 - Pb)^16 = 72 % of frames.
    - The false-frame rate asked for is 1e-6 a record of random bits, both
        polarities, every place. A wrong repeat of a real opening is
        predicted at 2.2e-10 a frame at 4 dB; each trial prints both.
    - The FECF is checked at the place found, and never chooses it. A frame
        found and wrong counts as an error, through `FrameMeter`, apart from
        one not found.
    - The truth only judges the place. A frame found elsewhere is an error
        whatever its FECF says.
    - A frame not placed is lost, even where its bits read clean. The
        verdict fails when there are more of them than the predicted miss
        rate (`find_p_miss`) allows over the level's frames at 95 %: none, at
        every Es/N0 of this plan.
- Mapping proofs, each with its failing case: the clean noiseless trial
    scores zero errors and moves no lag (`payload_ber_mapping_clean`); one
    output dropped mid-payload loses that frame and the next is delivered
    (`payload_ber_mapping_slip`); a whole-symbol slip in a gap loses no
    frame (`payload_ber_slip_count`).

## 5. Per-frame record (the raw data; the decision metric)

One row per frame (period), per trial, per SNR:
trial, snr_db, frame, t_start_s, scored (0/1), reason, n_payload_bits (the
TC frame's bits), n_errors, n_first_bits, n_first_errors, n_first_mapped,
octets and period_len (so the record holds how many periods of each length
a trial carried), n_acq_bits, n_acq_errors, n_acq_mapped, longest_error_run,
sync_flag_frac, floor_n_Pb (n_payload_bits times Pb at the
measured Es/N0, from dp_ber_theory_ser), lag_lock, lag_frame, lag_flag,
err_if_complemented, polarity_resolved, drift_chips, sync_time_s, noise_seed,
channel draw (f0, rate, fc, frame_off), box, build SHA, harness SHA, command;
and (rev 4) n_slips, slip_net and gap_drift from the strobe trace,
delivered, payload_errors (read as §6 says, undelivered bits errors),
start_errors (the start sequence at the frame's lag), pre_decl and
inverted (§6), aligned (0 refused, 1 detected, 2 read between its
neighbors) and late (symbols behind the prediction), findable (its opening
comes after the lock), found, found_lag, found_right and fecf; the header
carries t_decl_s, inv_lock, find_false and find_p_miss.

The complement column shows whether the bits scored better inverted, so an
inverted lock reads as an inversion and not as noise (item 2).

## 6. Polarity (item 2)

The receiver resolves its own polarity: the code-only reference declares
it in a frame's code-only gap (#3582), and the trial records when
(`t_decl_s`). The bits are scored AS DELIVERED from the declaration on, so a
180 degree output after it counts as errors. "Modulo BPSK sign" is NOT the
convention of this plan.

- A scored frame that starts after the declaration is read as delivered.
    Inverted, it is LOST, and its `inverted` column is 1: the receiver's
    fault, which the run must show never happens.
- A scored frame that starts before the declaration (`pre_decl`), or in a
    trial that never declares, is read in either polarity, as a deframer
    searching for its marker in both until polarity is known would. It is
    delivered if either reading holds k(n).
- Two of the acceptance's zeros (§3) are here: no frame inverted after
    the declaration, and no trial that never declares. The summary
    also counts the pre-declaration frames and gives the latest declaration
    against T0; when every declaration precedes T0 that column is all
    zeros, and the summary says so.
- Before the declaration the outputs carry whatever polarity the carrier
    loop locked to. `agree_lock` (the header) is its sign over the first
    second after lock, the premise of the pin on a trial that starts
    inverted; it orients nothing.

## 7. Summary per SNR (a summary, not the raw record)

First (rev 4): frames sent, delivered, the error rate over delivered frames
with its interval, and the start sequence's exact and within-2 reads
against their expectation. Then:

Errors, bits, BER with a 95% interval, next to the theory BER. The
interval is a cluster bootstrap over TRIALS (10,000 resamples, ratio of
sums, seeded): errors cluster within a trial (a lost frame is a block of
errors, a slip is a burst), so an interval over bits or frames would be far
too narrow.

Theory: dp_ber_theory_ser takes Es/N0 LINEAR, not dB (a known trap in this
tree). Pin it: esn0_lin = 10^(dB/10). Sanity values for BPSK (Eb/N0 = Es/N0
at one bit a symbol):

- 4 dB: Pb ~ 1.25e-2 (uncoded BPSK at 4 dB)
- 10 dB: Pb ~ 3.9e-6 (Q(sqrt(20)))
    A dB-for-linear mistake would show as a value wildly off these.

A second table holds the acceptance (§3). It lists the lost frames under
T0 alone, then splits them at each trial's sync, with the seeds of those
before it. It also gives sync's p50 / p95 / max, the trials synced and
declared after T0, the `no_output` frames after sync, the trials never
synced, and each level's verdict. The verdict names every nonzero count,
one `FAIL` line each, and the summary exits 1 on FAIL. Four pins hold the
rule in `test_summarize_payload_ber.py`: a frame lost before sync passes;
one lost after sync fails; a trial that syncs and then goes silent fails;
and a trial that never syncs fails, though it scores no frame.

## 8. Trial length against the question (item 5, amendment B)

Each trial: 20 s draw (rev 4; 5 s before). A period averages 4,547 symbols
(1.52 s) and 4,128 scored TC bits, and its length varies, so the number of
complete post-T0 periods a trial holds varies too. Estimated from those
averages, not measured; the run's own `frames` column is the measurement:

- Periods after T0 = 1.333 s that end by 20 s: about 11 on average
    ((20 - 1.333) / 1.52, less the one the trial end cuts off).
- Scored bits per trial: about 45,000; per SNR, 100 trials, about 4.5
    million.
- First-N bits per trial: about 650.

This sizes the BER: at 10 dB (about 3.9e-6) that is about 18 errors.

This does NOT size a grace period. With zero drop events in about 400 s, the
95% upper bound on a drop rate is about 3/400 = 7.5e-3 per second. A grace
period needs a longer-trial arm to see the burst-length distribution.

Per SNR summary (beside the BER, amendment C): the number of post-T0
no_output frames. A lost frame is the worst payload outcome, and a summary
without it overstates the receiver.

## 9. Sub-chip coverage (item 9)

Clock drift over a trial, in chips:
drift_chips = chip_rate * (f0 * T + rate * T^2 / 2) / fc, with T = 5 s.
Recorded per trial. Where |drift_chips| < 1, the sub-chip phase is NOT swept
for that trial; coverage is measured per trial, not assumed.

## 10. Provenance (item 10)

Every row carries harness commit, build SHA, box, command, seeds, channel
draw and noise seed. No citation until the DTTL build from 3b-ii is the one
that ran. Runs on the exp build are labelled NOT CITABLE.

## Launch

One arm, undisturbed: seeds 980000-980049 on swiftgo-ai9465 and
980050-980099 on cachyos-x8664-ai465, both GCC 16.2.1, `SECS=20`, no
TRIAL_ARGS, each box running nothing else. Before the shards: one seed run
on both boxes, its record byte-identical. The committed record is one CSV
row per trial (`summarize_payload_ber.py --per-trial FILE`), the two
MANIFESTs, the command and the summary table, under
`lock_trials/data/dttl20s/`; the per-period records stay on the boxes.

Each box runs `run_payload_ber_shard.sh OUTDIR FIRST LAST` over its seed
range, with LT_HOST, LT_HARNESS_SHA and LT_BUILD_SHA set (SECS for the trial
length, TRIAL_ARGS for an arm); the trial refuses without them, and refuses
an `--fc` other than 2.2 or 2.8 GHz. Each shard writes a MANIFEST naming its
box, compiler, commit, seeds and arguments. Shards from two boxes pool only
after one seed's record is byte-identical on both. `summarize_payload_ber.py DIR...`
prints both tables and the verdict, and refuses records that mix harness, build, T0 or trial
length, or repeat a (seed, dB) pair. `--judge FILE` prints the second
table and the verdict from a committed per-trial CSV. The citable run is on the assembled
train's head.
