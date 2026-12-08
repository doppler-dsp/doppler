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

### What it reads

The front end's band keeps a fraction ρ of the correlation, and the genie's
loss against theory is the band's, 20 log10 (1 / ρ). The noise is white at
the receive rate and the replica's power is the same, so nothing else
enters.

On the trial's air ρ is not one number. The drawn Doppler slides the chips
across the sampling grid, and ρ cycles with it. Noiseless, on seed 980000,
in 64-symbol means, it runs between 0.9529 and 0.9624 at 2.2 GHz and
between 0.9133 and 0.9262 at 2.8 GHz, with a period of about 1,090 symbols.
That cycle is the whole of the sums' noiseless spread, 0.36 % and 0.50 % of
the mean. Two other candidates carry almost none of it:

- the symbol's edges: the mean over symbols with no, one or two data
    transitions beside them differs by 0.03 %;
- the stretch of code a symbol covers: its chip-transition density
    correlates with its ρ at r = −0.06 and −0.16.

A trial's ρ is its average over the cycle: 0.9572 to 0.9596 at 2.2 GHz and
0.9192 to 0.9202 at 2.8 GHz over the seeds read, so each pin takes its own
seed's. With the Doppler set to zero the phase holds still at the floor,
0.952931 and 0.913427. Those are `test_dp_air.c` item 6's 0.9529 and 0.9134,
whose emitter has no Doppler, so the two despreaders agree. The trial prints
ρ on its `genie:` line. The cycle, its floor and the two candidates were
read with temporary edits to the trial that are not committed. They are a
record of where the spread comes from, not a claim anything runs.

### The interpolation

Calling the truth and a `sin`/`cos` on every sample doubles a trial's run
time. The truth is smooth across a 4096-sample block, so the genie reads it
at the block's two ends and interpolates between them
(`pbt_genie_block()`):

- the transmitted chip count linearly, its symbol by the synth's own clock
    (`dp_air_chip_symbol_from()`), and its place in the code stepped from the
    last chip's;
- the carrier by a phasor stepped at the block's mean frequency. Linear
    across a block, the phase is off by at most `rate h² / 8`, 1.9e-7 cycle
    (1.2e-6 rad) at `DP_CCSDS_415_R_ENV_HZ_S`.

The per-sample form stays as the definition, and `--genie-check` runs both.
On the band pin's seed every decision is identical, and the largest sum
differs by 5.75e-7 of the mean. The interpolated genie adds 12 % to a trial
(2.13 to 2.38 s on swiftgo at 5 s, 7.89 to 8.84 s at 20 s).

### What each trial writes, and the summary

Per frame, the record carries the genie's errors over the TC frame's bits
(`genie_errors`), whether or not the receiver synced. The summary's third
table gives, per Es/N0 (`summarize_payload_ber.py`, "The genie"):

- the genie's BER over the headline's set, with its cluster-bootstrap
    interval over trials;
- its loss against theory, in dB, with its interval: the channel's
    calibration;
- the receiver's loss against the genie's on the delivered frames' bits,
    with one bootstrap for both: the receiver's own. It is the cited figure
    once the run is on the final receiver (#3586 part 2, with #3585).

### Pins

The genie rides on runs the trial already makes, except one. Each failing
case below was run and goes red.

- **Noiseless, every decision right** (`--assert-genie-clean`, on
    `payload_ber_mapping_clean` at 2.2 GHz and `payload_ber_polarity_window`
    at 2.8 GHz): zero errors, and the quadrature's rms under
    `PBT_GENIE_TOL`, 1e-3, of the mean. It reads 7.0e-7 and 1.8e-7. Failing
    cases: the chip read one late (every bit wrong); the carrier conjugated
    (half wrong); the carrier off by 0.01 cycle (no error, quadrature
    0.063).
- **The band's loss, in noise** (`--assert-genie-loss L`, at 4 dB, on
    `payload_ber_recovery` at 2.2 GHz and the new `payload_ber_genie_band` at
    2.8 GHz). The pin reads `mean² / (2 sd²)` over the TC symbols of every
    complete frame from T0. It holds that within 3σ of L, the band's loss
    from the seed's own noiseless ρ: 0.376 dB (980004) and 0.731 dB
    (980045). The pin's σ is the delta method's,
    `(10 / ln 10) √(4 / (n R0) + 2 / n)`, at the `R0 = 2 · 10^((Es/N0 − L)   / 10)` the claim predicts. At the R read, a broken genie (R near 0) has
    no bound on its σ and passes. Read: 0.353 dB (3σ 0.106) and 0.775 dB
    (3σ 0.240). Failing case: the emitter 0.83 dB under its stated C/N0,
    the noise amplitude 1.1 times what the Es/N0 says, which reads 1.179
    and 1.603 dB.
- **The interpolation** (`--genie-check`, on `payload_ber_genie_band`):
    one decision on every symbol, and every sum within `PBT_GENIE_TOL` of
    the mean. The tolerance admits the phase bound above and one sample
    landing on the neighboring chip at a chip edge (two samples of about
    3,667, 5.5e-4). Failing case: the chip count's slope across the block
    dropped.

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
    detector's figure `F = S_e(0) / Kd²` at the Es/N0. DTTL's `F` is
    measured open loop at each plan the receiver builds by
    `validate_ratesync_pulse_model`, in rows keyed by `sps`
    (`ratesync-timing.md`, "DTTL at the receiver's plans"). At `bn` 0.005
    it predicts an rms of 0.0416, 0.0333, 0.0263 and 0.0209 symbol at 4, 6,
    8 and 10 dB at the 415.1-B-1 point's (sps 4, m 4), and 0.0434, 0.0341,
    0.0269 and 0.0214 at (sps 8, m 8). The loop divides by DTTL's measured
    slope (Kd/slope 1.0027 at both), so that is the loop's own prediction.
    The model's input is the rectangle in white noise at `sps` samples a
    symbol. The receiver's demodulator input is the DLL's partials
    resampled to `sps` a symbol, so the meter also says how close that
    model is.
- **The bound.** For a rectangle band-limited to `N` samples a symbol the
    figure's bound is `1 / (4 N γ)` (`ratesync-timing.md`), so the variance's
    is `bn / (2 N γ)`, with `N` = 8 at the demodulator's `sps`.

It is on D9 (`async-dsss-receiver-measurements.md` §3), with the command
that printed it: the spread within trials is the prediction to within 1 %
at every level. It gates nothing; its zero is pinned on
`payload_ber_mapping_clean` (noiseless, under 0.002 symbol rms; failing
cases the half not taken off and the reference one bank sample late).

## 4. Unknowns

- **The strobe's bias over many draws.** Each 5 s trial's mean sits within
    ±0.015 symbol of zero, and noiseless it is under 0.0007. Whether a fixed
    offset sits under the loop's slow wander needs more trials than D9's
    eight; the 400-trial run's timing table reads it (#3586 part 2).
- **The genie's loss over many draws.** The pins read one seed a carrier;
    the 400-trial run's third table reads it over the Doppler draws (#3586
    part 2).
