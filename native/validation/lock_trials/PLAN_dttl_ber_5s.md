# DTTL payload-bit errors per frame, 5 s trials, 4/6/8/10 dB (plan, rev 3)

Status: rev 3, amendment D folded in (12-06). Not citable until the run is
on a pushed build with DTTL as the declared detector (3b-ii) and polarity
resolved (#3580). DTTL only: the Gardner arm is dropped by owner direction
(12-06). Harness: `payload_ber_trial.c`, summary:
`lock_trials/summarize_payload_ber.py`, launcher:
`lock_trials/run_payload_ber_shard.sh`.

**The trial's frame.** It is a 275-symbol gap and 725 random payload
symbols, with no acquisition or start sequence and no TC frame, so its
first-N figure is an upper bound on the recovery error of a real 415 period,
whose 128-symbol dot pattern precedes every frame. The link's data is
coded, so every figure here is the channel-symbol error rate the decoder
sees, not a delivered-data BER.

## 1. Channel parameters (drawn per trial from the trial RNG)

| parameter              | range                                            | source                                                        |
| ---------------------- | ------------------------------------------------ | ------------------------------------------------------------- |
| Doppler offset f0      | uniform, +/-1500 Hz                              | DP_CCSDS_415_SPAN_HZ, native/inc/doppler/ccsds/ccsds_415.h:77 |
| Doppler rate magnitude | uniform, [0, 11] Hz/s                            | DP_CCSDS_415_R_ENV_HZ_S, ccsds_415.h:83                       |
| Doppler rate sign      | +/- equal probability                            | trial RNG                                                     |
| Carrier fc             | 2.2 or 2.8 GHz, 50/50                            | block design                                                  |
| Start offset           | frame_off uniform 0..999 symbols, chip-quantised | native/tests/dp_air_test.h:337                                |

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
- sha256 dttl5s/2p2/lock_trials_dttl5-2p2.csv = af38bfa81c7fafc60b117ae5926b77a55b07ab0a85653891f2d4263a3f7051cc
- sha256 dttl5s/2p8/lock_trials_dttl5-2p8.csv = 02149939087d840c6312bc5be2273ce56189bd3d06565404b999488fa3219f66
- command: v = first_up_s of rx.demod.sync.locked over both CSVs (100 rows,
    non-empty); p95 by linear interpolation at (n-1)\*0.95 -> 1.167 s; T0 = 4
    frames = 1.333 s. The provisional DTTL sweep (seeds 980000-099, 12-06)
    had no trial sync after T0: the latest sync was well inside it.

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
Inside a frame nothing is trimmed: the first payload symbols after the
code-only gap count like any other. That is the owner's recovery criterion
(12-06: the loop carries its state through the gap, which has no
transitions and so no timing feedback, and the next frame's opening pulls
it back), and it is measured directly:

- Per frame, the record holds the bits, errors and mapped count of the
    first N payload symbols. N is one decay time of the demodulator's timing
    loop: `dp_loop_filter_settle_time(bn, zeta, 1/e)` at
    ASYNC_DSSS_RX_DEMOD_BN_TIMING and \_ZETA, 59 symbols. The full 2 % settle
    (778.5 symbols) is longer than the 725-symbol payload and cannot split a
    frame.
- The summary prints the first-N error rate beside the rest of the frame's,
    each with an interval over trials, every trial in its own orientation.
    The criterion holds when the first is no worse than the rest.
- Its failing case: `--gap-kick D` offsets the timing integrator over
    truth symbols 20-255 of each post-T0 frame's opening, a drift of D
    symbols the DTTL cannot see. Two gates hold it on one 20 s, 4 dB trial
    (seed 980006): `payload_ber_recovery` (undisturbed, first-N / rest
    \<= 1.5) and `payload_ber_gap_kick` (D = 0.3, first-N / rest > 1.5).
    Measured on seeds 980003-007: 1.01 to 1.27 undisturbed, 1.95 to 2.6
    disturbed. One disturbed trial in five lost the whole trial instead
    (BER near 0.5 throughout).

## 4. Mapping (defined, not left to the receiver)

- Truth symbol index s maps to a receiver output index s + lag, where lag is
    fixed per trial at lock.
- Per frame, the lag the frame would choose is also recorded. A frame whose
    lag differs from the lock lag is flagged, so a slip shows as a burst and is
    never silently re-aligned.
- Mapping proof: the whole-frame decision check on ONE noiseless trial must
    PASS on the clean mapping and FAIL on the same trial with a one-symbol slip
    injected. One passing trial proves nothing without the failing one.

## 5. Per-frame record (the raw data; the decision metric)

One row per frame, per trial, per SNR:
trial, snr_db, frame, t_start_s, scored (0/1), reason, n_payload_bits,
n_errors, n_first_bits, n_first_errors, n_first_mapped, longest_error_run, sync_flag_frac, floor_n_Pb (n_payload_bits times Pb at the
measured Es/N0, from dp_ber_theory_ser), lag_lock, lag_frame, lag_flag,
err_if_complemented, polarity_resolved, drift_chips, sync_time_s, noise_seed,
channel draw (f0, rate, fc, frame_off), box, build SHA, harness SHA, command.

The complement column shows whether the bits scored better inverted, so an
inverted lock reads as an inversion and not as noise (item 2).

## 6. Polarity (item 2)

Score the bits AS DELIVERED. The receiver's own polarity resolution is what
downstream gets, so a 180 degree lock counts as errors. The complement is
recorded per frame. "Modulo BPSK sign" is NOT the convention of this plan.
Whether the receiver resolves polarity at all is to be measured in the
first runs and stated; until then the plan makes no claim.

## 7. Summary per SNR (a summary, not the raw record)

Errors, bits, BER with a 95% interval, next to the theory BER. The
interval is a cluster bootstrap over TRIALS (10,000 resamples, ratio of
sums, seeded): errors cluster within a trial (an inverted trial is ~100%
errors, a slip is a burst), so an interval over bits or frames would be far
too narrow.

Until #3580 resolves polarity, about half the trials lock inverted. A trial
is called inverted only when its complemented BER is below 0.25; anything
else that is not upright is `ambiguous` and is never treated as a sign flip.
The diagnostics `ber_noninv` (the headline over trials not inverted, with
the implementation loss it implies) and `ber_inv_c` (inverted trials
complemented) say what is left once polarity is resolved; neither is a
"modulo sign" score.

Theory: dp_ber_theory_ser takes Es/N0 LINEAR, not dB (a known trap in this
tree). Pin it: esn0_lin = 10^(dB/10). Sanity values for BPSK (Eb/N0 = Es/N0
at one bit a symbol):

- 4 dB: Pb ~ 1.25e-2 (uncoded BPSK at 4 dB)
- 10 dB: Pb ~ 3.9e-6 (Q(sqrt(20)))
    A dB-for-linear mistake would show as a value wildly off these.

## 8. Trial length against the question (item 5, amendment B)

Each trial: 5 s draw. Frames are 1000 symbols at 3000 sym/s = 0.333 s, and
the start offset shifts the frame grid per trial, so the number of complete
post-T0 frames per trial is about 10, not a fixed count:

- Frames after T0 = 1.333 s that end by 5 s: about 10 on average.
- Payload symbols per frame: 1000 - 275 = 725.
- Payload bits per trial: about 10 x 725 = about 7,250.
- Per SNR: 100 trials, about 725,000 payload bits.

This sizes the BER: at 10 dB (about 3.9e-6) that is about 3 errors, so the
10 dB interval is wide.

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

Each box runs `run_payload_ber_shard.sh OUTDIR SEED...` with LT_HOST,
LT_HARNESS_SHA and LT_BUILD_SHA set; the trial refuses without them, and
refuses an `--fc` other than 2.2 or 2.8 GHz. `summarize_payload_ber.py DIR...`
prints the table and refuses records that mix harness, build, T0 or trial
length, or repeat a (seed, dB) pair. The citable run waits for 3b-ii and
#3580 on a pushed build.
