# DTTL payload-bit errors per frame, 5 s trials, 4/6/8/10 dB (plan, rev 2)

Status: DRAFT, revised for ml-reviewer's ten points. Not citable.
DTTL only. The Gardner arm is dropped by owner direction (12-06): the
receiver to ship is DTTL. Runs only on the exp build until 3b-ii builds.
Harness: harness/lock-trials-main. The C per-trial mode is NOT YET WRITTEN.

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
    frames = 1.333 s. Expect about 5% of 4 dB trials to sync after T0, hence
    post-T0 no_output frames in the summary.

A frame is SCORED only if it is complete (amendment B):

- truth start >= T0 AND truth end \<= trial end (5 s).
- A frame cut off by the trial end is unscored with reason "truncated".

After T0 (amendment C), the receiver's sync flag does not choose the set:

- Every complete post-T0 frame for which the receiver delivered output
    mapped to it is scored, whatever its sync flag says.
- sync_flag_frac is recorded per frame: the fraction of the frame's symbols
    with rx.demod.sync.locked high. It is a column, not a filter.
- A frame with NO mapped output is unscored with reason "no_output". It is
    never written as errors = 0.
- Pre-T0 frames are unscored with reason "pre-T0".
- Sync time per trial is recorded beside the set. Trials that never sync are
    counted, and kept in the CSV.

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
n_errors, longest_error_run, sync_flag_frac, floor_n_Pb (n_payload_bits times Pb at the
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

Errors, bits, BER with a 95% interval over frames, next to the theory BER.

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

Blocked on: (1) the C per-trial mode, not written; (2) 3b-ii, not built;
(3) ml-reviewer check of the mode's SHA against this plan (the reviewer has
cleared the plan at rev 2 with amendments A-C folded in here).
