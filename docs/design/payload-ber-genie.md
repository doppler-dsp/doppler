---
description: "The payload-BER trial's two reference instruments: a genie demodulator on the trial's own air, which calibrates the channel, and a timing-error meter, which shows what DTTL's bandwidth costs"
---

# Payload BER: the genie and the timing-error meter

The payload-BER trial (`native/validation/payload_ber_trial.c`, plan
`native/validation/lock_trials/PLAN_dttl_ber_5s.md`) counts frames
delivered by `AsyncDsssReceiver`. Its delivered BER cannot yet be cited as
the receiver's loss, because nothing on the same air separates the channel's
Es/N0 calibration from the receiver (#3586). This page designs two
instruments that close that gap. Both are measurements only: neither changes
the receiver.

1. **The genie** demodulates the trial's own received samples with
    everything known from the truth. Its BER against `dp_ber_theory_ser` is
    the channel's calibration. The receiver's loss is then its BER against
    the genie's, on the same frames.
1. **The timing-error meter** reads DTTL's steady-state timing error against
    the truth. It is set beside the loop's predicted variance and the bound.
    The receiver's timing bandwidth (`ASYNC_DSSS_RX_DEMOD_BN_TIMING` 0.005)
    was chosen for Gardner, and what it means under DTTL is open
    (`async_dsss_receiver_core.c`, at the DTTL create).

## 1. Use cases

- **Cite the receiver's loss.** The certification puts the receiver 0.60 to
    0.77 dB from the BPSK bound at 4 to 7 dB
    (`src/doppler/dsss/tests/validation/async_dsss_receiver/results.md`
    §2.6). Of that, 0.39 dB is the despreading replica's correlation loss
    (#3134), and the rest is unattributed. The genie says how much of the
    rest the channel holds.
- **Read the receiver frame for frame.** The genie and the receiver see the
    same samples, the same noise and the same frames. The difference between
    their errors on one frame is the receiver's, with the channel common to
    both.
- **Size the timing loop.** The meter gives DTTL's timing variance at the
    shipped `bn`, in symbols², at 4, 6, 8 and 10 dB. That is the evidence a
    re-derivation of `bn` for DTTL starts from.

## 2. The genie

### What it is

For each receive sample `k`, the truth (`dp_air_truth()`, `dp_air_test.h`)
gives the chip the emitter is sending (`code_chips`), the carrier phase the
channel applied (`car_cycles`) and the symbol that chip carries (`symbol`).
The genie despreads the sample by that chip under `1 − 2c`, de-rotates it by
that phase, and adds its real part into that symbol's sum. It decides each
sum with `mpsk_bpsk_bit()`, the library's one decision under `1 − 2b`. It has
no loop, no lag and no polarity question. The symbols are the truth's.

It is the receiver's despread with every estimate replaced by the truth:
the same air, a chip-rectangle replica like the DLL's, the decision the
receiver makes. What it keeps that the receiver also has is the band.

### Why not the DLL's partials

The DLL (`dll_core.h`) despreads per sample and dumps per code-period
segment. A symbol is about 1072 chips and is not aligned to the code period,
so its edges fall inside partials. Summing whole partials into symbols would
mix each edge partial's two symbols, a loss the genie must not have. The
DLL test's own genie (`test_dll_core.c`, "genie symbol despread on the
partials") does that, and is right for what it checks, data recovery.

### Reuse, and what is new

Reused: the scene and its truth (`dp_air_t`, `dp_air_truth()`), the trial's
own received block, `mpsk_bpsk_bit()`, the trial's symbol classes and frame
scoring, and `dp_ber_theory_ser()`. New: the per-sample multiply and
accumulate, a few lines. No library object despreads by a truth given per
sample, and one is not built for this: the genie exists only where the truth
does, in the harness.

### What it should read

The front end's band keeps 0.953 of the correlation in amplitude at 2.2 GHz
and 0.913 at 2.8 GHz: 0.42 and 0.79 dB in power. That is derived from
`test_dp_air.c`'s despread check, not measured in noise. The noise is white
at the receive rate and the replica's power is unchanged, so the genie's
loss against theory is expected at those values. A genie that reads far from
them is examined before anything is built on it.

WIP, 2026-12-08, to be settled before landing: on the trial's air the
genie measures the band's correlation noiselessly at 0.9576 (2.2 GHz) and
0.9197 (2.8 GHz), 0.376 and 0.727 dB. `test_dp_air.c` item 6 prints 0.9529
and 0.9134 today. Its own statistic, the mean of |sum| over count per
symbol, reads 0.9576 and 0.9197 on the trial's air. So the two despreaders
agree, and the difference is the stimulus: the test renders
`dp_s415_emitter()`'s default (PRBS data, the fixed code-only window, no
Doppler) over 284 symbols, and the trial renders 415.1 periods.

The genie and the receiver also share the symbol edges. A chip's band
spreads it across the edge, so the samples there carry a little of both
symbols. That is about one chip of 1072, and it is in the noiseless spread.

### Its cost, and the interpolation

Calling the truth and `sin`/`cos` on every sample doubles a trial's run
time. The truth is smooth across a 4096-sample block: the code phase is
linear to the channel's dilation, and the carrier's curvature over a block,
`rate Δt² / 2`, is 7.6e-7 cycle at the 415.1 envelope's 11 Hz/s
(`DP_CCSDS_415_R_ENV_HZ_S`). So the genie
reads the truth at each block's two ends, interpolates the code phase and
the carrier phase between them, and steps the carrier by a phasor. It is
proven against the per-sample form on a seed set: every decision identical,
every sum within a stated tolerance.

### The record, and the summary

Per frame, the record gains the genie's errors over the TC frame's bits
(`genie_errors`). Every complete frame after T0 is read by the genie,
whether or not the receiver synced. The summary adds, per Es/N0:

- the genie's BER over the scored frames, with its cluster-bootstrap
    interval over trials;
- its loss against theory, in dB, with its interval: the channel's
    calibration;
- the receiver's loss against the genie: the receiver's own, the cited
    figure once the run is on the final receiver (#3586 part 2, with #3585).

### Pins

- **Noiseless, every decision right.** A noiseless 5 s trial at 10 dB:
    zero genie errors, and the quadrature sum is a stated fraction of the
    in-phase one. Failing cases: the chip read one chip late, and the
    carrier de-rotated the wrong way. Each must go red.
- **The band's loss, in noise.** A seeded trial at 4 dB per carrier: the
    genie's loss against theory, from its own mean and spread, sits within
    the estimator's interval of the derived 0.42 and 0.79 dB. Failing case:
    the replica's chip sign flipped on half the code.
- **The interpolation.** The interpolated genie and the per-sample one agree
    on a seed (the check above), as a test.

## 3. The timing-error meter

### What it reads

The trial already places every strobe the receiver emits on the truth (its
`rx.sym.t` trace): a position in transmitted symbols, 0.5 within its symbol
when on time. The meter's timing error is that position less 0.5, in
symbols, read only where it means something:

- strobes in the TC frame's and the acquisition sequence's symbols, where
    the data has transitions, of scored frames after the trial's sync;
- not in the gap, where DTTL sees no transition and coasts. The gap is
    `gap_drift`'s, already recorded.

Per trial: the count, the mean and the variance about the mean. A mean is a
bias, and it is reported apart from the variance.

### What it is set against

- **The loop's prediction.** A loop of noise bandwidth `bn` has timing
    variance `2 bn S_e(0) / Kd²` (`ratesync-timing.md` §9.4), with the
    detector's figure `F = S_e(0) / Kd²` at the Es/N0. DTTL's `F` is not
    tabulated. It is measured open loop as the Gardner and derivative rows
    were (`validate_ratesync_pulse_model`), or taken from Simon and Lindsey's
    closed form for the DTTL on the rectangle. Which one is an open choice
    (below).
- **The bound.** For a rectangle band-limited to `N` samples a symbol the
    figure's bound is `1 / (4 N γ)` (`ratesync-timing.md`), so the variance's
    is `bn / (2 N γ)`, with `N` = 8 at the demodulator's `sps`.

It goes on D9 (`async-dsss-receiver-measurements.md`) as measured, with the
command that printed it. It gates nothing.

## 4. Unknowns

- **The genie's loss in noise.** Derived at 0.42 and 0.79 dB; measured by
    the first run.
- **DTTL's figure `F`** at the receiver's `sps` and Es/N0: measured open
    loop, or the closed form. Without it, the prediction is not drawn.
- **The strobe's bias.** Whether the on-time strobe sits at 0.5 or off it
    by a fixed amount (the cascade's delay).
- **The trial's run time** with the interpolated genie, against the
    budgeted rows (`scripts/.validation-time-budget`).
