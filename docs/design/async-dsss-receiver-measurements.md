---
description: "the dated runs behind the design page under the same section numbers: the receiver at the 415.1-B-1 point and the rounds before it (§4), the pool's lock, arrival and cost runs (§6, §9), the pinned bench and the search profile, and every step of the receiver's build (§12)"
---

# AsyncDsssReceiver and AsyncDsssPool — the measurement record

*The dated record behind [the design page](async-dsss-receiver.md): the
receiver at the 415.1-B-1 point under §4, the pool's runs under §6 and §9, then what each step of its old §12 measured, in the order it was measured, with the
numbers, the wrong guesses and what corrected them. The design page
states what is; this page is why. Section numbers are shared — a `§12.17`
cited in an issue, a harness or a code comment is the same entry here and
there — and nothing is rewritten after the fact: a later entry corrects an
earlier one in its own words (§12.18 corrects §12.17's attribution of the
40 dB-Hz doubles, for example). Every number comes from a harness under
`native/validation/`, `native/benchmarks/` or a test under `native/tests/`;
the entry names it.*

**Step numbers.** Code and issues cite the step list this record was measured
against, which the design page's §12 held until 6c732291f removed it. The map:
step 1 is §12.2; steps 2–4 are §12.6; step 6 is §12.3; step 7 is §12.14 and §12.17;
step 8 is §12.1 and §12.17; step 11 is §12.7; step 12 is §12.9; step 13 is §12.8.

## 4. The receiver at the 415.1-B-1 point

*The runs behind §4.2 to §4.4 of the design page: measured 2026-11-15 on
main `f34f70027` with scratch patches, none in the tree, five seeds a cell.
The design page states the results at the specification point the owner
set, 3,000 sym/s at a 4 dB floor. These entries keep, verbatim, what the
page carried before that rewrite, at
[`0061ac803`](https://github.com/doppler-dsp/doppler/blob/0061ac8032c424b02af89232f3f53fbca49f1d79/docs/design/async-dsss-receiver.md): the points the
receiver was measured at before this one, the rounds at the 3 dB floor and
at 7,000 sym/s, and the alternatives that were measured and not proposed.
A section reference inside them is to the page at that commit.*

### 4.2 What was measured (2026-11-15) — the earlier points, and the receiver as built at the 415.1-B-1 point

**The earlier points**, as the design page's §1.3 gave them:

Two earlier points carry most of the measured numbers on this page.

**The 5 Mcps point** is where the pool and its search were sized (§5–§9):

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
dB-Hz. The default data-free block is 167 ms, 814 whole epochs.

Two of those are derived. **500 Hz/s** is set against the LEO nadir-pass
figure `f_dot_max = (f_c/c)·(v²/h)`, about 579 Hz/s at 2.5 GHz and 800 km;
the engine's coherent depth is sized from the bound (§2.1). **5 dB** is the
floor the receiver was held to: its BER is under 5% at 5 dB and over 10% at
4 dB, with the self-referenced EVM and the blind M2M4 SNR agreeing
(`_test_awgn_esn0_floor` in
`native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c`, at the
3.069 Mcps point, at the levels as labeled; below). §3.3 gives how far that
BER sits from the bound.

**The 3.069 Mcps point** is the receiver's
[certification record](https://github.com/doppler-dsp/doppler/blob/v0.93.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md):
23 of 23 limits at 3.069 Mcps and 2,700 sym/s, two samples a chip, on
continuous random data with no data-free block, `carrier_freq_hz` 0, and a
search over ±3 kHz (±1/T_E). It covers that point and no other: not the
415.1-B-1 point's chip rates, neither case of §1.5, not the data-free gap,
and not the coupling of code to carrier (§1.6), which `carrier_freq_hz` 0
turns off. The C test that pins its 5 dB floor, `_test_awgn_esn0_floor`,
adds 3 dB less noise than its label
([#689](https://github.com/doppler-dsp/doppler/issues/689)); at its true
5 dB it does not decode random data
([#3080](https://github.com/doppler-dsp/doppler/issues/3080)).

**The code loop and the demodulator's carrier loop are sized to a loop SNR
of at least 20 dB at the floor.** `rho(dB) = Es/N0(dB) − 10·log10(2·bn)`,
with `bn` normalized to the loop's own update rate so the rate cancels,
gives `bn ≤ 0.0158` at 5 dB. The Dll ships at `bn` 0.002
(`DP_ASYNC_DSSS_RX_DLL_BN`) and MpskReceiver's carrier loop at 0.01. The code
loop's per-epoch SNR is Es/N0 over `epochs_per_symbol`, 1.63 at the 5 Mcps
point, inside the same bound. The carrier loop (correction before
despreading, error formed after) is wider, 0.04
(`DP_ASYNC_DSSS_RX_BN_CARRIER`): pull-in and the 500 Hz/s ramp set its width,
not jitter (§4). There is no FLL. `bn` does not set the floor: sizing a
loop for steady-state jitter and pulling one in from a coarse estimate are
different problems, and §4's refining stage answers the second. At the
415.1-B-1 floor of 3 dB the same rule asks for `bn ≤ 0.010`.

**The gap at the 3 dB floor, and the frame the runs used**, from the design
page's §1.4:

These are the model's numbers, not a detection measured at the band edge,
and the gap's length is open (§1.7). The search does not hold its dwell
`K·D` inside a gap today (#3082). The same rule at the earlier 3 dB floor
gave 367 symbols (D 96), which §4.2 and §4.3's first two rounds used; the
third round uses 275. All rounds run a data clock 1 ppm fast, and all
predate the header: their frame was the data field and a CRC-16 over it
alone, 5 octets shorter than the transfer frame above, with the same
acquisition sequence and start sequence.

**Faster symbols**, from the design page's §1.5:

**Faster symbols were an experiment.** At 7,000 sym/s an epoch holds 1.75
to 2.23 symbols, no code-period window is free of a transition, and the
code loop's symbol-scale look shrinks to one partial. `create()` accepts it
(the chain asks only that the symbol rate not exceed the chip rate), and
`steps_max_out()` is not a bound above one symbol a code period
([#2469](https://github.com/doppler-dsp/doppler/issues/2469)). What the
receiver did there is in the dated record (§4.2, §4.3).

**The receiver as built at the 415.1-B-1 point**, the design page's §4.2:

This is a dated record, kept as an index: measured 2026-11-15, before the
owner fixed the point at 3,000 sym/s and a 4 dB floor, so its case H and
3 dB rows are the experiments that ruling set aside. It is the receiver as
built, on §1.4's stimulus rendered with shipped tools, the
Doppler verified in every run. The numbers and their tables are on the
issues each row names.

| what                               | result                                                                                                                                                                                                                                                             | record                                                                                                                   |
| ---------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------ |
| the stimulus                       | builds with shipped tools and no new code; a frame on a continuous source, and Doppler through `Synth.steps()`, are dropped without a word                                                                                                                         | [#3083](https://github.com/doppler-dsp/doppler/issues/3083), [#3091](https://github.com/doppler-dsp/doppler/issues/3091) |
| Es/N0 in the 11 MSa/s capture      | 0.06 to 0.17 dB under the source's, mostly the capture's bandwidth                                                                                                                                                                                                 | none; where Es/N0 is defined is open (§1.7)                                                                              |
| the timing detector alone at 3 dB  | Gardner and the DTTL tie at the contracted level; over-driven, Gardner loses frames and the DTTL does not                                                                                                                                                          | [PR #3087](https://github.com/doppler-dsp/doppler/pull/3087)                                                             |
| the level into the timing loop     | 0.50 to 0.63 of the contracted level: cold, not hot                                                                                                                                                                                                                | [#3079](https://github.com/doppler-dsp/doppler/issues/3079)                                                              |
| case H                             | a wrong hand-over in every noise-free run: the code loop's output level collapses on the acquisition sequence, which then wins the Doppler refine; the receiver recovers only with `reacquire`, about 2 s a bad attempt                                            | [#3089](https://github.com/doppler-dsp/doppler/issues/3089), [#3092](https://github.com/doppler-dsp/doppler/issues/3092) |
| case L, the static band edge, 3 dB | carrier half-cycle flips, 18 to 38 in a cell of five runs; 1.7 to 3.3 dB of loss between them; the carrier loops move first                                                                                                                                        | [#3090](https://github.com/doppler-dsp/doppler/issues/3090)                                                              |
| case L under 400 Hz/s              | the carrier loop (correction before despreading, error formed after) often fails to pull in: the refine's error in the scene (sd 57 to 121 Hz, biased negative) against a pull-in bound of 0.02 of the epoch rate, 63 to 80 Hz; nothing hands the rate to any loop | [#3090](https://github.com/doppler-dsp/doppler/issues/3090)                                                              |
| timing slips                       | none counted in any carried run                                                                                                                                                                                                                                    | none                                                                                                                     |
| search sizing                      | the dwell `K·D` is not held inside the gap                                                                                                                                                                                                                         | [#3082](https://github.com/doppler-dsp/doppler/issues/3082)                                                              |

Ruled out on the way: an over-driven Gardner loop, whole-epoch cancellation
in the carrier loop, a 45° lag in the outer carrier loop, and a stale
Doppler estimate as the main cause.

**What stays open, by the stage that owns it.** A finding is taken to the
lowest stage that owns it and validated there on §1.4's stimulus; a stage's
certification is not repeated. `MpskReceiver`, `CarrierNda`, `RateSync`,
the correlator, `resamp` and `lockdet` have records in the
[validation log](../dev/contributing/validation-log.md); four stages have
none (§1.7).

| stage                                    | finding                                                                                                                                                               | record                                                                                                                   |
| ---------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| test tools                               | the DSSS test captures add 3 dB less noise than their label                                                                                                           | [#689](https://github.com/doppler-dsp/doppler/issues/689)                                                                |
| symbol timing                            | the loop is level-sensitive, and the receiver hands it 0.50 to 0.63 of its contracted level                                                                           | [#3079](https://github.com/doppler-dsp/doppler/issues/3079)                                                              |
| matched filter and carrier               | `MpskReceiver` and `CarrierNda` run at settings their records did not                                                                                                 | none                                                                                                                     |
| code loop                                | case H: the symbol period buys the code loop nothing at `K` = 4 (§1.5)                                                                                                | [#3089](https://github.com/doppler-dsp/doppler/issues/3089)                                                              |
| the Doppler refine into the carrier loop | residuals of hundreds of hertz against a pull-in of 63 to 80 Hz                                                                                                       | [#3080](https://github.com/doppler-dsp/doppler/issues/3080), [#3090](https://github.com/doppler-dsp/doppler/issues/3090) |
| search                                   | the dwell `K·D` is not bounded by the gap; the band edge is charged at the band's average loss, and one roll cannot tell which side of the fold a signal is on (§1.5) | [#3082](https://github.com/doppler-dsp/doppler/issues/3082)                                                              |
| receiver                                 | the code-carrier coupling has never run in a certification (§1.6)                                                                                                     | none                                                                                                                     |
| receiver                                 | `steps_max_out()` is not a bound above one symbol a code period                                                                                                       | [#2469](https://github.com/doppler-dsp/doppler/issues/2469)                                                              |
| receiver                                 | two symbol-lock detectors on one symbol stream                                                                                                                        | [#3077](https://github.com/doppler-dsp/doppler/issues/3077)                                                              |

### 4.3 What was measured (2026-11-15) — the carrier, in three rounds, and the proposal as first written

**The carrier, measured in three rounds**, the design page's §4.3:

A dated record, measured 2026-11-15: scratch patches on main `f34f70027`,
none of them in the tree, five seeds a cell. Every round runs seven scenes
(static at +1,500, −1,500 and 0 Hz; sweeps from one band edge to the other
at ±400 Hz/s; ramps from 0 Hz at ±400 Hz/s) at 2.2 and 2.8 GHz. The tables
are on #3090: [round 1](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6899249652), [round 2](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6901179061), [round 3](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6902451986), and the
code loop's [measurement](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6901486835) and [window reading](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6901708084).

**Rounds 1 and 2, at the earlier 3 dB floor, cases L and H: alternatives,
measured.** These rounds took the carrier away from the code loop:

- the carrier loop off, the correction before despreading
    frozen at the hand-over, the M-PSK loop owning the carrier;
- the search's Doppler as the hand-over, with no refine dwell;
- the code loop's rate aid held at the hand-over;
- an M-PSK `bn` wide enough for the frequency rate.

That carried 278 of 280 runs, against 155 as built. Steering the frozen
correction from the M-PSK loop's frequency carried 279: not needed (owner:
"You don't need to steer it at all"). An earlier reading, "a frozen
correction is fatal across the band in case L", is withdrawn: those runs
used M-PSK `bn` 0.010, which cannot hold 400 Hz/s at 3,000 sym/s, so the
M-PSK loop was unlocked.

What the alternatives showed, kept because they still apply if any becomes
a knob:

- **The M-PSK loop's hold limit** (owner: "The maximum sweep rate of a
    second order perfect integrator is calculable from the bandwidth"). The
    loop is `dp_loop_filter`, once a symbol, ζ 0.707: wn = 8ζ·bn / (4ζ² + 1)
    a symbol (`loop_filter_core.c:20`), ki = 4θ² / (4 + 4ζθ + θ²), θ = wn
    (`:44-50`). It holds a frequency rate up to R_max = ki · g · Rs² / 2π,
    where g is the discriminator's peak mean output. For the hard-limited
    BPSK detector of `dp_carrier_nda_disc()` that is
    g(γ) = (γ/2) · e^(−γ) · ₁F₁(2; 3; γ), with γ the symbol Es/N0. At `bn`
    0.010 the limit is 0.7 to 0.9× of 400 Hz/s, and no case L sweep or ramp
    carried. At 0.020 it is 2.8 to 3.5×, and 19 and 39 of 40 carried. At
    0.033 it is 7.5 to 9.3×, and 38 and 40 carried.
- **If that bandwidth is ever exposed**, it is derived when not given
    (owner: "The bandwidth should be derived if not given"): the larger of
    the as-built 0.010 and what `doppler_rate` needs at the symbol rate and
    C/N0. At 3,000 sym/s and 400 Hz/s that lands near 0.02 to 0.033, which
    is 15 to 17 dB of loop SNR, under the 20 dB rule of §1.3. The margin
    under the limit was never ruled.
- **With the correction frozen**, the residual reaches the sweep's full
    2,963 Hz. Case L then loses about twice the partial's sinc² at 2 to
    3 kHz, with the code loop's lock flag falling while the symbols decode.
    The lock flag's window follows the symbol rate: with `segments` above 1
    and two or more partials a symbol, the code loop's look and steer sum
    ⌊P⌋ − 1 partials coherently (`dll_core.c:1361`, `aid_look()`). The release
    reads the symbol lock (`async_dsss_receiver_core.c:1594-1598`), which
    held, so the flag falling never released a receiver. `reacquire` was
    not exercised.

**Round 3, at the specification point: the receiver as built, given a
better hand-over.** The owner: "I'm unconvinced we needed to bypass the code
loop's carrier tracking, acquisition puts it well inside its loop bw and it
should just track". This round runs case L only, with the receiver designed
at the 4 dB floor and the 275-symbol gap. Every row is the receiver as
built (the carrier loop on at `bn` 0.04, M-PSK `bn` 0.010)
except for the search's Doppler as the hand-over with no refine dwell. Rows:

- **A**: symbol-period aid on.
- **A'**: aid off.
- **C**: A', with the carrier loop's error formed from one coherent sum
    over the code-period window find_max_power already picks
    (`dll_core.c:1066-1081`), squared and halved, in place of the sum of
    squared partials (`async_dsss_receiver_core.c:812-815`). It is a scratch
    switch, `SCR_CDET`.

Cells are carried of 70, loss against the bound, and flips (clean onsets
plus frames inverted without one):

| Es/N0                 | A'                  | C                      | A                    | as built (rounds 1-2, 3 dB design) |
| --------------------- | ------------------- | ---------------------- | -------------------- | ---------------------------------- |
| 3 dB, below the floor | 43 · 2.1 dB · 99+25 | **69 · 1.2 dB · 31+1** | 44 · 1.8 dB · 108+22 | 32 · 2.1 dB · 115+21               |
| **4 dB, the floor**   | 69 · 1.3 dB · 64+9  | **70 · 1.1 dB · 4**    | 67 · 1.3 dB · 54+6   | –                                  |
| 5 dB                  | 70 · 1.2 dB · 12    | **70 · 1.0 dB · 0**    | 70 · 1.1 dB · 12     | 64 · 1.2 dB · 18                   |

- **The hand-over alone fixes everything but the flips.** First data comes
    0.07 s after arrival, the hand-over error is −0 ± 10 Hz, and A' carries
    69 and 70 of 70 at 4 and 5 dB. The owner's reason holds: acquisition
    puts the loop well inside its bandwidth, and it tracks.
- **The flips are in the data.** Counting every polarity change against the
    truth, at the floor A' has 5 in the gap, 3 on the dots and 138 in the
    data. C has 0, 1 and 7.
- **The detector is the item.** The carrier loop (correction before
    despreading, error formed after), at `bn` 0.04, measures 10.2 to 12.8 dB of
    loop SNR at the floor as built, under the ~14.5 dB where flips stopped.
    With C it measures 13.2 to 16.8 dB. A Monte Carlo of each detector matches
    every measurement to within 0.6 dB.
- **Not causes:**
    - the symbol-period aid (A against A');
    - the sample rate: a whole multiple of the code-period rate changed
        nothing;
    - blocks giving the carrier loop `segments` ± 1 partials: every block
        gives exactly `segments`.

**The proposal as first written**, the design page's §4.4 ("Proposed, not
yet built: the hand-over, and the carrier detector on the code period"):

The design statement the detector follows is the owner's, in his words,
with what was measured beside each:

| the owner                                                                                                                      | measured (§4.3, round 3)                                                                                                                           |
| ------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| "The integration window should be fixed at the epoch boundary, the segments only divide up an epoch" (epoch = the code period) | the carrier error from one coherent sum over the code-period window cuts the flips at the floor from 146 to 8                                      |
| "When no data is present it is a tone"                                                                                         | the loop holds the tone in the gap (5 of A''s 146 flips there, 0 of C's 8); with C its gap loop SNR is 16.8 / 15.4 dB at the floor (2.2 / 2.8 GHz) |

**Proposed, not yet built, and the names are not ruled**: `refine` and
`carrier_window` are placeholders (§1.7). The owner's ruling is that §4.3's
changes become constructor knobs. Nothing certified is removed: every
default is the receiver as built, so a caller who sets none gets today's
behavior bit for bit.

| knob (constructor) | type | default, as built                                                   | proposed      | what it switches                                                                                                                                                 |
| ------------------ | ---- | ------------------------------------------------------------------- | ------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `refine`           | bool | true                                                                | false         | false: the search's Doppler is the hand-over and the refine's dwell is not spent (tracking starts at the seed's sample); the `refine_*` settings are then unused |
| `carrier_window`   | enum | `partials`: each partial squared, the squares summed over the block | `code_period` | the carrier loop's error from one coherent sum over the code-period window find_max_power picks, squared and halved                                              |

`refine` false needs nothing else, and is useful alone: case H's false lock
(#3089), in the dated record.

`code_period` holds only while a symbol is at least a code period, which the
specification's case is (§1.5). In the model, at 7,000 sym/s on the dots it
loses 14.5 to 18 dB of loop SNR against today's detector. A receiver
configured outside the case keeps `partials`, and a refusal or a warning
there is part of the knob's design.

Measured alternatives, not proposed (§4.3): the carrier loop
off, the steer (not needed), and the derived M-PSK bandwidth, which keeps its
ruling should it ever be exposed. Not knobs: the symbol-period aid (no
difference), the timing detector (no difference), and gating on lock (no
gain). `K` is the existing `segments`, default 4; at 8 the prototype
slipped symbols on one seed in every scene
([#3095](https://github.com/doppler-dsp/doppler/issues/3095)).

**What is not shown:**

- Five seeds a cell, so nothing here speaks to Pd 0.999.
- `reacquire` was not exercised.
- The detector row is a scratch build (`SCR_CDET`) on `f34f70027`. It is to
    be measured again once built properly through
    [`adding-algorithms.md`](../dev/contributing/adding-algorithms.md).
- The as-built certification still covers only its own point (§1.3).
- The names are placeholders.

The order is [`adding-algorithms.md`](../dev/contributing/adding-algorithms.md)'s:
this section agreed, then declared in `objects/async_dsss_receiver.toml`,
implemented, each knob pinned in C and proven by sabotage, bound, and
§4.3's table measured again through the knobs.

## 4, moved from the design page (2026-11-17)

The runs, proposals and superseded numbers that stood on the design page's §4 until 2026-11-17, moved unchanged. Every 400 Hz/s figure is outside the use case (design page §1.8); nothing on the design page rests on one.

### 4.2 The design page's results at the specification point (2026-11-15, scratch patches)

Measured 2026-11-15 at main `f34f70027` with scratch patches, none in the
tree, five seeds a cell, seven scenes at each of two carriers; the tables
are on [#3090](https://github.com/doppler-dsp/doppler/issues/3090#issuecomment-6902451986),
and the runs that lead here are in
[the measurement record](async-dsss-receiver-measurements.md), §4.

**Conditions.**

- **The frame has no primary header.** Each period is §1.4's gap of 275
    symbols, the 128 dotted bits and EB90, then a data field of 1 to 1,017
    random octets and a CRC-16 over the data field alone: 5 octets short of
    §1.4's transfer frame. This limits the result (§4.6).
- **Stimulus:** 20 frames a run, the data clock 1 ppm fast, built with the
    shipped `Frame` → the continuous DSSS source's `data=` → `Composer`
    (its Doppler channel) → `RateConverter` to 11 MSa/s; the Doppler is
    verified in every run, and Es/N0 is set at the source (§1.7).
- **Scenes:** static at +1,500, −1,500 and 0 Hz; sweeps from one band edge
    to the other at ±400 Hz/s; ramps from 0 Hz at ±400 Hz/s; each at 2.2
    and 2.8 GHz, for 70 runs a cell.
- **Receiver:** `AsyncDsssReceiver`, m 2, `segments` 4, `sps` 8,
    `carrier_freq_hz` the carrier, `doppler_uncertainty` 1,500,
    `doppler_rate` 400, `code_only_s` the gap over the symbol rate, and
    `cn0_dbhz` 38.77, the floor. The carrier loop's `bn` is 0.04 and the
    M-PSK loop's 0.010.
- **Rows**, each the receiver as built with scratch switches:
    - **A**: the search's Doppler is the hand-over, with no refine dwell;
    - **A'**: A with the symbol-period aid off;
    - **C**: A' with the carrier loop's error formed from one coherent sum
        over the code-period window find_max_power picks
        (`dll_core.c:1066-1081`), squared and halved, in place of the sum of
        squared partials (`async_dsss_receiver_core.c:812-815`).
- **Cells:** carried of 70 (a run carries when over 80% of its 500-symbol
    windows match the data at either polarity) · loss against the BPSK
    bound · flips (clean inversion onsets, plus frames inverted with no
    clean onset). The slip counter reads 0 in every cell but one run
    (§4.5).

| Es/N0                              | A                    | A'                  | C                   |
| ---------------------------------- | -------------------- | ------------------- | ------------------- |
| 3 dB, 1 dB under the floor: margin | 44 · 1.8 dB · 108+22 | 43 · 2.1 dB · 99+25 | 69 · 1.2 dB · 31+1  |
| **4 dB, the floor**                | 67 · 1.3 dB · 54+6   | 69 · 1.3 dB · 64+9  | **70 · 1.1 dB · 4** |
| 5 dB                               | 70 · 1.1 dB · 12     | 70 · 1.2 dB · 12    | 70 · 1.0 dB · 0     |

- **By carrier, at the floor:** A' carries 34 of 35 at 1.2 dB with 8 flips
    at 2.2 GHz, and 35 of 35 at 1.5 dB with 56+9 at 2.8 GHz. C carries 35 of
    35 at 1.1 dB at both, with 0 and 4 flips.
- **Hand-over and first data:** the hand-over error is −0 ± 10 Hz, and
    first data comes 0.07 s after arrival in every row that carries.

**Flips by region.** Every polarity change of the output against the
truth, from 16-symbol windows aligned to the truth by symbol count, all
runs; a flip and its return are two changes:

| row | Es/N0 | gap | dots | start sequence | data    |
| --- | ----- | --- | ---- | -------------- | ------- |
| A   | 3 dB  | 26  | 29   | 3              | 453     |
| A   | 4 dB  | 27  | 3    | 0              | 136     |
| A   | 5 dB  | 1   | 1    | 0              | 21      |
| A'  | 3 dB  | 22  | 17   | 5              | 477     |
| A'  | 4 dB  | 5   | 3    | 0              | **138** |
| A'  | 5 dB  | 0   | 0    | 0              | 23      |
| C   | 3 dB  | 0   | 14   | 0              | 65      |
| C   | 4 dB  | 0   | 1    | 0              | **7**   |
| C   | 5 dB  | 0   | 0    | 0              | 3       |

**The carrier loop's SNR by region**, gap / dots / data, from the measured
variance of its error and each detector's model slope, at `bn` 0.04. The
model is a Monte Carlo of the detector over `K` partials at a random
symbol-clock phase, the tone, dots and data modeled apart:

| GHz | Es/N0 | A'                 | C                  | model, C           |
| --- | ----- | ------------------ | ------------------ | ------------------ |
| 2.2 | 4 dB  | 12.8 / 11.7 / 12.3 | 16.8 / 13.9 / 15.4 | 17.5 / 14.4 / 16.1 |
| 2.8 | 4 dB  | 11.1 / 10.2 / 10.5 | 15.4 / 13.2 / 14.4 | 16.2 / 13.9 / 15.0 |
| 2.2 | 3 dB  | 11.4 / 10.1 / 10.6 | 15.6 / 12.2 / 14.3 | –                  |
| 2.8 | 3 dB  | 9.3 / 8.2 / 8.9    | 14.2 / 11.8 / 13.0 | –                  |

**Controls.**

- **A whole-multiple sample rate**, 10,997,988.93916541 Sa/s (3,500 times the
    code-period rate at 2.2 GHz, 2,750 times at 2.8 GHz), on A', the
    static scenes and the upward sweep: 40 of 40 at 1.3 dB with 64+2 flips
    at the floor, as A'.
- **Partials per block:** always exactly `segments`; 45,971 blocks of 4,
    never 3 or 5.
- **The M-PSK lock:** 0.97 to 1.00 in every region and row, but A' at
    2.8 GHz and 3 dB, at 0.88 on the dots and the data.

**What stays open, by the stage that owns it.** A finding is taken to the
lowest stage that owns it and validated there on §1.4's stimulus; a stage's
certification is not repeated. `MpskReceiver`, `CarrierNda`, `RateSync`,
the correlator, `resamp` and `lockdet` have records in the
[validation log](../dev/contributing/validation-log.md); four stages have
none (§1.7).

| stage                                    | finding                                                                                                                                                               | record                                                                                                                   |
| ---------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| test tools                               | the DSSS test captures add 3 dB less noise than their label                                                                                                           | [#689](https://github.com/doppler-dsp/doppler/issues/689)                                                                |
| symbol timing                            | the loop is level-sensitive, and the receiver hands it 0.50 to 0.63 of its contracted level                                                                           | [#3079](https://github.com/doppler-dsp/doppler/issues/3079)                                                              |
| matched filter and carrier               | `MpskReceiver` and `CarrierNda` run at settings their records do not cover                                                                                            | none                                                                                                                     |
| the Doppler refine into the carrier loop | residuals of hundreds of hertz against a pull-in of 63 to 80 Hz                                                                                                       | [#3080](https://github.com/doppler-dsp/doppler/issues/3080), [#3090](https://github.com/doppler-dsp/doppler/issues/3090) |
| search                                   | the dwell `K·D` is not bounded by the gap; the band edge is charged at the band's average loss, and one roll cannot tell which side of the fold a signal is on (§1.5) | [#3082](https://github.com/doppler-dsp/doppler/issues/3082)                                                              |
| receiver                                 | the code-carrier coupling is not in any certification (§1.6)                                                                                                          | none                                                                                                                     |
| receiver                                 | `steps_max_out()` is not a bound above one symbol a code period                                                                                                       | [#2469](https://github.com/doppler-dsp/doppler/issues/2469)                                                              |
| receiver                                 | two symbol-lock detectors on one symbol stream                                                                                                                        | [#3077](https://github.com/doppler-dsp/doppler/issues/3077)                                                              |

### 4.3 The design page's conclusions from them

1. **The hand-over is the search's Doppler, with no refine dwell.** Its
    error is −0 ± 10 Hz; the refine's dwell alone ages an estimate 0.12 s,
    48 Hz at 400 Hz/s.
1. **With that hand-over the carrier loop tracks from acquisition; nothing
    is bypassed or steered.** A, the receiver as built but for the
    hand-over, carries 67 and 70 of 70 at 4 and 5 dB; A', with the aid off,
    69 and 70.
1. **The remaining errors are half-cycle flips in the data, and they stop
    near 14.5 dB of carrier-loop SNR.** At the floor 138 of A''s 146
    polarity changes are in the data, where its loop SNR is 10.5 to
    12.3 dB.
1. **The code-period window lifts that SNR 3.1 to 3.9 dB on the data**,
    and the changes at the floor fall from A''s 146 to C's 8.
1. **Not causes:** the symbol-period aid (A against A'), the sample rate's
    ratio to the code period (the whole-multiple control), the partial
    count per block (always `segments`), and the timing detector (Gardner
    and the DTTL tie, [PR #3087](https://github.com/doppler-dsp/doppler/pull/3087)).

### 4.4 `refine` false against the refine, on a 400 Hz/s ramp (outside the use case)

At 2.8 GHz on a +400 Hz/s ramp from −1,000 and −500 Hz, 30 draws from each
start, both settings on the same draws (`validate_async_dsss_receiver_lock`,
RAMP, the full sweep of `make validate-c`; its `--check` runs `refine`
false alone, three draws a start, to the hand-over):

|                          | `refine` true (as built)                   | `refine` false                            |
| ------------------------ | ------------------------------------------ | ----------------------------------------- |
| hand-over error, largest | 225.5 Hz; 47 of 60 past the bound          | 13.6 Hz; 0 of 60 past the bound           |
| symbol lock at 0.5 s     | 42 of 60 [0.575, 0.801]                    | 52 of 60 [0.758, 0.931]                   |
| symbol lock at 2.0 s     | 46 of 60 [0.646, 0.856]                    | 55 of 60 [0.819, 0.964]                   |
| not locked at 2.0 s      | 4 on the emitter with code lock, 10 off it | 3 on the emitter with code lock, 2 off it |

The bound is the header's: half a row plus `doppler_rate` times half the
dwell, 21.3 Hz here; the validator asserts it on every `refine` false draw
it runs, in the sweep and in `--check`, and the C test pins it on one (`_test_no_refine_hands_over_the_search_doppler`).
The lock rates are printed, not asserted. Intervals are Wilson 95%.

`refine` false is not a strict improvement draw by draw. Paired at 0.5 s,
15 draws lock only with it and 5 only as built (sign test p about 0.04);
those 5 are late, not wrong: each is locked on its emitter by 2.0 s. Its
5 misses at 2.0 s are misses as built too. Three are on the emitter with
code lock and no symbol lock yet. In two the carrier left the emitter
after a hand-over inside the bound. Those misses are the open item, the
carrier loop's margin (§4.5).

### 4.4 The two carrier windows on the 400 Hz/s scene (outside the use case)

At the 415.1-B-1 point, three emitters with known bits on one code, a pool
of four at 11 MSa/s, both windows on the same draws, 30 draws a cell at
4 dB and 40 at 7 dB (`validate_async_dsss_receiver_ber`, SPEC, the full
sweep, 26 minutes on the dev box). "Slipped" is a receiver whose alignment
to its emitter's bits at the end is not its alignment at the start; the
loss is the Es/N0 the BPSK bound needs for the unslipped receivers' error
rate, subtracted from the Es/N0 applied (95% intervals):

| Es/N0, carrier | `partials` (as built): slipped, loss | `code_period`: slipped, loss   |
| -------------- | ------------------------------------ | ------------------------------ |
| 4 dB, 2.2 GHz  | 3 of 85; 0.91 dB [0.88, 0.94]        | 0 of 88; 0.78 dB [0.75, 0.81]  |
| 4 dB, 2.8 GHz  | 31 of 89; 3.23 dB [3.20, 3.27]       | 2 of 89; 0.79 dB [0.76, 0.82]  |
| 7 dB, 2.2 GHz  | 0 of 120; 0.86 dB [0.82, 0.90]       | 0 of 120; 0.84 dB [0.79, 0.88] |
| 7 dB, 2.8 GHz  | 0 of 120; 0.74 dB [0.70, 0.78]       | 0 of 120; 0.71 dB [0.67, 0.75] |

A slipped receiver errs on about half its symbols after the slip; over
every receiver scored, slipped included, the 2.8 GHz floor read 7.9 dB as
built and 1.4 dB with `code_period` (the same scene in a scratch harness
on other draws). The unslipped subset still holds flips a receiver
recovered from, so its loss moves with the code underneath, and the slip
count is the steadier statistic. With the symbol-period aid off (a scratch
build, for the record) `code_period` reads the same: 2 of 90 slipped at
2.8 GHz, 0.78 dB.
The floor's half-cycle flips (§4.5) are `partials`', and at 7 dB, where
neither flips, the two windows agree. The pool's one front end (§4.6)
costs the floor nothing with `code_period`: on the stream resampled to
2,048 samples a period, 1 of 90 slipped at each carrier, 0.80 and 0.79 dB
among the unslipped, against 7 and 32 of 90 with `partials`.

Alternatives measured and not proposed (the carrier loop off, a steered
correction, a derived M-PSK bandwidth) are in
[the measurement record](async-dsss-receiver-measurements.md), §4.3.

### 4.5 The hypotheses, as written 2026-11-16

Each with what would confirm it or kill it.

1. **C flips on the dots in a larger sample.** Its dots loop SNR is 13.2 to
    13.9 dB at the floor, under 14.5, and it reads 1 dots change in 70
    runs. Confirmed if, at §4.6's run count, its dots changes per symbol
    exceed its data's; killed if they do not.
1. **C's 4 flips at the floor are all at 2.8 GHz because its loop SNR is
    lower there**: 15.4 / 14.4 dB in the gap and the data, against 16.8 /
    15.4 at 2.2 GHz. Confirmed if flips across 2.2, 2.5 and 2.8 GHz follow
    the loop SNR; killed if 2.2 GHz flips at the same rate at §4.6's count.
1. **The symbol-period aid costs gap flips**: 27 with it on (A) against 5
    with it off (A') at the floor. Confirmed if the split holds at §4.6's
    count and the aid's steer is seen moving the code loop at each gap
    flip; killed if the counts meet.
1. **The slip counter reads an inverted stretch as slips.** One A' run at
    3 dB reads 1,922 slips with every frame's lag unchanged and five
    inversions. Confirmed if the counter, fed a clean stream with one
    inverted stretch, counts slips; killed if it counts none, and the
    1,922 are then real.
1. **`segments` 8 slips symbols**
    ([#3095](https://github.com/doppler-dsp/doppler/issues/3095)): 63 slips
    in the scratch prototype, all on one seed, against 0 on the receiver as
    built at 2.2 GHz on that seed. Confirmed if the receiver as built slips
    at `segments` 8 across the scenes; killed if it does not, which puts
    the slips in the prototype's patches.
1. **The timing loop runs at 0.50 to 0.63 of its contracted level**
    ([#3079](https://github.com/doppler-dsp/doppler/issues/3079)), at a cost
    not measured at this point. Confirmed if setting the level lowers C's
    1.1 dB loss at the floor; killed if the loss does not move.

### 4.6 The next steps, as written 2026-11-16

1. The owner rules the knob names (§1.7).
1. Measure again through the knobs at the 4 dB floor, with:
    - **an as-built baseline row at the 4 dB design.** §4.2 has none; its
        as-built comparison is the record's runs at the 3 dB design;
    - **§1.4's full transfer frame**, primary header included;
    - **`reacquire` exercised**;
    - **3,010 runs a row**, 215 seeds over the 7 scenes at 2 carriers.
        Zero failures in n runs bound the failure rate under 3/n at 95%
        confidence, so 3,000 bound it under 1e-3, Pd 0.999's complement.
1. Settle §4.5's hypotheses at that count.

**Speed.** The goals, at 11 MSa/s in on the portable build: the receiver
at least five times real time on one thread in searching and in tracking
(18 ns a sample or less), and the pool at least twice real time on all
cores with nine receivers tracking and the search running (45.4 ns or
less). No row measures either at this point (§9). In order:

1. Benchmark rows at this point for the receiver and the pool, and a
    profile by stage.
1. A one-tile deep search fans its block across the workers
    ([#3055](https://github.com/doppler-dsp/doppler/issues/3055)).
1. The pool resamples the capture once, and its search and receivers are
    created at that rate, so each tracker works on $N$ samples a code
    period (§5). **Measured, and not built: it costs the floor.** With the
    trackers on the resampled stream (2.0 samples a chip, band-limited by
    the resampler) in place of the capture's 3.4 and 2.7, the loss against
    the bound at 4 dB goes from 1.07 to 3.39 dB at 2.8 GHz, and at 2.2 GHz
    the receivers that change alignment within 4 s go from 3 of 88 to 7 of
    90; at 7 dB the two match within 0.04 dB. A stream resampled outside
    the pool gives the same counts to the error, so the cause is the rate
    and the band limit, not the pool. The hypothesis is that it spends
    carrier-loop margin the receiver does not have at the floor (§4.5), so
    it is to be measured again once the carrier error is formed on the code
    period (§4.4).
1. The search's resampler, written so the compiler vectorizes it.
1. Kernel changes, each adopted only on a measured gain of half or more.

### 4.8 The bandwidth rule, proposed and not built

**Proposed, not built.** The pre-despread carrier loop's bandwidth is a
constant, `DP_ASYNC_DSSS_RX_BN_CARRIER`: 0.04 of the code-period rate, 120 to
160 Hz across the band. This section derives it instead from what create
is told: the link's C/N0, its Doppler rate and the hand-over error the
search delivers. It writes the loop's budget as stress, the standard's
term: the loop as coded, the two stresses it carries and what the receiver
does about each, the rule, and the pull-in the rule predicts, so that the
re-take of the pull-in measurement has a prediction to check.

The numbers come from a model of the loop alone. The library's Costas
(`dp_costas_init()`, `dp_costas_wipeoff()`, `dp_costas_update()`) is driven as
`adr_track_period()` drives it, on a data-free carrier, with no Dll and
no demodulator. Every number below is measured on that loop model, which
ships as the validator in the implementing PR. The three cases
are 3.069 Mcps at 2,700 symbols a second, and 415.1-B-1 at 2.2 and 2.8 GHz
at 3,000. At the 4 dB floor the per-period SNR, `ρ = C/N0·T`, is 3.54,
3.80 and 2.75 dB.

### 4.8 The loop noise-free at bn 0.04 and 400 Hz/s (outside the use case)

Noise-free, at the as-built `bn` 0.04:

|                                      | 3.069 Mcps | 2.2 GHz | 2.8 GHz |
| ------------------------------------ | ---------- | ------- | ------- |
| `Bn`, Hz                             | 120        | 126     | 160     |
| lag at 400 Hz/s, `2πR·T²/ki`, rad    | 0.0518     | 0.0472  | 0.0291  |
| lag measured, rad                    | 0.0518     | 0.0472  | 0.0291  |
| ramp held, static `ki/(2π·T²)`, Hz/s | 7,727      | 8,477   | 13,732  |
| ramp held, onset from lock, measured | 7,361      | 8,076   | 13,082  |
| lock-in, no slip, `0.75·bn/T`, Hz    | 90         | 94      | 120     |
| pull-in limit, `0.36·√bn / T`, Hz    | 216        | 226     | 288     |
| blind alias, `1 / (2T)`, Hz          | 1,500      | 1,571   | 2,000   |

- **Lag:** the continuous `2πR/ωn²` reads 5% low. The update's own
    delay is the difference.
- **Largest ramp held:** where the error saturates at 1 (θ = π/2), less
    the 5% overshoot of a ramp that starts from lock. `ωn²/(4π)` is half
    of it.
- **Lock-in:** 0.70 to 0.78 of `bn/T` for every `bn` from 0.01 to 0.08,
    measured at 3.069 Mcps. The loop is the same in update units at any
    `T`, so the other two columns are scaled from it.
- **Pull-in:** a sampled loop's limit; the beat locks into a limit cycle
    past it. It goes as `√bn`: 3.6 `bn/T` at 0.01 and 1.3 at 0.08.
- **The alias:** a residual of `1/(2T)` turns the carrier π a period,
    which the squared window cannot see. It is a false lock as stable as
    the true one.

### 4.8 The two stresses, the rule and the hand-over, at 400 Hz/s (outside the use case)

The loop carries two stresses on top of its jitter.

- **Dynamic stress, from the Doppler ramp.** A steady phase error,
    `θ_e = 2πR·T² / (ki·g)`. A second-order loop has no rate state, and
    nothing seeds a rate, so the ramp is left for the loop to hold. At the
    floor and 400 Hz/s that is 3.9 to 4.1° at the sized `bn`.
- **Transient stress, from the hand-over.** The seed sets the NCO and the
    integrator at the estimate (`seed()` in `costas_core.c`), so only the
    estimate's error steps the loop. A step of `Δf` peaks at 0.49·`Δω/ωn`:
    0.80 to 0.83° a hertz at the sized `bn`, linear to about 60 Hz. Past
    the lock-in, 0.75 `bn/T` (84 to 87 Hz here), the peak passes the fold
    and the loop slips while it pulls in.

**The hand-over error also reaches the code loop.** Every period the
receiver sets the code loop's rate aid from the carrier loop's frequency
times `chip_rate / carrier_freq_hz`. While the carrier pulls in, the code
NCO is off by the carrier's frequency error times that ratio. The code
phase it accrues is the carrier phase the loop falls behind, in cycles,
times the same ratio: 31/21,216 chip a cycle at 415.1-B-1.

- **Noise-free:** a 200 Hz pull-in at 3.069 Mcps slips 29 half-cycles,
    0.021 chip.
- **At the floor:** a 150 Hz pull-in under the ramp takes about 0.5 s at
    a mean error near half the step, about 37 cycles, 0.055 chip.

Both are a tenth or less of the Dll's 0.5-chip early-late spacing, so the
code loop holds through the carrier's pull-in.

#### The rule

Minimize the total phase error at the floor:

`θ_rms² = (2πR·T² / (ki(bn)·g(ρ)))² + (bn/ρ)·(1 + 1/(2ρ))`

`ki` is dp_loop_filter's own gain at `bn`, so no second formula exists.
The rule has no fitted constant. Create already holds every input:
`chip_rate` and `code_len` give `T`, `cn0_dbhz` gives `ρ`,
`doppler_rate` gives `R`, and `carrier_window` gives `K`.

Measured, the closed loop's rms, swept over `bn` 0.015 to 0.08 for 75 to
100 s a point, against the rule:

|                                     | 3.069 Mcps     | 2.2 GHz        | 2.8 GHz        |
| ----------------------------------- | -------------- | -------------- | -------------- |
| sized `bn` (`Bn`, Hz), 4 dB         | 0.0375 (112.5) | 0.0365 (114.7) | 0.0290 (116.0) |
| rms at the optimum, rule / measured | 0.160 / 0.162  | 0.152 / 0.154  | 0.157 / 0.161  |
| rms at 0.04, rule / measured        | 0.160 / 0.162  | 0.153 / 0.155  | 0.168 / 0.174  |
| sized `Bn` at 7 / 10 dB, Hz         | 124.5 / 142.5  | 127.3 / 146.1  | 128.0 / 146.0  |

The minimum is flat. At the use case the as-built loop is within 1% of it
at 3.069 Mcps and 2.2 GHz, and 8% at 2.8 GHz. The rule moves the loop
where the use case does not hold it: a higher stated C/N0 widens it, and
`doppler_rate` 0 drives `bn` to zero. At that point the hand-over sets
the bandwidth.

Slips at 400 Hz/s, every slip counted in either direction, 300,000
periods (75 to 100 s) a point:

- **`code_period`:** none from `bn` 0.02 to 0.05 at any carrier.
- **`partials` at 2.8 GHz:** 2 to 38 a run at every `bn` from 0.02 to
    0.05.
- **`partials` at 3.069 Mcps:** 8 and 18 at `bn` 0.04 and 0.05. At 0.02
    and 0.03 the ramp's lag drags it out of lock for good.
- **`partials` at 2.2 GHz:** 0 and 1 at `bn` 0.02 and 0.03, then 15 to
    20 at 0.04 and 0.05.

That is §4.4's SPEC split, here without data or a code loop. Its cause is
the detector (`g` 0.55 to 0.65, and 19% more variance), and at the two
lower-SNR floors no `bn` removes it.

#### The tracking-threshold rule beside it

The standard's tracking threshold holds 3σ of jitter plus the dynamic
stress under a quarter of the detector's range: `3σ_j + θ_e ≤ X`.

For this detector `X` follows from its S-curve, `e = sin(fold(θ))`:

- **Range:** its stable zero is at 0 and its unstable one is the fold at
    ±π/2, so its pull-in range is π.
- **Quarter:** a quarter of π is 45°, the figure usually quoted for a
    Costas loop.

The bn sweep above puts this detector's slips against `3σ_j + θ_e`
(measured σ and mean, 75 to 100 s a run):

| `3σ_j + θ_e` | `code_period`, slips a minute | `partials`, slips a minute |
| ------------ | ----------------------------- | -------------------------- |
| under 31°    | 0 in every run                | 0 at 30.6° and under       |
| 32 to 34°    | 0 to 0.6                      | 0.6 at 34.5 to 36.1°       |
| 36 to 38°    | 1.6 to 6.6                    | 0.6 to 12.6 at 37 to 40°   |
| 41 to 45°    | 15 to 32                      | 2.4 to 16 at 42 to 44°     |
| 46 to 50°    | 47 to 134                     | 8 to 58 at 45 to 49°       |

The rule's boundary is not where slips begin. They begin at 32 to 36°,
and at 45° the loop slips 15 to 70 times a minute.

Applied to the hand-over, it is too strict instead. At the sized `bn`,
`3σ_j + θ_e` is 27.2 to 28.6°. A 45° limit leaves 16 to 18° for the
step's peak, which allows a step of 20 to 22 Hz; a 32° limit allows 4 to
6 Hz. The loop pulls in 50 Hz in every floor-and-ramp draw. The rule adds
the transient's peak to a 3σ excursion of the jitter, and a peak that
lasts some tens of milliseconds seldom meets one.

So the page does not adopt the threshold rule. It adopts three rules,
each set where its own failure is measured:

- **Sizing:** minimum rms.
- **Hand-over:** lock-in at `Bn/2` at the floor under the ramp.
- **Ceiling:** the slip time against a stated requirement.

It keeps the threshold rule's vocabulary: `θ_e` and the transient are the
loop's stresses, and the sized loop's budget at the floor and 400 Hz/s is:

|                                  | 3.069 Mcps | 2.2 GHz  | 2.8 GHz  |
| -------------------------------- | ---------- | -------- | -------- |
| `Bn`, Hz                         | 112.5      | 114.7    | 116.0    |
| jitter σ_j, model                | 8.2°       | 7.8°     | 8.0°     |
| dynamic stress θ_e, 400 Hz/s     | 4.1°       | 3.9°     | 4.1°     |
| `3σ_j + θ_e`                     | 28.6°      | 27.2°    | 28.1°    |
| margin to 45°                    | 16.4°      | 17.8°    | 16.9°    |
| largest step that margin allows  | 20 Hz      | 22 Hz    | 21 Hz    |
| lock-in, `0.75·bn/T`             | 84 Hz      | 86 Hz    | 87 Hz    |
| pulled in, floor and ramp, 50 Hz | 40 of 40   | 40 of 40 | 40 of 40 |

The dynamic stress is a seventh of the budget. The jitter and the
hand-over are the rest.

#### Lock-in against the hand-over

The jitter-optimal loop is narrower than the as-built one, and under a
ramp it pulls in less far. At the floor with 400 Hz/s moving the carrier
away from the seed, 40 draws a cell, a pull-in of 150 Hz succeeds in 6,
9 and 3 draws for the sized loop. The as-built loop succeeds in 15, 26
and 37. Static, both pull in to 250 Hz in 39 or 40 of 40. A draw that
fails walks to the blind alias and stays there.

The hand-over error the search delivers:

- **`refine` false:** half a Doppler row plus `doppler_rate` times half
    the dwell. Create computes this bound already (21.3 Hz in §4.4's case);
    the 415.1 runs measure 6 to 16 Hz.
- **`refine` true:** create states no bound, but one follows from first
    principles (below). At 3.069 Mcps, hand-overs past 200 to 250 Hz walk
    to a false lock, which is the pull-in limit above.

The refine (§4.7) folds the despread stream in `N` FFT blocks of 64
samples at 12 kSa/s (5.33 ms each), averaged noncoherently, through two
estimators: the data spectrum's template on the stream, and a tone's on its
square, where the data drops out. `N` is 16 at 4 dB, 12 at 5, 8 at 6 and
the floor of 7 from 7 dB up, a dwell `T_d` of 85 to 37 ms; the squared
estimator starts after the refine `Dll`'s level start-up, one block in.
The squared estimate is handed over when it is found, in 1,410 of 1,440
draws over §4.7's grid; the data estimate otherwise.

Its bound is the frequency Cramér-Rao bound for a tone,
`σ_f² = 3 / (2π²·C/N0·T³)` over one block, divided by the blocks
averaged. Squaring scales C/N0 by `ρ/(4ρ + 2)`, `ρ = (Es/N0)/4`, and the
estimate of `2f` is halved, a factor 1/4 on the variance. A ramp adds
`R·T_d/2`, 17 Hz at most at 400 Hz/s; the 415.1 runs below are static.

| Es/N0 | `N`, squared | bound, 3σ | the receiver at 2.2 GHz, median / max | the receiver at 2.8 GHz, median / max |
| ----- | ------------ | --------- | ------------------------------------- | ------------------------------------- |
| 4 dB  | 15           | 12.0 Hz   | 9.1 / 32 Hz                           | 6.5 / 168 Hz                          |
| 5 dB  | 11           | 11.9      | 6.9 / 163                             | 5.7 / 32                              |
| 7 dB  | 6            | 11.8      | 4.0 / 129                             | 4.1 / 15                              |
| 10 dB | 6            | 7.8       | 2.8 / 12                              | 2.8 / 12                              |

The receiver columns are 80 draws a cell: 20 frame start phases by 4
seeds (§4.7).

**A finding about the refine:** the squared estimator's own errors stay
under 41 Hz at every point, a median 1.5 to 3.4 times the bound's
(0.67σ). Every larger hand-over error but one, from 43 to 168 Hz, is a
draw the squared estimator gave up on and the data template decided: 30
draws in 1,440, at 4 to 7 dB on 415.1. The tail is the data template's.

With a stated hand-over bound `e_h`:

`bn = max(bn_opt, 2·e_h·T)`

`e_h ≤ Bn/2` is `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`'s own factor. The floor
and ramp runs support it: every draw pulls in at 50 Hz, and 93 to 98% at
75 Hz, against the sized loop's 56 to 58 Hz.

For `refine` false, `e_h = 1/(2·D·T)` plus the ramp term, and the rule is
`D ≥ 1/bn` read the other way, so the two cannot disagree.

**The ceiling is a slip rate.** Create refuses a `bn` whose predicted
mean time between slips falls under a stated requirement. No bandwidth
then serves both the floor and the hand-over, and the search has to
deliver a finer one.

The prediction has no fitted constant. It is the first-order mean
first-passage time for this detector:

- **The loop:** a first-order loop with the same noise bandwidth, gain
    `4·bn/g`.
- **The drift:** the detector's own mean error `S(θ)` at `ρ` and `K`.
- **The diffusion:** the error's own variance `V(θ)`.
- **The ramp:** a tilt equal to the mean error its lag needs,
    `2πR·T²/ki`.
- **The time:** the Fokker-Planck mean first-passage time from the well
    to ±3π/4 of it, which is where the counter counts a slip.

For `K = 1`, `S` and `V` follow from the same phase density as `g`.

Viterbi's closed form, `T_slip = π²·ρ'·I0(ρ')² / (2·Bn)`, does not
predict these slips. It was tried with this detector's `ρ' = ρ_L/2`: a
barrier of 1, not the plain PLL's 2, and `ρ_L = 1/σ²`. It predicts 10⁵ to
10⁹ times too few. Its premise is small Gaussian noise on a sinusoidal
error, and at a per-period SNR of 3 dB the normalized detector's error is
neither.

Counted against the first-passage prediction, every run with at least 20
slips (300,000 periods, static and 400 Hz/s, `bn` 0.02 to 0.12):

| window        | counted / predicted                                     | outliers                                                                                                                                   |
| ------------- | ------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| `code_period` | 0.8 to 2.5 (e.g. 40 / 28, 120 / 137, 37 / 16, 160 / 67) | none                                                                                                                                       |
| `partials`    | 0.4 to 3.0 (e.g. 162 / 160, 228 / 244, 844 / 941)       | 7× and 12× at 2.2 GHz, `bn` 0.04 and 0.06 under the ramp; 8× at 3.069 Mcps, `bn` 0.12; lock lost for good at 5 points (10⁴ to 10⁵ counted) |

The first-order loop is optimistic: a second-order loop at ζ 0.707 slips
up to 2.5 times as often in these runs. Below 20 slips a run the counts
are too few to test, and the operating point (`code_period` at the sized
`bn`) counts none, against 2·10⁻⁴ to 0.03 predicted. The prediction is
therefore tested only where slips are common. It extrapolates to the
operating point as the same model, not as a measured rate.

The requirement, seconds between slips, is an open input: the caller's or
the owner's to state. As an illustration only, at 400 Hz/s with
`code_period` the ceiling and the largest hand-over it allows:

| requirement | 3.069 Mcps      | 2.2 GHz          | 2.8 GHz         |
| ----------- | --------------- | ---------------- | --------------- |
| 10 min      | `Bn` 190, 95 Hz | `Bn` 222, 111 Hz | `Bn` 190, 95 Hz |
| 1 h         | 163, 82         | 192, 96          | 162, 81         |
| 1 day       | 125, 62         | 152, 76          | 123, 61         |

**Missing inputs:**

- **The slip requirement**, seconds between slips. Create has none to
    refuse against.
- **`refine` true's achieved hand-over error.** The bound above is 7 to
    10 Hz at 3σ; the receiver measures maxima of 65 to 208 Hz. Sizing to
    the bound would size for a refine the receiver does not have. Either
    the refine is brought to its bound, or create sizes to a stated
    achieved error.
- **`partials` has no closed-form `g`.** The proposal sizes both windows
    with the `K = 1` rule. The bare loop says no `bn` rescues `partials` at
    the floor.
- **`cn0_dbhz` defaults to 55 dB-Hz.** A receiver left at the default is
    sized for that level, not for the floor.

#### The refine's dwell: where averaging helps and where it hurts

The refine's error is the hand-over stress. These numbers come from the
receiver's data-template CarrierAcquisition, with its own arguments,
driven alone on identical draws. That is a carrier `±75 Hz` from the seed,
tone or BPSK at 4 samples a symbol, static or 400 Hz/s, with 2,000 draws a
cell, measured at the hand-over instant. They are a scratch measurement of
that estimator; the refine's squared one (§4.7) is the answer to the tails
they show.

**The instant.** The receiver starts tracking at the dwell's end
(`samples_consumed_refine`, rounded up to a whole code period). It seeds
the carrier with `seed + residual_hz`, and nothing extrapolates. The
estimate describes the PSD averaged over the dwell, so under a ramp it is
`R·N·T_b/2` behind at the hand-over. `T_b` is 64 samples at 12 kSa/s,
5.33 ms, so that is 17 Hz at `N` 16.

**The budget.** Averaging `N` picks of spread `σ_1` leaves
`σ_1²/N + (R·N·T_b/2)²`, least at `N_opt³ = 2σ_1² / (R·T_b)²`. `σ_1` is
the measured spread of one block's pick (the median absolute error over
0.6745, 20,000 blocks).

| Es/N0 | as built `N` (ms) | `σ_1`, tone | `N_opt` (ms) | best `N`, measured | `σ_1`, BPSK | `N_opt` | `σ_1`, tone, one-bin template | `N_opt` |
| ----- | ----------------- | ----------- | ------------ | ------------------ | ----------- | ------- | ----------------------------- | ------- |
| 4 dB  | 16 (85)           | 102 Hz      | 16.6 (89)    | 16                 | 509 Hz      | 48      | 18.0 Hz                       | 5.2     |
| 5 dB  | 12 (64)           | 82          | 14.3 (76)    | 12                 | 436         | 44      | 16.0                          | 4.8     |
| 7 dB  | 7 (37)            | 52          | 10.6 (57)    | 7 to 12, flat      | 329         | 36      | 12.7                          | 4.1     |
| 10 dB | 7 (37)            | 27          | 6.9 (37)     | 7                  | 223         | 28      | 9.0                           | 3.3     |

The "best `N`" column is the measured minimum of the as-built median error
at 400 Hz/s on a tone. As built, the dwell sits on the optimum for a tone
with the shipped template; it was sized for detection, not for this. On
BPSK the optimum is past the as-built dwell at every level.

**The search's own dwell**, which `refine` false hands over, has the same
trade:

- **Its error:** a uniform error over its Doppler row,
    `1/(D·T)`, against the ramp's `R·D·T/2`.
- **Its optimum:** `D_opt⁴ = 1/(3R²T⁴)`, which is 114, 119 and 152 epochs
    at the three cases.
- **What ships:** the depth's existing rate bound, `f_epoch/√(2R)`, gives
    106, 111 and 141, 7% short of the optimum.

**The tails.** They show in the per-block picks:

- **The template is the cause on a tone.** CarrierAcquisition correlates
    the PSD with the data spectrum's sinc², 3 kHz wide. On a tone, one
    block's pick is a native bin (187.5 Hz) or more off in 11.6% of blocks
    at 4 dB, 5.8% at 5 and 0.7% at 7. With a one-bin template the same
    blocks are never a bin off, and their spread falls 3 to 6 times (the
    table's last columns).
- **Interpolation is not the cause.** Noise-free, the estimate is exact
    to 0.01 Hz on a tone and on BPSK, so the parabolic fit carries no
    bias.
- **Data transitions are not the cause either.** A 64-sample block holds
    16 symbols, so every block on data straddles transitions. The data's
    own spectrum is the template's width, and one block's pick on BPSK is
    a bin or more off in 42 to 69% of blocks.
- **The give-up.** No detection at the dwell's end hands over the
    unrefined seed. That happens on BPSK at 4 dB in 14% of draws at
    `N` 7, and in none at the as-built `N` 16.

**The combiners**, at the as-built `N`, 400 Hz/s; median / 95th
percentile / maximum error, Hz:

| Es/N0, `N` | input                  | PSD averaged (as built) | mean of picks     | median of picks | median, line removed |
| ---------- | ---------------------- | ----------------------- | ----------------- | --------------- | -------------------- |
| 4 dB, 16   | tone                   | 22 / 61 / 127           | 25 / 82 / 388     | 24 / 69 / 138   | 38 / 115 / 245       |
| 7 dB, 7    | tone                   | 14 / 44 / 79            | 15 / 46 / 88      | 17 / 49 / 96    | 31 / 92 / 189        |
| 10 dB, 7   | tone                   | 9 / 26 / 43             | 9 / 26 / 45       | 10 / 29 / 54    | 16 / 46 / 104        |
| 4 dB, 16   | BPSK                   | 84 / 249 / 465          | 134 / 454 / 1,218 | 90 / 294 / 822  | 198 / 614 / 1,831    |
| 7 dB, 7    | BPSK                   | 85 / 270 / 561          | 124 / 363 / 886   | 93 / 329 / 658  | 208 / 736 / 1,801    |
| 10 dB, 7   | BPSK                   | 58 / 185 / 462          | 94 / 281 / 502    | 62 / 222 / 588  | 142 / 593 / 1,591    |
| 4 dB, 16   | tone, one-bin template | 17 / 25 / 32            | 17 / 25 / 31      | 17 / 26 / 40    | 6.5 / 19 / 39        |
| 4 dB, 32   | tone, one-bin template | 34 / 40 / 45            | 34 / 40 / 194     | 34 / 42 / 52    | 4.7 / 14 / 25        |
| 10 dB, 32  | tone, one-bin template | 34 / 37 / 39            | 34 / 37 / 39      | 34 / 39 / 47    | 2.3 / 6.7 / 11       |

The line removed is a Theil-Sen fit through the per-block picks (the
median of the pairwise slopes), read at the hand-over instant. Its slope
is a rate to hand over. The full grid, `N` 1 to 32 static and ramping,
is in the loop model's outputs.

**The expectation, written before the run:**

- the PSD average and the mean of picks agree on a tone;
- the median costs about 2 dB (1.25× the error);
- the line fit costs about 2× at small `N`;
- on outlier-prone input, averaging the PSD before the pick beats every
    filter on picks;
- under the ramp the line fit overtakes past `N_opt`.

All held but two:

- **The median's loss:** 1.1 to 1.2× on a tone, not 1.25.
- **The give-up:** expected to worsen the as-built maximum at small `N`.
    It improves it instead, because a give-up hands over a seed this
    probe draws within ±75 Hz.

**The answer.**

- **Where averaging stops helping:** the dwell where the ramp's bias,
    `R·N·T_b/2`, outgrows the averaging's gain. That is
    `N_opt³ = 2σ_1²/(R·T_b)²`.
- **For the data template, the shipped dwell already sits there:**
    85 ms at 4 dB down to 37 ms at 10 dB on a tone at 400 Hz/s. On data
    the optimum is longer than any dwell it uses.
- **Which combiner:** averaging the PSD before the pick beats every
    filter on picks, on every input measured. A median of per-block picks
    bounds the tails a mean of picks shows (388 against 138 Hz at 4 dB),
    but never beats the PSD average.
- **Where the tails come from:** neither the averaging nor the lack of a
    median. They come from correlating a tone against a 3 kHz
    data-spectrum template. With a tone's template the per-block spread
    falls 3 to 6 times and every wrong-bin pick goes. The ramp's bias
    then dominates past `N` 4 to 5. There, only a line through the
    per-block picks removes it, reaching 4.7 Hz at 4 dB and a rate
    besides.
- **What else counts:** whether the dwell holds data. The data template's
    medians in the receiver (19 to 98 Hz, §4.7) sit between this tone row
    and this BPSK row at the same `N`, as dwells sometimes inside and
    sometimes past the data-free window give. The refine's squared
    estimator (§4.7) is a tone's template on a stream with the data
    removed, so a dwell over data is the tone row; its medians are 3 to
    9 Hz at the static points.

#### Removing a stress rather than budgeting for it

Options, each with its cost; none is proposed here.

- **Seed a rate.** This would remove `θ_e`, 4° here.
    - The burst engine searches rate hypotheses and stamps the winner on
        its hit (`doppler_rate_hz_s`). Its header says the winner is
        reliable only well above the design point: 30% at it.
    - The continuous search the receiver builds takes `doppler_rate` only
        to bound its depth, and nothing hands a rate to the loops.
    - A second-order loop has no state to seed. A rate would enter as a
        feed-forward ramp on the NCO, and a rate error `δR` leaves
        `2π·δR·T² / ki` behind.
- **A third-order loop.** This would also remove `θ_e`, with no rate
    estimate. Its costs:
    - `dp_loop_filter` is second-order only, so it needs a new primitive.
    - A third-order loop is only conditionally stable, and rings longer
        on a step.
    - It would buy 4° at 400 Hz/s.
- **FLL-assisted pull-in.** This would shrink the transient stress.
    - The header keeps the FLL off because the cross-product is too noisy
        on data. That holds for a decision-directed cross product of raw
        prompts. It does not hold for the phasor this loop is fed: one per
        period from the squared, transition-free window. That phasor is
        already free of data (`Re ≥ 0`, so the FLL's data wipe does
        nothing), and its period-to-period angle is unambiguous to
        `1/(4T)`.

    - At the floor under the ramp, `code_period`, the sized loop with
        `bn_fll` 0.002 pulls in where the bare loop fails:

        | hand-over | 3.069 Mcps, bare | 3.069 Mcps, FLL | 2.2 GHz, FLL | 2.8 GHz, FLL |
        | --------- | ---------------- | --------------- | ------------ | ------------ |
        | 150 Hz    | 6 of 40          | 39 of 40        | 40 of 40     | 37 of 40     |
        | 300 Hz    | 0 of 40          | 40 of 40        | 38 of 40     | 34 of 40     |
        | 500 Hz    | 0 of 40          | 38 of 40        | –            | –            |

        At 700 Hz, near `1/(4T)`, it fails (5 of 40).

    - Its cost is jitter: rms up 5%, 5% and 13% at the three cases, with
        no slips in 300,000 periods.

    - The 0.002 was tried, not derived. At 0.005 the pull-in is already
        worse (29 to 34 of 40), and 0.01 loses lock. Building it needs
        `bn_fll` sized by the same kind of rule.

    - It does little for `partials` (10 and 14 of 40 at 2.8 GHz).

    - This is a bare-loop result. The receiver, with data and a code
        loop, has not run it.
- **A smaller hand-over error.** `refine` false hands over 6 to 16 Hz at
    415.1, so the transient stress is 5 to 13°. Its costs:
    - The deep search `D ≥ 1/bn` that §4.4 states.
    - Its own lock-rate trade (§4.4).

#### API and what moves

- **Create:** computes `bn` from its own arguments, with no new argument.
    A read-only `carrier_bn_hz` property reads it back.

- **Function:** one public C function computes it, so a validator asks
    rather than re-derives. It reuses `dp_loop_filter_wn()` and the
    loop filter's gains body. `g(ρ)` sits beside the detector, in the
    receiver.

- **Constants:**

    - `DP_ASYNC_DSSS_RX_BN_CARRIER` goes; the frozen-carrier copy never
        updates, so its `bn` does not matter.
    - `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ` takes `bn`.
    - `DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS` becomes the per-receiver
        `ceil(1/bn)`.

- **Pins that move:**

    - `test_async_dsss_receiver_core.c`'s `== 25` and its depth checks.
    - `async_dsss_receiver_ber.c`'s 60 Hz hand-over gate.
    - `validate.py`'s pull-in message, the pool test's depth comment and
        the binding's docstring.
    - §1.3 and §3.4 here, and every committed number from a receiver run:
        the examples' prints and figures, the validators' recorded tables,
        and the §4.2 and §4.4 rows. With `bn` computed, every receiver's
        output changes.

- **Gate:** the loop model becomes a validator. It asserts:

    - the lag against `2πR·T²/ki`;
    - the closed-form `g` against Monte Carlo;
    - the rule's rms against the measured rms at the sized `bn`;
    - the counted slips against the first-passage prediction, inside the
        measured 0.8 to 2.5 for `code_period`;
    - pull-in at `Bn/2` at the floor under the ramp.

    Each is sabotaged red.

#### The prediction the re-take checks

The sized loop at the 4 dB floor, the carrier seeded `df` away, 40 draws
a cell, 4 s each. Each cell gives the draws that pull in and stay in, and
their median time to the last slip. In the ramp rows 400 Hz/s moves the
carrier away from the seed.

| `df`, Hz | 3.069, static | 3.069, ramp | 2.2, static | 2.2, ramp  | 2.8, static | 2.8, ramp  |
| -------- | ------------- | ----------- | ----------- | ---------- | ----------- | ---------- |
| 25       | 40, 0.00 s    | 40, 0.00 s  | 40, 0.00 s  | 40, 0.00 s | 40, 0.00 s  | 40, 0.00 s |
| 50       | 40, 0.00      | 40, 0.01    | 40, 0.00    | 40, 0.00   | 40, 0.00    | 40, 0.01   |
| 75       | 40, 0.03      | 39, 0.08    | 40, 0.03    | 38, 0.05   | 40, 0.04    | 37, 0.09   |
| 100      | 40, 0.09      | 26, 0.22    | 40, 0.08    | 35, 0.14   | 40, 0.10    | 26, 0.26   |
| 150      | 40, 0.25      | 6, 0.62     | 40, 0.21    | 9, 0.51    | 40, 0.25    | 3, 0.25    |
| 200      | 40, 0.43      | 0           | 40, 0.42    | 0          | 40, 0.51    | 0          |
| 250      | 39, 0.67      | 0           | 39, 0.65    | 0          | 39, 0.75    | 0          |

Reading it against the receiver:

- **Time:** the table is carrier pull-in. The receiver's symbol lock
    adds its lock detector's verify time on top.
- **Failures:** the loop alone ends near `±1/(2T)`. With data, the
    receiver has also locked falsely at `±Rs/2` (1,350 Hz at 3.069 Mcps).
- **Ramp sign:** a ramp toward the seed is easier, so the re-take runs
    both signs.
- **`partials`:** predicted to slip at the floor at any `bn`.
- **Widening:** a `bn` widened by `2·e_h` moves toward the as-built
    loop's pull-in.

### 4.9 The order and the window on a constant 400 Hz/s ramp (outside the use case)

**Measured on a dynamics outside the use case.** Every rate figure in this
section was measured on a constant 400 Hz/s ramp. Under the use case's
dynamics (§1.8) the receiver meets 11 Hz/s at most, and the order-2 lag
there is 0.80°. What this section concludes is re-read on the use-case
cells before anything rests on it.

**Proposed, not built; for the owner's ruling.** The pre-despread carrier
loop moves to a third-order filter, `StateFilter`
([loop-filter.md](loop-filter.md) §10 to §15). Its window (§4.4,
`carrier_window`) and its order are ruled here together, because each one
changes what the other has to carry.

**Where the figures come from.** Every figure below is printed by
`validate_async_dsss_receiver_pullin --design` from the shipped exact
functions (`dp_state_filter_loop_bandwidth`, `_loop_stable`,
`_steady_error`, and the two filters' own gains). That holds except where
a row is marked dev, which means a development run, not citable. The
section lives on the integration branch until the validator lands.

#### Why the order changes

The second-order loop cannot hold both the ramp and the noise at the
floor. Its steady error on a ramp of `R` Hz/s is `x/ki`, with
`x = R·T²` (loop-filter.md §14), and `ki` falls as `bn²`:

| `bn` | 2.2 GHz, order 2 | 2.8 GHz, order 2 | order 3 |
| ---- | ---------------- | ---------------- | ------- |
| 0.04 | 2.70°            | 1.67°            | 0       |
| 0.01 | 41.56°           | 25.66°           | 0       |

That is the lag at 400 Hz/s, noise-free (`dp_state_filter_steady_error`).
Measured (dev runs, not citable):

- At `bn` 0.01 the static cells work: 2.8 GHz `code_period` at 4 dB went
    from 0 of 16 to 16 of 16.
- Under the ramp, every 4 dB draw false-locked, and 2.2 GHz failed at
    10 dB.

So no single second-order `bn` serves both. Order 3 has no steady error
on a ramp. Its acceleration error is `a/kr`, which a linear Doppler ramp
does not excite except at its onset (a rate step: a transient, not a
steady error).

#### 1. Where the third order lives

The carrier loop is a `dp_costas_state_t` held by value (`car`, plus
`car_held` and `car_frozen`). Costas embeds a `dp_loop_filter_state_t`
`lf` and steers its NCO from `lf.integ` and `lf.kp` inside
`dp_costas_update()`.

**A. Costas holds both orders (recommended).** `dp_costas_state_t` gains
a `dp_state_filter_state_t sf` beside `lf`, plus the active order.
`dp_costas_update()` steps the active filter and steers from its `integ` and
`kp`. The FLL assist and the getters (`get_norm_freq`, `get_nco_freq`)
read the active filter's `integ`. A switch carries `integ` across, as
loop-filter.md §13 anticipates ("an embedder that holds both orders").

- **Blobs:**
    - `COSTAS` v3 to v4: it snapshots the struct whole, which grows by one
        `StateFilter` (7 doubles) and the order word.
    - Every blob that nests Costas changes size: `despreader`,
        `dsss_receiver`, `async_dsss_receiver` (three Costas) and through it
        `async_dsss_pool`. Each nests Costas as a child sub-blob, so it moves
        by size, not by version (condition 3 below).
    - The order and the filter's estimates are mutator values (#2022), so
        they travel in the blob and are checked.
- **Certification:**
    - The order-2 path stays bit-identical. Proof: the existing
        `test_costas_core.c` pins, `costas_pullin --check` and
        `costas_jitter --check` unchanged, and a `bench-ab` row for
        `dp_costas_update` because the hot inline gains a branch (once an
        update, not a sample).
    - Order 3 needs pins of its own: zero steady error on a ramp; a switch
        that keeps `integ` and seeds `rate`; the blob round trip at each
        order; the refusal of a blob with an unknown order.
    - Binding the setter in Python is a manifest change (`costas.toml`);
        it can follow the C work.
- **Reach:** every Costas user (despreader, DsssReceiver) can then use
    order 3. Nothing changes for them unless they ask.

**B. The receiver composes the order itself.** The receiver holds a
`StateFilter` (and a held copy for the coast) beside its Costas, and
steers the Costas NCO from it.

- This needs `dp_costas_update()` split into a discriminator and a steer, so
    that no private copy of the steering exists. That split is a Costas
    refactor that must be bit-identical anyway.
- `COSTAS` does not move. The receiver's blob grows by two filters, and
    the Costas `lf` it carries becomes dead state.
- Every Costas getter the receiver uses (rate aid, reported Doppler,
    `get_nco_freq`) would read the wrong filter unless it is re-plumbed.
- Only the async receiver gets the order.

**C. A new carrier object.** Rejected: it would be a second Costas.

**A is the choice, on four conditions** (VA, 11-17), each met on the page
before a header is edited.

**1. Costas's change is its own spine pass and its own pull request,
landed before the receiver's adoption.** Costas has no design page
today, so that PR starts one. The order is a mutator's value (`dp_costas_set_order`), so it travels in
the blob and is checked, per state-serialization.md's rule 2 (the Costas
page, §3.3). Order 2 is the
default, and bit-identical on every existing pin and bench row. Order
3 is pinned and sabotaged on its own. `costas_pullin` and
`costas_jitter` gain order 3 with the same assertions in `--check` and
the sweep. The receiver's PR is then small.

**2. What each Costas user pays.** The struct grows by 64 bytes: the 56
of a `StateFilter`, plus the order word padded to 8.
`dp_costas_wipeoff()`, once a sample, does not change. `dp_costas_update()`,
once an update, gains one branch on the order.

| user                | Costas held                         | per update              | bench rows that must tie (`bench-ab`) |
| ------------------- | ----------------------------------- | ----------------------- | ------------------------------------- |
| `Costas` itself     | 1                                   | one branch              | `costas`                              |
| `Despreader`        | 1 (`car`)                           | one branch              | `despreader`                          |
| `DsssReceiver`      | 1 (`car`)                           | one branch              | `dsss_receiver`                       |
| `AsyncDsssReceiver` | 3 (`car`, `car_held`, `car_frozen`) | one branch (`car` only) | `async_dsss_receiver`                 |
| `AsyncDsssPool`     | 3 per receiver, N + 1 receivers     | as the receiver         | `async_dsss_pool`                     |

The burst chain (`burst_despreader`, `burst_demod`, `burst_capture`)
holds its loop filters directly and embeds no Costas, so it pays
nothing. If the order-2 rows do not tie, the alternative is two update
functions, `dp_costas_update()` unchanged and a `costas_update3()`, with
the embedder choosing. The measurement decides.

**3. Every blob that moves, before one is touched.**

| blob                           | packs Costas                  | on main | on the stack (train) | moves with this work                |
| ------------------------------ | ----------------------------- | ------- | -------------------- | ----------------------------------- |
| `COSTAS` (`CSTS`)              | itself, whole struct          | v3      | v3                   | v3 to v4, in Costas's PR            |
| `DESPREADER` (`DSPR`)          | child sub-blob (`DP_W_CHILD`) | v5      | v5                   | size only, no bump                  |
| `DSSS_RECEIVER` (`DSRX`)       | child sub-blob                | v4      | v4                   | size only, no bump                  |
| `ASYNC_DSSS_RECEIVER` (`ADRX`) | three child sub-blobs         | v17     | v19                  | size, and once if adoption adds one |
| `ASYNC_DSSS_POOL` (`ADPL`)     | the receivers as children     | v7      | v8                   | size only, no bump                  |

A composition sums `child_state_bytes`, so a leaf's migration
propagates without a parent bump (state-serialization.md, the envelope
section), and an old blob is refused by Costas's own envelope check.
`COSTAS` is bumped once, in Costas's PR. The receiver bumps only if its
adoption adds a field of its own (the narrow `bn`, an acquisition
state), and then once, numbered after whatever main holds when it
lands: v20 if the train's v19 is already there. Nothing is bumped twice
for one landing.

**4. Switching order on a live loop**, in Costas's terms, since Costas
owns the switch:

- **2 to 3:** the state filter's `integ` takes `lf.integ`, the
    frequency estimate in radians per update.
    - `rate` is zeroed, or seeded by the caller in Costas's units:
        `2π·R·T²` radians per update per update for `R` Hz/s at an update
        period `T`.
    - The NCO's phase and frequency, the lock metric, the lock
        detector and the FLL's previous prompt are untouched, so the NCO
        frequency is continuous across the switch.
- **3 to 2:** `lf.integ` takes the state filter's `integ`, and `rate`
    is dropped.
- **Pins:** the NCO frequency is identical on the update before and
    after a switch; `integ` is equal across it; a seeded `rate` is held;
    a switch then a switch back with `rate` zero is an order-2 loop with
    the same `integ`.

A costs one blob version in the object that owns the loop, and keeps one
steering path. B moves fewer blobs but splits the loop across two
objects, and the coast's `car_held = car` copy would have to learn about
the second one.

#### 2. The numbers

**The cells.** `ρ = C/N0·T` at the antenna:

| carrier, `T`      | 4 dB  | 10 dB |
| ----------------- | ----- | ----- |
| 2.2 GHz, 318.2 µs | 2.398 | 9.547 |
| 2.8 GHz, 250.0 µs | 1.884 | 7.501 |

**Where the receiver sits in StateFilter's rectangle.**

- **Gain:** `K` is the detector's slope at the floor.
    - `code_period`: 0.76 to 0.83 by §4.8's closed form; 0.72 to 0.76 by
        the dev slope table.
    - `partials`: 0.55 to 0.65 by §4.8's Monte Carlo; 0.58 by the slope
        table.
- **Delay:** `d` from the lag instrument (dev). The window's end lags the
    update uniformly over 0 to 1 update. On about 70% of `code_period`
    updates the look-back adds 0.25 to 0.75, so `d` lies in 0 to 1.75.
- **Edges:** both are inside `K_MIN` 0.5 to `K_MAX` 2, and `d` is inside
    `DELAY_MAX` 2.
- **Lower gain edge:** order 3's `K_low` at `bn` 0.0025 to 0.04 is 0.245
    to 0.265 over that delay range. That leaves 9.3 dB of downward margin
    for `code_period` (0.74 / 0.254) and 7.2 dB for `partials`
    (0.58 / 0.254) at `bn` 0.01 and `d` 1.75.
- **Partials, K_MIN and the edge:** `partials` at 0.55 is 0.8 dB above
    `K_MIN` 0.5. That is StateFilter's **stated floor**, the bottom of the
    certified rectangle, not its stability edge. The edge is 0.245 to 0.265
    here, 6.3 to 7.0 dB below 0.55. Below the certified floor the loop is
    still stable, but it is outside what StateFilter claims. Slope at
    hand-over (a frequency error, a decorrelated window) is not measured.
    That is [#3123](https://github.com/doppler-dsp/doppler/issues/3123)'s
    "lower edge under noise", and the reason the measurement logs it.

**The loop's delivered bandwidth at the receiver's `(K, d)`**, as a
fraction of the `bn` asked for:

| order, `bn` | K 0.58, d 0 to 1.75 | K 0.76    | K 1       | K 2       |
| ----------- | ------------------- | --------- | --------- | --------- |
| 3, 0.01     | 0.87-0.90           | 0.90-0.94 | 1.00-1.05 | 1.56-1.69 |
| 3, 0.04     | 0.85-1.00           | 0.89-1.05 | 1.00-1.20 | 1.63-2.26 |
| 2, 0.01     |                     | 0.85-0.88 | 1.01-1.06 |           |

**The bandwidth is the owner's rule, §1.3, as written** (ruled 11-17: "My
rule as written, report squared-phase beside it"). `bn` is set so that
`ρ − 10·log10(2·bn) = 20 dB` at the 4 dB floor, with `ρ` the per-update
SNR there: `bn = ρ_floor / 200`, 0.0120 at 2.2 GHz and 0.0094 at 2.8 GHz.
It is derived at create from `T` and the floor's `ρ`, not stored as a
constant. The validator writes the rule once, `pi_bn_rule()`, and
`--bn-carrier rule` tracks with it. The receiver's create gets one named
function with the same body when it adopts.

**What the loop is expected to read there, on the squared phase.** This
is reported, not designed to. The model is `SNR = 1/(4σ²)` with the noise
referred to phase through the detector's slope `g`:
`σ² = (Bn(g, d)/(g²·ρ))·(1 + Kw/(2ρ))`.

- At the two dev points (order 2, 2.8 GHz, 4 dB, `code_period`) it read
    within 0.5 dB of the measurement: 7.35 to 7.68 against 7.6 at `bn`
    0.04, and 13.78 to 13.86 against 14.3 at 0.01.
- Without the `1/g²` it reads 2 to 3 dB high. That disagrees with §4.8's
    loop-alone jitter, which matched the unreferred form to 6%. The table
    shows measured against both.

At the rule's `bn`, the 4 dB floor, delays 0 to 1.75:

| loop on the squared phase   | 2.2 GHz `cp` | 2.2 GHz `parts` | 2.8 GHz `cp` | 2.8 GHz `parts` |
| --------------------------- | ------------ | --------------- | ------------ | --------------- |
| detector slope `g`          | 0.825        | 0.667           | 0.762        | 0.594           |
| order 2, dB                 | 14.8 to 15.0 | 11.7 to 11.9    | 14.2 to 14.3 | 10.5 to 10.7    |
| order 3, dB                 | 14.6 to 14.9 | 11.2 to 11.4    | 13.9 to 14.1 | 9.8 to 9.9      |
| ramp lag, 400 Hz/s, order 2 | 29.0°        | 29.0°           | 28.9°        | 28.9°           |

- **`g`** is a Monte Carlo of the receiver's own error on the shipped
    `awgn`. The code-period values match §4.8's closed form (0.83, 0.76).
- **Order 3** reads slightly lower than order 2 at the same `bn`: its
    delivered bandwidth at `g` is a little wider.
- **Lag:** order 2's lag at the rule's `bn` is about 29°, which is why
    order 3 comes with the rule. Order 3 has none.
- **Measured at the rule's `bn`, order 2** (dev, 11-17; the same seeds
    as the 0.04 and 0.01 runs). `code_period` reads what the model says:
    14.5 dB against 14.3 at 2.8 GHz, and 14.6 against 15.0 at 2.2 GHz.
    For `partials` (`Kw = 4`) the model is **pessimistic**: 12.3 dB
    measured against 10.7 at 2.8 GHz, and 12.8 against 11.9 at 2.2 GHz,
    0.9 to 1.6 dB under.
    - The model is not tuned to it. Its `Kw = 4` slope is a Monte Carlo of
        equal-SNR partials, and the receiver's are not equal.
    - Static cells work: 13 to 16 of 16 at 4 dB.
    - Every 4 dB ramp cell false-locks, the order-2 lag the table above
        predicts.
    - At 10 dB, 2.8 GHz misses are the code-lock sizing, a separate fix,
        at every bandwidth.

Every figure here is printed by the validator:
`validate_async_dsss_receiver_pullin --design`, the `# design` section.
--emit prints the same section. Each figure is a shipped exact function at
the measured slope and delays. The section asserts the page's stability
claim on every row: the loop is stable at the detector's slope, and the
slope clears order 3's lower gain edge. Its sabotage (a slope of 0.2) goes
red on all 96 order-3 rows.

#### 3. Acquisition

The hand-over's error is 7 to 19 Hz (medians, dev). The tails pass 48 Hz,
and the 27 data-template hand-overs are hundreds of hertz off. Order 3's
pull-in with this discriminator is not known
([#3123](https://github.com/doppler-dsp/doppler/issues/3123)). §4.8 had
the order-2 loop at its sized `bn` holding a 100 Hz step under the ramp
in only 26 of 40 draws.

Three designs, all to be measured:

- **(a) Acquire at order 2, wide, then switch to order 3, narrow.**
    `integ` is carried. `rate` starts at zero or is seeded from the order-2
    loop's `integ` slope over the acquisition. The order-2 pull-in is
    known.
- **(b) Order 3 from the first update, wide, then narrowed by
    `dp_state_filter_configure`.** `configure` keeps `integ` and `rate`, so
    the rate the wide loop learned carries across with no seeding question.
    Its pull-in at the wide `bn` is the unknown.
- **(c) Order 3 narrow from the first update.** Expected to fail: the
    narrow `bn` is 0.001 to 0.012, against hand-over errors past 48 Hz. It
    is measured only as the control.

**When to narrow:** on the same event the coast uses, both flags up
(`code_up && sym_up`, §4.4). A narrowing is a gain change with the
estimates kept, so its transient is bounded by the error at that moment.

#### 4. The window

The owner agreed `code_period` is the mode for this use case (§1.5: a
symbol is at least a code period at every 415.1 carrier). The default
flips on results. The order sharpens the case for it:

- The slope is higher (0.74 against 0.58).
- `Kw = 1` takes less squaring loss than `Kw = 4`.
- So `partials` needs a loop 2.6 times narrower for the same loop SNR
    (0.0009 against 0.0023 at 2.8 GHz).
- The window comparison (dev) had 0 false locks and 35 fold crossings for
    `code_period`, against 4 and 1,337 for `partials`.

The proposal is that order 3 and `code_period` are ruled together, with
`partials` kept as the option it is.

#### 5. Open, not built

- **Updating the carrier loop on the code loop's epoch** instead of the
    receiver's sample grid. That removes the delay that sweeps over 0 to 1
    update (the lag instrument). It is not ruled.
- **Coast and release reading the despreader's own flags** instead of the
    symbol-lock statistic. Not ruled.
- **The 2.8 GHz 10 dB code-lock sizing** (the look count from the
    despread C/N0) is a separate fix and is kept out of this change.

#### 6. The measurement that decides

The pull-in validator, extended:

- A `--loop-order 2|3` flag beside `--bn-carrier`, and the acquisition
    design of §3 as a flag.
- A `# design` section printing every figure above from the shipped
    functions, so the page cites the tree.
- Runs: the static and ramp cells at 4 and 10 dB, both carriers, both
    windows, the same seeds as the order-2 runs.

It reports the order-2 table's columns: works, false locks, loop SNR
measured against design, fold crossings, lock changes, time to lock. It
adds two: the slope at hand-over, and the lowest per-block slope seen,
against `K_low`. The table decides the order, the window, the acquisition
design and the `bn` convention.

______________________________________________________________________

## 4.10, moved from the design page (2026-11-23)

The design page's §4.10 carrier-loop text as it stood at `7b86529c9`, moved unchanged when §4.10 was rewritten to the loop that is built. It describes the proposal the owner ruled on 2026-11-22 ("Let's do it") and the half-bandwidth sweep read at `1b7312b09`; the built loop differs from it where the design page now says so (the swap took option (b) of #3224, the slope divided in `dp_carrier_nda_loop_error()`, and the carrier lock's length is sized by `dp_det_ratio_block_len()`). Line numbers in it are into the files at that time.

### The pre-despread carrier loop, as proposed and swept (page text at 7b86529c9)

#### The pre-despread carrier loop (the existing `Costas`, `dp_costas_state_t`)

The pre-despread loop **is** `dp_costas`: `dp_costas_init()` at `async_dsss_receiver_core.c:387` (and `:170` for the refine's frozen copy), with bn `DP_ASYNC_DSSS_RX_BN_CARRIER` = 0.04 and ζ 0.707. Everything below is configuration of that object through setters it already has, except the lock metric's block average.

- **bn from §1.3's rule**: `bn = ρ_floor · S_L / 200`, a loop SNR of 20 dB at the floor counting the squaring loss. That is 0.00993 at 2.2 GHz and 0.00744 at 2.8 GHz (`dp_async_dsss_receiver_carrier_bn()`).
- **Order 2.** The use case's 11 Hz/s residual is a ramp, which a second-order loop holds with a steady phase error of `2π R T² / (ω_n T)²`, `ω_n T = 8ζ bn / (4ζ² + 1)`. At the rule's bn the pull-in validator's `--design` prints 1.16° (2.2 GHz) and 1.27° (2.8 GHz), under the loop's jitter, so a third order would remove an error that does not matter.
- **Pull-in at hand-over.** Reliable to twice `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`: 31.2 Hz (2.2 GHz) and 29.8 Hz (2.8 GHz) at the rule's bn (the pull-in rows' `base_pullin_hz`, 15.59 / 14.89 Hz). Step D's worst fine hand-over error, 1.68 Hz over 720 draws, is far inside it.
    - Whether the tail past 37.6 Hz needs a wide acquisition bn that narrows after pull-in is **not derived**: it needs the hand-over error's distribution at the floor, set against the bound.
- **The search depth tied to bn.** `DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS` requires `coherent_bins ≥ 1/bn` for a receiver without the refine, so that half the search's Doppler row lies inside the pull-in bound. At the rule's bn that is 83 bins (2.2 GHz) and 106 (2.8 GHz). The engine runs 108 and 140 (the pull-in validator's `# search`), which holds with about 30% margin at both carriers. With `refine` always on (D2, proposed) the hand-over comes from the refine, not the search's row, so the requirement no longer binds. It moves with bn if it is kept.

#### The pre-despread carrier loop becomes `carrier_nda`, and the half-bandwidth rule is tested on it (proposed; not built, not run)

**The rulings (owner, 2026-11-22).**

- A second-order loop is predictable for a frequency step under half its loop bandwidth, and where that holds "depends on the detector".
- "The snr is too low for decision-directed".
- Every loop and lock statistic "should be non data-aided", and "all be calculated on the despread signal".
- The phase detector "should see unit amplitude - as far as possible".
- The first loop is the library's NDA loop: "I thought we already had this NDA loop?", then, on this row's reuse answer, "Agreed, and the division is correct but the denominator could be averaged as well".

**The word to build (owner, 2026-11-22): "Let's do it".** The owner gave it on the recommended set, as relayed by visionary-architect, who recorded it as five rulings:

- The 20 dB loop-SNR rule counts the squaring loss: bn 0.00993 at 2.2 GHz and 0.00744 at 2.8 GHz.
- The denominator is the unit amplitude. The averaged form `⟨abs(w)²⟩` bounds it from above, through the derived clamp below.
- The error-rate window is as proposed ("The error-rate window", below).
- The block lock detectors are sized as proposed ("The five lock detectors at today's settings", below). The sync detector waits for its derivation.
- The hand-over is the M-th power of the summation's intermediate dumps ("The hand-over: the M-th power of the refine's partial dumps", below).

They are built in this order, each step with its pin and its sabotage:

1. the meter;
1. `carrier_nda`'s options, on the object alone;
1. the sweep below, on that commit.

The receiver's swap to `carrier_nda`, the hand-over and the receiver's detector changes wait until the owner has read the sweep.

So the pre-despread loop becomes `carrier_nda` at M = 2, fed the Dll's despread window sum once a code period, and `Costas` gains no detector mode. This row derives that loop at the four cells, compares its two denominators, and specifies the sweep that tests the half-bandwidth rule on it.

**Every number in this row is printed by `validate_costas_pullin --design`.** It derives the S-curve by quadrature of the window sum's Gaussian noise and runs the loop's mean equations. It draws nothing and adds no noise. Its `today` rows are the present receiver's `Costas` detector, kept for comparison. Half the loop bandwidth is `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`, `bn / (2T)`: 18.84 Hz at both carriers at the rule's bn, where `B_L = bn / T` = 37.7 Hz.

##### Today's detector, and why it goes

`Costas`'s detector is `sgn(Re P) · Im P / |P|` (`dp_costas_update()`), the sine of P's phase folded to ±90°. The receiver feeds it a unit phasor at half the angle of the squared window sum (`async_dsss_receiver_core.c:870-887`). `½ atan2` of the square is the same fold as the sign decision. So the error is decision-directed in effect, whichever feed it gets, and the comment at `:872-883` calling it "the NDA principle" of `MpskReceiver`'s loop is not what it computes.

##### `carrier_nda` at M = 2, and its two denominators

Its error is `Im((z/|z|)²) = 2IQ/(I² + Q²)`, the I·Q detector (`dp_carrier_nda_disc()`, `carrier_nda_core.h:292`). Its lock signal is `(I² − Q²)/(I² + Q²)`. On the window sum `w = I + jQ` at update SNR `γ = C/N0 · T`, the two denominators are:

- **as it is:** the update's own `I² + Q²`, a per-update limiter;
- **the owner's option:** the same numerator over an average of `I² + Q²`.

The average of `I² + Q²` is `A² + E|n|²`, signal plus noise. So the averaged form's gain is `A²/(A² + E|n|²) = γ/(γ + 1)`. That is the size of "as far as possible" without subtracting the noise: 0.706 (−1.51 dB) and 0.653 (−1.85 dB) at the floor, and 0.905 and 0.882 at 10 dB. Subtracting the Dll's noise estimate would take it to 1, at the cost of that estimate's own error. That is the `iq_unit` row, left for the owner.

Slopes are given in the convention where an ideal detector's slope is 1 (`I·Q/A²`), so they compare directly with today's.

| cell   | γ, dB | today: slope, `B_eff/B_L` | limiter: slope, `B_eff/B_L` | averaged: slope, `B_eff/B_L` | unit (noise subtracted): slope |
| ------ | ----- | ------------------------- | --------------------------- | ---------------------------- | ------------------------------ |
| 2.2/4  | 3.80  | 0.826, 0.884              | 0.621, 0.747                | 0.706, 0.804                 | 1, 1                           |
| 2.8/4  | 2.75  | 0.761, 0.841              | 0.550, 0.700                | 0.653, 0.769                 | 1, 1                           |
| 2.2/10 | 9.80  | 0.973, 0.982              | 0.895, 0.930                | 0.905, 0.937                 | 1, 1                           |
| 2.8/10 | 8.75  | 0.964, 0.976              | 0.867, 0.911                | 0.882, 0.922                 | 1, 1                           |

**Noise and loop SNR at the rule's bn.** `var(e)/K²` is the noise at the loop's input. The jitter is `σ_θ² = 2 B_eff T var(e)/K²`, and the loop SNR is `1/σ_θ²`.

| cell   | limiter: var/K², σ_θ, loop SNR | averaged: var/K², σ_θ, loop SNR |
| ------ | ------------------------------ | ------------------------------- |
| 2.2/4  | 0.258, 3.89°, 23.4 dB          | 0.252, 3.99°, 23.1 dB           |
| 2.8/4  | 0.352, 3.90°, 23.3 dB          | 0.336, 4.00°, 23.1 dB           |
| 2.2/10 | 0.055, 2.01°, 29.1 dB          | 0.055, 2.02°, 29.1 dB           |
| 2.8/10 | 0.071, 2.00°, 29.1 dB          | 0.071, 2.01°, 29.1 dB           |

- **The averaged form has less noise at the loop's input**, by 0.10 dB at 2.2/4 and 0.20 dB at 2.8/4.
- **Its σ_θ reads higher at the same bn only because it keeps more of its bandwidth.** The limiter's lower jitter is its narrower loop, not a better detector.
- **Effective bn against design over 4 to 10 dB:** the limiter's spans 0.70 to 0.93, the averaged 0.77 to 0.94, today's 0.84 to 0.98.

**The averaging length.** An EMA of α = 1/256 updates: 81 ms at 2.2 GHz and 64 ms at 2.8, against the loop's `1/(4 B_L)` = 6.6 ms.

- **Slow enough not to modulate the error**, at 10 to 12 times slower. Its relative sd is `√(2γ + 1)/(γ + 1) · √(α/(2 − α))`: 3.1% / 3.3% at the floor and 1.9% / 2.1% at 10 dB.
- **Fast enough for the use case's level changes**, which follow range over a pass, seconds and longer. After a step it follows in about 3 time constants (0.25 s). Until then the gain is off by the step's ratio.
- **Before lock** it reads what it reads in lock: `|w|²` does not depend on the carrier phase. So the gain during pull-in is the gain in track. It needs only the code aligned, which the hand-over gives, and loses only the window's sinc to the frequency error: under 0.01 dB at 2 `B_L` and the rule's bn.
- **It starts as a cumulative mean from the hand-over**, the Dll's own boot (`lock_nz`). After 16 updates (5 ms) its sd is under 20% at the floor.

**The unit form: subtracting the noise, and what it costs.** "Unit amplitude - as far as possible" reaches 1 only if the noise is taken out of the denominator: `Â² = ⟨abs(w)²⟩ − N̂_w`, with `N̂_w` the Dll's offset-tap noise estimate (`noise_ema`, `dll_core.c:158`). It is converted from the look's normalization to the window sum's by the geometry's sample counts, a conversion pinned in the build. At the floor it moves the worst-start edge from 0.27 to 0.29 `B_L` to 0.38, and the effective bandwidth to the design bn.

- **The noise estimate's own error.** `noise_ema` is an EMA of the offset tap's power, once a look (a symbol), at α = 1/1024 (the code rule's `alpha`, `rules.csv`), booted as a cumulative mean (`lock_nz`). One look's power is exponential, relative sd 1, so the EMA's relative sd is `√(α/(2 − α))` = 2.2%, over about 0.68 s.
- **The gain's error.** In units of the noise power, `⟨abs(w)²⟩` at α = 1/256 has sd `√(2γ + 1) · 0.044`, and `N̂_w` has sd 0.022. So `Â²`'s relative sd is 4.5% (2.2/4), 5.3% (2.8/4), 2.1% (2.2/10) and 2.4% (2.8/10). That is the gain's sd, and about ±3% on the effective bn at the floor, against the averaged form's 3.1 to 3.3% on a gain that sits at 0.65 to 0.71.
- **Its biases.** The offset code's Gold sidelobe in `N̂_w` is at most (65/1023)² of `A²`, a 0.4% gain error. The look-back's pick of the strongest window inflates `⟨abs(w)²⟩` under noise, in both forms alike. It is not derived; the run prints `Â²` beside the truth's `A²`.
- **At boot, and when signal less noise goes small or negative.** Both averages boot as cumulative means. After 16 updates `Â²` has a relative sd of 27% (2.2/4) and 32% (2.8/4), and the chance it is at or below 0 is about 10⁻⁴. A small `Â²` is a large gain, and a negative one turns the loop's sign. So `Â²` is clamped between two values:
    - **below,** at `⟨abs(w)²⟩ · γ_d / (γ_d + 1)`, with `γ_d` the update SNR at the receiver's design C/N0, which it is built with (`cn0_dbhz`). At the floor the gain is then at most 1, and at higher SNR the clamp lies below the estimate and is inactive.
    - **above,** at `⟨abs(w)²⟩`, which is the averaged form.
    - The clamp is derived from the design point, not fitted. With no signal it holds the gain at the averaged form's.

**Recommendation: the unit form, with the clamp. The averaged form is its floor and its fallback.**

- At the floor its no-slip edge is 0.38 `B_L` (14.4 Hz at today's rule bn) against 0.27 to 0.29 (10.3 to 10.9 Hz), 31 to 39% wider.
- Its effective bandwidth is the design bn ±3% at every level, against 0.77 to 0.94.
- It costs a dependence on the Dll's noise estimate, a gain sd of 4.5 to 5.3% at the floor against 3.1 to 3.3%, and a clamp at boot.
- The dwell paper below sizes the refine to each, since the hand-over requirement is the edge: the averaged form's narrower edge needs a longer dwell.
- Both forms are options in `carrier_nda`, with its default unchanged (the limiter). Each is pinned and sabotaged there: the slope at a known power, the gain against level, and the clamp at boot, with the option ignored as the failing case. `MpskReceiver`'s loop may take either later, on its own evidence; not in this change.

**All of it on the despread signal.** The error, the averaged denominator and the lock statistic are all formed on the Dll's despread window sum, `w = dp_dll_get_window_sum()` (read at `async_dsss_receiver_core.c:884`), or on sums of it.

- **Nothing in the carrier loop's gain path is measured before despreading.** The one pre-despread operation is the wipe-off, a rotation by the NCO once a sample. It measures nothing.
- **The receiver's one AGC is `MpskReceiver`'s** (`DP_MPSK_RX_AGC_BW_RATIO`, `:379`). It acts after despreading and feeds the demodulator's timing detector level, not this loop.
- **Why**, in numbers:

| cell   | SNR of one window sum (γ) | SNR of one pre-despread sample (C/N0 / 11 MSa/s) |
| ------ | ------------------------- | ------------------------------------------------ |
| 2.2/4  | 3.80 dB                   | −31.6 dB                                         |
| 2.8/4  | 2.75 dB                   | −31.6 dB                                         |
| 2.2/10 | 9.80 dB                   | −25.6 dB                                         |
| 2.8/10 | 8.75 dB                   | −25.6 dB                                         |

**The loop SNR rule counts the squaring loss** (§1.3, the owner's ruling): `bn = ρ · S_L / 200`, 0.00993 and 0.00744. I·Q's loss at the floor is 0.82 dB (2.2 GHz) and 1.02 dB (2.8 GHz), and the averaged denominator's gain moves the effective bandwidth further (0.80 / 0.77). §1.3's form `ρ/(2bn)` is 3 dB under `1/σ_θ²` for an ideal loop: the table's 23.1 dB at the floor is that form's 20 dB.

##### The half-bandwidth rule on this detector: the mean loop's edge

The S-curve is `sin 2φ` in shape: it peaks at ±45°, and its restoring range ends at the unstable null at ±90°, as today's does. Both 0 and π are lock points for BPSK. So a start near the null may end at the adjacent one: one lock point crossed, a choice of ambiguity resolved downstream. **A slip is two or more lock points crossed.**

The edge below is the largest step from which no start phase slips (the worst start), and from which the start at 0 crosses none. It uses the mean equations, the detector's mean S-curve at its slope, and the rule's bn. Its peak restoring force is half of today's high-SNR peak (½ at 45° against today's 0.82 at 63° at 10 dB), and that is what sets the edge.

| cell   | today: worst, start 0 | limiter: worst, start 0 | averaged: worst, start 0 | unit: worst, start 0 |
| ------ | --------------------- | ----------------------- | ------------------------ | -------------------- |
| 2.2/4  | 0.405, 0.482 `B_L`    | 0.263, 0.332            | 0.290, 0.361             | 0.382, 0.458         |
| 2.8/4  | 0.368, 0.442          | 0.240, 0.307            | 0.274, 0.344             | 0.383, 0.459         |
| 2.2/10 | 0.572, 0.653          | 0.349, 0.424            | 0.353, 0.428             | 0.382, 0.458         |
| 2.8/10 | 0.553, 0.633          | 0.342, 0.416            | 0.347, 0.421             | 0.383, 0.459         |

**What this does to the rule.** For `carrier_nda` at M = 2 the half-bandwidth rule is predicted not to hold at any cell. The worst-start edge is 0.27 to 0.29 `B_L` at the floor (10.3 to 10.9 Hz at the rule's bn) and 0.35 at 10 dB (13.1 to 13.3 Hz) with the averaged denominator. Even at unit amplitude it is 0.38. In units of the loop's own effective bandwidth the averaged edges are 0.36 at the floor and 0.38 at 10 dB: the gain lost to the noise explains part of the gap, the S-curve's half-height peak the rest. The hand-over requirement that follows from the owner's rule, for this detector, is that edge, not one half. The sweep tests it.

##### The sweep, on `carrier_nda` at M = 2 (after its changes are built)

It cannot run on today's `carrier_nda`, which updates once a sample and has no averaged denominator. It runs after the changes listed below, in the configuration the receiver would build: once a code period, on the window sum, ζ 0.707.

- **Points:**
    - the step `Δf/B_L` at 0.15, 0.20, 0.25, 0.30, 0.35, 0.40, 0.45, 0.50, 0.65, 1.0 and 2.0, both signs, read as separate sets of 60 and pooled;
    - γ at the four cells;
    - the rule's bn: 0.00993 / 0.00744 (§1.3, the 20 dB counting the squaring loss);
    - three denominators: the limiter, the averaged, and the unit form with its clamp;
    - 60 draws a point.
    - That is 11 × 2 × 4 × 3 × 60 = 15,840 draws.
- **Each draw** starts at a uniform phase from its own stream, independent of the sign, the data and the noise. The phase is `dp_xs32` seeded `104729 · seed + 7`, the data `7919 · seed + 3`, and the noise `dp_awgn` seeded `7919 · seed + 1`. A draw runs to its sustained lock plus 1,000 updates, capped at 20 s of updates.
- **Readings, from the loop's probes**, with the `.nco` probe `carrier_nda` gains:
    - **the phase error** at the update's middle: the truth's phase less the summed `.nco` command;
    - **its pin:** the summed probe is the LO's phase word, and read one update late it is not;
    - **the lock points crossed** by the lock time, and the gross crossings;
    - **the lock time**, the start of the first 200-update run inside `3 σ_θ` of a lock point, then 90% of the rest (`dp_ber_lock_symbol()`). `σ_θ` is the derived jitter, checked on every draw against the folded error's sd past the lock;
    - **beside it**, `.freq` within `B_L/4` (comparable with run 415's `t_pull_s`) and the `.locked` flag's sustained time;
    - **the mean loop's prediction** for the draw's own start phase and step.
- **The prediction, fixed before the run:**
    1. **Slips.** At or below a configuration's worst-start edge, 0 of 60 draws a sign cross two or more lock points. Past it, the share is above 0 by the first grid point beyond the edge. The owner's one half is predicted to show slips at every cell.
    1. **Lock points crossed.** Draws starting `3 σ_θ` or more from the null cross the number their own start predicts.
    1. **Lock time.** Inside the edge, a draw starting `3 σ_θ` or more from the null locks by the point's budget. The budget is the worst over such starts of the mean loop's last update more than `σ_θ` from its lock point, printed by `--design`. `5 / B_eff` is printed beside it.
        - A local pilot of today's detector (60 draws, one point) had 3 of 52 such draws past the budget, up to 0.128 s against 0.098 s.
        - So this prediction may be refuted by the noise's delay of the first sustained run, which is not derived. The prediction is kept as written; a refutation is read as that.
- **The control, which must fail:** a step of 10 `B_L`, both signs, 60 draws in each of the twelve configurations (four cells, three denominators). The mean loop spins through the whole 20 s cap in every configuration, so every draw should reach the cap slipping throughout. A draw that locks inside 20 s refutes that.
- **Run:** 15,840 draws plus 1,440 control, one job on swiftgo-ai9465 from a clean detached tree at the commit that builds `carrier_nda`'s changes. About 5.3 CPU-hours, 20 minutes over 16 processes. One shard is timed first, and the rows are committed with their command.

**`validate_costas_pullin --half-bw`** runs this sweep on `carrier_nda` from `1b7312b09`, where today's `Costas` draw was retired. `--design` prints the predictions below, the object's filter for each configuration, and each point's budget.

##### The sweep's read, at `1b7312b09`

The run: 17,280 draws (288 points × 60) in 16 shards, one job on swiftgo-ai9465 from a clean detached tree, 15 minutes. The rows, `--design`'s output and the read script are `async-dsss-receiver-measurements/sweep-1b7312b09/`. `python3 read_sweep.py .` prints every number below.

**The configured loop is the design's, measured.** From the jitter, `B_eff` is the design's `B_eff` times (the tail's sd / the derived σ)², over the locked draws inside the edge. It reads 0.964 to 1.003 of the design at the twelve configurations. Eleven of the 95% intervals hold 1; the twelfth (2.8/10, averaged) is [0.929, 0.998].

| prediction                                                                                     | verdict                | the reading                                                                                                                                                                                                                                                                                            |
| ---------------------------------------------------------------------------------------------- | ---------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 4. The 10 `B_L` control never locks inside 20 s                                                | **holds**              | 0 of 1,440 locked                                                                                                                                                                                                                                                                                      |
| 1. At or below the worst-start edge, no draw slips; past it, some do from the first grid point | **refuted as written** | 13 (configuration, step) pairs inside the noise-free edge slipped, 1 to 8 draws in 120, all at the last one or two grid points under it. Past the edge every configuration slipped from the first point. The owner's one half slips at all twelve configurations, 72 to 120 draws in 120, as predicted |
| 2. A draw starting 3 σ or more from the null crosses the lock points its start predicts        | **refuted as written** | 9,268 of 14,608 agree. Inside the edge 5,277 of 5,440 (97.0%); past it 3,991 of 9,168, where the mean loop spins and the noise picks where it stops                                                                                                                                                    |
| 3. Inside the edge, such a draw locks by the point's budget                                    | **refuted as written** | 114 of 5,560 (2.1%) locked after it, by up to 0.088 s against budgets of 0.12 to 0.27 s. The pilot had flagged this: the noise's delay of the first sustained run is not derived                                                                                                                       |

**The noise-free edge is not the noisy one.** In 120 draws no configuration slipped up to a step of 0.57 to 0.87 of its mean-loop edge, and the first slips came at 0.76 to 1.02 of it:

| cell   | limiter: edge, last step with no slip, first slip | averaged          | unit              |
| ------ | ------------------------------------------------- | ----------------- | ----------------- |
| 2.2/4  | 0.263, 0.15, 0.20 `B_L`                           | 0.291, 0.20, 0.25 | 0.382, 0.25, 0.30 |
| 2.8/4  | 0.240, 0.15, 0.20                                 | 0.274, 0.20, 0.25 | 0.383, 0.25, 0.30 |
| 2.2/10 | 0.350, 0.30, 0.35                                 | 0.353, 0.30, 0.35 | 0.382, 0.30, 0.35 |
| 2.8/10 | 0.343, 0.30, 0.35                                 | 0.347, 0.30, 0.35 | 0.383, 0.30, 0.35 |

**What it says about the owner's rule.** For `carrier_nda` at M = 2 the half-bandwidth rule does not hold, at any cell or with any denominator. A step under the last slip-free one is the reach. 0 slips in 120 draws bounds the slip probability under 3% (95%). The reach is 0.15 to 0.25 `B_L` at the floor and 0.30 at 10 dB:

- the unit form, 7.8 Hz (2.2 GHz) and 7.4 Hz (2.8 GHz) at the floor;
- the averaged form, 6.2 and 6.0 Hz;
- the limiter, 4.7 and 4.5 Hz;
- 9.4 and 8.9 Hz at 10 dB for every form.

`B_L` is 31.2 and 29.8 Hz at the rule's bn with the squaring loss. The hand-over requirement is that reach, not the mean-loop edge. The fine estimate proposed above (sd 0.2 Hz, age about 1 Hz at 11 Hz/s) sits inside it.

**The `.nco` pin, and its limit.** The summed probe is the NCO's word to under 10⁻³ cycles on every draw of up to 4,145 updates (1.3 s). Past that the float probe's rounding accumulates: up to 1.2 × 10⁻² cycles (4.3°) on a locked draw and 1.9 × 10⁻² on a capped one. Read one update late it is off by at least 2.7 × 10⁻³ on every locked draw. The verdicts above rest on draws that lock inside their budgets, well under 1.3 s, or on counts of whole half-cycles, which 4° does not move. A rerun accumulates the phase from the NCO's word.

**The owner's rulings on the sweep, 2026-11-22: "1 go, 2 yes, 3 lock time".**

1. The receiver's swap to `carrier_nda` goes ahead.
1. #3224, yes: the object accounts for its own detector slope, so `bn` is the loop's bandwidth.
1. The hand-over's requirement is a lock time within a budget, not zero slips. With it: "Slips can't reliably be controlled". A cycle slip on the way in is therefore a reading, never a pass criterion: no check, pin or prediction may require zero slips during pull-in. Each is printed, and the gate is lock inside the budget and inside 20 s.

**Prediction 3, restated as ruling 3 makes it.** The budget is a lock-time bound as a function of the hand-over error in `B_L`, taken from this sweep with its interval. It is not `5 / B_eff`, and not the mean loop's last excursion.

- The table holds every draw of a step: both signs and every start phase, slips included.
- The worst of 120 bounds the chance of a longer lock under 2.5% (95%, the rule of three).
- `read_sweep.py` prints every step, with the 90th percentile beside these.

Time to the sustained phase lock, s, median / worst of 120 draws, by the hand-over error:

| cell   | form     | 0.25 `B_L`  | 0.5         | 1.0         | 2.0          | unlocked in 20 s |
| ------ | -------- | ----------- | ----------- | ----------- | ------------ | ---------------- |
| 2.2/4  | limiter  | 0.12 / 0.26 | 0.38 / 0.59 | 1.43 / 1.92 | 5.87 / 8.27  | 0 of 480         |
| 2.2/4  | averaged | 0.10 / 0.23 | 0.29 / 0.45 | 1.16 / 1.67 | 4.40 / 7.32  | 0 of 480         |
| 2.2/4  | unit     | 0.06 / 0.12 | 0.15 / 0.27 | 0.57 / 0.86 | 2.32 / 3.36  | 0 of 480         |
| 2.8/4  | limiter  | 0.17 / 0.31 | 0.51 / 0.76 | 1.92 / 2.87 | 7.86 / 12.39 | 2 of 480         |
| 2.8/4  | averaged | 0.11 / 0.24 | 0.36 / 0.66 | 1.38 / 2.18 | 5.52 / 7.83  | 0 of 480         |
| 2.8/4  | unit     | 0.06 / 0.18 | 0.16 / 0.28 | 0.57 / 0.94 | 2.27 / 3.65  | 0 of 480         |
| 2.2/10 | limiter  | 0.08 / 0.20 | 0.21 / 0.29 | 0.73 / 0.84 | 2.83 / 3.29  | 0 of 480         |
| 2.2/10 | averaged | 0.08 / 0.16 | 0.21 / 0.32 | 0.71 / 0.86 | 2.75 / 3.30  | 0 of 480         |
| 2.2/10 | unit     | 0.07 / 0.14 | 0.17 / 0.28 | 0.58 / 0.68 | 2.27 / 2.60  | 0 of 480         |
| 2.8/10 | limiter  | 0.09 / 0.20 | 0.23 / 0.30 | 0.79 / 0.94 | 3.09 / 3.55  | 0 of 480         |
| 2.8/10 | averaged | 0.09 / 0.19 | 0.22 / 0.32 | 0.77 / 0.92 | 2.97 / 3.62  | 0 of 480         |
| 2.8/10 | unit     | 0.08 / 0.19 | 0.17 / 0.25 | 0.59 / 0.76 | 2.33 / 2.86  | 0 of 480         |

The unit form locks about twice as fast as the averaged form at the floor. Up to 2 `B_L` every form locks inside 20 s, except 2 of 480 draws of the limiter at 2.8/4.

##### `carrier_nda`'s options

Built at `cac908f39`, step 2 of the build order, on the object alone; the review's four defects are fixed at the commit after it. Each option is off by default. `steps()`, `MpskReceiver` (which shares only `dp_carrier_nda_disc()`) and every existing caller are unchanged.

| option            | the call                                                    | what it does                                                                                                                                                                                                                                                                                                                                                                                               | its pin, in `test_carrier_nda_core.c` §17                                                                                                                                                                                                                                                                                                                                                       |
| ----------------- | ----------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| the update period | `dp_carrier_nda_set_update_period (s, t_upd)`               | `bn` per update; the filter's output, cycles an update, is spread over the update's `t_upd` samples (`dp_carrier_nda_steer()`), and `get_norm_freq` follows. `steps()` is the per-sample loop and returns 0 at any other period. On a running loop the integrator, cycles an update, is rescaled by new over old, so the tracked frequency holds through the call                                          | the steer against an independent filter, exactly; a composer's sums at 0.2 `B_L` settle on the step, and with the period left at 1 they do not; a loop tracking 0.004 cycles a sample keeps it through a change of period to 64, which unscaled would read 64 times low                                                                                                                         |
| the denominator   | `dp_carrier_nda_set_denominator (s, alpha, gamma_d)`        | `alpha` 1 with `gamma_d` 0 is the limiter (the default, `dp_carrier_nda_disc()`'s arithmetic); `alpha` < 1 the averaged form, an EMA booted as a cumulative mean; `gamma_d` > 0 the unit form, the average less the caller's noise power, clamped between `avg · γ_d/(γ_d + 1)` and `avg`. M = 2 only, except the limiter                                                                                  | the quotient on known inputs, exactly, against the limiter's value; the same at 10⁻³ and 10³ times the level; the clamp from below, from a noise past the power (the sign kept) and from above; the weight at α once the boot's 1/n falls under it; under noise at γ 2.4, the averaged gain 0.718 against `γ/(γ + 1)` = 0.706 and the unit gain 1.017 against 1, the limiter's 0.639 under both |
| the block lock    | `dp_carrier_nda_set_block_lock (s, len, pfa, n_up, n_down)` | `R = Σ(I² − Q²)/Σ(I² + Q²)` on a block, once a block, against the Beta threshold through `dp_det_threshold_f()`: `r = (g − 1)/(g + 1)`. M = 2 only, and `len` at most `DP_CARRIER_NDA_BLOCK_MAX_LEN` (10⁷): against scipy the quantile holds r to 10⁻⁹ relative there and fails outright between 2 × 10⁸ and 5 × 10⁸. `configure_lock()` returns to the EMA, so `block_thresh` and the rule deciding agree | 0.518 at 31 updates and 0.463 at 40 (this page's table); 211 crossings in 200,000 noise blocks against Pfa 10⁻³ (Wilson 99%); the decision's 2 up and 3 down; the length cap and a length past 2³¹ refused                                                                                                                                                                                      |
| `.nco`            | `set_telemetry`                                             | the full NCO command, cycles a sample, a fifth probe                                                                                                                                                                                                                                                                                                                                                       | the probe list and its record, against `.freq`; the command and its record at a period of 64, the filter's output over the period                                                                                                                                                                                                                                                               |

- **One update, for a composer:** `dp_carrier_nda_update (s, z, noise_pw)` runs the configured denominator and lock on its integrate-and-dump `z`, then steers. `steps()` calls it, and at the defaults it is the same arithmetic in the same order.
- **State version 6.** The options and their running sums are in the blob, and a blob its setters and an update could not leave is refused. That covers a period under 1, an unknown form or weight, an averaged form at M ≠ 2, a block of 1, a count past its block, sums an update could not give (`abs(num) > den`, `den < 0`, any sum with the block off or at a block's start), an average under 0 or left with the limiter, the lock rule apart from the block's threshold, the padding word, and a v5 blob. Fifteen forgeries are pinned.
    - The block's threshold is checked against its `(len, pfa)` within 10⁻⁹ relative, not bit for bit. It comes out of a bisection over `lgamma` and a continued fraction, so a blob written on one libm may differ by ulps on another, and a threshold one ulp off restores (pinned).
    - The four 32-bit fields sit together with a zero word (`opt_zero`), so the whole-struct blob has no padding among them.
- **Sabotage.** Each of twenty breaks turns §17 red, from 1 to 10 checks:
    - the steer not spread; the denominator ignored; the unit form unclamped; the average not booted; the weight held at 1/n;
    - the block lock ignored; the threshold left as `g`; the threshold compared bit for bit; no length cap; `configure_lock()` leaving the block in force;
    - no `.nco` emit; `steps()` ignoring a period; `get_norm_freq` not spread; the period's integrator not rescaled;
    - the period, the block's sums, the sums with the block off, the limiter's average, the padding word or the lock rule's agreement left out of the blob check.
- **The defaults, shown unchanged.**
    - Every existing C, Python, stub and state-matrix test passes.
    - `carrier_nda`'s validation report regenerates byte-identical data on this tree and on the base (`befe01125`). The committed data was already stale against that base. `cac908f39` carries its regeneration, and the data's change is not that commit's effect: the base regenerates the same bytes.
- **The Python face grew.**
    - `set_update_period`, `set_denominator`, `set_block_lock` and `block_thresh` are bound. #2022's gate probes every mutator, and its exempt list only shrinks, so a C-only setter could not land. Bound, the three read TRAVELS. A second state-matrix row, `CarrierNda_m2`, gives the probe the order they accept.
    - `set_denominator` takes two numbers, not a mode name. A method's `string_enum` renders as `str` in the stub, which no probe can make; an init parameter's renders as `Literal`.
    - The probe list gains `car.nco`.

**The gains under noise read high, inside the interval.** §17's gain row measures the averaged form at 0.718 against `γ/(γ + 1)` = 0.706, and the unit form at 1.017 against 1.

- Its estimate's sd, from the error's variance `2A² + 1` over 200,000 updates and divided by `sin 0.2`, is 0.0080 for the averaged form and 0.0113 for the unit form. Both readings are +1.5 σ.
- The three forms read one noise stream (seed 99), so that is one draw seen twice, not two biases.
- The quotient's own bias, `var(avg)/avg²` at α 1/256, is about 0.1%.

**The detector's slope (#3224).**

- **The finding.** `dp_carrier_nda_disc()` is scaled to slope 2 at lock for every M (`sin 2θ` at M = 2), and `dp_loop_filter`'s gains assume the rest of the loop has unit gain.
    - So the object's `bn` is its filter's design value, not its loop's bandwidth. At ζ 0.707 the closed loop runs about 1.67 times wider, at ζ about 1.0.
    - This holds for `MpskReceiver`'s carrier loop too, and nothing in either validation report measures the bandwidth against `bn`. That is a fact about the shipped object, filed on the general object.
- **The sweep's handling.** The sweep configures the object's filter so that the closed loop is the design's. It solves `2·kp′ = kp(bn, 0.707)` and `2·ki′ = ki(bn, 0.707)` on `dp_loop_filter_init()`'s own gains, giving bn′ 0.006593 / 0.004952 and ζ′ 0.498. The solve is pinned, and the sweep's read sets the jitter it measures against the design's.
- **For the receiver swap, two options:**
    - (a) **Configure (bn′, ζ′) at the call site,** as the sweep does. Nothing in the object changes. The receiver carries a solve, and `bn` stays nominal for every other caller.
    - (b) **The object owns its slope,** so `bn` means the loop's bandwidth for every M and every denominator. The averaged form's `γ/(γ + 1)` is the same kind of term. That changes every caller's loop and every pinned pull-in and settling number in `carrier_nda`'s and `MpskReceiver`'s reports.
    - **Recommended: (b),** once the owner rules on #3224. A general object's `bn` that names its loop's bandwidth is the object's job, and (a) would leave the receiver as the one caller whose `bn` means what it says. Until then the swap can use (a), which is exactly the configuration the sweep validates.

**The receiver:**

- `s->car`, `s->car_held` (the coast's snapshot) and `s->car_frozen` (the refine's) become `carrier_nda`, by-value POD; the boxcar ring is inline (`boxcar_core.h:61`), so the coast's struct copy holds.
- Once a code period it calls `dp_carrier_nda_disc()` on the window sum and `_steer()`, with the boxcar arm bypassed: the window sum is already the integrate-and-dump.
- The rate aid's tap, `dp_costas_get_norm_freq (&s->car)` at `:901` and `:2339`, becomes `dp_carrier_nda_get_norm_freq()`.
- The probes stay under `rx.car`, so the pull-in harness and its figures keep their names.
- The receiver's state version moves.

**Why two carrier loops in cascade.**

- **The first loop runs before despreading.** It keeps the Dll's coherent integration coherent and supplies the code loop's rate aid, the coupling of §1.8 (`:901`).
- **The second**, `MpskReceiver`'s at 0.01 a symbol, takes up the residual phase at the decision strobe, after `RateConverter` and the matched filter: the first loop's jitter where its bandwidth passes it, and the reference that moves with the timing.
- **Control (b)** of run 415 shows the second loop alone carrying a 40 Hz hand-over error at 10 dB.

##### The loop's lock statistic: `I² − Q²` on a block

The owner's ruling, 2026-11-22.

**The statistic** is on the window sum, summed over a block of B updates and dumped: `R = Σ(I² − Q²) / Σ(I² + Q²)`, D8's ratio-of-sums form. It replaces D7's block mean of `|Re P|/|P|`, whose `|·|` is the fold.

- **Its noise scale** is the block's own total power. Under noise alone `(R + 1)/2` is exactly `Beta(B/2, B/2)`: mean 0, variance `1/(B + 1)`.
- **The threshold** is that Beta's 10⁻³ upper point. It needs no noise estimate and no Gaussian approximation; the Dll's noise estimate would bring its own error into the threshold.

**With signal at the floor, in lock,** the mean is `μ₁ = γ/(γ + 1) · E[cos 2θ]`, averaged over the loop's jitter at the rule's bn: the unit form's `σ_θ² = bn (1 + 1/(2γ))/γ`, 1/200 rad² (4.05°). The detection probability is exact for that model: `R > r` is `Σ((1 − r) I² − (1 + r) Q²) > 0`, a sum of independent terms, whose characteristic function is inverted (`det_ratio_pd()`). B is the least that reaches Pd 0.99 (`det_ratio_block_len()`). The length follows the jitter the denominator gives, so the receiver derives it at create from its design C/N0 (`adr_size_carrier_lock()`) and carries no table; `_test_carrier_bn_follows_the_loop_snr_rule` pins the loop it builds.

| cell  | γ     | μ₁    | B            | threshold (Beta, Pfa 10⁻³) | Pd    | false unlock a decision |
| ----- | ----- | ----- | ------------ | -------------------------- | ----- | ----------------------- |
| 2.2/4 | 2.397 | 0.699 | 33 (10.5 ms) | 0.504                      | 0.990 | 1.0 × 10⁻²              |
| 2.8/4 | 1.884 | 0.647 | 43 (10.8 ms) | 0.449                      | 0.991 | 8.8 × 10⁻³              |

**A Gaussian for the ratio undersizes the block.** D8's delta method gives the per-update sd (0.417 / 0.484) and, with a Gaussian block mean, B = 31 / 40 at Pd 0.992 / 0.991 (at 4.40° / 4.50°). Measured, those blocks detect at 0.982 / 0.983, and the exact tail gives the same (0.9822 against 0.9827, `test_detection_core.c`, the ratio section). The Gaussian is optimistic in the lower tail, where Pd 0.99 is read. At 4.40° / 4.50° the exact B is 34 / 43.

**Verify counts** are the code lock's budget, on independent block decisions: 2 up (`det_verify_count(10⁻³, 10⁻⁶)`) and 3 down (`(0.01, 10⁻⁶)`). The blocks are disjoint. Their only dependence is the loop's phase memory, about `1/(4 B_L)` = 6.6 ms, under one block.

**Out of lock**, at a frequency offset `Δf`, `cos 2φ` turns at `2Δf` and the block mean falls as `sinc(2 Δf B T)`. It averages fully to 0 from `1/(2BT)` = 51 / 50 Hz. Below that a slow beat reads partly as lock.

**A false lock exists** at `Δf = 1/(2T)` (1,571 / 2,000 Hz): the phase advances π an update and the square is still. The window sum's coherent loss there is 3.9 dB, and the statistic reads lock at that loss. It is past every hand-over error run 415 saw (worst 403 Hz).

##### Non-data-aided, every loop and lock statistic

The owner, 2026-11-22: "It should be non data-aided".

Magnitudes are written `abs(·)` so the table's cells hold.

| what                        | what it computes                                                                               | SNR a decision          | verdict                                                                                        |
| --------------------------- | ---------------------------------------------------------------------------------------------- | ----------------------- | ---------------------------------------------------------------------------------------------- |
| pre-despread carrier error  | `sgn(Re P) · Im P / abs(P)` on the folded phasor (`dp_costas_update()`; the feed `:870-887`)   | γ 3.80 / 2.75 dB        | **fails**: a sign decision, and a fold in the feed. `carrier_nda` on the window sum fixes both |
| its lock metric             | EMA of `abs(Re P) / abs(P)` (`dp_costas_update()`)                                             | the same                | **fails**: `abs` is the fold. `I² − Q²` on a block replaces it                                 |
| its FLL assist              | data-wiped cross product, `sgn(Re)` on both prompts (`dp_costas_update()`)                     | —                       | decision-directed, **off** in the receiver (`bn_fll` 0, `:392`), and gone with `Costas`        |
| demodulator's carrier error | `dp_carrier_nda_disc()`: `Im((z / abs(z))²)`, from `dp_mpsk_rx_disc()` (`mpsk_rx_loops.h:590`) | Es/N0 4 dB a symbol     | **complies**: no decision and no fold. Its limiter's gain falls with SNR (above)               |
| its lock output             | `Re((z / abs(z))²) = cos 2ψ`, EMA α 0.05 (`mpsk_rx_loops.h:591`)                               | the same                | **complies** in form; its sizing is the detector table's                                       |
| timing detector             | Gardner, `DP_RATESYNC_TED_GARDNER` (`mpsk_receiver_core.c:419`), blind                         | the same                | **complies**                                                                                   |
| sync lock                   | `2(abs(on)² − abs(mid)²) / (abs(on)² + abs(mid)²)`, block of 133                               | the same                | **complies** in form; not sized for this pulse (D8)                                            |
| symbol lock                 | EMA of `(I² − Q²) / (I² + Q²)` (`async_dsss_receiver_core.c:972-976`)                          | the same                | **complies** in form; D8's block replaces the EMA                                              |
| code loop error             | `abs(E)² − abs(L)²` of the window's magnitudes (`dll_core.c:256`)                              | look SNR 2.55 / 2.75 dB | **complies**: powers, no decision                                                              |
| code lock                   | `R = sqrt(2 Σ abs(P)² / noise)` over n looks                                                   | the same                | **complies**                                                                                   |

### §4.10's opening, D0, the code look, the π slip, the demodulator's loops, the three reds and the validation plan, as proposed (page text at 7b86529c9)

Moved unchanged with the carrier text above. Of its decisions, D1, D3, the carrier lock and D5's sizing are built and stated on the design page's §4.10; D0, D2, D5's choice on ended windows, D6, D8 and D11 are not built.

### 4.10 The tracking stage, derived (proposed, not built)

**Status.** This is a proposal for the owner's ruling. None of it is in the code except the `carrier_window` removal this branch is written on (`72f577f90`, D1, pending). The comparison runs that led here are committed on a parked branch (`park/look-comparison-3134`, 54374605a), not on the line to main, and are not cited. Each part names the decision it serves (D0 to D14), and the validation plan at the end gives each decision its row. Every number below is derived here, cited to a committed file, or marked *uncommitted, to be rerun*. Where a derivation does not exist, the part says **not derived** and what it needs.

**Inputs: nothing new.** Every size in this section follows from arguments `dp_async_dsss_receiver_create()` already takes: `chip_rate`, `symbol_rate`, `sample_rate`, `segments` (K), `cn0_dbhz` (the design C/N0), `pfa`, `pd` and the code. No new required argument appears. The receiver sizes for the C/N0 the caller states. A link stronger than stated keeps the floor's sizing: at 10 dB on a receiver designed for the 4 dB floor, the code look keeps n = 19 (2.2 GHz), so it decides about 6 times more slowly than a 10 dB design would (n = 3), and misses less. Every derived value has a setter that overrides it, named in each part (the card's principle 8: least input, every knob behind it).

#### D0: the carrier error on the epoch the code loop finds (proposed)

**The code at `edea9c649`.** The Dll makes two window choices. The symbol-period aid
(`aid_look()`, `dll_core.c:209`) keeps `Q = ⌈P⌉` boundary hypotheses, an EMA
of each one's window power over about 32 symbols, and steers the code loop
once a symbol on the winner's window. The per-epoch look-back
(`dll_core.c:1207-1229`) takes, at each epoch boundary, the argmax of `|Σ|`
over K one-epoch windows shifted by whole partials, with no memory. It runs
whether or not the aid is on, and its winner is `win_p`, which
`dp_dll_get_window_sum()` returns. With the aid on, the look-back has two
consumers left: the output level and the carrier, which forms its error
from `win_p` (`adr_track_period()`). No design reason is recorded for the
carrier taking the look-back's window; §4.4 states the choice and not why.

**Proposed.** The carrier's error is formed on the window the aid looks at:
the winner's coherent prompt sum `Σ_k ring_p[k]` over its window, which
`aid_look()` already forms. The window is the one D5 decides: one epoch,
K partials, chosen on ended windows. The shipped aid's window, `L = ⌊P⌋ − 1`
partials, is 3 at 2.2 GHz and 4 at 2.8 GHz. At 2.2 GHz it is always
transition-free, since its slack `P − L` is 1.19, but it holds 3/4 of a
code period. Under §4.8's variance model, below, that costs the carrier
1.2 dB of loop SNR against the epoch window's placement cost, so the
carrier takes the epoch window (D5), not L.

**The window's sum, from the rings.** The aid's rings hold the last
`aid_ring` partial prompts (`ring_p`). A look is the sum over the
winner's window, `start … i`, and only the winner's look is formed
(`aid_look()`'s second pass). D0 needs it kept: the Dll stores the look's
prompt sum and counts its looks, and the receiver forms one carrier update
per new look. Both are a field and an accessor on the Dll, beside
`dp_dll_get_window_sum()`. A window holding a data transition at
`x` partials from its edge sums to `(1 − 2x/K)` of the clean amplitude,
still on the carrier's axis: squaring removes the sign, and the
transition costs amplitude, not phase. With a residual frequency `δf`, the
two signs' parts differ in phase by at most `ε = 2π δf T`. That biases the
squared phase by about `ε · x/(K − 2x)`: 2.2° at `x` = 1 partial and
`δf` = 37.6 Hz, the reliable pull-in (twice the bound). A window centred on a transition
(`x = K/2`) has no signal at all; its EMA power is the lowest, so the
aid does not choose it once it has settled.

**What changes in the loop.**

- **Cadence.** One update a look, once a symbol. Consecutive looks are
    `⌊P⌋` or `⌈P⌉` partials apart (4 or 5 at 2.2 GHz, 5 or 6 at 2.8), with
    mean `T_sym` = 333.3 µs, 1.0475 T at 2.2 GHz and 1.333 T at 2.8. The Costas
    instance is created with `tsamps` = the symbol in samples, rounded (3,667 at
    11 MSa/s). Its frequency conversion, `integ / tsamps`, then holds on the
    mean interval to 10⁻⁴. A loop created with the code period's `tsamps`
    and updated once a symbol would scale its integral path by `P/K`.
- **The rule's bn is per update and unchanged** (§1.3: `bn = ρ/200`, `ρ`
    the window's SNR, which is still one code period's). The loop SNR does
    not move, and the loop's bandwidth in hertz falls by `K/P`:
    `B_L = bn / T_sym`, 36.0 Hz at 2.2 GHz (37.7 today) and 28.2 Hz at
    2.8 GHz (37.6).
- **The reliable pull-in** (twice `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`, which is `bn / T_u`) falls with it: from 37.7 to 36.0 Hz
    at 2.2 GHz, and from 37.6 to 28.2 Hz at 2.8. The uncommitted hand-over
    errors at 2.8 GHz 4 dB (90th percentile 22.8 Hz, worst 68.8 Hz) put
    more of the tail outside it. D2's row reads it. This sharpens the
    question the Costas part leaves **not derived**: whether the tail past
    the bound needs a wide acquisition bn that narrows after pull-in. At
    2.8 GHz the bound the tail is set against is 37.6 Hz today and 28.2 Hz
    under D0.
- **The ramp lag** at 11 Hz/s scales as `T_u²`: 0.86° at 2.2 GHz and
    1.40° at 2.8, against 0.78° and 0.79° on the code-period cadence. Both
    stay under the jitter's 5°.
- **The squaring detector's unambiguous range**, `±1/(4 T_u)`, goes from
    786 and 1,000 Hz to 750 Hz at both carriers. That is far outside the
    pull-in bound. It matters only to a carrier break (red 1, below).
- **The delay** from a window's centre to its update is at most 1.5 T.
    That is `ωn τ` of 1.9° of phase margin at 2.2 GHz and 1.1° at 2.8.

**When the aid's winner changes.** The new window sits a whole number of
partials from the old one. Its phase differs only by the residual frequency
over that shift: 1.1° a partial at the 37.6 Hz reliable pull-in, and nothing once the
loop holds the frequency. So a change of winner steps the phase by no more
than that. If the new winner's window overlaps the last look, `aid_look()`
skips it (`aid_last_end`), and the carrier skips that update. On signal,
the winner changed between neighbours 1,800 to 5,500 times in 20 s
(#3134, the 2026-11-19 comment, integ `d2e66eea9`), at most 9% of the
symbols. That is a gain loss of at most 9% while it lasts. The error's gain
also follows the new window's placement, through `g(ρ)` below.

**Before the hypothesis settles: the pull-in rule.** The carrier loop
does not switch (owner, 2026-11-21: "There should be no switching in the
carrier loop; always on"). At the chain's build the aid's EMAs are zero.
Its first look comes after one window ends, so the first carrier update
comes within two symbols of the hand-over; until then the NCO holds the
seed's frequency. From the first look on, the carrier takes the aid's
window. Before the EMAs settle, the winner may be a neighbour one partial
off. On a symbol with a transition, its window carries `1 − 2/K` = 0.5 of
the amplitude (−6 dB on that update), with the phase bias bounded above,
about 2°. The cost is a lower window SNR on some updates for as long as
the aid takes to settle, and that time is not derived (the EMA length,
D5). There is one window source, one cadence, no switch condition and no
added state. If D0's row refutes it, what stands is today's look-back,
which does not switch either. The rules weighed against it are in
[the measurements companion](async-dsss-receiver-measurements.md#1231-what-was-weighed-2026-11-21-the-carriers-window-before-the-hypothesis-settles).

**The expected effect, with numbers.** §4.8's variance model gives the loop
phase variance as `σ² = 2 bn · E[e²] / ḡ²`, with `g` and `E[e²]` from the
phase density by quadrature. At high SNR that is `bn/ρ`. A window's
amplitude `a` sets its SNR to `ρa²`, and half the boundaries carry a
transition. The model's loop SNR (`1/σ²`) at the rule's bn:

| window                                                        | 2.2 GHz 4 / 10 dB | 2.8 GHz 4 / 10 dB                                                                 |
| ------------------------------------------------------------- | ----------------- | --------------------------------------------------------------------------------- |
| one epoch, always clean (the bound)                           | 21.8 / 28.8 dB    | 21.4 / 28.7 dB                                                                    |
| one epoch, the aid's fixed hypothesis (D0)                    | 20.9 / 28.0 dB    | 21.3 / 28.7 dB                                                                    |
| one epoch, the look-back's best placement, noise-free         | 21.2 / 28.3 dB    | 21.4 / 28.7 dB                                                                    |
| the shipped aid's `L` (3 partials at 2.2 GHz), clean          | 20.0 / 27.4 dB    | = the epoch                                                                       |
| the symbol's span, `⌊P⌋` partials, at its own rule bn (below) | = the epoch       | 21.2 / 28.3 dB placed by its own hypothesis; 20.6 / 27.7 dB placed by the epoch's |

The two choices place windows differently. The look-back picks, per
epoch, the whole-partial start nearest the clean span of *that* symbol.
The aid's hypotheses are whole partials too (`⌊h + nP + ½⌋`, h an
integer), so one fixed hypothesis sits at an offset from the true
boundary whose fractional part the signal sets and no hypothesis can
choose. Its rounding then sweeps a unit interval across the symbols.
Averaged over the boundary's phase:

- **At 2.2 GHz (slack 0.19 partial).** The look-back's noise-free
    placement leaves a transition window at most 0.405 partial of the wrong
    sign (amplitude ≥ 0.795, mean 0.918). The aid's fixed hypothesis leaves
    up to 0.9 partial (amplitude ≥ 0.551, mean 0.877). **In this model D0
    costs 0.34 dB** of loop SNR at 2.2 GHz (20.9 against 21.2 dB), against
    0.55 dB that the look-back already pays to the always-clean bound.
- **At 2.8 GHz (slack 1.33).** The fixed hypothesis rounds a window up to
    0.16 partial past a boundary on some symbols, which costs 0.04 dB.
- **What D0 removes is the look-back's choice on its own noise.** The argmax of `|Σ|`
    over overlapping windows also picks a transition window when the noise
    favours it. The same kind of choice measured 1.7 to 2.6 times its Pfa in
    the code look (§4.10's code look, below). For the carrier, that effect is
    **not derived**.

**A third window: the symbol's whole transition-free span.** This is
`⌊P⌋` partials on a symbol hypothesis. At 2.2 GHz that is 4, the epoch
itself. At 2.8 GHz it is 5 of the 5.33 partials a symbol holds, where the
epoch window uses 4. Derived at 2.8 GHz, 4 dB, on the same model and the
same integer hypotheses:

- **Slack and placement.** The slack is `P − 5` = 0.33 partial, against
    the epoch's 1.33.

    - Placed by its own best hypothesis, a transition window keeps a mean
        0.923 of the amplitude (worst 0.670).
    - Placed by the epoch's choice, it keeps a mean 0.845 (worst 0.473). The
        aid ranks hypotheses on epoch power, and at 2.8 GHz two neighbours'
        epochs lie clean inside a symbol and rank alike. So the fifth partial
        lands past the boundary about half the time.

- **The rule's bn.** The window's SNR is 3.72 dB (`ρ · 5/4`), so §1.3's
    rule gives bn 0.0118 per update, against the epoch's 0.0094.

- **The bandwidth.** `B_L` is 35.3 Hz, and so is the reliable pull-in (28.2 Hz
    for the epoch, 37.6 Hz today). The ramp lag at 11 Hz/s is 0.89°
    (1.39° for the epoch).

- **The loop SNR.**

    | window                                   | at its own rule bn | at an equal 35.3 Hz |
    | ---------------------------------------- | ------------------ | ------------------- |
    | 5 partials, placed by its own hypothesis | 21.2 dB            | 21.2 dB             |
    | 5 partials, placed by the epoch's choice | 20.6 dB            | 20.6 dB             |
    | the epoch                                | 21.3 dB            | 20.4 dB             |

    The epoch pays `10 log10(35.3/28.2)` = 0.96 dB to widen to 35.3 Hz. At
    equal bandwidth the 5-partial window then gains 0.8 dB placed by its own
    hypothesis, and 0.2 dB placed by the epoch's choice.

- **The cost in the Dll.** The code look stays one epoch, which is the
    owner's fixed-epoch ruling (D5), and nothing here changes it.

    - The 5-partial sum is the look's sum plus the next partial, read from
        the same ring (32 slots already cover it). It is ready one partial
        later: one more add, one more field, and 0.25 T more delay.
    - The 0.8 dB needs its own placement, and that is a second choice. The
        hypothesis ranking is on epoch power, which cannot tell the clean
        5-partial position from its neighbour. Placing it needs an EMA bank of
        its own over 5-partial windows, or a rule that takes the earlier of two
        hypotheses tied on epoch power. That is a second choice on the same
        hypotheses, against one window chosen one way.

**So the 5-partial window does not earn a second window length.** Placed
by the one choice, it gains 0.2 dB at equal bandwidth, which is no
margin. Its 0.8 dB needs a second placement mechanism.

What it buys is bandwidth: 35.3 Hz of pull-in against 28.2. The epoch
window can have the same bandwidth by raising its bn per update, for
0.96 dB of loop SNR, which on this model still leaves it at 20.4 dB, above
the rule's 20. Whether to do that belongs to D2's row (the hand-over tail
against the bound) and to the wide-acquisition question in the Costas
part, not to a second window.

The slips this tests are not steady-state noise. On the doubled phase, a
first-order loop's mean time to slip, `π² ρ₂ I₀(ρ₂)² / (2 B_L)` with
`ρ₂` = loop SNR/4, is over 10¹⁵ s at 19 dB or more. One draw in ten
slipping within 59 s needs a loop SNR near 13 dB at both carriers.
(This is the first-order result, used here as an order of magnitude.) The
uncommitted 5 to 6 of 60 slipping draws at 2.2 GHz, at a measured 20.6 dB,
are events. D0's prediction follows. If the look-back's noise-driven
choice is the event, D0 clears the 2.2 GHz slips. If it is not, they are
unchanged and the cause is open (D4).

**The row.** The pull-in validator at 4 dB, static, both carriers,
`--bn-carrier rule`, on the same seeds in each arm: the look-back window
(today) against D0. It runs 120 draws at 2.2 GHz and 60 at 2.8. Each arm reports draws with
`car_slips` > 0, `ho_slips`, and `err.car_deg`'s sd. The decision is a
paired sign test on the draws whose slip outcome differs between arms.
D0 clears the 2.2 GHz slips if those pairs favour it at one-sided
p ≤ 0.05; with none against it, that is 5 or more of 5. It is **refuted**
as their cause otherwise: D4 stays open and D3 stays held. D0 is harmful,
and refuted as a change, if the D0 arm is worse at p ≤ 0.05 on
`car_slips` at 2.8 GHz or on `ho_slips` at either carrier. The loop SNR
is predicted 0.34 dB lower in the D0 arm at 2.2 GHz, and equal at 2.8. A
D0 arm more than 0.8 dB below the look-back arm at 2.2 GHz, or 0.5 dB
below it at 2.8, refutes the placement model.

#### The code look (the Dll, `dp_dll_state_t`)

- **Window: one code period, K partials, coherent** (the owner's fixed-epoch ruling). A window one epoch long avoids a data transition only when it lies inside a symbol, so its position matters.
- **Position: the Dll's symbol-period hypotheses** (`dp_dll_set_symbol_period()`, §3.7). `Q = ⌈P⌉` hypotheses, boundary `n` of `h` at `⌊h + nP + ½⌋`. The hypothesis whose windows carry the most power is the timing, and its windows are the looks. The power is an EMA over **about 32 symbols** (`DLL_AID_EMA_SYMBOLS`). That length is **not derived**: it needs the probability that the EMA's argmax is the true hypothesis, as a function of its length and the floor's ρ, set against how quickly a re-acquired timing must be found. Under Doppler, the chip and symbol clocks scale together, so `P` does not change and a fixed hypothesis needs no drift tracking.
- **Why the choice is independent of the window looked at.** The EMAs take a window only once it has ended *and* the window to be looked at has not started. At partial `i` they fold the windows that ended at `i − L`, and the winner is read after that. No partial of a looked-at window is in any window the choice has seen, so under noise the look is the single window det's model sizes for. The choice is one window late. The reason, measured (committed, `data/sweep.txt`, `# code_lock_pinned` and `# code_lock_noise`, integ `d2e66eea9`): the shipped choice, which reads the current window's own power, false-declares 1.66 to 2.64 × 10⁻³ per decision against det's 10⁻³. The same look held at one hypothesis reads 0.98 to 1.20 × 10⁻³.
- **The statistic.** `R = sqrt(2 Σ|P|² / E|O|²)` over `n` looks. It is χ² with 2n degrees of freedom under noise and non-central under signal, and its threshold is `det_threshold_noncoherent(Pfa, n)`. `E|O|²` is a running estimate. Its effect on the tail is **not derived**; the held control's 1.0 to 1.2 × 10⁻³ is the only reading of it.
- **Derates, from the code and the geometry.**
    - **The replica:** `(1 − p/4)² / (1 − p/3)` = 0.392 dB for the 415.1 Gold code (`p = 544/1023`). It is held on the replica by `test_dll_core.c`, `replica_terms_follow_transitions` (`bc2b41de9`), and read at the receiver by `# code_lock_terms` (`110ee156e`).
    - **The placement** of an epoch-long window on the partial grid, derived from the slack `s = P − K`. The window starts `u` partials after the true boundary. The edge partial then carries a wrong-sign fraction `x = −u` (u < 0), `0` (0 ≤ u ≤ s) or `u − s` (u > s), and with a transition the amplitude is `1 − 2x/K`. Transitions fall on half the boundaries (random data; the frame's code-only symbols are not counted on). The hypotheses are whole partials (`⌊h + nP + ½⌋`, h an integer), so the fractional part of a hypothesis's offset from the true boundary is set by the signal, not chosen. Along the symbols the rounding sweeps `u` over a unit interval around that offset. The winning hypothesis is the best of its integer neighbours, and the cost is averaged over the boundary's phase. The look's statistic is a power, so the derate is the RMS amplitude, which is what `# code_lock_terms` reads as ρ (`sqrt(E|P|²)/L`).
        - **At K = 4 (D5):** RMS amplitude 0.9436 (0.50 dB) at 2.2 GHz, where `s` = 0.19. At 2.8 GHz, where `s` = 1.33, it is 0.997 (0.026 dB): a fixed hypothesis still rounds a window up to 0.16 partial past a boundary on some symbols. Re-derived for this commit, §4.10's 2.2 GHz figure was already the fixed hypothesis averaged over phase, and it stands.
        - **It is an expectation, not a bound.** No whole-partial placement can do better than choosing afresh for each symbol, and that gives 0.961, a cost of 0.34 dB. So placement alone costs between 0.34 dB (per-symbol best) and 0.50 dB (one hypothesis) at 2.2 GHz.
        - **The uncommitted 0.25 dB reading at 2.2 GHz is not inside that range:** it is 0.09 dB under the best any placement can do. It was taken on the shipped aid, which chooses on the current window's own power. That inflates the power read, as the free look against the held one shows (#3134, the 2026-11-19 comment). Under D5's choice on ended windows the prediction is 0.50 dB, and the 0.25 dB reading is no evidence for it either way.
- **n and thresholds**, from `det_n_noncoh(a, N, Pd 0.99, Pfa 10⁻³)`, with `a` the per-sample amplitude times both derates (computed with the library's own functions):

| cell          | look SNR, derated | n   | threshold | predicted miss / decision | decisions / s (`symbol_rate / n`) |
| ------------- | ----------------- | --- | --------- | ------------------------- | --------------------------------- |
| 2.2 GHz 4 dB  | 2.90 dB           | 19  | 8.409     | 0.0087                    | 158                               |
| 2.2 GHz 10 dB | 8.90 dB           | 3   | 4.739     | 0.0057                    | 1,000                             |
| 2.8 GHz 4 dB  | 2.33 dB           | 23  | 9.022     | 0.0091                    | 130                               |
| 2.8 GHz 10 dB | 8.33 dB           | 4   | 5.111     | 0.0023                    | 750                               |

The false declare is 10⁻³ per decision by construction, before the noise reference's effect. The verify counts are `n_up = det_verify_count(10⁻³, 10⁻⁶)` = 2 and `n_down = det_verify_count(0.01, 10⁻⁶)` = 3. Overrides: `dp_dll_configure_lock()`, `dp_dll_set_lock_verify()`, and the receiver's `configure_lock_raw()`.

- **The option at 2.2 GHz: K = 8** (`segments`, an existing argument). The placement grid halves, so `s` = 0.38 of a partial. On the same fixed-hypothesis average the RMS amplitude becomes 0.9788 (0.19 dB), against 0.988 (0.10 dB) for the per-symbol best. That halving is what K = 8 buys. The look SNR at 2.2 GHz becomes 3.22 / 9.22 dB. n at 4 dB moves from 19 to 17 (threshold 8.078, miss 0.0089); at 10 dB it stays at 3 (threshold 4.739, miss 0.0028). 2.8 GHz is unaffected. The costs:

    - the Dll's partial buffers and look-back candidates double;
    - Q rises to 9 (2.2 GHz) and 11 (2.8 GHz);
    - the EMA work per partial doubles.

    The per-partial SNR halves, which matters only to per-partial consumers; there are none in this design.

- **Steer and carrier on the same window.** The code loop's discriminator and the pre-despread carrier's error both take the looked-at window. Today the carrier takes `dp_dll_get_window_sum()`, the per-epoch look-back's winner; D0 above moves it. One window, chosen one way, feeds all three.

#### The π slip

**Not designed.** A carrier π slip (seed 11 at 55.3 s, *uncommitted*) inverts every later symbol, and none of the five flags sees it: `sym.locked` and `demod.car.locked` read cos 2φ-type statistics, which are blind to π; `demod.sync.locked` is an eye ratio, blind to sign; and the code and pre-despread carrier statistics are magnitudes. The receiver has no polarity reference. The 415.1 frame has one: its 275 code-only symbols in every 1,000 are known (unmodulated) and would read inverted after a slip. No frame layer in the tree uses them for polarity. The design's answer is the rule's bandwidth, which takes carrier-slip draws from 32 to 1 of 60 at the floor (*uncommitted*); it is not a detector.

#### The demodulator's carrier loop (`MpskReceiver`, `dp_mpsk_rx_loops_t`)

- **What it is for, once the first loop is at the rule.** It is handed the first loop's residual: zero-mean jitter of about 5.4° in a band of `bn / T` ≈ 38 Hz, plus the ramp's 0.8° steady error. At its shipped bn of 0.01 a symbol (`DP_ASYNC_DSSS_RX_DEMOD_BN_CARRIER`, 30 Hz), its own loop SNR at the floor is `Es/N0 − 10 log10(2 bn)` = 21 dB, so it adds about 5° and cannot remove jitter that sits in a band as wide as its own. Measured at the decisions (*uncommitted, to be rerun*; upper bounds): 7.35° total against 5.36° handed over at 2.2 GHz at the rule's bn, a quadrature excess of 5.0°, which is its own noise.
- **Proposed: bn 0.001 a symbol**, for a quasi-static offset: 31 dB of its own (1.6°). The time it must take to remove the hand-over's phase is **not derived**; it needs the error-rate harness's settling budget (`dp_ber_settle()`). Whether to track at all is open: a fixed rotation set once fails when the first loop's steady error moves.
- **Setter: none.** The bn is `MpskReceiver`'s create argument, passed by the receiver's track-chain build. `configure_chain_raw()` re-pins segments, sps and n, but not this.

#### The demodulator's timing loop (`RateSync`, `dp_ratesync_loop_t`, inside `MpskReceiver`)

**Not derived, and not measured.**

- Shipped bn: 0.005 a symbol (`DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING`), ported from DsssReceiver, where it was chosen on steady-state EVM.
- The rule it needs is §1.3's loop-SNR form with the Gardner detector's gain and noise on the integrate-and-dump pulse. The gain exists (`dp_symsync_ted_slope()`, which `ted_scale` inverts). The detector's noise variance at the floor, thermal plus self-noise for this pulse, is not derived.
- Measuring it needs the strobe's input-sample time as telemetry ([#3177](https://github.com/doppler-dsp/doppler/issues/3177)).
- **Setter: none** (a create argument, like the carrier's).

#### The removal's three reds (D1)

72f577f90 diagnosed three reds and fixed none. D1 keeps the one mode only
if each ends as a fix or a declared limit. Each is written here before
any run.

**Red 1: code lock falls after a carrier break, without `reacquire`**
(`_test_reacquire_is_symbol_lock_alone`, `code_held == 1` fails twice;
there is one check per arm, so both arms fail).

- **The fixture:** a 7-chip code at 1 Mcps, 4 samples a chip, 35,714
    symbols a second, so `P` = 16 partials. The aid's window is `L` = 15
    partials (26.25 µs), at 70 dB-Hz. A 20 kHz carrier step is applied, with
    a 0.02 s confirm interval.
- **What was measured** (72f577f90's message; the run is not committed): at
    every step of 10 kHz or more, code lock falls 0.12 to 0.14 s after the
    break.
- **The step alone does not do it.** The look's coherent loss at the step
    is `sinc²(δf · T_look)` = −4.4 dB at 20 kHz, against a look SNR of
    24 dB (70 dB-Hz over 26.25 µs). The fall comes from the carrier NCO
    moving after the step, and how it moves is **not derived**. The
    code-period loop's pull-in at this fixture is `bn/T` = 0.04/7 µs =
    5.7 kHz, and its unambiguous range is ±35.7 kHz, so the step sits outside
    the pull-in and is not aliased. The partials form updated four times a
    code period, and the test's own comment records that it re-locked at
    16 kHz.
- **Declared limit.** A carrier break outside the pull-in takes the code
    lock with it, because the code look is coherent over the carrier's
    wipe-off. The test's control arm assumed a code loop blind to the
    carrier, which was a property of the `partials` form. With
    `reacquire` (D9) the break is a release and a new search, which is the
    intended behaviour.
- **Fix to the test:** its claim stands (reacquire's trigger is symbol lock
    alone), but it is pinned on a step inside the code look's coherence and
    outside the carrier's pull-in.
    - On this tree that band is 5.7 kHz (the pull-in) to 7.6 kHz
        (`δf · T_look ≤ 0.2`, a 0.6 dB look loss).
    - Under D0 the cadence is a symbol (28 µs) and the window is one epoch
        (7 µs). The pull-in is 1.4 kHz, the unambiguous range ±8.9 kHz, and
        the coherence 28.6 kHz.
    - A **6.5 kHz** step lies inside both trees' bands.
- **Refuted if,** at 6.5 kHz, the control arm's code lock falls within the
    0.02 s confirm interval of symbol lock's fall. That would mean the NCO's
    walk, not the step, sets the timing. The claim would then need a stimulus
    that leaves the carrier loop where it is, and none is designed.
- Both arms failing `code_held` means that in the reacquire arm the code
    lock fell before the release. The release's timing is not in the
    message, so the run must print it.
- **Now green, both arms, on its fixture unchanged,** with the pre-despread
    loop `carrier_nda` at M = 2 (`730820f5e`; the gate run at `e6a47ba9f`).
    What turned it back is not isolated: the swap changed the detector, its
    denominator, the bandwidth rule and the lock statistic at once. The
    refutation above (the 6.5 kHz step) still stands as the claim's test.

**Red 2: the lifecycle example loses lock after its 10 ms fade.**

- **The example:** the retired 3.069 Mcps point, 2,700 symbols a second,
    10 dB, carrier bn 0.04, and a fade of 30 code periods (333.3 µs each).
- **Why both loops run on noise through the fade.** Neither flag falls in
    10 ms: the code lock needs `n_down` decisions, and the symbol lock 15
    symbols below 0.3 on a 30-symbol EMA. So the coast (both flags down)
    never engages.
- **The walk, derived.** On noise the folded phase is uniform: the error
    has mean 0 and `E[e²] = ½`. The integrator random-walks, with
    `σ_f = ki √(N/2) / (2π T)`. `dp_loop_filter`'s gains at bn 0.04 and
    ζ 0.707 are kp 0.1011 and ki 5.39 × 10⁻³. That gives σ_f = 10.0 Hz and a
    phase walk of 31° over the fade.
- **Measured** (72f577f90's message, one draw): 17 Hz (1,517 against
    1,500), which is 1.7 σ. The `partials` form walked 9.5 Hz on the same
    draw. One draw each says nothing about which form walks less.
- **Under D0** the error on noise is the same. On noise the aid's EMAs
    decay together and the winner holds. Only the cadence moves the walk:
    with bn per update fixed, `σ_f ∝ T_u^(−3/2)`, so 2,700 symbols a second
    (370 µs) walks 15% less.
- **At the 415.1 point at the rule's bn** (D3) the same formula gives
    1.0 Hz and 7° at 2.2 GHz, and 0.9 Hz and 7° at 2.8, over 10 ms. That
    is 30 to 40 times inside the pull-in. At bn 0.04 it is 10.7 Hz and
    15.4 Hz, still inside the 126 and 160 Hz pull-in.
- **What is not derived:** the walk stays inside the pull-in, so why the
    carrier, demodulator-carrier and symbol flags fall *after* the fade.
    The candidate is the re-pull of a 30° to 40° phase walk against the
    symbol flag's 15-symbol drop count.
- **Fix:** the example moves to 415.1-B-1 (with the rest of the line) at
    the bn D3 decides. **Declared limit** until D3 rules: a fade shorter than
    the flags' drop time is ridden by loops running on noise, with the walk
    above.
- **Row:** the example at 415.1 with its 10 ms fade, plus the fades at
    415.1 the report lacks (§2 of the plan). It is **refuted** if any flag
    falls after a 10 ms fade at the rule's bn, at 10 dB.
- **Now green, both faces, on the example unchanged,** with the
    pre-despread loop `carrier_nda` at M = 2 (`730820f5e`; the gate run at
    `e6a47ba9f`). As for red 1, what turned it back is not isolated, and the
    row above is still its test.

**Red 3: `pullin --check` at 10 dB static** (2.8 GHz, one 20 s draw).

- **Read as #3134** (its 2026-11-18 comment): the code lock's
    `det_n_noncoh` takes the antenna's C/N0 with no replica derate and picks
    n = 3 where 4 holds. That gives a miss of 1.6 to 2.0% a decision, and
    drops at about 1.5 × miss³, because decisions share the noise reference.
- Which flag changed in the failing draw is not in 72f577f90's message.
    If it is not the code lock, this reading is wrong, and the run must
    print it.
- **Fix: D5's derates.** The replica's 0.39 dB and the 0.026 dB placement
    cost at 2.8 GHz give n = 4 at 2.8 GHz 10 dB (the receiver is designed
    at the true C/N0 in the pull-in validator). That is a predicted miss of
    0.0023 a decision. A 20 s check at 750 decisions a second then expects
    `1.5 × 0.0023³ × 15,000` ≈ 3 × 10⁻⁴ drops, and the 60-draw, 60 s row
    0.05.
- **Refuted if** the `--check` fails at D5's sizing, or the 60-draw
    10 dB static row shows any code-lock drop.

#### What retires

- The `partials` carrier window: removed on this branch, pending D1. Its evidence is measurements §12.30. `refine` as an argument (it always runs), proposed as D2.
- The symbol aid's choice made on the current window (the shipped `aid_look()`), replaced by the choice on ended windows.
- The aid's window `L = ⌊P⌋ − 1`, replaced by the epoch, K partials.
- The per-epoch look-back's argmax as the source of the steer's and the carrier's window. The output level it supplies today would read the looked-at window instead; that is **not derived**.
- `DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS`, with `refine` as an argument.
- The shipped constants this replaces with derived values: carrier bn 0.04; the Costas default lock rule for this loop; the demod carrier's bn 0.01.
- The receiver's symbol-lock EMA and `MpskReceiver`'s carrier-lock EMA, replaced by the block decisions of D8 (each as an opt-in mode of its object).

#### What moves

- `validate_async_dsss_near_far` and `validate_async_dsss_receiver_release` run at their own older points with `carrier_freq_hz` 0, the aid off (the second's fades are given it since 2026-12-24, [§12.3](#123-what-was-measured-2026-09-02-step-6-the-release)). Each moves to the 415.1 point, with the aid on, when its inventory item comes up. Their present mode is not a choice.
- The comment in `adr_track_period()` (`async_dsss_receiver_core.c:928`) names a 500 Hz/s ramp. The specified rate is 11 Hz/s (§1.8). The build step corrects it.

#### Validation plan (written before any of it runs)

Each row confirms or refutes one prediction. Unless a row says otherwise it
runs at the four cells (2.2 and 2.8 GHz, 4 and 10 dB), with 60 draws (the
pull-in validator) or 300 s of noise (the lock harness), on the same seeds
as the committed runs, one heavy run at a time. Every decision of the
session plan has a row. One marked "n/a" is the owner's to state, and has
nothing to refute.

|               | prediction                                                                                                                                                                                                                                                                                                                                       | row that tests it                                                                                                      | refuted if                                                                                                                                                                                                                                                                             |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D0            | the carrier on the found epoch clears the 2.2 GHz carrier slips, if the look-back's own-noise choice causes them; its loop SNR on §4.8's model is 0.34 dB under the look-back's at 2.2 GHz (20.9 against 21.2 dB) and equal at 2.8 (21.3)                                                                                                        | D0's row above: pull-in, 4 dB static, rule bn, look-back against D0, same seeds, 120 draws at 2.2 GHz and 60 at 2.8    | the paired sign test on slip draws does not favour D0 at one-sided p ≤ 0.05 (then the cause is open, D4); or D0 is worse at p ≤ 0.05 on 2.8 GHz `car_slips` or either carrier's `ho_slips`; or its loop SNR is more than 0.8 dB under the look-back arm's at 2.2 GHz, or 0.5 dB at 2.8 |
| D1            | `code_period` is the one mode                                                                                                                                                                                                                                                                                                                    | the committed comparison holds it (`window_comparison.txt`); the three reds' rows above                                | a red ends as a defect of the mode itself, not a fix or a declared limit                                                                                                                                                                                                               |
| D1, red 1     | at a 6.5 kHz step, symbol lock falls and code lock holds past the 0.02 s interval                                                                                                                                                                                                                                                                | `_test_reacquire_is_symbol_lock_alone` at 6.5 kHz, both arms                                                           | the control's code lock falls within 0.02 s of symbol lock's fall                                                                                                                                                                                                                      |
| D1, red 2     | a 10 ms fade at 415.1 and the rule's bn walks about 1 Hz and 7° (1 σ), and every flag holds                                                                                                                                                                                                                                                      | the lifecycle example at 415.1-B-1, 10 dB, with its fade                                                               | any flag falls after the fade                                                                                                                                                                                                                                                          |
| D1, red 3     | D5's n = 4 at 2.8 GHz 10 dB: about 3 × 10⁻⁴ drops in the 20 s check                                                                                                                                                                                                                                                                              | `pullin --check`; the 10 dB static row                                                                                 | the check fails, or any code-lock drop in 60 draws                                                                                                                                                                                                                                     |
| D2            | the refine's hand-over error stays inside the reliable pull-in, twice the bound, at the cadence D0 decides (36.0 / 28.2 Hz under D0; 37.7 / 37.6 Hz today)                                                                                                                                                                                       | pull-in: untracked or unsettled draws against `ho_err_hz`                                                              | any failure with `ho_err_hz` inside the bound                                                                                                                                                                                                                                          |
| D3            | the loop SNR at the floor, on §4.8's variance model: 21.2 dB at 2.2 GHz and 21.4 at 2.8 on today's window (sd 5.0° and 4.9°); 20.9 dB at 2.2 GHz on D0's (sd 5.2°). §1.3's form, read as `1/σ²`, gives 19.2 / 19.0 dB at the same bn: it is 3 dB under `bn/ρ` before the squaring and placement terms. This row decides which describes the loop | capture `err.car_deg` sd at the rule's bn, both carriers; and the pull-in `car_slips` at the shipped and the rule's bn | the sd lies outside ±1 dB of the variance model (4.4° to 5.6° at 2.2 GHz, 4.4° to 5.5° at 2.8); or, once D0's row has run, the rule bn's slip-draw interval excludes 0                                                                                                                 |
| D4            | the 2.2 GHz slip cause is the one D0 tests                                                                                                                                                                                                                                                                                                       | D0's row                                                                                                               | the slips are unchanged after D0: the cause is open, and D3 stays held                                                                                                                                                                                                                 |
| D5            | the code look's false declare is 10⁻³, free and held                                                                                                                                                                                                                                                                                             | `# code_lock_noise`, both looks                                                                                        | either is outside its 95% interval around 10⁻³                                                                                                                                                                                                                                         |
| D5            | the look's miss is 0.23 to 0.91% a decision                                                                                                                                                                                                                                                                                                      | `# code_lock`, misses over decisions                                                                                   | any cell is above 1%, outside its interval                                                                                                                                                                                                                                             |
| D5            | placement, from the fixed hypothesis averaged over phase: ρ ≈ 0.818 at 2.2 GHz (0.9436 × 0.867) and 0.864 at 2.8 (0.997 × 0.867); the per-symbol best gives 0.833 at 2.2 GHz                                                                                                                                                                     | `# code_lock_terms`, ρ on clean draws                                                                                  | 2.2 GHz is below 0.818, or 2.8 GHz is below 0.864, by more than seed scatter; or 2.2 GHz is above 0.833, which no whole-partial placement reaches, and would mean the choice is reading its own window again                                                                           |
| D6            | K = 8 at 2.2 GHz: ρ ≈ 0.849 (0.9788 × 0.867), at most 0.857 (the per-symbol best)                                                                                                                                                                                                                                                                | `# code_lock_terms` at `segments` 8; run only if D5's 2.2 GHz row fails                                                | below the bound                                                                                                                                                                                                                                                                        |
| D7            | `car.locked` on blocks of 30 / 41 at 0.810 / 0.785 holds in the data                                                                                                                                                                                                                                                                             | capture at 4 dB static: changes of the flag after settling                                                             | any change                                                                                                                                                                                                                                                                             |
| D8            | `sym.locked` on blocks of 40 / 41 at 0.463 / 0.458, and `demod.car.locked` on blocks of 35 / 36 at 0.369 / 0.364, hold in the data. Their signal means at the floor are 0.66 / 0.66 and 0.57 / 0.56, with timing loss 0                                                                                                                          | capture at 4 and 10 dB static: each flag's changes after settling, and each statistic's mean on signal                 | any change at 4 dB static; or a measured signal mean more than 3 standard errors under the prediction, which would mean the timing loss is not 0 and the sizing must be redone; `demod.sync.locked` has no prediction until its pulse is derived                                       |
| D8, no toggle | a working link at 10 dB: no change of **any** of the five flags after settling                                                                                                                                                                                                                                                                   | pull-in `works`                                                                                                        | under 57 of 60 at either carrier                                                                                                                                                                                                                                                       |
| D9            | `reacquire` releases a wrong-Doppler lock (#3092)                                                                                                                                                                                                                                                                                                | #3092's runs at 415.1 on the decided tree                                                                              | a wrong-Doppler lock that does not release                                                                                                                                                                                                                                             |
| D10           | n/a: the owner chooses a π-slip detector or the bandwidth alone                                                                                                                                                                                                                                                                                  | the slip rate at the decided bn (D3's row) is printed for that choice                                                  | n/a                                                                                                                                                                                                                                                                                    |
| D11           | the demodulator's carrier adds 1.6° or less at bn 0.001                                                                                                                                                                                                                                                                                          | capture `err.demod_car_deg` against `err.car_deg`, after #3177's probe; not this session                               | a quadrature excess above 2.5°                                                                                                                                                                                                                                                         |
| D12           | n/a: the owner states the allowed loss, time to decode, dropout time and lock budget (#3157)                                                                                                                                                                                                                                                     | they become the report's limits                                                                                        | n/a                                                                                                                                                                                                                                                                                    |
| D13           | BER loss over unslipped draws: replica 0.39 + band 0.24 / 0.38 + carrier jitter `4.34 σ²` ≈ 0.06 dB; timing and the band-replica interaction are not derived                                                                                                                                                                                     | pull-in, pooled errors over unslipped draws                                                                            | more than 0.2 dB above the predicted total                                                                                                                                                                                                                                             |
| D14           | n/a: the PR stack                                                                                                                                                                                                                                                                                                                                | —                                                                                                                      | n/a                                                                                                                                                                                                                                                                                    |
| ramp          | the lag at 11 Hz/s at the rule's bn is 0.78 / 0.79° on today's cadence, and 0.86 / 1.40° under D0                                                                                                                                                                                                                                                | `--dynamics pass`, the carrier error's mean                                                                            | outside ±0.3°                                                                                                                                                                                                                                                                          |
| timing        | —                                                                                                                                                                                                                                                                                                                                                | none until #3177                                                                                                       | —                                                                                                                                                                                                                                                                                      |

### The lock flags, as sized on paper (page text at 7b86529c9)

§4.10's "The five lock flags" and §4.11's "The five lock detectors at today's settings, and the proposed sizing", moved unchanged when the design page's flags table was rewritten to the flags as built. At that commit the carrier flag was already `carrier_nda`'s block lock; the `Costas` rows describe the receiver before the swap. The symbol and demodulator flags are still the EMAs these sections describe; their block sizing (D8) is not built.

#### The five lock flags

The owner's rule is that a working link shows **no toggle of any flag** in the data section.

| flag                | object, statistic                                                                                            | sized today                                                                                                             | proposed                                                                 |
| ------------------- | ------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ |
| `code.locked`       | the Dll, R above                                                                                             | det, Pd 0.99 / Pfa 10⁻³ (#3134)                                                                                         | the code look above                                                      |
| `car.locked`        | `Costas`: EMA (α 0.1) of \|Re P\|/\|P\| = \|cos φ\| per update                                               | under noise only: up 0.85, down 0.78, n 8 / 32 (`costas_core.c:7-17`, #3176)                                            | block average, below                                                     |
| `sym.locked`        | the receiver: power-weighted EMA over 30 symbols of (I² − Q²)/(I² + Q²) = cos 2φ (`DP_ASYNC_DSSS_RX_LOCK_*`) | constants: up 0.5, down 0.3, n 30 / 15                                                                                  | block of B = 40 / 41, threshold 0.463 / 0.458 (D8, below)                |
| `demod.car.locked`  | `MpskReceiver`: EMA (`DP_CARRIER_NDA_LOCK_ALPHA`) of `dp_carrier_nda_disc()`'s lock output                   | constants: 0.3, down 0.24, n 8 / 32                                                                                     | block of B = 35 / 36, threshold 0.369 / 0.364 (D8, below)                |
| `demod.sync.locked` | `RateSync`: block of 133 of 2(\|on\|² − \|mid\|²)/(\|on\|² + \|mid\|²)                                       | symsync's Pfa 10⁻³ / Pd 0.9 sizing at roll-off 0.35, Es/N0 10 dB, transferred (`ratesync_core.c:18-32`); 0.311, n 1 / 8 | **not derived** for this pulse at the floor; what it needs is below (D8) |

- **`car.locked`, derived.** With the code-period window the metric is `|cos φ|` per update, where φ is a phasor's phase at the window's ρ.

    - Under noise φ is uniform: mean 2/π = 0.637, sd 0.308.
    - Under signal, §4.8's density gives single quadratures: 0.884 / 0.169 at 2.2 GHz 4 dB, and 0.858 / 0.196 at 2.8 GHz 4 dB. The loop's 5° error lowers the mean by about 0.4%.
    - With a block average of B updates, so that decisions are independent as det assumes, and a Gaussian approximation of the block mean (B ≥ 30): `√B = (z_fa σ₀ + z_d σ₁) / (μ₁ − μ₀)`, threshold `= μ₀ + z_fa σ₀ / √B`. At Pfa 10⁻³ and Pd 0.99 per decision that is B = 30 (9.5 ms) with threshold 0.810 at 2.2 GHz, and B = 41 (10.3 ms) with threshold 0.785 at 2.8 GHz. The verify counts come from the code lock's 10⁻⁶ budget (2 up, 3 down).
    - **This is a change to the general `Costas` object**, not configuration. It gains a lock-metric mode: a block average of B with caller-given thresholds, beside today's EMA, or replacing it. B and the thresholds are sized by the caller from its own ρ, not hardcoded for this receiver.
    - Users of `Costas`'s lock metric that it touches: the Python `Costas` (`track_ext_costas.c`), the `Despreader` (`despreader_core.c:59`, `:383-389`), `DsssReceiver` (`dsss_receiver_core.c:148`) and this receiver (`:170`, `:387`). Each keeps today's rule unless it opts in. The override is `dp_costas_configure_lock()`.
    - Measured today at 2.8 GHz 4 dB (*uncommitted, to be rerun*): the metric's mean is 0.839 at the shipped bn and 0.851 at the rule's bn. Both sit on the 0.85 declare threshold, and the flag drops 25 times in 53 s.
    - Under D0 the metric updates once a symbol, so B = 30 and 41 updates last 10.0 and 13.7 ms. At 2.2 GHz the placement lowers the signal mean slightly. The sizing is redone on the window D0 decides, by the same formula.

- **D8: how the three receiver-side flags are sized.** A flag decides on a block of B symbols, so that its decisions are independent, as `det` assumes. It declares at Pfa 10⁻³ and Pd 0.99 per decision, with verify counts 2 up and 3 down from the code lock's 10⁻⁶ budget, as `car.locked` does. The signal model is fixed before any run:

    - the Es/N0 at the decisions is the floor less the replica (0.39 dB) and the front-end band (0.24 / 0.38 dB): 3.37 dB at 2.2 GHz and 3.23 dB at 2.8;
    - the phase error at the decisions is Gaussian, with sd 5.6° (the predicted jitter handed over, plus the demodulator's own 1.6° at bn 0.001) or 7.4° (the uncommitted reading at the shipped demodulator bn). The table gives the larger;
    - the timing loss is 0. That is **not derived** (#3177), and the rows' measured mean tests it.

    A receiver sized at the floor keeps its sizing at 10 dB, as the code look does (§4.10's inputs).

- **`sym.locked`, derived.** The statistic is `R = (ΣI² − ΣQ²) / Σ(I² + Q²)` over B symbols, a ratio of sums: the power weighting the EMA form approximated.

    - **Under noise** I and Q are independent `N(0, σ²)`, so `ΣI²` and `ΣQ²` are independent `σ²χ²_B`, and `(R + 1)/2` is exactly `Beta(B/2, B/2)`. Its mean is 0 and its variance `1/(B + 1)`. The threshold is that Beta's 10⁻³ upper point, with no Gaussian approximation.
    - **Under signal** (`A² = 2 Es/N0` with σ = 1), the mean is `μ₁ = (Es/N0) E[cos 2θ] / (Es/N0 + 1)`. The delta method gives the per-symbol sd as `√(Var x − 2μ₁ Cov(x, y) + μ₁² Var y) / E y`, with `x = I² − Q²`, `y = I² + Q²`, `Var x = Var y = 4 + 4A²` and `Cov = 4A² E[cos 2θ]`.
    - At the floor that gives μ₁ 0.662 / 0.656 and per-symbol sd 0.459 / 0.468. `√B = (z_fa · 1 + z_d σ₁)/μ₁` gives B = 40 (13.3 ms) at 2.2 GHz with threshold 0.463, and B = 41 (13.7 ms) at 2.8 GHz with threshold 0.458. The Pd at the Beta threshold is 0.996 to 0.997.
    - At 10 dB on a 10 dB design the same formula gives B = 17 and threshold 0.662. That is under 30, where the Gaussian form for the signal is not trusted, so the floor's sizing is the one proposed.
    - **Setter: none today.** It needs one on the receiver (B, thresholds, verify counts), and the receiver's `configure_lock_raw()` is where it goes.

- **`demod.car.locked`, derived.** The statistic per decision is `dp_carrier_nda_disc()`'s lock output, `Re((z/|z|)²) = cos 2φ` of the limited strobe, which `dp_mpsk_rx_disc()` steps once an on-time strobe.

    - **Under noise** it is bounded, with mean 0 and variance exactly ½ (`carrier_nda_core.h`, for every M).
    - **Under signal** its mean and variance come from §4.8's phase density at the decision's Es/N0: `E[cos 2φ]` and `(1 + E[cos 4φ])/2 − E[cos 2φ]²`, each scaled by the Gaussian phase error's `e^(−2s²)` and `e^(−8s²)`. At the floor that gives μ₁ 0.573 / 0.564 and sd 0.501 / 0.508.
    - The block mean, by the same Gaussian form (B ≥ 30), gives B = 35 (11.7 ms) at 2.2 GHz with threshold 0.369, and B = 36 (12.0 ms) at 2.8 GHz with threshold 0.364.
    - Today's rule is an EMA (N_eff 39) at 0.3 / 0.24 with n 8 / 32. Its verify counts are shorter than its correlation length, the failure mode `carrier_nda_core.h` documents for n_up = 8.
    - **This is a change to `MpskReceiver`**, a block mode beside its EMA, as `car.locked`'s is to `Costas`. It needs a setter too, since `lock_thresh` is create-only.

- **`demod.sync.locked`, not derived, and what is missing.** The statistic is `2(|on|² − |mid|²)/(|on|² + |mid|²)`, averaged over a block of 133. Three things are missing:

    - **The pulse.** The despread stream's symbol is a rectangle (the Dll's integrate-and-dump partials) through `RateConverter` and `MpskReceiver`'s RRC (β 0.35, span 8). The on-time and mid strobes' signal values follow from that composite pulse sampled at `RateConverter`'s sps, with the data's transitions on half the boundaries. Nobody has written that composite pulse down.
    - **The noise.** The on and mid strobes share noise through the same filter. Their correlation is the composite filter's autocorrelation at half a symbol, which is not computed.
    - **The timing error at the strobes** (#3177), which shifts both values.

    With those three, the statistic's mean and variance follow from the same delta method, and the block's B and threshold by the formula above. `RateSync`'s transferred 0.311 at roll-off 0.35, Es/N0 10 dB was sized for a different pulse and a different floor, and its own source declines to resize it. The override is `dp_ratesync_configure_lock_raw()`.

#### The five lock detectors at today's settings, and the proposed sizing

On paper.

**The owner's question.** "are we using the proper integrate-and-dump length on the test statistic so that signals snr is high enough to not declare unlock falsely? Are we assuming a DC level in AWGN for the lock signal or are we calibrating the null hypothesis threshold to false alarm-rate?"

**How the table is computed.** H0 is noise alone. H1 is the floor, Es/N0 4 dB. The H1 per-look statistics are D7's and D8's (§4.10), and the code look's is `det`'s.

- An EMA's sd is the per-look sd times `√(α/(2 − α))`, with `N_eff = (2 − α)/α`.
- Rates on an EMA are per update, Gaussian on the EMA. They are not per-decision rates, because the verify counts are shorter than the EMA's memory.
- The changes measured are run 415's committed rows (guideline arm, at the floor, 2.2 / 2.8 GHz, after each flag sustained), per minute.

| flag                | statistic and integration                                                                                      | H0, and the threshold from it                                                                                                                                                                                                                                                                                          | H1 at the floor                                            | Pd, and the false-unlock rate                                                                                                                                              | consecutive decisions independent?                | measured changes, a minute |
| ------------------- | -------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------- | -------------------------- |
| code                | `R = √(2 Σ abs(P)² / noise)` over a block of n = 22 / 20 looks, one a symbol: 7.3 / 6.7 ms; noise EMA α 1/1024 | χ² with 2n degrees of freedom; η = `det_threshold_noncoherent(10⁻³, n)` = 8.87 / 8.57. **Set from H0 at a stated Pfa** (10⁻³), with the noise reference taken as exact                                                                                                                                                 | look SNR 2.55 / 2.75 dB; R mean 11.10 / 10.74, sd 0.91     | Pd 0.993 / 0.992 a decision; false unlock 0.007 / 0.008 a decision, 10⁻⁶ after 3 down. Measured Pfa 1.7 to 2.2 × 10⁻³, twice the stated (`# code_lock_noise`, `d2e66eea9`) | yes: disjoint blocks, sharing only the noise EMA  | 0.07 / 0.13                |
| carrier (`Costas`)  | EMA (α 0.1) of `abs(Re P)/abs(P)` once a code period: `N_eff` 19, 6.0 / 4.75 ms                                | `abs(cos)` of a uniform phase: mean 0.637, sd 0.308, EMA sd 0.071. Up 0.85 sits 3.0 sd above, down 0.78 2.0 sd. **Modeled, but no Pfa is stated and none is derived**; "about 3σ" in Gaussian terms                                                                                                                    | mean 0.884 / 0.858, sd 0.169 / 0.196; EMA sd 0.039 / 0.045 | above up on 81% / 57% of updates; below down on 3.7 × 10⁻³ / 4.1 × 10⁻² of updates                                                                                         | no: 8 up and 32 down, against an EMA memory of 19 | 0.43 / 8.77                |
| symbol              | EMA ratio (α 1/30) of `(I² − Q²)/(I² + Q²)` once a symbol: `N_eff` 59, 19.7 ms                                 | mean 0, EMA sd 0.130; up 0.5 sits 3.8 sd above, down 0.3 2.3 sd. **No derivation** (`DP_ASYNC_DSSS_RX_LOCK_*` constants)                                                                                                                                                                                               | mean 0.662 / 0.656, sd 0.459 / 0.468; EMA sd 0.060 / 0.061 | above up on 99.7% / 99.5% of symbols; below down on 7 × 10⁻¹⁰ / 3 × 10⁻⁹                                                                                                   | no: 30 up and 15 down, against 59                 | 1.16 / 0.69                |
| demodulator carrier | EMA (α 0.05) of `Re((z/abs(z))²)` once a symbol: `N_eff` 39, 13 ms                                             | exact: mean 0, variance ½, EMA sd 0.113. The object's own threshold, 0.5, is derived at Pfa 5 × 10⁻⁶ a look with n_up 64. **The receiver overrides it** with 0.3 (2.65 sd) and 8 / 32 (`DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH`, no derivation). `carrier_nda_core.h` measured n_up 8 false-locking 4 times in 30 on noise | mean 0.573 / 0.564, sd 0.501 / 0.508; EMA sd 0.080 / 0.081 | above up on 99.97% / 99.94%; below down on 1.7 × 10⁻⁵ / 3.4 × 10⁻⁵                                                                                                         | no: 8 and 32, against 39                          | 1.07 / 0.97                |
| sync                | block of 133 of `2(abs(on)² − abs(mid)²)/(abs(on)² + abs(mid)²)`: 44.3 ms                                      | symsync's Monte Carlo at Pfa 10⁻³, Pd 0.9, roll-off 0.35, **Es/N0 10 dB**, transferred (`ratesync_core.c:18-32`); 0.311 for both. **Not derived for this pulse or the floor**                                                                                                                                          | not derived (D8 lists the three missing inputs)            | not derived                                                                                                                                                                | yes: disjoint blocks; 2 / 6 from the 10⁻⁶ budget  | 3.69 / 3.45                |

**What the model and the measurement say together.** For the symbol and demodulator flags, the stationary model at the floor gives a false unlock of 10⁻⁹ to 10⁻⁵ an update. The rows show about one change a minute.

- So those changes come from outside the stationary model: excursions such as the carrier loop's slips, which the rows' `exc*_win_frac` columns attribute. They do not come from the threshold's noise.
- The carrier flag at 2.8 GHz sits on its own up threshold: H1's mean 0.858 against 0.85. It changes 8.8 times a minute. That one is the threshold.

**The answer to the owner's two questions, at today's settings.**

- **Integrate-and-dump length:** only the code flag's is sized for the floor's SNR (`det_n_noncoh` at Pd 0.99, Pfa 10⁻³).
    - The carrier, symbol and demodulator flags are EMAs with lengths not derived from SNR.
    - The sync flag's 133 was sized for another pulse at 10 dB.
- **A DC level in AWGN:** no detector assumes one.
- **Calibrating the null hypothesis to a false-alarm rate:**
    - only the code flag sets its threshold from H0 at a stated Pfa, and its measured Pfa is twice that;
    - the carrier flag's threshold is placed by a Gaussian rule of thumb on a modeled H0;
    - the symbol and demodulator thresholds are constants;
    - the sync threshold is calibrated for a different case.
- **The verify counts:** on every EMA they count correlated looks, so the 10⁻⁶ budget they are meant to give is not what they give.

**The proposed sizing, beside today's.** Every flag decides on a block of B with a threshold from H0 at Pfa 10⁻³ and B from H1 at the floor for Pd 0.99. The verify counts are 2 up and 3 down from the 10⁻⁶ budget, on independent blocks. Each is formed on the despread signal, without a decision (the NDA audit above).

| flag                | today                              | proposed                                                                                                                               | B, threshold (2.2 / 2.8 GHz)                    | Pd            | from                        |
| ------------------- | ---------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------- | ------------- | --------------------------- |
| code                | det block, n 22 / 20               | unchanged; the look's Pfa excess is D5's, on paper                                                                                     | —                                               | 0.993 / 0.992 | §4.10                       |
| carrier             | `Costas` EMA of `abs(Re P)/abs(P)` | `carrier_nda`'s `Σ(I² − Q²) / Σ(I² + Q²)` on the window sum, exact Beta threshold. This replaces D7's block mean of `abs(Re P)/abs(P)` | 33 / 43 updates (10.5 / 10.8 ms), 0.504 / 0.449 | 0.990 / 0.991 | the `carrier_nda` row above |
| symbol              | EMA, 0.5 / 0.3, 30 / 15            | block ratio of sums, exact Beta threshold                                                                                              | 40 / 41 symbols (13.3 / 13.7 ms), 0.463 / 0.458 | 0.996 / 0.997 | D8                          |
| demodulator carrier | EMA, 0.3 / 0.24, 8 / 32            | block of `Re((z/abs(z))²)`                                                                                                             | 35 / 36 symbols (11.7 / 12.0 ms), 0.369 / 0.364 | 0.99          | D8                          |
| sync                | block 133, 0.311                   | **not derived**: needs the composite pulse, the noise correlation at half a symbol, and the timing error (#3177)                       | —                                               | —             | D8                          |

**EARLY LOCK, from the error-rate window's budget check** (`77547aa86`, the burst `--check` at 2.8 GHz 7 dB): the three bursts handed over inside the edge (+2.1, −13.6 and +8.9 Hz) open their window at symbols 265 to 531. The budget is 3,000. Two readings fit it:

- **The budget is loose,** by 6 to 11 times. Its `2 (5/bn_t + 5/bn_c)` settles both demodulator loops from any start, and these hand-overs start inside the edge.
- **The flags declare before the loops settle.** The window then opens on a transient, and the first scored second carries it.

**What tells them apart.** The carrier phase error's sd over the first second of the scored window, against its last second.

- Equal within their intervals: the loops had settled, and the budget is loose.
- The first wider: the flags declared early, which is a detector finding for the sizing above.

It stays printed, and there is no run for it yet.

### D9, the timing loop on DTTL and the sync lock for it

**Status.** The timing loop is built: the async receiver's demodulator runs DTTL from create (§3), with the m = 8 refusal (§1) and the detector packed in the state blob as a reject key. The sync-lock sizing (§5) is design: RateSync's sync lock is report-only on this receiver, so nothing acts on it yet. The receiver is BPSK, maybe QPSK (owner scope, 2026-12-05). Floor numbers are BPSK; QPSK appears only where it costs nothing.

**1. The timing detector: DTTL, the standard choice.**

- **The standard.** Decision-directed sign-sign timing, DTTL, is Simon, Hinedi and Lindsey's standard timing error for rectangular BPSK and QPSK, and it is the textbook decision-directed loop. It is adopted as the standard choice.
- **The error, as the tree has it.** `dp_dttl_ted()` (`symsync_core.h:239`): `Re{mid}·(sgn Re y − sgn Re prev) + Im{mid}·(sgn Im y − sgn Im prev)`, per-rail. It reads the on-time strobe, the mid-sample gate and the previous strobe on the **sampled arms**, so no optimum bank and no `DP_RC_ARM_SYMBOL` plumbing. For BPSK it is exact. For QPSK it is the standard form, whose per-rail signs are the nearest decisions.
- **The alternative, not chosen.** The derivative detector in decision-directed form, `Re{conj(â) dy}`, needs the optimum arms, a new mode and a bank change. It is not chosen.
- **Limit: m = 8 is refused under the DD timing loop.** The per-rail sign is not the nearest 8PSK decision, so the form does not hold at M = 8. `create()` refuses `m = 8` with the reason "owner scope 2026-12-05: BPSK, maybe QPSK". This narrows today's `m ∈ {2, 4, 8}` contract (`mpsk_receiver_core.c:338`), so it is a **contract change**: the header's `m` doc, the Python face's docstring, and a test that pins the refusal (sabotage: remove the check and the test goes red).

**2. Gain at the floor, sign-sign, SNR-dependent.**

- The error's mean is the ideal slope times the probability the decision is right. For BPSK, `P_e = Q(√(2 Es/N0))`, so the factor `(1 − 2P_e)` is 0.963 at the decisions (3.37 dB, D8's signal model) and 0.975 at the input (4.00 dB). At 10 dB it is 1.000 (`P_e = 3.9 × 10⁻⁶`).
- **The gain is nominal (owner, 2026-12-05).** The loop's gain is 1 and is not scaled with Es/N0. The construct-time slope is taken at unit amplitude with no noise (`dp_symsync_ted_slope`), and the floor's `(1 − 2P_e)` factor is the loop's operating point, not a deviation: nothing is scaled, nothing is declared.
- **Carrier phase.** The decisions come after the front-end carrier loop, so the gain also carries the carrier's residual phase `φ`: the decision is right for `|φ| < π/2` for BPSK, and the slope averages over `φ`. The prediction uses `φ`'s rms as the receiver measures it (`rx.phase.car` against truth), not zero phase.
- **Pull-in range, BPSK, noiseless.** The rectangle's I&D gives the on-sample `a_k(1 − |e|) + a_{k±1}|e|`, whose sign is `a_k` for `|e| < ½` symbol. The decision and the error's sign are right for `|e| < 0.499` symbol (computed; pinned in C with a sabotage on the decision threshold).

**3. DTTL from create, no handover.**

- **The loop runs DTTL from its first symbol.** The demodulator's timing loop sits after the despread, behind the pre-despread carrier loop (loop 1), which removes the carrier before any symbol reaches it. So the decisions DTTL reads are good from the demodulator's first symbols, and a Gardner acquisition stage with a handover would be a second detector and a run-time switch that buy nothing here.

- **Evidence.** 400 trials, 100 at each of 4, 6, 8 and 10 dB, 5 s each, every channel parameter drawn within §1 of `native/validation/lock_trials/PLAN_dttl_ber_5s.md`, seeds 980000 to 980099, DTTL from create: every trial synced, none after T0 = 1.333 s, the median sync time was 0.33 to 0.42 s, and no frame was lost (`validate_payload_ber_trial` per trial, `native/validation/lock_trials/summarize_payload_ber.py` over the records). The same 400 trials on the shipped build (3034d2d3e, swiftgo-ai9465) give per-trial records byte-identical to them: never-synced 0 and lost frames 0 at every Es/N0, and the sync time's 95th percentile 0.584 s at 4 dB (maximum 0.635 s), 0.500, 0.409 and 0.389 s at 6, 8 and 10 dB, all under T0.

- **Recovery after the gap, measured.** That run's frame is a 275-symbol gap and 725 random symbols, with no acquisition sequence. On it the first 59 symbols after the gap are worse than the rest of the frame, and at 4 and 6 dB the intervals do not overlap:

    | Es/N0 | first 59 [95% CI]          | rest [95% CI]              | ratio          |
    | ----- | -------------------------- | -------------------------- | -------------- |
    | 4 dB  | 0.0277 [0.0261, 0.0294]    | 0.0216 [0.0213, 0.0219]    | 1.28           |
    | 6 dB  | 0.00695 [0.0062, 0.00769]  | 0.00536 [0.0052, 0.00553]  | 1.30           |
    | 8 dB  | 9.49e-4 [6.95e-4, 1.22e-3] | 6.62e-4 [6.01e-4, 7.27e-4] | 1.43           |
    | 10 dB | 1.69e-5 [0, 5.08e-5]       | 3.0e-5 [1.8e-5, 4.35e-5]   | too few errors |

    So the recovery criterion is not met on a frame without an acquisition sequence: coasting through 275 symbols costs about 0.5 dB of Es/N0 over the first decay time at 4 dB when nothing pulls the loop back before the data. On the 415.1 period a user sends, the gap is followed by the 128-symbol dot pattern; whether that pattern pulls the loop back, and whether "no hold, no special treatment" holds as it stands, is decided by the 400-trial run on that frame ([#3584](https://github.com/doppler-dsp/doppler/pull/3584)).

- **A whole-symbol slip is reported by nothing.** With the timing integrator offset by 0.3 symbol over the gap of each frame without an acquisition sequence (`validate_payload_ber_trial --fc 2.2 --seed 980006 --esn0 4 --secs 20 --gap-kick 0.3`), the demodulator emits an extra symbol seven times in 20 s, read from the strobe-time probe `rx.sym.t` against the truth; the sync flag reads locked throughout, because the symbol lock's statistic (cos 2φ) is the same one symbol later.

- **What the gap puts on the timing loop.** Across a 275-symbol code-only gap the DTTL sees no transitions, so the strobe carries the loop's rate error for the whole gap. Measured undisturbed on the 415.1 period with its dot pattern, as the strobe's displacement across each scored gap in symbols (`run_payload_ber_shard.sh OUT 980000 980039` with `SECS=20`, then `summarize_payload_ber.py OUT`, the `gap_drift` column; dfdd279fa on cachyos-x8664-ai465, 20 seeds a carrier):

    | Es/N0 | 2.2 GHz, rms / max | 2.8 GHz, rms / max |
    | ----- | ------------------ | ------------------ |
    | 4 dB  | 0.090 / 0.283      | 0.087 / 0.241      |
    | 6 dB  | 0.077 / 0.230      | 0.072 / 0.211      |
    | 8 dB  | 0.069 / 0.192      | 0.062 / 0.202      |
    | 10 dB | 0.060 / 0.181      | 0.054 / 0.184      |

    The symbol clock's own motion over a gap is not in it: R_env (11 Hz/s) over 275 symbols moves the strobe 6.3e-8 symbol at 2.2 GHz. In those 160 trials nothing slipped, and at 4 dB 38 of 40 recovered after the gap and 2 were degraded (first 59 over 1.5 times the rest).

- **The timing jitter is what DTTL's figure predicts.** The timing-error meter (`payload-ber-genie.md` §3) reads each strobe's place in its transmitted symbol less one half, over the TC and acquisition symbols of scored frames after sync. On 8 trials of 5 s, seeds 980000 to 980007 (even seeds at 2.2 GHz, odd at 2.8), with 980005 having no scored frame after sync in 5 s (`validate_payload_ber_trial --secs 5` per trial, then `summarize_payload_ber.py`'s timing table; b87af6f0e on swiftgo-ai9465), the spread within trials matches `2 bn S_e(0) / Kd²` from DTTL's open-loop figure at `bn` 0.005 (`ratesync-timing.md`, "DTTL at the receiver's plan") to within 1 %:

    | Es/N0 | strobes | sd within trials, symbols | predicted | trials' bias, least / most |
    | ----- | ------- | ------------------------- | --------- | -------------------------- |
    | 4 dB  | 39,328  | 0.0429                    | 0.0434    | −0.0106 / +0.0144          |
    | 6 dB  | 39,328  | 0.0343                    | 0.0341    | −0.0118 / +0.0079          |
    | 8 dB  | 39,328  | 0.0267                    | 0.0269    | −0.0093 / +0.0077          |
    | 10 dB | 39,328  | 0.0213                    | 0.0214    | −0.0057 / +0.0064          |

    Noiseless, the same trials read 0.0005 symbol of spread and a bias under 0.0007; `payload_ber_mapping_clean` pins that zero at 0.002 symbol rms. DTTL sits 11.7 to 11.8 dB above the bound `1/(4 N γ)` at N = 8, and half its figure is the quadrature rail's noise, which BPSK does not need (`ratesync-timing.md`). This is evidence, not a gate, and 7 trials a level do not resolve the bias from the loop's slow wander.

- **Interface.** `dp__mpsk_receiver_create_ted()` (`mpsk_receiver_private.h`) takes the detector; the async receiver passes `DP_RATESYNC_TED_DTTL`. MpskReceiver's public creates build Gardner and have no `ted` by decision: a knob nobody is asked to turn is not built.

**4. The gap: no timing information, and DTTL's error is sparse there.**

- On a constant run the received waveform does not depend on timing: the I&D triangle's shifts sum to a constant (partition of unity). So the derivative's mean is zero, and Gardner's and DTTL's errors are zero, except where decisions are wrong. This is observability, not a detector choice.
- DTTL's in-gap error is sparse. With constant symbols `â_k − â_{k−1} = 0` except at decision errors, so the error is exactly 0 on most gap symbols and the loop coasts on its integrator. Its in-gap decision-error rate is about `2 P_e` per symbol (`2 × 1.9 × 10⁻²` at the floor, uncoded).
- Gardner's in-gap error is noise-driven on every symbol.
- **Prediction (refutable).** The end-of-gap rms timing error under DTTL is far below Gardner's. It is predicted from the integrator state at the gap's start and the in-gap decision-error rate, with the machinery the in-situ rule's M1 uses. Refuted if DTTL's end-of-gap rms is not far below Gardner's. The criterion is written before the run, and the stimulus caveat stands: fixed 275-in-1,000 window, i.i.d. data, static offset.

**5. The sync lock: the statistic and the H0 both ways.**

- **Statistic.** The per-symbol term `2(|on|² − |mid|²) / (|on|² + |mid|²)`, averaged over the block (RateSync's mean of per-symbol ratios, not a ratio of sums: §5 below). The lock flag is not the timing error, so DTTL does not change it.

- **H1 mean, BPSK, ideal timing, noiseless.** With `mid = (a_k + a_{k+1})/2` and transition probability `p`, `E|mid|² = 1 − p`, and the noiseless per-symbol mean is `2p/(2 − p)`: 0.667 at random data (`p = ½`), 0 in the gap, 2 in the acquisition field. The floor's H1 mean is this times a noise factor below 1, pinned by Monte Carlo. QPSK at random data gives `E|mid|² = ½` and the same 2/3, so the BPSK row holds for QPSK at random data at no cost.

- **The sync block is derived for the statistic the code computes (B = 126).** `ratesync_core.c:20-46` carries symsync's `133` and `0.311`, sized at Pfa 10⁻³, Pd 0.9, roll-off 0.35, Es/N0 10 dB; this receiver is a rectangle at the floor with the D8 convention (Pd 0.99), so the sizing is redone here. The statistic is **the mean of per-symbol ratios**, as RateSync computes it (`ratesync_core.h:922-960`): `lock_signal = 2(on_pwr − mid_pwr) / (on_pwr + mid_pwr + DP_RATESYNC_LOCK_EPS)` per symbol, averaged over the block. It is not a ratio of sums, which is a different statistic with a different mean. The on/mid pair keeps `ρ = ½` and the per-symbol terms are dependent, so the block mean's variance is `S(0)/B`, with `S(0) = γ₀ + 2γ₁` (lags of two and more are below 10⁻³ of `γ₀`). **γ₀ and γ₁ are measured, by long-series Monte Carlo under the overlap model that gives ρ = ½, not derived analytically** (owner's acceptance of the overlap model).

- **Inputs, measured (`scratchpad/s0.py`, 4 × 10⁶ symbols each, complex baseband noise, rectangle I&D, ideal timing, BPSK at 3.37 dB):**

    |                          | mean  | γ₀    | γ₁/γ₀  | S(0) = γ₀ + 2γ₁ |
    | ------------------------ | ----- | ----- | ------ | --------------- |
    | H0 (noise only)          | 0.000 | 1.183 | −0.114 | **0.914**       |
    | H1 (floor, ideal timing) | 0.462 | 0.950 | −0.132 | **0.698**       |

    The batch-means estimate agrees to within its spread (0.92 / 0.69 at 200-symbol batches). ε = 10⁻¹² (`DP_RATESYNC_LOCK_EPS`) against powers near 1 at the floor is negligible, and the MC below uses the same expression.

- **Sizing, by the library (`dp_det_dwell_gauss(mean, var, pd, pfa)`, `dp_det_threshold_gauss(mean, pd, pfa)`, `detection_core.h:292, 319`):** with the H0 `S(0)` as the variance, `dp_det_dwell_gauss(0.462, 0.914, 0.99, 10⁻³) = 126`, and `dp_det_threshold_gauss(0.462, 0.99, 10⁻³) = 0.2637`. The library uses one variance for both tails; the H1 `S(0)` is smaller, so the two-variance form would give 112. That is not used: the B = 112 block fails the Pfa tail below, so the equal-variance library value is the one the pins support.

- **Tail pin, the block statistic directly (`scratchpad/block_mc.py`, 3 × 10⁶ blocks per row, Clopper–Pearson 95 %):**

    | B       | thr        | Pfa (H0)                      | Pd (H1, ideal timing)       |
    | ------- | ---------- | ----------------------------- | --------------------------- |
    | 112     | 0.2637     | 1.79 × 10⁻³ [1.74, 1.84]      | 0.9945                      |
    | **126** | **0.2637** | **9.86 × 10⁻⁴ [9.51, 10.22]** | **0.9966 [0.9965, 0.9966]** |

    B = 126 holds both: Pfa's interval contains 10⁻³ and Pd's lower bound clears 0.99. The H0 block sd 0.0851 against `√(0.914/126) = 0.0852`, and the H1 sd 0.0745 against `√(0.698/126) = 0.0744`, so the `S(0)/B` form is right in both hypotheses.

- **Verify counts, with the threshold's uncertainty.** `n_up = dp_det_verify_count(10⁻³, 10⁻⁶) = 2` and `n_down = dp_det_verify_count(10⁻², 10⁻⁶) = 3`, the D8 convention. The measured Pfa is 9.86 × 10⁻⁴, so the two-look budget is met at `(9.86 × 10⁻⁴)² = 9.7 × 10⁻⁷ ≤ 10⁻⁶`: met, with about 3 % to spare, and the interval's upper end (1.02 × 10⁻³) gives `1.04 × 10⁻⁶`. The threshold's own Monte Carlo uncertainty is inside this margin.

- **Pd is at ideal timing.** The 0.99 is the floor's H1 at ideal timing. In lock the loop's residual jitter lowers it slightly; that is unmeasured and small against the band edge below.

- **Set through the setter, defaults untouched.** The receiver calls `dp_ratesync_configure_lock_raw(state, 126, 0.2637, 2, 3)`. `RATESYNC_LOCK_DEFAULT_*` stay symsync's.

- **The signal-present, timing-unlocked H0, by the band.** The noiseless `μ(e)` of §5's table (BPSK, random data, `e` in symbols from the symbol centre) crosses the threshold 0.2637 at `|e| ≈ 0.165`. The flag is designed to read "locked" for `|e|` up to that edge. At `|e| = 0.25`, where the noiseless mean is zero, the per-decision probability of crossing the threshold is the false-lock figure: `P(block mean ≥ 0.2637 | mean 0)`, which is `9.8 × 10⁻⁴` with the H0 variance and `2.0 × 10⁻⁴` with the H1 variance. **These are Gaussian and use the noise variance at the decision, not the offset's own; the offset Monte Carlo that pins them is open.**

- **Correction, recorded as ml-reviewer's:** QPSK's "0.5" in the review was `E|mid|²`, misread as the ratio. The H1 mean is `2/3` at every M for iid data, as §5's first bullet has it.

- **No hold.** A transition-free stretch carries no timing information, so a detector that reads transitions (this statistic, and the DTTL error itself) has nothing to say there. The loop needs no special case for it: DTTL's error is zero on equal decisions (§4), so the loop carries its state through the stretch, and the next frame's acquisition sequence (128 alternating symbols) pulls it back before the frame. §3 gives what is measured of that pull-back so far, and the run that decides it. A dip of this statistic inside the stretch is expected, and nothing on this receiver acts on it.

- **What acts on a lock flag here.** The release clock (`async-dsss-receiver.md` §10) reads the symbol lock, a power-weighted `cos 2φ` (a carrier-phase lock), and, without reacquire, the Dll's code lock. Neither depends on data transitions, so a transition-free stretch cannot release the receiver at any confirm time. RateSync's sync lock, the statistic above, is report-only on this receiver. Pinned: `_test_release_clock_ignores_constant_runs` in `test_async_dsss_receiver_core.c`, with frames 300 of 400 symbols constant and reacquire on; pointing the clock at the sync lock turns it red.

- **H0, both ways.**

    - **(i) Noise only**, the false-alarm for no signal. On the I&D rectangle `on` and `mid` have equal variance and correlation `ρ = ½` exactly (windows overlapping by half a symbol). With `s = (on + mid)/√2` and `d = (on − mid)/√2`, `s` and `d` are uncorrelated, hence independent, with variances `1 ± ρ`. The statistic is `4 Re{s d*}/(|s|² + |d|²)`. It is an indefinite quadratic-form ratio, not Beta. The per-decision quantile at Pfa 10⁻³ is computed numerically (Imhof, or Monte Carlo with a fixed seed, pinned).

    - **(ii) Signal present, timing unlocked.** The mean depends on the offset `e`. Noiseless BPSK at random data, `e` in symbols from the symbol centre:

        | `e`  | 0.00   | 0.05   | 0.10   | 0.15   | 0.20   | 0.25  | 0.50   |
        | ---- | ------ | ------ | ------ | ------ | ------ | ----- | ------ |
        | μ(e) | +0.667 | +0.567 | +0.447 | +0.310 | +0.159 | 0.000 | −0.667 |

        The threshold 0.2637 (B = 126) is crossed at `|e| ≈ 0.165` symbol, between the 0.15 and 0.20 entries. At `e = ½` on and mid swap and the statistic is −0.667. The per-decision false-alarm at offset `e` is `P(stat ≥ thr | μ(e), σ_B)`, with `σ_B` the block sd pinned by Monte Carlo. The flag's claim is therefore a timing band, `|e| ≲ 0.15` symbol noiseless, and its edge is where the false lock sits: at `e ≈ 0.15` the block passes about half the time. The design choice is the band's edge, not a single Pfa over the unlocked range.

- **Pd at the floor** is `P(stat ≥ thr | μ_1, σ_B)` with the floor's μ_1, pinned.

**6. D8 is redone on the DTTL loop.** D8's timing-loss-zero assumption (#3177) is not derived. The DTTL loop's residual timing error at the floor is the measured quantity, and D8's rows are recomputed on it before any build. The rows in the table are for the Gardner loop and are not carried over. The standalone DTTL reference is `symsync.md` §5.2, which says DTTL's coefficients have no closed form and are computed numerically at the decision error rate. The prediction's base is that standalone DTTL variance row, at ideal carrier, labelled standalone.

**7. Contract changes, listed.**

- `create()` refuses `m = 8` under the DD timing loop, reason "owner scope 2026-12-05: BPSK, maybe QPSK", with its test.
- The header's `m` doc and the Python face's docstring change to match.

**8. Pins (to build after review).**

- DTTL's slope factor against Monte Carlo at 3.37, 4 and 10 dB, BPSK, with QPSK where it costs nothing.
- The noiseless pull-in: decisions right for `|e| < ½`, pinned in C with a sabotage on the decision threshold.
- The H1 mean `2p/(2 − p)` at `p = 0, 0.27, 0.5, 1`, and 2/3 at random data for QPSK.
- The ρ = ½ H0 quantile by Monte Carlo at Pfa 10⁻³, with a fixed seed.
- The `m = 8` refusal, with its sabotage.
- The end-of-gap rms prediction (§4), with the refutation criterion written first.

**Open.** (a) CLOSED (owner, 2026-12-05): the gain is nominal, so no deviation is declared. (b) The handover's gain, a measurement with its prediction in §3. (c) The sync band's edge (§5), and the offset Monte Carlo that pins the false-lock figure at the μ zero. (d) D8 redone on the DTTL loop, with the timing loss measured.

**10. The demodulator's samples per symbol (`sps`), derived.** `ccsds_415.c:104` sets `.sps = 8` and the header says "default 8". `docs/design/async-dsss-receiver.md` §3.4 says only that a demodulator's `sps` is chosen for its own reasons. This section gives the reasons.

- **What DTTL needs.** The error reads the on-time strobe, the mid-symbol gate and the previous strobe. The mid-symbol gate needs a sample half a symbol from the on-time one, so the demodulator's grid needs at least two samples per symbol. Two is the classical DTTL: on and mid, with no more. An even `sps` is required for the mid to sit on the grid, and `RateSync` refuses an odd `m` for the same reason (`ratesync_core.c`, the M-refusal).

- **The input's information rate.** The `RateConverter` takes the Dll's partials. The partial rate is `K · chip_rate / SF` with `K = 4` (§3.4). The chip rate is `fc · 31 / (221 · 96)` (`ccsds_415.c:30`), so the partial rate per symbol is `4 · T_sym / T_epoch`: **4.19 partials per symbol at 2.2 GHz and 5.33 at 2.8 GHz** (rechecked: 3.215 and 4.091 Mcps; 1023 chips per code period, 3000 symbols per second). Going to `sps = 8` upsamples by 1.5 to 1.9 times, and an interpolated sample carries no information the partials do not. Going to `sps = 4` is about the input rate at 2.2 GHz and a 1.3 to 1 decimation at 2.8 GHz.

- **Timing resolution: set by the interpolator, not by `sps`.** The strobe is not on the grid. The `RateConverter` reads it at a fractional position between grid samples, so the placement is continuous, and the grid spacing `1/sps` does not set the resolution. What sets it is the interpolation error on the matched output, the I&D triangle `g(t) = max(0, 1 − |t|)` in symbol units. Measured with a 4-tap cubic Lagrange, at a grid offset of 0.37 symbol, over all fractional strobe positions (`scratchpad/sps_interp.py`):

    | `sps` | worst error, peak units (= symbols of timing) | strobe amplitude loss, worst |
    | ----- | --------------------------------------------- | ---------------------------- |
    | 2     | 0.174                                         | 1.66 dB                      |
    | 4     | 0.087                                         | 0.79 dB                      |
    | 8     | 0.043                                         | 0.39 dB                      |

    The error halves with each doubling. Linear interpolation is 0.117 at `sps = 4`. **These are placeholders for the tree's polyphase arms**, which are the `RateConverter`'s own interpolator and are not measured here; the table is the cubic's bound, not the receiver's. An earlier version of this test put the grid on the symbol boundaries and read zero error. That was an artifact of the kinks falling on the grid, and it is withdrawn.

- **Cost.** The loop evaluates the error at one strobe and one mid per symbol, whatever `sps` is, so the loop's own work does not change. The converter's filter work per output sample is fixed, so its cost scales with `sps`: twice the work at 8 as at 4.

- **The generic cubic bound, labelled as such, and contradicted by the tree.** On a triangle `g(t) = max(0, 1 − |t|)` read by a 4-tap cubic at grid offset 0.37 (`scratchpad/sps_interp.py`), the worst-phase signed error is −0.151, −0.065 and −0.022 symbol at sps 2, 4 and 8, with a mean over phase of +0.008, +0.002 and +0.001. It is not the receiver's error: the standalone RateSync at sps 8 measures a worst-column rms of 0.0065 (DD) and 0.0074 (NDA) at bn 0.00068, and a deterministic 0.022 bias would appear in every loop's rms at that edge phase. So the cubic bound does not describe the tree's arms and is not used to decide sps.

- **The criterion, and its split.** The verdict limit is 0.0159 symbol rms, so the timing budget is `b² + j² ≤ 0.0159²`, where `b` is the worst-phase deterministic bias and `j` the jitter. The split is a choice: `b ≤ 0.008` (half the limit) leaves `j ≤ √(0.0159² − 0.008²) = 0.0137`. The measured jitter at the floor (0.0065 DD, worst column) sits within that with margin, so the split is checked against the measured jitter, not fitted to it. An equal-power split (`b = j = 0.0112`) would be the alternative; it is not chosen here.

- **The measurement that decides sps.** The bias is the noiseless closed loop's settled offset per edge phase, measured through the loop on the tree's own arms (`ratesync`'s internal `RateConverter`, 1024 phases), not read off the interpolated sample. The harness is `native/validation/timing_loop_noise.c`, copied to scratch with a settle mode (`scratchpad/settle/settle.c`). Results so far, 32 edge phases, bn 0.00068, noiseless, settled mean over the last half, wrapped to one symbol:

    | loop                        | sps 2          | sps 4                                                        | sps 8                                    |
    | --------------------------- | -------------- | ------------------------------------------------------------ | ---------------------------------------- |
    | Gardner (the validated TED) | not run        | `−0.50` at phase 0 (a half-symbol lock), `+0.0003` elsewhere | `+0.0004` flat                           |
    | DTTL, `m = 2`               | `+0.0002` flat | `−0.14` to `−0.23`, phase-dependent                          | `+0.31` with slope `−0.75` in the offset |

    **Sweep, RateSync alone, 32 phases, noiseless (`scratchpad/settle/settle2.c`; env TED, MOD, RRC).** At sps 8, m 8, the RRC pulse: DTTL worst `0.00012`, Gardner `0.00052`. So DTTL is clean on the RRC at the production m. The I&D (rectangle) pulse: DTTL and Gardner both worst `0.0939`, identical, so the cause is on the common path, not the detector. At m 2 both TEDs fail at sps 8 on both pulses (`0.15` to `0.49`), so m 2 is a configuration artifact. The `+0.31` DTTL run above is that artifact. The `dp_dttl_ted()` pairing (mid between `prev_on` and `on`, `ring[half]`) matches the sign-sign form in `symsync_core.h:239`. Draft issue for the I&D bias: `scratchpad/issue_draft_ratesync_iandd_bias.md`; withheld until the architect has seen it. **The I&D offset was the stimulus, not RateSync (resolved 2026-12-05).** `dp_tx`'s DP_TX_NRZ is sample-and-hold: sample `i` takes symbol `sy[(size_t)c]` with `c` truncated (`native/tests/dp_tx_test.h`, the NRZ branch), so the rectangle's edges fall on whole samples and the fractional part of `tau` is floored. The truth reference uses the exact `tau`, so the error is `tau mod one sample`, a sawtooth of `(samples − 1)/32` symbol, exactly the measured 3/32 at sps 8 and 7/32 at sps 4. Sweeping whole-sample phases only (`WHOLE=1`, `scratchpad/settle/settle3.c`), noiseless, m = sps: sps 4 worst `0.00024` (DTTL and Gardner), sps 8 worst `0.00012` (both). The I&D pulse is clean at RateSync's own arms. The I&D issue draft is **withdrawn**. A fractional I&D sweep needs a band-limited or fractional-delay stimulus, which is not in the tree's harness and is not needed to decide the loop.
    **Fractional-phase sweep, decided (2026-12-05, `scratchpad/settle/settle4.c`, env `FRAC=1`).** The stimulus is the NRZ rectangle rendered at 32 samples a symbol and box-decimated to `sps`, so each output sample is the rectangle's mean over its own interval and the edge sits at the exact fractional phase (quantised to the 1/32 grid). The truth is the exact `tau`, which the 32-per-symbol render carries without snapping. Noiseless, m = sps, 32 phases, settled mean over the last half: DTTL worst `0.00049` at sps 2, `0.00024` at sps 4, `0.00012` at sps 8; Gardner `0.00044`, `0.00024`, `0.00012`. The sawtooth is gone (the bias is flat across phase at sps 8). All three pass the 0.008 criterion by more than 15×. **Recommendation: sps 4**, by the rule that the smallest sps passing the criterion is chosen, with 2 excluded by the production practice of 4 as the maximum. Limits: noiseless only; the stimulus is box-decimated, not the band-limited resampler of the air test harness, which is the pending check of a sub-sample edge; the jitter at sps 2 and 4 under noise is not measured, so the choice of 4 over 2 rests on the production maximum, not on a noisy measurement. The `dp_tx` NRZ snap is the stimulus's own convention and the truth is taken from the exact edge, as `dp_tx_center()` documents.
    **Decided by the owner: sps = 4 ("matches legacy").** The noiseless fractional sweep above is the evidence (2, 4 and 8 all pass the 0.008 criterion). The 2-vs-4 noise comparison is not needed. **Contract change, not yet made (the plan has not cleared):** the `.sps = 8` point in `ccsds_415.c` becomes `.sps = 4`, the header default ("default 8") becomes 4, and `docs/design/async-dsss-receiver.md` §3.4 gives the reason: the input partial rate is 4.19 to 5.33 per symbol, sps 4 matches it, and the fractional sweep shows the timing clean at 4.
    **Earlier state, superseded by the fractional sweep above.** The Gardner row validates the harness: it tracks the offset with bias 0.0004. The DTTL row does not yet agree with the tree's measured DD floor (0.0065 worst column at sps 8): the sps 8 DTTL run gives 0.31, so either the DTTL configuration in this harness (`m = 2`, the normaliser, the pulse) differs from the production DD measurement, or the DTTL loop has a fault at that setting. Until that is reconciled, the sps decision is **open**, and the default of 8 stays. The Gardner sps 4 phase-0 lock at −0.5 is a half-symbol false lock to be reported with the same care.

- **Does the sync and D8 sizing depend on `sps`?** Not to first order. The lock statistic's windows are defined in symbols: on is the symbol's integral and mid the half-symbol window, so `ρ = ½` does not depend on the grid. The H0 and H1 `S(0)` values were measured at ideal timing, and the grid changes them only through the interpolator's own noise shaping, which is to be measured with the arms. D8's timing-loss term is the strobe error above, and it is the term that moves with the interpolator.

- **Contract change, if `sps` moves.** `ccsds_415.c:104` (`.sps`), the header default ("default 8"), and the design's §3.4 sentence, which must then give the reason. The point-table change is listed for ml-reviewer with the rest.

**11. The on-time / mid-sample lock statistic's sizer, in the detection module (design, 2026-12-05).** Any loop that strobes on-time plus one transition sample forms the same per-symbol statistic, `2(|on|² − |mid|²)/(|on|² + |mid|² + ε)`, averaged over a block. RateSync, symsync and any future two-sample loop use it. So the sizer is not RateSync's: it is one function in the detection module, beside `dp_det_dwell_gauss` and `dp_det_threshold_gauss`, and each loop makes a one-line call. The hold (§5) is unchanged and stays with this receiver's design.

- **Name and home.** `dp_det_size_onmid()` in the detection module (name for review). No per-object copy: RateSync's `ratesync_core.c` and symsync each call it, or their docs point to it.

- **What differs between users, and is therefore a parameter.** (a) The pulse, through the noise correlation of the on and mid samples, `ρ`, and through the H1 mean's dependence on the pulse's mid-sample geometry. For the rectangle I&D, `ρ = ½` exactly, the windows overlapping by half a symbol. For RRC at roll-off `β`, `ρ` is the pulse's own overlap, a function of `β`. (b) The operating point: `Es/N0` at the decisions. (c) `Pfa`, `Pd`, and the verify budget.

- **Inputs.** `esn0`, `rho`, and the pulse's H1 geometry (or the pulse descriptor from which it is tabulated), `Pfa`, `Pd`, `budget`. **Outputs:** `avgs`, the threshold, `n_up`, `n_down`, ready for `dp_ratesync_configure_lock_raw()` (or symsync's equivalent).

- **What it computes.** The H1 mean `μ₁` and the H0 and H1 `S(0) = γ₀ + 2γ₁` for the per-symbol statistic, as functions of `esn0`, `rho` and the geometry. It sizes with the library, reusing `dp_det_dwell_gauss(μ₁, S₀, Pd, Pfa)`, `dp_det_threshold_gauss(μ₁, Pd, Pfa)` and `dp_det_verify_count(Pfa, budget)` and `dp_det_verify_count(1 − Pd, budget)`; it reimplements none of them.

- **One variance.** `dp_det_dwell_gauss` takes one H0 variance, as §5's sizing does, and that is the form the direct Monte Carlo supports. A two-variance form would be a library change, not made here.

- **Moments: derive what closes, tabulate what does not.** For the rectangle, `ρ = ½` and the H0 moments `γ₀` and `γ₁` should admit closed forms from the overlap algebra; this is to be derived, not assumed. `μ₁` and the H1 `S(0)` depend on the ratio's non-linearity and have no closed form I have derived. My recommendation, for ml-reviewer to decide: tabulate those from a validation run, pinned, and interpolate in `esn0` and `rho`, so the sizer is deterministic and fast. A Monte Carlo inside the sizer at call time is the alternative and is not recommended.

- **The table key.** Not `ρ` alone. The H1 moments depend on the pulse's ISI and on the noise overlap of its own mid sample, so the key is `(pulse, β, sps, M, Es/N0)`. For the rectangle `ρ = ½`; for RRC at `β = 0.35` the measured noise overlap is `ρ = 0.619`, which is not the half-window value.

- **Moments, RRC `β = 0.35`, 10 dB, measured (`scratchpad/rrc_size.py`, 2 × 10⁶ symbols, sps 8, complex baseband, unit-energy RRC, matched filter; `rrc_moments.py`).** H1 mean `μ₁ = 0.5618`, H1 `S(0) = 0.539`; H0 `S(0) = 0.547`; H0 `γ₀ = 1.086`, `γ₁ = −0.254`, `γ₂ = −0.015`. These are measured, not analytic: ISI makes the RRC moments harder than the rectangle's, and the table is their home.

- **Pins, as a result.** (i) The rectangle at 3.37 dB, `ρ = ½`: `126 / 0.2637 / 2 / 3` (§5). (ii) RRC 0.35 at 10 dB, Pd 0.9, Pfa 10⁻³, in the **matched-filter** convention (the sizer's own noise model above): `33 / 0.397`. Block MC at this convention, `B = 33`, `thr 0.3971`: Pfa `1.54 × 10⁻³` (70 of 45 454), 95% interval `[1.20, 1.95] × 10⁻³`, which excludes the nominal `10⁻³`. So the Gaussian sizing under-states Pfa by about 1.5× at this model: a margin or a correction is needed before the sizer is trusted. This is a finding about the sizer, recorded as such.
    **2026-12-05, measured in the tree.** The RRC key is now measured by `detection_rrc grid 400000` (`native/validation/detection_rrc.c`, the library's `dp_wfm_rrc_h` pulse, span 8, sps 8, matched filter, 10 dB), and the `B = 33` finding reproduces: Pfa `1.39 × 10⁻³` (556 of 4 × 10⁵), 95% interval `[1.28, 1.51] × 10⁻³`, which excludes `10⁻³` and is consistent with the scratch run's `[1.20, 1.95]`. The moments are `μ = 0.5619`, `S(0) = Σγₖ = 0.5387` (`γ0 = 1.0866`, `γ1 = −0.2539`, `γ2 = −0.0163`); the sizer returns `33 / 0.3972`, the pin. The upper bound on the Pfa ratio is above `1.2` at every grid point from `B = 2` to `160` (`1.237` at `B = 160`), so this key has no measured floor below 160: the Gaussian sizing under-states Pfa at all of them. The finite-block variance `B·Var(block mean) = S(0) + 2·Σk·γk·(−1)/B` accounts for about 1.18 of the 1.39 at `B = 33`; the rest is not explained by the variance term. Decision open with the architect: refuse for this pulse, or take the finite-block term. Recorded in `src/doppler/detection/tests/validation/detection/results.md` §3.

    **2026-12-06, variance and tail, the architect's two measurements.** From the same H0 stream (`detection_rrc varcheck 4000000`, `data/sizer_rrc_varcheck.txt`; `detection_rrc grid 200000 320 640 1280`, `data/sizer_rrc_tail.txt`). (1) Variance: `S(0) = Σₖ γₖ` sums lags to 12, with `γ0..γ10` printed in the data file. The measured `B·Var(block mean)` sits above the finite-block prediction `Σ_{|k|<B}(1 − |k|/B) γₖ` by `0.002–0.009` over `B = 48…160`, about 1% at `B = 160` (`0.554 ± 0.005` against `0.546`). That is a small but systematic excess, worth about 1.07 in the Pfa ratio at `B = 160`. (2) Tail: the block mean's skewness is `−0.004` at both `B = 33` and `B = 160`, so there is no skew. The Pfa ratio at `B = 320`, `640` and `1280` is `0.95 [0.82, 1.09]`, `0.94 [0.80, 1.07]` and `0.99 [0.85, 1.12]`, so it converges to one above `B ≈ 300`, and the 1.2 bound is crossed only in the `B = 48…160` range. The sizer's refusal and any variance correction are held for the architect's decision.

- **The convention question, checked (2026-12-05).** The 4× gap to symsync's `133 / 0.311` is a convention mismatch, not an oversized default. Symsync's validation (`native/validation/symsync_lock.c`) puts a raised-cosine (not root-raised) BPSK stream at 4 samples per symbol, with noise added **to the samples** at an SNR set on the sample power (`dp_awgn_amplitude_for_snr`). Measured through symsync's own object (`scratchpad/symstat/`): the statistic's looks are **independent** (ρ₁ = −0.001, ρ₂ = −0.001), so its H0 `S(0) = γ₀ = 1.343`, the value its formula uses. The H1 mean is `0.447` under per-rail SNR and `0.561` under total SNR; symsync's formula gives `0.440`, so the per-rail convention is the one it uses, to 1.5%.

- **Symsync reproduces under its own convention.** The sizer with symsync's formula mean `0.440` and `S(0) = 1.343` gives `B = 132.5` (133) and threshold `0.311`, exactly its pin. With the measured mean `0.447` it gives `128.5` (129) and `0.316`. So the constants are consistent with their convention, and the 1.5% mean difference is the fitted formula's imprecision, not a 4× error. **The symsync finding is withdrawn**; no issue is filed.

- **What this means for the sizer.** The sizer's inputs must include the noise model, not only `ρ`: whether the looks are correlated (a matched-filtered pulse, `S(0) = γ₀ + 2γ₁`, which is 0.547 for the RRC) or independent (sample-level noise, `S(0) = γ₀`, which is 1.343). Two conventions with the same `Es/N0` label give B values 2.5 times apart in `S(0)` and 4 times apart in `B`. The table key is therefore `(pulse, β, sps, M, Es/N0, noise model)`, and the convention is part of the key, not a footnote.

- **Sabotage:** drop the `2γ₁` term from `S(0)`; pin (i) must go red, and it moves from 126 to about 162.

**12. The plan: every new mechanism, its public home, its symbol, and the phases it owes (2026-12-05, revised for ml-reviewer).** Rule (owner): reusable code is public, not `static` inside the receiver; the receiver only calls these with its operating point. Phase 1 (Why) is this page. Phases follow `docs/dev/contributing/adding-algorithms.md`: 2 declare, 3 implement, 4 pin with a sabotage, 5 bind (Python through jm), 6 instrument (state, mutators, probes), 7 explore, 8 certify, 9 document with a runnable example, 10 land (changelog, issues). N/A is stated with its reason. Symbols are **proposed**, fixed at the header.

| #   | Mechanism                                                                                                                                                                                                                                                                                   | Public home                                                                                                                 | Proposed symbol                                                                                           | Pin and sabotage                                                                                                                                                                                                                                                                                                                                                                                                                               | Phases owed                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1   | Two-sample on/mid lock sizer: `ρ`, pulse geometry, `Es/N0`, `Pfa`, `Pd`, budget, and the noise model, in; `avgs`, threshold, `n_up`, `n_down` out                                                                                                                                           | detection module, beside `dp_det_dwell_gauss`                                                                               | `dp_det_size_onmid()`                                                                                     | 126 / 0.2637 / 2 / 3 at 3.37 dB; symsync's convention gives 133 / 0.311; sabotage drops `2γ₁` (126 becomes about 162)                                                                                                                                                                                                                                                                                                                          | 2 declare, 3, 4, 5, 9, 10. **6 N/A:** a pure function, no state.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| 2   | Validity of row 1, measured on the I&D model and the symsync key: no floor on B = 1..160                                                                                                                                                                                                    | the validity table, a pinned grid per key                                                                                   | none (no refusal; the sizer has no floor to enforce)                                                      | the table rows; each command printed there                                                                                                                                                                                                                                                                                                                                                                                                     | 7 explore (the B grid), 8 certify (the table). **6 N/A.**                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| 3   | Decision-transition tail and threshold for the hold: `P(N_c ≥ k)` for the count of transitions in a block, for a constant run (paired flips) and for data; the smallest `k` meeting the false-update target                                                                                 | detection module                                                                                                            | `dp_det_transition_tail()`, `dp_det_transition_threshold()` (returns `k`, or `-1` with the miss reported) | exact DP against MC at `B = 126`, `P_e = 1.9×10⁻²`: `k = 19`, tail `8.46×10⁻⁵`. Sabotage treats flips as independent: at the same point `P(N_c ≥ 19) = 2.2×10⁻⁷`, far below `8.46×10⁻⁵`, so the pin goes red on that assertion. **The tail models whichever decision is fed:** coherent carrier-corrected decisions (the Markov law above), or differential decisions, which have their own law (about `2P_e` at the floor) and their own pin. | 4, 7, 8, 9, 10. **6 N/A:** pure function.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| 4   | Hold option in the shared lock detector: freeze the lock decision on a block with fewer than `k` decision transitions. **Shared, not per object:** RateSync's block loop and symsync's (`symsync_core.h:349`) both call `dp_lockdet_step`, so the hold goes in the lock detector both call. | the lock detector (`dp_lockdet_*`), with RateSync and symsync as callers                                                    | the hold's configure call and its per-block step (neither written yet)                                    | a block with fewer than `k` transitions leaves the lock unchanged; sabotage ignores the hold and the test goes red. **Decision source:** the owner supplies the per-block transition count from its own carrier-corrected decisions, so RateSync stays carrier-agnostic. RateSync counting differential transitions itself (option b) is deferred until a standalone caller needs it, and then gets row 3's second model and its own pin.      | 2 declare (no new object), 3, 4, 5, 6, 7, 8, 9, 10. **6 REAL:** `B` and `k` are mutator values, so they go in the state blob (#2022, `docs/design/state-serialization.md`, "What goes in the blob"); the running count of a block that straddles a `get_state` goes in the blob too; the gate `test_mutator_state.py` covers them. A telemetry probe counts held blocks. Default: **off**, so no default moves. **N1 (reviewer):** `dp_lockdet` has its own state triplet (`lockdet_core.h`), and dll, symsync, RateSync and the async receiver embed it, so adding `B`, `k` and the running count changes `state_bytes` for every owner. Bump `DP_LOCKDET_STATE_VERSION`; the format is unreleased, so the layout may change. Run every owner's round-trip test and the Python state matrix in the PR, not only RateSync's. The default-off state must still round-trip. |
| 5   | D8's block lock decisions for the sync and the demodulator carrier: options on the owning objects, sized by row 1                                                                                                                                                                           | existing setters: `dp_symsync_configure_lock` (sync) and the carrier-NDA block lock (carrier)                               | the existing setters, plus row 4's hold option                                                            | the symsync default stays pinned at 133 / 0.311 under its convention; the carrier pin comes from its own sizer call. **No default moves** unless the sizer replaces one; if one does, it is a behaviour change with pins and a changelog entry.                                                                                                                                                                                                | 4, 8 (the pins), 10 only if a default moves. **2 N/A:** existing objects. **6 N/A:** the setter's state is already in the blob.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| 6   | TED selection: a public `ted` argument. **MpskReceiver's default stays Gardner** (a general object serving 8PSK and other callers; no behaviour change). **The async receiver passes DTTL explicitly at its build site.**                                                                   | MpskReceiver's create already takes `int ted` (`mpsk_receiver_core.c:56`); the async receiver's create or configure gets it | the existing `DP_RATESYNC_TED_DTTL` / `DP_RATESYNC_TED_GARDNER` enum                                      | each TED selected at construction; the two-sample test pins DTTL's form at `symsync_core.h:239`. **Least-input (N2, architect's call):** the M = 8 case never reaches a default on the async receiver, since row 7 refuses M = 8 under every TED. MpskReceiver keeps Gardner as its default, so an 8PSK caller who passes nothing gets the same behaviour as today. Resolving its default by M is not part of this plan.                       | 4, 5 (the argument is bound), 6 (**REAL:** `ted` is a reject key, §3, so a mismatch is rejected: a test in both the C harness and the Python state matrix), 8, 10 if the async signature changes.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| 7   | **m = 8 refusal at the async receiver's create, whatever TED is selected (Gardner included).** Owner scope: the async receiver is BPSK, maybe QPSK, so `m = 8` is outside it. RateSync's own DTTL refusal for `m > 4` is a separate matter and stays as it is.                              | the async receiver's create                                                                                                 | refusal returns `DP_ERR_INVALID` with the owner-scope reason through `create_error`                       | a red test: create with `m = 8` is refused under each TED; sabotage removes the check and the test goes red. A caller asking for 8PSK gets the refusal and the reason, not a fallback.                                                                                                                                                                                                                                                         | 4, 5 (the error message through `create_error`), 8, 10 (changelog: a public behaviour change).                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| 8   | sps contract, 8 → 4 (§10): `ccsds_415.c` point `.sps`, and the header default                                                                                                                                                                                                               | `native/src/ccsds_415/ccsds_415.c` and its header                                                                           | `.sps = 4`                                                                                                | the 415 point's round-trip test at sps 4                                                                                                                                                                                                                                                                                                                                                                                                       | 3, 4, 8, 9, 10. **Invalidates the records listed below.**                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 |

**Records that sps 8 invalidates (row 8), and their phase.** A record measured at sps 8 is relabelled "sps 8" or re-run at sps 4 in phase 8 (certification) or phase 9 (documentation):

- The 415-point receiver runs (the 415.1 certification in-tree, and the receiver's 415 point). **Re-run at sps 4**, phase 8.
- D8's sizing and its counts at sps 8: the replica budget and the block sizes measured at sps 8 (the sizer's RRC moments, `μ₁` and `S(0)`, were measured at sps 8 in §11, so they are **re-measured at sps 4**, phase 8). The sizer's table key already carries `sps`, so the entry is new, not a patch.
- The in-situ baselines of the async receiver, measured at sps 8 (`dev/insitu`). **Re-baselined**, phase 8.
- The RateSync and carrier-NDA certification results (`src/doppler/track/tests/validation/ratesync/results.md`, `.../carrier_nda/results.md`): both carry "default 8" text. **Re-run**, phase 8.
- My own sps 8 settle and sweep figures (`scratchpad/settle`, and §10): kept, labelled "sps 8, noiseless", and the sps 4 sweep stands as the decision's evidence.
- The "default 8" text. Many hits are RRC **span**, not sps, and do not move. Each hit must be checked. Those that are sps: `native/src/ccsds_415/ccsds_415.c`, its header, `docs/design/async-dsss-receiver.md` §3.4, and any sps default in `async_dsss_receiver_core.h`. **Phase 9** updates the text and the examples.

Two things stay the same: the receiver's own operating point (Es/N0, pulse, roll-off, sps, `Pfa`, `Pd`, budget), and the calls into rows 1 to 7. Nothing `static` inside `async_dsss_receiver_core.c` that a second object could use. Cleared by ml-reviewer, then ml-architect, is what the next step needs; no code until then.

### The error-rate window, as built at 77547aa86 and read against run 415 (page text at 7b86529c9)

The design page's "The error-rate window" as it stood at `7b86529c9`, moved unchanged when the page was rewritten to the window as built: the owner's points, the `--check` and control runs at `77547aa86`, why the window replaced `dp_ber_settle()`'s budget, and the four D3 checks read against it. Two statements in it no longer describe the tree: the 3.069 Mcps unit tests it calls "not moved to the window" are on it, and the carrier flag is `carrier_nda`'s block lock.

#### The error-rate window

Built at `77547aa86`, step 1 of the build order.

**The owner's points.**

- (a) "This tells me our ber meter is still flawed".
- (b) "These signals are typically allocated 20 seconds to lock".
- The analytic settle budget "is only budget-able when the offset is well inside the loop bandwidth ... otherwise it's non-deterministic and follows a different path each draw in phase space".

**The window opens at the observed lock and fails at 20 s.**

- **The start** is the latest of the five flags' sustained times: symbol, code, carrier, demodulator carrier and sync.
    - Each flag is held to `dp_ber_lock_symbol()`'s rule: 200 up in a row, then 90% of the rest.
    - The latest of the five is `dp_ber_lock_all()` (`native/tests/dp_ber_test.h`).
    - Every harness reads the five flags through one reader, `dp_s415_lock_flags()` (`dp_s415_test.h`).
    - All five, because "works" already needs all five sustained (C17). When the carrier loop changes, its flag becomes the `I² − Q²` block decision (above).
- **A link whose latest flag has not sustained by `DP_CCSDS_415_LOCK_S` (20 s from arrival) has not locked.** It is counted as "not locked in 20 s" and never scored. The 20 s is 415.1-B-1 §7.4.1's allocation.
- **The meter aligns once, at that start.** A failure there is its own verdict, `unaligned_lock` / "unaligned at lock", never a silent 0.
- **The analytic budget is a check, used only on hand-overs inside the loop's worst-start edge**, where the loop's path is predictable.
    - The edge is today's detector on the mean loop, at the draw's Es/N0 and the loop's own bn: `hb_edge_hz()` in `native/validation/carrier_edge.h`. That is `validate_costas_pullin --design`'s derivation, moved there unchanged; `--design` prints identical output.
    - A window that opens before the hand-over plus the budget is a flag that declared before its loops settled. It is printed as `early_lock` / EARLY LOCK, and the window stays the observed one.
    - Outside the edge the budget is not computed.

**At each call site:**

| harness                                                                  | flags in                | scored                                                                                                                                   | its verdicts                                                                                                                                |
| ------------------------------------------------------------------------ | ----------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| pull-in, every draw (`async_dsss_receiver_pullin.c`)                     | blocks of 4,096 samples | from the start to the draw's end; the 90% test is read over the whole draw                                                               | columns `t_lock_s`, `lock20`, `unaligned_lock`, `edge_hz`, `budget_s`, `early_lock`; "works" (`pi_works()`) requires `lock20` and `aligned` |
| error rate, a burst (`async_dsss_receiver_ber.c`)                        | symbols                 | `DP_S415_SCORE_S`, 5 s. The burst runs until all five have been up 200 in a row, then 5 s more, stopping at 20 s with none: at most 25 s | columns `lock_at`, `lock20`, `unaligned_lock`, `early_lock`; a burst that did not lock or align is unsettled                                |
| error rate, the pool rows (same file, `spec_draw()`)                     | symbols, per receiver   | 5 s per held receiver. The draw runs until three receivers have scored, or 20 s with none still filling: at most 25 s                    | `unlocked` (not locked in 20 s), `unaligned`; `--check` asserts every emitter held, locked and aligned                                      |
| 3.069 Mcps unit tests (`_best_ber()`, `test_async_dsss_receiver_core.c`) | none                    | unchanged: the stream's back half, at the best of ±250 lags and both polarities                                                          | unchanged                                                                                                                                   |

**The 3.069 Mcps unit tests are not moved to the window.**

- Their streams are 0.56 s and 1 s, against a window that needs up to 25 s.
- The point they test is not the receiver's specification point.
- Two of them are D3's reds (i) and (ii), read below as too short to read the receiver.
- Moving them means 25 s streams in the unit suite, or retiring them with their point. That decision is #3080's, items 1 and 2, where this carve-out is recorded.

**The pins**, each red under its sabotage:

- `test_dp_ber`'s `test_settle`:
    - the latest of three differing flags decides (the earliest instead fails 3 checks);
    - the limit is inclusive (no limit fails 1; an exclusive one fails 1);
    - a flag that never sustains is not locked (ignoring it fails 2).
- The pull-in `--check`'s `check_cell()`: a working draw with `lock20` cleared, or with `aligned` cleared, must not work. Dropping either term from `pi_works()` fails its own line.

**At `77547aa86`, the `--check` runs** (dev box; one draw or one point each):

- **Burst, 2.8 GHz 7 dB:** 7 bursts, 0 unsettled, 0 slipped, loss 0.88 dB (0.71 to 1.05).
    - Seed 4, D3's slipped burst, opens at symbol 3,593 and scores 14,598 symbols with 27 errors, unslipped.
    - Three bursts handed over inside the edge (+2.1, −13.6 and +8.9 Hz) open at symbols 265 to 531, before the 3,000-symbol budget: EARLY LOCK. The budget is `2 (5/bn_t + 5/bn_c)` at the demodulator's bandwidths. That it is 6 to 11 times longer than the observed lock at 7 dB inside the edge is a finding for the detector row, not a meter defect.
- **Pool, the same cell:** 3 of 3 held, locked and aligned; loss 0.82 dB (0.62 to 1.02) over 43,146 symbols.
- **Pull-in, 2.8 GHz 10 dB:** works 1 of 1. Lock at 0.35 s, not locked 0, unaligned 0, early 0; 2 errors in 57,549.
- **The ramp row (D3's red (iv)) is still red,** as before.

**The controls, rerun at `77547aa86`** on a clean tree (swiftgo, one job; `async-dsss-receiver-measurements/meter-77547aa86/`, `verdicts.txt` and `controls.csv`): run 415's 13, all PASS.

- The 8 no-emitter draws: no flag sustains.
- The 3 carrier-null draws: they do not work; the symbol flag never sustains.
- The 2 opened-loop draws: they do not work; the carrier flag never sustains.
    - They score 0 of 0 now, against 9 / 176,133 and 8 / 176,129 in run 415. With the carrier flag down, the window never opens.
    - The old window scored them from the budget anyway.

**Why the old window was replaced.** Run 415's committed rows, read at `68047547b`, when the window started at `dp_ber_settle()`'s budget:

- **The meter aligned once,** at the budget plus the lag span. If the alignment failed, the draw was scored on nothing for its whole 60 s (`scored` 0).
- **33 guideline-arm draws never aligned:** 19 at 2.2/4, 11 at 2.8/4, 2 at 2.2/10 and 1 at 2.8/10. All 33 handed over outside 18.84 Hz, and pulled in after the alignment point (`t_track_s` + 1 s) or never.
- **The budget's premise holds inside the edge and nowhere else**, as the owner said. Hand-overs inside 18.84 Hz pulled in within 0.03 to 0.09 s. Those outside took up to 13.7 s.

**What the 20 s rule does to run 415's rows.**

- **One guideline-arm draw sustains all five past 20 s:** 2.8/4 seed 36, at 20.37 s, handed over at −218.6 Hz. It fails.
- **The 3 + 1 draws that never pulled in** (2.2/4 seeds 3, 8 and 33; 2.8/4 seed 34) handed over at +297, +403, +322 and −351 Hz.
    - All four came from dwells that were all data (the dwell section's table).
    - That is 8 to 11 times the loop bandwidth, where the mean loop spins through the 20 s cap (the half-bandwidth row's control).
    - They ran 60 s and never pulled in, so the draw's length is not the cause; the hand-over is.

**The four checks D3 turned red, against this.**

| check                                                                                                           | its window                                                                                          | verdict                                                                                                                                                                                                                                                                                                                                                                                                                                                                      | the line that shows it                                                                       |
| --------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| (i) `_test_awgn_esn0_floor` `ber_at[1] < 0.05`, 3.069 Mcps, 5 dB (`:764`)                                       | 1,500 symbols, 0.56 s (`:770`), scored on the back half by `_best_ber` with no lock                 | **too short to read, by construction.** The window starts 0.28 s after the first symbol, against a 20 s allocation, at a rule bn whose pull-in from outside the edge takes seconds (run 415). It says nothing either way about the receiver at that point                                                                                                                                                                                                                    | its reading, 0.44, is chance                                                                 |
| (ii) `_test_handover_under_clock_offset`, "locks and decodes on every seed" (`:586`)                            | 2,700 symbols, 1 s (`:605`), the symbol flag at the end and `_best_ber` on the back half            | **too short to read.** That point's hand-overs run 2 to 6 times the 60 Hz bound (#982), far outside the edge, so their pull-in is the non-deterministic path. 1 s holds none of it                                                                                                                                                                                                                                                                                           | `decoded == 8` fails                                                                         |
| (iii) `validate_async_dsss_receiver_ber --check`, "no burst slips" (2.8 GHz, 7 dB)                              | a 6 s burst, from the later of the 1 s budget and the symbol flag; the pre-despread loop in neither | **decided by the window: green at `77547aa86`.** Seed 4, which slipped under the old window, opens at symbol 3,593 (1.2 s) and scores 14,598 symbols with 27 errors, unslipped; all 7 bursts settle. Under the old window it was handed over at −69.6 Hz, about 4 times the 7 dB edge (17.9 Hz), and slipped with 13,948 errors                                                                                                                                              | D3's table of `d9041d731`'s eight `--check` bursts                                           |
| (iv) `validate_async_dsss_receiver_pullin --check`, "the live carrier holds a 400 Hz/s ramp at 10 dB" (`:2698`) | a 3 s draw (`PI_RAMP_CHECK_S`, `:232`); asserts the end state                                       | **not a window of this kind.** It asserts tracking at a rate the owner ruled outside the loops' sizing (11 Hz/s governs). D3's wording "an order-2 loop lags that ramp past the check's limit" is not borne out by the loop's own ramp error, `2π R T²/(ω_n T)²` (`:1642`): 0.79° at 11 Hz/s is 29° at 400 Hz/s, inside the fold. So the failure is the pull-in under the ramp, not a steady lag. No line from the failing run is committed. D3's wording is to be corrected | printed by `--check`, not gated (the receiver is configured for R_env); no committed reading |

So (i) and (ii) cannot read the receiver at all with a window that short, (iii) is green under the window at `77547aa86`, and (iv) is a check outside the use case. None of the four is shown on this page to be a receiver that fails inside a 20 s allocation.

### The hand-over dwell, derived on paper against run 415 (page text at 7b86529c9)

The design page's "The hand-over: `CarrierAcquisition`'s dwell" as it stood at `7b86529c9`, moved unchanged when the page was rewritten to the dwell as built. Its run-415 reading predates the fine hand-over, which is the hand-over at that commit, and its edges (14.4 Hz, 10.3 to 10.9 Hz) are at the superseded rule bn.

#### The hand-over: `CarrierAcquisition`'s dwell

On paper; nothing in this section is built or run.

**The owner's direction.**

- "Why raise the noise by squaring? The quasi-maximum likelihood is the frequency domain matched filter, i.e. correlate the spectra - you just need to do it for longer which you now can given the reduced doppler rate."
- "The data region is unavoidable": the estimator is sized on data symbols and may not assume or wait for the frame's code-only symbols.
- The hand-over requirement is the pre-despread loop's worst-start no-slip edge, not 18.84 Hz: 14.4 Hz for `carrier_nda` at unit amplitude, and 10.3 to 10.9 Hz with the averaged denominator, at today's rule bn (the section above).

**The estimator as it is.** `CarrierAcquisition` (`carrier_acq_core.h`) is that frequency-domain matched filter:

- a Welch-averaged power spectrum of the refine chain's despread stream, correlated against the `sinc²` spectrum of random rectangular BPSK;
- the argmax, refined by a three-point parabola on the correlation map.

The 415.1 receiver builds it (`adr_new_carrier_acq()`, `async_dsss_receiver_core.c:621`; `dp_s415_rx()`'s arguments) with:

- a stream at 12 kSa/s (4 samples a symbol);
- blocks of 64 samples: 16 symbols, 5.33 ms, 187.5 Hz resolution;
- zero-padding × 8: 512 bins of 23.4 Hz;
- a Hann window;
- `refine_sequential` false: it tests **once**, at a fixed `dwell_target` sized by `det_n_noncoh` to **detect** at C/N0 − 14 dB, floored at 7 blocks (`DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS`). It does not stop on a first crossing.

In run 415 that dwell is 16 blocks, 85.3 ms, in every row (`ho_age_s`). All 240 guideline-arm rows hand over from a detection (`ho_src` 2), none from the search's seed. The dwell is sized to detect, not to an accuracy.

**What the averaged spectrum is, by where the dwell falls in the frame.** The 415.1 frame is 1,000 symbols: 275 code-only, then 725 data (`dp_air_symbol_bit()`, `dp_air_test.h:355`).

| the dwell is  | its despread spectrum                                                         | what the `sinc²` template does with it                                                                            |
| ------------- | ----------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| all data      | the `sinc²` of random BPSK, 6 kHz between first nulls, centred on the carrier | the matched case: the correlation peaks at the centre                                                             |
| all code-only | a line at the carrier                                                         | the correlation is the template itself, centred on the line, so it peaks at the line, with a far sharper estimate |
| straddling    | the two, weighted by their shares                                             | the line dominates in proportion to its share; both are centred on the carrier, so the peak is too                |

**Its error, derived.**

- **The law.** For a shift of a known spectral shape `S(f)` in white noise, the bound is `var ≥ 1/J`, with `J = T ∫ (S'(f)/(S(f) + N0))² df` (Whittle).
- **The sd falls as `1/√T`.** A fixed-width hump gains information only in proportion to the dwell `T`.
- **At the point,** with `S` the `sinc²` at Es/N0 over ±2 symbol rates (the stream's ±6 kHz): 91.8 Hz at the floor and 45.9 Hz at 10 dB, for the 85.3 ms dwell.
- **The estimator's own losses** are small against that. The block resolution, 187.5 Hz, is 32 times finer than the hump. The correlation peak spans about 128 bins, so the parabola's bias over its top three bins is far under a hertz.
- **The bound is for the all-data case.** A code-only line obeys a tone's bound, which falls as `T^(−3/2)`: 0.2 Hz at 85 ms at the floor.

**Against run 415** (guideline arm; the share of the 85.3 ms dwell that was code-only, read from `frame_off`, `t_track_s` and `ho_age_s` in the committed rows):

| cell   | all data: n, median abs error, worst | straddling: n, median, worst | all code-only: n, median |
| ------ | ------------------------------------ | ---------------------------- | ------------------------ |
| 2.2/4  | 8, 70.2 Hz, 402.9 Hz                 | 49, 54.6 Hz, 147.3 Hz        | 3, 28.2 Hz               |
| 2.8/4  | 4, 162.4 Hz, 351.1 Hz                | 55, 19.4 Hz, 178.2 Hz        | 1, 7.2 Hz                |
| 2.2/10 | 29, 43.4 Hz, 115.9 Hz                | 30, 17.7 Hz, 71.4 Hz         | 1, 9.4 Hz                |
| 2.8/10 | 26, 32.5 Hz, 173.9 Hz                | 31, 11.8 Hz, 47.3 Hz         | 3, 2.4 Hz                |

```text
python3 - <<'EOF'   # prints the table above from the committed rows
import csv, statistics as st
R = [r for r in csv.DictReader(open(
    "docs/design/async-dsss-receiver-measurements/run415/pullin_rows.csv"))
     if r["arm"] == "G"]
def frac(r):
    t1 = float(r["t_track_s"]); t0 = t1 - float(r["ho_age_s"])
    fo = int(r["frame_off"]); n0, n1 = int(t0 * 3000), int(t1 * 3000)
    return sum((fo + n) % 1000 < 275 for n in range(n0, n1)) / (n1 - n0)
for c in [("2.2", "4.0"), ("2.8", "4.0"), ("2.2", "10.0"), ("2.8", "10.0")]:
    g = {"none": [], "part": [], "all": []}
    for r in R:
        if (r["fc_ghz"], r["esn0_db"]) == c:
            f = frac(r)
            g["none" if f == 0 else "all" if f == 1 else "part"].append(
                abs(float(r["ho_err_hz"])))
    print(c, {k: (len(v), round(st.median(v), 1), max(v)) for k, v in g.items() if v})
EOF
```

- **The tails to 403 Hz are all-data dwells at the floor.** Their median, 70 and 162 Hz, sits where a 92 Hz sd puts it (the median of `abs(N(0, 92))` is 62 Hz), with the tail a long-dwell bound does not reach. Every row's source is a detection, so they are not seed fallbacks. A sidelobe or wrong-lobe peak is not ruled out on three draws.
- **The medians of 19 to 55 Hz at the floor come from dwells that straddle the code-only window:** 49 of 60 and 55 of 60 there, against 30 and 31 at 10 dB. The rows are consistent with the search detecting preferentially on the code-only stretch, where its coherent sums are not split by data, so that the refine that follows overlaps it. That is an inference from the rows, not derived.
- **At 10 dB the all-data medians (43 and 33 Hz) sit at the bound's 46 Hz sd**, so the estimator is near efficient there.

**hand-over error against `frame_off`:** the dependence is through where the dwell falls, as above. The split is printed by the command.

**The requirement: the hand-over inside the loop's worst-start edge with probability 0.99, all-data, at the floor** (the owner, 2026-11-22: "0.99 is fine"). It comes from 415.1-B-1 §7.4.1's acquisition: 0.9 within the 20 s lock allocation (`PI_ACQ_P`, `PI_ACQ_S`). The hand-over is one link of that chain, and it is held one decade under the allowed miss so the search's own Pd (0.9 a dwell, the receiver's `pd`) stays the binding term. It is `DP_ASYNC_DSSS_RX_FINE_P_HO`.

**The dwell that meets it, all-data, at the bound** (`T = 85.3 ms · (σ₀ z / edge)²`, with σ₀ the bound above and z the two-sided quantile; no Doppler rate):

| edge                      | P    | floor, 2.2 / 2.8 GHz | 10 dB, 2.2 / 2.8 GHz |
| ------------------------- | ---- | -------------------- | -------------------- |
| unit (14.4 Hz)            | 0.99 | 23.0 / 22.9 s        | 5.8 / 5.7 s          |
| unit (14.4 Hz)            | 0.9  | 9.4 / 9.3 s          | 2.3 / 2.3 s          |
| averaged (10.9 / 10.3 Hz) | 0.99 | 39.9 / 44.8 s        | 10.0 / 11.2 s        |
| averaged (10.9 / 10.3 Hz) | 0.9  | 16.3 / 18.3 s        | 4.1 / 4.6 s          |

The dwell grows as the edge's inverse square, so the averaged form's narrower edge costs 1.7 to 2.0 times the unit form's dwell. That is part of the choice between them.

**What bounds the dwell from above.**

- **The 20 s allocation.** At the floor, 0.99 does not fit for either form, even at the bound and with no Doppler rate.
- **The Doppler rate, 11 Hz/s.** The estimate is the dwell's mean, so at the hand-over it is `R T / 2` stale: 5.5 Hz at 1 s, 27.5 Hz at 5 s, 110 Hz at 20 s. Over the dwell the hump also smears by `R T`.
    - At any dwell long enough to meet the edge, the staleness alone is past it.
    - The rate must be handled: estimated within the dwell, or supplied.
- **Within the dwell, by regression on sub-dwell estimates.** For a straight line through evenly spaced estimates, the end-point's sd is twice the mean's. That is four times the dwell for the same edge: 92 s at the floor (unit, 0.99), 23 s at 10 dB. It does not fit at the floor, and fits at 10 dB only for P = 0.9 (9.2 s, unit).
- **Supplied by the refine Dll's rate aid?** No. The code rate is the carrier rate over `fc / chip_rate` (1,449), so its noise is multiplied by 1,449 on the way back to carrier hertz.
- **The search's seed** has no rate.

**So, plainly: the dwell that meets the edge does not fit at the floor.** The all-data frequency-domain matched filter's sd falls as `1/√T`. With the 11 Hz/s rate handled in the dwell, no dwell inside 20 s puts the hand-over inside either form's edge at 0.99, or at 0.9, at the floor. At 10 dB, 0.9 fits for the unit form.

**What does fit, and the pull-in that then follows**, from run 415's committed rows (today's `Costas` detector, so the pull-in times are not yet `carrier_nda`'s). With today's 85.3 ms dwell:

| cell   | inside the unit edge | inside the averaged edge | the draws outside the unit edge: pull-in after the hand-over, median / p90 / worst; never |
| ------ | -------------------- | ------------------------ | ----------------------------------------------------------------------------------------- |
| 2.2/4  | 11 / 60              | 8 / 60                   | 0.82 / 2.01 / 6.64 s; 3 never                                                             |
| 2.8/4  | 23 / 60              | 13 / 60                  | 0.74 / 2.78 / 13.66 s; 1 never                                                            |
| 2.2/10 | 24 / 60              | 17 / 60                  | 0.22 / 0.75 / 1.66 s                                                                      |
| 2.8/10 | 26 / 60              | 20 / 60                  | 0.08 / 0.33 / 3.73 s                                                                      |

- **A dwell of a few hundred milliseconds** would cut the noise term by `√(T / 85 ms)`, with a staleness under 2 Hz: 300 ms gives 49 Hz sd at the floor and 24 Hz at 10 dB. That still puts most floor hand-overs outside the edge, so the loop pulls in on the path the owner calls non-deterministic.
- **The code-only line.** Any dwell of a frame or more (0.333 s) holds a whole code-only window, so its spectrum holds the line. With that line in it, the tone's `T^(−3/2)` law would put the hand-over inside the edge. The owner ruled that the estimator may not rely on it. It is stated here as what the frame structure gives, not as the design.

**The fine estimate below is the hand-over, and `CarrierAcquisition`'s estimate is its fallback.** The numbers above stand as `CarrierAcquisition`'s own.

### 4.11 The receiver as it is: step 1 and step 2, as planned (page text at 7b86529c9)

The design page's §4.11 from its heading through "Step 2, proposed: the telemetry run", moved unchanged when the page was rewritten to the receiver as built. It is the owner's build plan of 2026-11-21: the baseline (A), the telemetry (B), the harness's defects C1 to C18 and their fixes (C), the conformance table (D) and step 2's run. Code, tests and validators cite it as "async-dsss-receiver.md §4.11" with an item (B, C1, C12, C17, C18): those cites name this record entry. The page's §4.11 is now the hand-over, and §4.12 the error-rate window.

### 4.11 The receiver as it is: what is run, what it shows, and what the harness can tell (step 1, proposed)

The owner's rulings of 2026-11-21 come before any change of behavior: the testing is made right first, and the receiver is seen as it is, with all of its telemetry. One kind of change is not held: a change that brings a setting into line with a guideline the owner has already set, such as §1.3's 20 dB of loop SNR. This section is step 1, on paper only. It states which commit is the receiver (A), what it can show and what it hides (B), what the harness can and cannot tell (C), and where each setting stands against its guideline (D). Nothing in it has been run.

#### A. The baseline

**The baseline is `integ/async-rx` at the commit after the squared refine's revert, D3 and the instrumentation of B**, on the one branch this work commits to (owner, 2026-11-21); the run names it. It is the design branch merged with `main` twice, last at `91d77d55d`. It holds the 415.1 harness and the receiver this page describes, its tree is clean, and the validators' seeds are their own (`1 … draws`, per cell). A figure is cited by its command and a commit on this branch.

**Where its receiver differs from the last release (`93083ee01`)**, in the library source:

- D1, owner's ruling 5 (§12.30): the carrier error is formed over the code-period window, its one mode (`72f577f90`).
- `refine` is an argument (`b3d3bdf1c`), and its default is the release's behavior.
- The refine's estimator is the release's. The squared-stream estimator (`79fa50cfe`) is reverted on this branch: a behavior change with no failing requirement behind it (owner, 2026-11-21).
- The pool's 60 dB-Hz ghost case is `_test_shipped_pool_frees_a_dropped_ghost`: it asserts that the loss release frees seed 2 inside the 20 s allocation, under every build. The held case is the record's rate, 5 of 20 at k = 2, 2.8 GHz (`final-9ce208250`); its count check is [#3263](https://github.com/doppler-dsp/doppler/issues/3263)'s. *Replaced since (2026-12-25): that test is gone, and `_test_shipped_pool_holds_a_ghost_while_its_emitter_stays` asserts the opposite, that the ghost is held while its emitter is on the air. The pool's validation report, section 2.1, reads 20 of 20 held at k = 2, 2.8 GHz.*
- The Dll's run correlation (`b6ed0118a`, `7e80adb45`), a performance change; the Dll's own tests hold its outputs.
- The pool joins its workers once every 16 code periods (`3b41f5dd1`).
- Probes and readbacks: the Dll's look terms, the receiver's state probes, and the lock-rule getters (`7772ced26`, `edfcb0c86`, `8a1e04e34`). No decision is touched.

The comparison arm is this commit at the release's carrier bn (D's rows), so the owner sees what each conformance change does.

#### B. What the receiver shows: loops, detectors and their settings

Read from the code at `eef09663f` (A's baseline). A probe is a `dp_tlm` probe under the receiver's prefixes (`adr_tlm_attach()`): `rx.code` (the Dll), `rx.car` (the pre-despread Costas, and `car_held` under the same ids), `rx.demod` (MpskReceiver), and `rx.demod.sync` (its RateSync). All of them are decimated by the receiver's `d`. A setting that is "a field" can be read from a built receiver's public state struct and has no getter.

**The loops.** "kp·e" is the proportional term and "integ" the integrator.

| loop                         | update and flush                                                                                                                                | error                                        | kp·e                                            | integ                                                                                 | filter output / NCO control                                                                                                                                               | bn: value, where set, readback                                                                  |
| ---------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------- | ----------------------------------------------- | ------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| Dll (code)                   | steers once per symbol window (the aid, `dll.c:257`); its probes flush once per code epoch (`dll.c:1088`, `:1328`), so they hold the last steer | `rx.code.e`, `0.5(\|E\|²−\|L\|²)/\|P\|²`, ±1 | **no probe**                                    | **no probe**; the field `dll->lf.integ`                                               | `rx.code.rate` (the loop's code rate, periods per nominal period, without the aid); `rx.code.nco` (with the aid); the aid itself: **no probe**, the field `dll->rate_aid` | 0.002, `DP_ASYNC_DSSS_RX_DLL_BN`; `dp_dll_get_bn()`                                             |
| pre-despread Costas          | once per code period (`adr.c:922-955`); none in the hold                                                                                        | `rx.car.e`, `Im/\|P\|`                       | **no probe** (it is `rx.car.nco − rx.car.freq`) | `rx.car.freq`, cycles/sample at `chip_rate·spc`                                       | `rx.car.nco`, cycles/sample. `.car.freq_rate` and `.car.order`, the release's, kept at the merge                                                                          | 0.04, `DP_ASYNC_DSSS_RX_BN_CARRIER`; `dp_costas_get_bn()`                                       |
| demod carrier (MpskReceiver) | once per symbol (`dp_mpsk_rx_steer`)                                                                                                            | `rx.demod.car.e`, radians                    | **no probe** (`nco − freq`)                     | `rx.demod.car.freq`                                                                   | `rx.demod.car.nco`, `(integ + kp·e)·freq_scale`, cycles per LO sample (inferred from `mr.c:47`)                                                                           | 0.01 a symbol, `DP_ASYNC_DSSS_RX_DEMOD_BN_CARRIER`; **no getter**, the field `rx->l.bn_carrier` |
| RateSync timing              | once per symbol (`rs.c:180-191`)                                                                                                                | `rx.demod.sync.e`, TED × `ted_scale`         | **no probe**                                    | **no probe**; recoverable from `rx.demod.sync.rate = sps/(1+integ)` outside its clamp | `rx.demod.sync.ctrl` (filter output × `term_rate`); `rx.demod.sync.mu` (the resampler's accumulator)                                                                      | 0.005, `DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING`; **no getter**, the field `l.timing.lf`               |

**The lock detectors.** Thresholds are given as up / down, and verify counts as `n_up` / `n_down`. "Rule getter" means `dp_async_dsss_receiver_get_<x>_lock_rule()`, which the baseline has. The pull-in capture's `<stem>.rules.csv` prints the five rules from those getters, as `up_thresh, down_thresh, n_up, n_down`.

| detector          | statistic (probe)                                                                                                                                        | thresholds                                        | verify counts                                          | other settings                                                                                                                       | sized from                                                                                             | readback                                                                                                                                                                |
| ----------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------- | ------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| code (Dll)        | `rx.code.lock`, `R = sqrt(2Σ\|P\|²/noise_ema)` over n looks. It holds between decisions. and the look's terms, `.code.prompt_amp` and `.code.offset_pwr` | η = `det_threshold_noncoherent(1e-3, n)` for both | 2 / 3, `det_verify_count(1e-3, 1e-6)` / `(0.01, 1e-6)` | n = `det_n_noncoh(amp(cn0_dbhz), look, 0.99, 1e-3)`; the look is the aid's window `⌊P⌋−1` partials; noise EMA α from `det_ema_alpha` | Pfa 1e-3, Pd 0.99 at the design `cn0_dbhz`; budget 1e-6 (`adr.c:310-335`)                              | rule getter; n and α as the fields `dll->n_looks`, `dll->lock_alpha`; the noise from `dp_dll_get_noise_est()`. Pfa, Pd and the budget are literals with **no readback** |
| carrier (Costas)  | `rx.car.lock`, EMA of `\|Re P\|/\|P\|`                                                                                                                   | 0.85 / 0.78                                       | 8 / 32                                                 | α 0.1 a code period (`DP_COSTAS_LOCK_ALPHA`)                                                                                         | the Costas default (`cos.c:14-17`), "about 2σ" on noise alone; never set by the receiver               | rule getter; α: **no readback** (a compile-time constant)                                                                                                               |
| symbol (receiver) | `rx.sym.lock`, a power-weighted EMA of cos 2φ, per symbol                                                                                                | 0.5 / 0.3                                         | 30 / 15                                                | EMA 1/30 (`ASYNC_DSSS_RX_LOCK_DWELL`)                                                                                                | **no derivation**                                                                                      | rule getter; `get_lock_threshold()` (up only); α and the EMA's terms as fields: **no probe** for `lock_num`/`lock_den`                                                  |
| demod carrier     | `rx.demod.lock`, EMA of the NDA lock statistic                                                                                                           | 0.3 / 0.24                                        | 8 / 32                                                 | α 0.05 (`DP_CARRIER_NDA_LOCK_ALPHA`)                                                                                                 | **no derivation** (`DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH`, and 0.8 of it to drop)                        | rule getter; `dp_mpsk_receiver_get_lock_thresh()` / `_drop_thresh()`; α: **no readback**                                                                                |
| sync (RateSync)   | `rx.demod.sync.lock`, the tumbling mean of `2(\|on\|²−\|mid\|²)/ref` over 133 looks                                                                      | 0.311 for both                                    | 2 / 6 (the release's; `84b68f9ab` had 1 / 8)           | 133 looks (`RATESYNC_LOCK_DEFAULT_AVGS`)                                                                                             | counts from a per-decision budget (`08aa82223`); the threshold's source is not stated at the call site | rule getter; `get_sync_lock_thresh()`; looks as a field                                                                                                                 |

**The receiver's own probes.**

- `rx.state`, `rx.handover_hz`, `rx.refused`, `rx.sym.lock` and `rx.sym.locked`.
- `rx.ho_src`, `rx.cn0`, `rx.phase.car` and `rx.phase.code`; `rx.had_lock`, `rx.coast` and `rx.hold` once a code period; `rx.release`; and the refine's `rx.ref.*`.
- The pull-in `--telemetry` capture adds, once a block: `truth.{car,code,hz,data}`, `err.{car_deg,code_chip,car_unwrapped,sym_lag,count,demod_car_deg}`, `car.order`, `car.rate_hz_s` and `rx.code.hyp`.

**The one switch: the coast (#1271).** Once both flags have been up in this stint (`had_lock`, set when code and symbol lock are up together and cleared when a chain is built, `adr.c:580`), both down at a code period's start (`adr.c:856-893`) enters it:

- **The carrier.** It is restored to `car_held`, the snapshot taken at the last period with both flags up (`adr.c:886`, `:891`). Its updates stop while the coast lasts (`adr.c:904`: no `dp_costas_update`), and its NCO keeps turning at the held frequency.
- **The Dll.** It is held, `dp_dll_set_coast()` (`dll.c:1391`): its filter goes back to the point `dp_dll_hold_here()` marked with both flags up (`dll.c:1360`), and nothing steers its phase increment. Its lock detector keeps looking.
- **The exit.** Either flag up again ends it, and both loops run from where they were held. A blip that steers them is dropped on the next entry, because the hold point moves only with both flags up.
- **Its probes,** once a code period: `rx.had_lock`, `rx.coast` (the carrier is held) and `rx.hold` (the code loop's hold point moving: both flags up, and only without `carrier_freq_hz`, [§10](async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone)).

**Each loop's outputs at its own update.** The owner asked to see every loop's error, proportional term, integrator and NCO control at that loop's cadence.

- **Pre-despread Costas:** it updates once a code period and flushes at each update, so the error (`.e`), the integrator (`.freq`) and the control (`.nco`) are there at its cadence. The proportional term is the control less the integrator, `nco − freq`, in the same record. Nothing is added; the figure draws `freq` and `nco` together and says the gap between them is kp·e.
- **The demodulator's carrier loop:** the same, once a symbol (`rx.demod.car.e`, `.freq`, `.nco`).
- **RateSync:** once a symbol, `.e` and `.ctrl` (the filter output) are there. The integrator is not: `.rate` is `sps/(1 + integ)`, clamped. Added: `rx.demod.sync.integ`. The proportional term is then `ctrl/term_rate − integ`, and the figure says so.
- **The Dll does not meet it.** It steers once a symbol window (`dll.c:257`), but its probes flush once a code epoch (`dll.c:1088`, `:1328`). So `rx.code.e`, `.rate` and `.nco` hold the last steer, and it has no proportional or integrator probe. Added: a second, per-steer set, registered by its own setter (`dp_dll_set_steer_telemetry()`) that the receiver calls and the despreader does not. It holds `rx.code.steer.e`, `.prop`, `.integ`, `.ctrl` (the filter output) and `.aid` (the rate aid), emitted at each steer. The epoch-cadence probes and the despreader's fourteen records stay as they are. A held value sampled at another cadence is drawn as held, and its figure says so.

**Gaps.** Every addition below is instrumentation: a probe or a getter, with no decision touched. Each arrives with its header doc and a pin. The pin reads the value back from a receiver whose setting is known, and fails if the probe reads anything else.

| gap                                                                                                                 | addition                                                                                       |
| ------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------- |
| no proportional term on the Dll; Costas and the demod carrier have it as `nco − freq`                               | the Dll's per-steer set: `rx.code.steer.prop`                                                  |
| no integrator probe on the Dll or RateSync                                                                          | `rx.code.steer.integ`, `rx.demod.sync.integ`                                                   |
| the Dll's aid                                                                                                       | `rx.code.steer.aid`                                                                            |
| the Dll's probes hold the last steer at epoch cadence                                                               | the per-steer set, by its own setter, so the despreader's fourteen records do not move         |
| the symbol lock's EMA terms                                                                                         | `rx.sym.num`, `rx.sym.den`                                                                     |
| each lockdet's running count                                                                                        | `<x>.lock_cnt`                                                                                 |
| settings with no getter: Dll n and α, demod bn and α, the timing bn, the sync looks, the Costas α, the symbol dwell | getters, and columns in `rules.csv`: n or looks, α or dwell, bn, the sizing Pfa, Pd and budget |
| the refine stage's Dll and Costas                                                                                   | not instrumented. Whether they are wanted is the owner's call                                  |

#### C. What "testing correct" needs: the harness's own defects

Each defect is read from the harness at `eef09663f` (`native/validation/async_dsss_receiver_pullin.c` unless named). Each has a fix, and a negative control that shows the fixed test can tell a working receiver from a broken one.

| #   | defect                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 | where                                                                      | fix                                                                                                                                                                                                                            | negative control                                                                                                                                                                                           |
| --- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| C1  | **A flag that never sustains counts no changes.** The changes over the data are counted from the sustained point (`dp_ber_lock_symbol()`, 200 blocks up and 90% of the rest). A flag that flaps too often to sustain gets `*_tog = 0`. "Works" still fails it, through `*_up_end` and `s_* >= 0`, but every count of "draws whose flags change" is low by the draws that never sustain. The 11-18 tallies were read this way.                                                                                                                                                                                                                                                                                                                                          | `:1528-1567` (`sym_tog`, `code_tog`, and the loop for car, demod and sync) | Per flag and draw, print three values: sustained or not, changes after the sustained point, and changes over the data from the hand-over on. Count a draw whose flag never sustains as its own category, never as "no change". | A flag array that toggles every 50 blocks, through the same code: never sustained, so it must be reported as not sustained, not as 0 changes. A unit row beside `dp_ber_lock_transitions()`'s own example. |
| C2  | **Flags are sampled once a block.** One read per 4,096 samples (0.372 ms; `PI_PUSH`), at the block's end. The carrier flag decides once a code period (0.250 to 0.318 ms), faster than the block, so a change and its return inside one block are never seen.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          | `:1394` (`f_x`), `PI_PUSH`                                                 | Count from each flag's own decisions, through its probe at its own cadence (B lists the probes), and keep the block read beside it.                                                                                            | On one captured draw, the probe count is at least the block count, and the two agree on a draw where the flag is slow (code, symbol).                                                                      |
| C3  | **The same cell gives two counts.** The code flag changes on 11 (or 16) of 60 draws at 2.8 GHz 10 dB static on the page (§4.5), and on 32 of 60 in the 11-18 `cmp` run. They come from different scratch trees, and neither is committed.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              | §4.5; swiftgo `logs/cmp`                                                   | Both are replaced by one run on A's baseline, committed with its command. The figure with no commit is withdrawn from the page.                                                                                                | The same command, run twice on the same commit, prints identical rows: the harness is deterministic in its seeds.                                                                                          |
| C4  | **Figures from dirty trees.** Every 11-18 pull-in tally (`sf2-new` at `c7f10fc06`, `sf2-unaid` at `d2e66eea9`) was compiled from a tree with uncommitted edits. Nothing can reproduce them.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            | swiftgo `logs/{cmp,bn,dyn}`                                                | Each `--emit` run prints the commit it was compiled from and whether the tree was clean (a build-time stamp). The record script refuses a dirty run.                                                                           | Build with one file touched: the stamp reads dirty, and `record_415.py` refuses the output.                                                                                                                |
| C5  | **The 10 dB claim's sweep is red, and nothing runs it.** `check_cell()` asserts that every draw works at 10 dB static. At 2.8 GHz the 11-18 run has 27 of 60 working, and the cause is the code flag (#3134). `--check` runs one draw, seed 1, and the #3134 pin (seed 5) is in the known red set.                                                                                                                                                                                                                                                                                                                                                                                                                                                                     | `check_cell()` `:2061`; the #3134 block `:2532`                            | The 60-draw sweep on A's baseline is run and committed. Its result is stated as the known red with #3134, not left implied by one draw.                                                                                        | Already a control: the n = 4 look count holds seed 5 (`:2558`).                                                                                                                                            |
| C6  | **Rows that assert nothing.** They print at the floor and assert nothing: the 4 and 5 dB cells (the header: "printed with their intervals and not claimed"); the lock harness's dropout times (#3157); `# code_lock_noise` (sweep only); the error-rate harness's losses against an allowed loss that is NOT SET (#3157).                                                                                                                                                                                                                                                                                                                                                                                                                                              | the three harnesses' headers                                               | Each row is one of VA's three kinds, named on the row: asserted; a gap with its issue; or printed citing #3157. A printed row is never cited as a pass.                                                                        | For each asserted row, the sabotage that turns it red, named beside it (the repo's rule).                                                                                                                  |
| C7  | **A `--check` that bounds only one side.** The error-rate harness asserts `ber.hi >= theory`, that the rate is not better than physics allows. Any receiver worse than theory passes it, up to a rate of 0.5. What fails a broken receiver there is the settle, alignment and slip asserts beside it, at 7 dB.                                                                                                                                                                                                                                                                                                                                                                                                                                                         | `async_dsss_receiver_ber.c:714-727`                                        | Say so on the row, and add the upper side once #3157 sets an allowed loss. Until then the 7 dB slip row is the claim that can fail.                                                                                            | The carrier loop opened (bn 0) on the `--check` burst fails the slip or settle row.                                                                                                                        |
| C8  | **#689, the noise label.** The DSSS test captures (`dp_dsss_capture`) add 3 dB less noise than they are labeled. Eight checks in `test_async_dsss_receiver_core` and `test_async_dsss_pool_core` are red for it. The 415.1 harnesses do not use these captures: their noise is the shipped `awgn`, sized by `dp_awgn_amplitude_for_snr()` (`dp_air_test.h:18`).                                                                                                                                                                                                                                                                                                                                                                                                        | §4.5; `023a9682f` (the fold, WIP)                                          | The fold lands. The eight old-point checks retire with the 3.069 Mcps point, and their 415.1 successors are the floor brief's.                                                                                                 | A capture's measured Es/N0 (M2M4 over a known stream) equals its label within its interval.                                                                                                                |
| C9  | **The known red set.** The eight #689 checks, plus the #3134 pin in `pullin --check` (seed 5).                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         | §4.5                                                                       | Printed by name on every "ready". It may only shrink.                                                                                                                                                                          | Each entry's own failing case, already in the set.                                                                                                                                                         |
| C10 | **Loop SNR read from a folded error.** `car_sd_deg` is the sd of the carrier error folded to the detector's half cycle, over the whole draw. A slip inflates it. The 11-18 tally used the median over draws for that reason.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           | `:1609` on                                                                 | Loop SNR per draw over the settled, unslipped stretches, from the unwrapped error (`err.car_unwrapped`), with the stretch length printed.                                                                                      | A draw at 30 dB reads the variance model's value within ±1 dB. A draw with a forced π step reads the same SNR outside the step, and counts one slip.                                                       |
| C11 | **The carrier flag is a detector nobody sized.** "Works" includes `car.locked`, whose rule is the Costas default, sized on noise alone (#3176). A draw can fail on that detector alone with the loop fine.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             | `:1883`                                                                    | Keep it in "works", because a user acts on it. Print the per-flag counts, so a draw failing on the carrier flag alone reads as that (D7's row).                                                                                | —                                                                                                                                                                                                          |
| C12 | **No run shows that "works" can fail on a broken receiver, or that no flag rises on noise.**                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           | the pull-in harness                                                        | `--check` gains two draws. A no-emitter draw: no flag may sustain. And the baseline with the carrier loop opened: "works" must be 0.                                                                                           | These two draws are the controls.                                                                                                                                                                          |
| C13 | **A time budget read by hand.** `scripts/.validation-time-budget` carries this branch's readings for `validate_dll_aid_jitter` (1.6 s) and `validate_rx_battery` (9.0 s), kept over main's (4.2 and 3.5 s) at the merge `43e4379e5`. Main's numbers were read on main's receiver.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      | the merge's item 7                                                         | CI re-reads both when the first piece of this branch goes up as a pull request. No hand value survives that.                                                                                                                   | The budget gate's own: a run over its budget fails `make test-sweep`.                                                                                                                                      |
| C14 | **A count no conflict flags.** The despreader's per-period record count was a literal, 12, in its header, its doctest and `test_despreader_core.c`. Each side of the merge added two probes, the branch on the Dll and main on Costas, and each side's 12 stayed true on its own. The merge was 14, and neither file conflicted.                                                                                                                                                                                                                                                                                                                                                                                                                                       | `despreader_core.h`, `test_despreader_core.c:489`                          | Fixed at the merge (14). A count that sums other objects' probes is derived from their tables, not written as a literal.                                                                                                       | The test itself: at 12 it fails on the merged tree.                                                                                                                                                        |
| C15 | **A cited row moved with code nobody aimed at it.** The lock harness's 2.8 GHz 10 dB dropout draw (seed 1) read 21.0 ms at `84b68f9ab` and 24.4 ms at the merge (`1c7d81fa7`), and the release rows' worst drop went from 34 to 45 ms. By reading, with no run: the merge brought the release's SSE2 FIR tier (`ee32b38e4`, `2a095533b`) into the portable build. Before it, that build's FIR was scalar. The FIR runs in the `RateConverter` on the draw's path, in the scene's front end and in the receiver's chain. Its outputs move in the last place, and a single noisy draw then lands elsewhere. The release's other changes on the path touch no symbol-lock arithmetic: RateSync's verify counts are the sync flag's, and Costas's are probes and contract. | `data/dropout.csv`; results.md §2.5                                        | A drop time is a distribution, not a draw. It is cited as the median over its draws with its spread (23 ms over 80 settled draws, at both commits), never as one seed's value.                                                 | Two builds of one commit, portable and native, give the same median within its interval.                                                                                                                   |
| C16 | **A scratch build that changed a constant.** In `wt-bnt` (detached at `4c96f8853`, 2026-11-17), `DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING` was halved, 0.005 → 0.0025, uncommitted. It answered the owner's question, "What happens if the symbol bn is halved?", at 2.2 GHz 4 dB: a scratch result, never cited.                                                                                                                                                                                                                                                                                                                                                                                                                                                              | the old scratch tree, now pruned                                           | No page, report or data file carries a timing-loop figure at 0.0025: the timing bn is 0.005 everywhere (§4.10, B, D). A scratch build changes no constant in a tree a figure is cited from (C4's stamp).                       | C4's: the stamp reads dirty on such a build, and the record refuses it.                                                                                                                                    |
| C17 | **"Works" passes a draw whose carrier flag never sustains.** At `5e9b56301`, `d->works` (`:1961`) requires `s_sym >= 0 && s_cod >= 0` (symbol and code sustained), zero changes of all five flags, and `car_up_end && dem_up_end && syn_up_end` (each up at the last block). It has no sustained term for the carrier, demod or sync flags. Their change counts are taken only from a sustained point (`*tog[k] = s >= 0 ? dp_ber_lock_transitions (...) : 0`, `:1634`), so a flag that never sustains scores 0 changes (C1). Control (b)'s draws passed on both: the carrier flag never sustained (`t_car_s` NaN), so it scored 0 changes, and it happened to be up at the last block (`car_up_end` 1, its last change at 59.99 s of 60).                             | `:1634`, `:1644`, `:1961`                                                  | Proposed below as (i).                                                                                                                                                                                                         | Control (b) and its proposed successor (ii) below.                                                                                                                                                         |
| C18 | **A probe whose name reads as a held loop.** `rx.hold` is `code_up && sym_up` (`async_dsss_receiver_core.c:864`): 1 in every code period where both flags are up, the same periods that re-mark the hold point (`car_held = car`, `dp_dll_hold_here()`). The loops are held only by the coast (`rx.coast`). The header says so ("whether this period re-marked the hold point"), but beside `rx.coast` the name reads as "a loop is held", and a tracking draw shows it at 1 for most of its length.                                                                                                                                                                                                                                                                   | `async_dsss_receiver_core.c:864`; the header's probe list                  | Proposed, not done: rename it `rx.mark`, the doc unchanged. Until then every figure's caption says what it is.                                                                                                                 | A reader of a tracking draw's page who takes 1 as "held" — the caption names it.                                                                                                                           |

#### D. Conformance: each setting against the guideline that governs it

At the specification point the floor is Es/N0 4 dB, C/N0 38.77 dB-Hz. The code period is 0.318 ms at 2.2 GHz and 0.250 ms at 2.8, and ρ = C/N0·T is 3.80 and 2.75 dB there. A loop SNR comes from §1.3's form, `ρ_upd(dB) − 10 log10(2 bn)`, with ρ_upd the update's SNR. Each guideline value below is computed at the four cells, and a measured value is given where one exists (uncommitted unless named).

| setting                        | guideline (source)                                                                                           | the code at `eef09663f`                                                                                                                       | the guideline's value: 2.2/4, 2.8/4, 2.2/10, 2.8/10                                                                                      | verdict                                                                                                                                                                                                                  |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| pre-despread carrier bn        | §1.3: ≥ 20 dB of loop SNR at the floor counting the squaring loss, `bn = ρ_floor·S_L/200` (owner's rule)     | 0.04                                                                                                                                          | bn 0.00993 and 0.00744. At 0.04 the form gives 14.8 / 13.7 / 20.8 / 19.7 dB; the 11-18 runs read 14.9 / 13.7 / 21.5 / 20.3 (uncommitted) | owner's rule: **does not conform**. A create-time derivation. Built as D3 (below)                                                                                                                                        |
| its error window               | owner's ruling 5: the code-period window (§12.30)                                                            | the code period, the one mode (D1, `72f577f90`); the release forms it from the sum of squared partials                                        | —                                                                                                                                        | owner's rule: conforms. It is a precondition of D3: at the rule bn the `partials` form reads 18.1 dB at 2.8 GHz 4 dB and the code period 20.5 (uncommitted), so the 20 dB needs both                                     |
| carrier loop order             | owner, 2026-11-21: second order                                                                              | 2                                                                                                                                             | 2                                                                                                                                        | owner's rule: conforms                                                                                                                                                                                                   |
| the carrier loop's switching   | owner, 2026-11-21: no switching in the carrier loop; always on                                               | the coast (#1271, B): with both flags down after a lock, the carrier is restored to its snapshot and its updates stop, and the Dll is held    | —                                                                                                                                        | owner's rule: **does not conform**; left by the owner until the run shows whether it engages here (2026-11-21). Step 2's figures mark `rx.coast` and `rx.hold` on every panel                                            |
| the carrier-to-code rate aid   | owner, 2026-11-21: on (§1.8)                                                                                 | on whenever `carrier_freq_hz` > 0: `dp_dll_set_rate_aid(dll, norm_freq · chip_rate · spc / carrier_freq_hz)` once a code period (`adr.c:935`) | on, at both carriers                                                                                                                     | owner's rule: conforms                                                                                                                                                                                                   |
| Dll bn                         | §1.3 as the page states it; the owner ruled the carrier loop's, and the Dll's rule is the page's proposal    | 0.002                                                                                                                                         | 28.0 / 28.0 / 34.0 / 34.0 dB by the form                                                                                                 | the page's proposal: conforms (form only, not measured)                                                                                                                                                                  |
| demod carrier bn               | §1.3 as the page states it; the owner ruled the carrier loop's, and the demodulator's is the page's proposal | 0.01 a symbol                                                                                                                                 | 21.0 / 21.0 / 27.0 / 27.0 dB by the form                                                                                                 | the page's proposal: conforms (form only). The 11-18 reading of its excess jitter (5°, uncommitted) is D11's, not this row's                                                                                             |
| timing (RateSync) bn           | none: no rule exists (#3177)                                                                                 | 0.005                                                                                                                                         | —                                                                                                                                        | **no guideline**                                                                                                                                                                                                         |
| code lock: n and threshold     | the code's own claim: det sizing at Pfa 1e-3, Pd 0.99 (`adr.c:310-329`)                                      | sized by `det` at the design C/N0                                                                                                             | n 22 / 20 / 4 / 3 on the lock harness (`sweep.txt`, `# code_lock`, committed `d2e66eea9`)                                                | the code's own claim: **does not conform in measurement**: the free look false-declares 1.7 to 2.2 × 10⁻³ (`# code_lock_noise`, committed), and the held look 0.86 to 1.2 × 10⁻³. The fix is a design choice (D5): paper |
| code lock: verify counts       | the code's own claim: the 10⁻⁶ budget, `det_verify_count`                                                    | 2 / 3                                                                                                                                         | 2 / 3                                                                                                                                    | the code's own claim: conforms                                                                                                                                                                                           |
| carrier lock                   | no owner-set guideline; the library's convention is det sizing at a stated Pfa and Pd                        | the Costas default, 0.85 / 0.78, 8 / 32, α 0.1, sized on noise alone                                                                          | D7's derivation: B 30 / 41 updates, thresholds 0.810 / 0.785 (2.2 / 2.8 GHz)                                                             | convention: **does not follow it**. D7 derives a block mean that would (a new mode on the general object); paper                                                                                                         |
| symbol lock                    | none stated                                                                                                  | 0.5 / 0.3, 30 / 15, EMA 30                                                                                                                    | not derived (D8)                                                                                                                         | **no guideline**: paper (D8)                                                                                                                                                                                             |
| demod carrier lock             | none stated                                                                                                  | 0.3 / 0.24, 8 / 32, α 0.05                                                                                                                    | not derived (D8)                                                                                                                         | **no guideline**: paper (D8)                                                                                                                                                                                             |
| sync lock: verify counts       | the code's own claim: a per-decision budget (`08aa82223`)                                                    | 2 / 6                                                                                                                                         | 2 / 6                                                                                                                                    | the code's own claim: conforms (the release's counts, brought in by the merge)                                                                                                                                           |
| sync lock: threshold and looks | not stated at the call site                                                                                  | 0.311, 133                                                                                                                                    | —                                                                                                                                        | **no guideline found**. To check against RateSync's record before the run                                                                                                                                                |

**The owner's rulings this table rests on (2026-11-21).** 11 Hz/s governs the tracking loops (§1). The receiver's `cn0_dbhz` is the floor's at every level (§1), so the harness builds every cell's receiver at 38.77 dB-Hz.

- **What the second does at the 10 dB cells:** D3 gives the floor's bandwidth there too, 0.00993 and 0.00744. The code lock's look count, sized by `det` at `cn0_dbhz`, goes from 3 or 4 (the cell's own C/N0) to 22 or 20, the floor's. The 10 dB cells at 3 and 4 looks are where #3134's changes of the code flag were seen. This table predicts nothing about them; the run reads them.

**D3, the row that is built.** The carrier bn is `bn = ρ·S_L/200` at create, with `ρ = 10^(cn0_dbhz/10) · code_len / chip_rate`, replacing `DP_ASYNC_DSSS_RX_BN_CARRIER`. It is one formula, in one place in the receiver. The validator's `pi_bn_rule()` calls it, not a copy of it. `--bn-carrier BN` stays, so the comparison arm can run at 0.04. Each arm's rows print the bandwidth it ran at, read from the built receiver (`dp_costas_get_bn()`; the rows' `bn_car`). Every cell's receiver is built at the floor's C/N0. The comparison arm keeps the release's carrier bandwidth (`--bn-carrier 0.04`) at that same `cn0_dbhz`, so the arms differ in one thing.

- **What it sets:** the loop's bandwidth, and with it the acquisition bound `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`, 15.59 Hz at 2.2 GHz and 14.89 Hz at 2.8 GHz (62.9 / 80.0 Hz at 0.04), and the reliable pull-in, twice that bound (`native/validation/costas_pullin.c`: reliable to twice, dead by four), 31.2 / 29.8 Hz.
- **What the hand-over brings to it:** the fine hand-over's worst error over step D's 720 draws is 1.68 Hz (the fine hand-over section), far inside the reliable pull-in.
- **What it moved, open:** four rows went red with D3. They are not on the known red set and are not edited. All three are decided after the run (owner, 2026-11-21).
    - Two are 3.069 Mcps rows of `test_async_dsss_receiver_core`: `_test_awgn_esn0_floor`'s `ber_at[1] < 0.05` (5 dB reads 0.44), and `_test_handover_under_clock_offset`'s "the carrier locks and decodes on every seed". At that point's 5 dB design C/N0 the rule gives bn 0.0142 and a 21 Hz pull-in bound, against 0.04 and 60 Hz, and that point's hand-overs run 2 to 6 times the 60 Hz bound (#982).
    - One is at 415.1: `validate_async_dsss_receiver_ber --check` fails "at the regression point no burst slips" (2.8 GHz, 7 dB, eight bursts), through `make validate-check` and the Python validation tests. Its printed output on `integ/async-rx` at `d9041d731` is one `--check` draw per seed, not a rate, and it is not cited as one:

| seed | hand-over error | outcome                |
| ---- | --------------- | ---------------------- |
| 1    | +44.0 Hz        | settled, 22 errors     |
| 2    | +2.1 Hz         | settled, 32 errors     |
| 3    | −13.6 Hz        | settled, 31 errors     |
| 4    | −69.6 Hz        | slipped, 13,948 errors |
| 5    | −21.4 Hz        | settled, 36 errors     |
| 6    | +8.9 Hz         | settled, 36 errors     |
| 7    | −34.6 Hz        | settled, 13 errors     |
| 8    | +40.4 Hz        | settled, 34 errors     |

```
- The fourth is `validate_async_dsss_receiver_pullin --check`'s "the live carrier holds a 400 Hz/s ramp at 10 dB" (2.8 GHz), on `integ/async-rx` at `5e9b56301`. It asserts tracking at a rate the owner's ruling 4 says the loops are not sized for (11 Hz/s governs; 400 Hz/s only selects the passes in scope). At the floor's bandwidth, 0.00744 at 2.8 GHz, an order-2 loop lags that ramp past the check's limit. It is no longer gated: the check prints it as an out-of-use-case stress, with the receiver configured for R_env (`dp_s415_r_env()`).
```

- **What left the known set with it:** the #3134 pin in the same `--check` now holds. The cn0_dbhz ruling puts the code lock at the floor's look count, and the pin printed, at `5e9b56301`: "code lock, 2.8 GHz 10 dB static seed 5: the receiver's own (n = 20) changes 0 times over the data; at n = 4, 0 (#3134)".

- **Its pin:** `_test_carrier_bn_follows_the_loop_snr_rule`: a receiver created at the floor's `cn0_dbhz` reads its carrier bn equal to ρ·S_L/200 at both carriers. The failing case is the constant restored, which reads 0.04.

- **The changelog** says the default bandwidth moved, and gives the rule.

- **Where it is built:** on `integ/async-rx`, A's baseline, after this table is reviewed.

#### Step 2, proposed: the telemetry run

This runs after A to D are reviewed, the owner has seen them, and the instrumentation gaps of B are closed on the baseline. One heavy job at a time, on swiftgo, announced with a measured shard time before it starts.

1. **The rows.** `validate_async_dsss_receiver_pullin --emit --fc F --esn0 E --rate 0 --shard i/n` at the four cells, 60 draws a cell (seeds 1 to 60). It runs in two arms on the baseline commit: the guideline receiver (D3), and the shipped settings with `--bn-carrier 0.04`.

1. **The draws, chosen by rule from those rows before any capture.** Per cell and arm, the lowest seed that:

    - works;
    - has a flag change over the data after it sustained, by C1's corrected count;
    - has a flag that never sustains;
    - slips (`car_slips > 0`);
    - hands over outside the guideline arm's acquisition bound, `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ` at its bandwidth, 15.59 / 14.89 Hz (`|ho_err_hz| > base_pullin_hz`), pulled in or not. Its figure shows the carrier loop's error, integrator and NCO control from the hand-over on, with the truth error (`err.car_unwrapped`) beside them.

    An empty category is reported as empty. Nothing replaces it.

1. **The captures.** `--telemetry DIR --draw F,E,0,SEED`, whole draw. Each writes `<stem>.tlm` and `<stem>.rules.csv`.

1. **The figures**, with `scripts/plot_capture.py --time` only. Per captured draw:

    - each loop's error, proportional term, integrator and NCO control (B's probes);
    - each detector's statistic, with its up and down thresholds drawn by `--line` from that draw's `rules.csv`, and its flag on the panel beneath;
    - `--mark rx.state` across every panel;
    - the truth errors (`err.car_unwrapped`, `err.code_chip`) beside them.

1. **The settings table**, printed by the harness from the built receiver's getters (B's `rules.csv` with its added columns). It is not restated by hand.

1. **The pull-in, every draw of both arms.** Each row carries the signed hand-over error against the truth (`ho_err_hz`), the arm's pull-in bound read from the built receiver (`base_pullin_hz`, at `bn_car`), whether the loop pulled in (`pulled_in`: tracking at the end with the live carrier inside that bound) the carrier flag's sustained time (`t_car_s`, NaN for never), and the time the loop brought its frequency error against the truth inside half its own bound and held it there (`t_pull_s`: the per-block test `|status().doppler_hz − truth| < 0.5 × DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ(bn)`, sustained by `dp_ber_lock_symbol()`'s rule, 200 blocks and 90% of the rest; NaN for never). `t_car_s`, `pulled_in` and `t_pull_s` were added for this run; `t_car_s` is the lock flag's time, and `t_pull_s` is the truth's. `record_415.py handover` summarizes each cell and arm: the hand-over error's median, 90th percentile and worst, the count outside the bound, how many of those pulled in, and the carrier-lock times with the count that never locked.

The rows, the selection and the captures' sidecars are committed to the measurements companion with their commands. Nothing on this page cites them until they are.

**After the controls (2026-11-21), proposed and not built.** Control (a) passed. Control (b), the first loop at bn 0, failed: "works" read 1 on seed 1 at 10 dB static at both carriers (measurements §12.32). The arithmetic of that row:

- With the first loop open its NCO holds the hand-over's frequency, so its error against the truth spins at the hand-over error: 21.27 Hz at 2.2 GHz and 40.30 Hz at 2.8. Over a 60 s draw that is about 2,550 and 4,840 crossings of its ±90° fold, against the 2,504 and 4,742 carrier slips the rows count. Those slips are the first loop's own spin.

- The spin is 0.0068 and 0.0101 cycle per code period, so the despreading's coherent loss is negligible.

- `status().doppler_hz` is the first loop's frequency plus the demodulator's carrier-loop integrator (`adr_tracked_doppler_hz()`), and it ends within 0.4 Hz of the truth. So the demodulator's loop took up the whole hand-over error.

- At its 0.01 a symbol, the bound in `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`'s form is 15 Hz, reliable to twice that, 30 Hz. It took up 40.3 Hz, 2.7 times its bound: inside the measured "dead by four" (costas_pullin.c). This holds for a Costas-type loop, which is not measured for this demodulator.

- So at 10 dB static this draw decodes with no pre-despread loop.

- **(i) The flags in "works".** "Works" requires each of the five flags sustained (`s >= 0`, i.e. `t_car_s`, `t_demod_s` and `t_sync_s` not NaN, beside the symbol's and the code's), not only up at the end. A flag that never sustains is written as its own value in the rows, `-1` changes, not `0`, so no consumer can read it as clean (C1). Its negative control is control (b), which must then read `works` 0: its carrier flag never sustains.

- **(ii) A receiver broken by construction.** The first loop is opened (bn 0) and its NCO is set off the hand-over by `K / T` (four partials a code period): 12,569 Hz at 2.2 GHz and 15,997 Hz at 2.8. That is harness-only, through `dp_costas_set_norm_freq()` at the entry to tracking. Every partial's coherent sum is then at the null of `sinc(Δf T / K)`, so no despread quantity carries signal: not the code loop's looks, not the symbols, not the demodulator's input. Required before it is run, by that arithmetic: the code and symbol flags never sustain, and the symbols' error rate is chance. "Works" must read 0 under (i) and under the criterion as it stands.

______________________________________________________________________

### The fine hand-over's test row, as fixed before step D (page text at c7aa34468)

The design page's "The test row, fixed before any run" in "The hand-over: the M-th power of the refine's partial dumps", moved unchanged once step D's run (`d-6fc84cc80`) had read it; the page keeps what the run measured. Its pass criterion names the averaged denominator's edge (10.9 / 10.3 Hz); the built loop's edge is the unit form's, 11.9 / 11.4 Hz.

**The test row, fixed before any run.**

- **The draws.** Run 415's guideline draws (seeds, `frame_off` and `f0`; 60 a cell) at 4, 5 and 10 dB on both carriers, at 0 Hz/s as run 415 ran and at R_env, 11 Hz/s (`--dynamics pass`). The 5 dB cells are there because the decision rule names 4 and 5 dB inside 20 s. Each draw records:

    - the refine `Dll`'s code error over the total dwell, against the truth;
    - the fine estimate, its `snr_db`, `ho_src`;
    - `CarrierAcquisition`'s estimate beside it.

- **Pass.** In each cell, the hand-over error is inside the averaged form's worst-start edge (10.9 / 10.3 Hz) on at least 0.99 of the draws, which on 60 draws is all of them. It is reported separately for all-data, straddling and code-only total dwells.

    - The total dwell is 624 / 672 symbols (688 at 2.8 GHz and 11 Hz/s), so an all-data total dwell lies wholly in the frame's 725 data symbols.

- **Predicted, from the derivation.**

    - No draw outside the edge.
    - A median abs error of 0.10 / 0.09 Hz at the floor (0.674 sd) and 0.03 to 0.05 Hz at 10 dB, at 0 Hz/s. At 11 Hz/s, add the age. 5 dB lies between; no separate number is derived for it.
    - No refusal: `P_miss` at the rows' conditions is about 10⁻⁸.
    - `snr_db` near `10·log10(1 + p·ρ) + 2.51`: 20.4 / 20.2 dB at the floor and 28.9 / 29.0 dB at 10 dB, at the rows' median `ε`.

- **The image cases, named.** These are the 8 draws whose seed error is past `±1/(4T)`:

    - 2.2/10: seeds 4, 5, 13, 46 and 50 (871 to 1,235 Hz);
    - 2.8/10: seeds 7, 31 and 46 (1,085 to 1,498 Hz).

    Each must hand over inside the edge with `ho_src` 3.

- **The control that must fail.** On those 8 draws, `K = 1` (the dumps summed to the whole period) used alone is predicted to land exactly one image off: 1,571 Hz at 2.2 GHz and 2,000 Hz at 2.8, each ± the edge. If they land inside the edge, the control does not discriminate and the image claim is unproven.

- **What refutes it.**

    - Any draw with `ho_src` 3 outside the edge.
    - A cell's median error more than 3 times the prediction.
    - Any refusal at the rows' conditions.
    - A median `snr_db` more than 1 dB under the prediction at the measured `ε`. That means the SNR model is wrong. If the measured `ε` is the cause, the total dwell is resized at it.

______________________________________________________________________

## 6 and 9. The pool's runs

*The runs behind §6 and §9 of the design page. §6.1 to §9.2 predate the
5 Mcps specification and are at the 3.069 Mcps point. Their tables come from
two runs of shipped tools, at one commit: the lock validator,
`native/validation/async_dsss_receiver_lock.c`, and the C benches of the
three objects. A third run, of the same validator, draws §6.2's figures, and
is held to the first instead: each of its stories must match its sweep
trial's carrier, arrival and symbol-lock time. Every one of those tables,
and every number the design page quotes from them, is rendered from their
data, committed beside this page in `async-dsss-receiver-measurements/` by
its `record.py`, whose `--check` (in `make docs-invariants`) fails when
either page differs from the data. The pool as built before the design
page's one search, with its never-stopping central searcher and its cell
receivers, is the design page at
[`4a4c437d0`](https://github.com/doppler-dsp/doppler/blob/4a4c437d0/docs/design/async-dsss-receiver.md);
the design page's §9 keeps what it taught.*

<!-- async-dsss-pool:stamp:start -->

| run                        | when                       | cpu                                            | load before / after | commit             | toolchain                                                             | command                                                                                                                         |
| -------------------------- | -------------------------- | ---------------------------------------------- | ------------------- | ------------------ | --------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| lock validator, full sweep | 2026-10-20 04:37 UTC, 42 s | AMD Ryzen AI 9 465 w/ Radeon 880M (20 threads) | 1.9 / 1.5           | `e3dc58307`, clean | GNU 14.2.0; glibc 2.41; build Release, flags -O3 -DNDEBUG, native OFF | `make build`, then `record.py measure`                                                                                          |
| C benches                  | 2026-10-20 04:40 UTC       | AMD Ryzen AI 9 465 w/ Radeon 880M (20 threads) | 2.0 / 1.8           | `e3dc58307`, clean | GNU 14.2.0; glibc 2.41; build Release, flags -O3 -DNDEBUG, native OFF | `make bench BENCH_ARGS="--c-only acq async_dsss_receiver async_dsss_pool"` once the load fell under 2, rows kept by `record.py` |
| lifecycle stories (§6.2)   | 2026-10-20 04:39 UTC, 1 s  | AMD Ryzen AI 9 465 w/ Radeon 880M (20 threads) | 2.4 / 2.4           | `e3dc58307`, clean | GNU 14.2.0; glibc 2.41; build Release, flags -O3 -DNDEBUG, native OFF | `make build`, then `record.py stories`; each story is the sweep's arrival trial of its draws, checked                           |

<!-- async-dsss-pool:stamp:end -->

*The operating point throughout: Gold-1023 (CCSDS #365) at 3.069 Mcps, two
samples a chip, so one code epoch is 2,046 samples, 333.3 µs, and 1/T_E is
3 kHz; asynchronous BPSK at 2,700 sym/s. The receiver is the searching flavor
at the binding's defaults, its own search over ±1/T_E, its lock detector the
shipped `lockdet` at the header's settings, read as it reports: locked or
not. The emitter is the shipped continuous-DSSS synth carrying the
validator's own data bits, with no data-free window, and the validator
checks the synth is sending them: every lock measurement is taken where the
symbols transition, and each row's "data flips" is the fraction of symbol
boundaries that flip around its event, counted from the bits. The noise is
the shipped awgn, and an arrival or a dropout cuts the signal only. A
fraction carries its 95% Wilson interval.*

______________________________________________________________________

### 6.1 Symbol lock through a dropout

The validator's `dropout` trials. Each draws its carrier over ±1/T_E, and is fed until the receiver tracks with symbol
lock up for 200 epochs in a row, then up to 10 ms more, then cut at a random
sample of the next epoch. A draw that has not held lock that long within
4 s, or whose lock is down at the cut, is excluded and counted (§6.3 says
why a draw can miss); trials are drawn until 20 settle, so the intervals'
fixed-n assumption is approximate. The receiver's state at the cut is saved
and every case resumes from it on the same noise, so they differ only in
the dropout: the validator checks that the restore is exact, every case's
lock reading the for-good case's until its signal returns. Symbol lock is
read after every epoch, so every time is to 0.33 ms. The receiver stays
tracking throughout (`lost_confirm_s` = 0): a lock that falls comes back by
itself.

<!-- async-dsss-pool:dropout:start -->

| Es/N0 | carriers drawn | draws settled: lock held 200 epochs within 4 s, up at the cut | lock falls after a loss, min / median / max | a 50 ms dropout: fell; back within 300 ms; min / median / max               | a 200 ms dropout: the same                                                   | data flips at the cut |
| ----- | -------------- | ------------------------------------------------------------- | ------------------------------------------- | --------------------------------------------------------------------------- | ---------------------------------------------------------------------------- | --------------------- |
| 10 dB | -2892–+2821 Hz | 20 of 20 (0.84–1.00)                                          | 26.1 / 29.9 / 34.6 ms                       | fell 20 of 20 (0.84–1.00); back 20 of 20 (0.84–1.00); 13.7 / 26.8 / 44.9 ms | fell 20 of 20 (0.84–1.00); back 20 of 20 (0.84–1.00); 14.9 / 36.5 / 62.7 ms  | 0.45–0.54             |
| 5 dB  | -2892–+2821 Hz | 20 of 20 (0.84–1.00)                                          | 14.8 / 21.2 / 42.4 ms                       | fell 20 of 20 (0.84–1.00); back 20 of 20 (0.84–1.00); 26.6 / 47.2 / 99.7 ms | fell 20 of 20 (0.84–1.00); back 20 of 20 (0.84–1.00); 40.9 / 67.2 / 140.0 ms | 0.46–0.53             |

<!-- async-dsss-pool:dropout:end -->

**The hold, by dropout length.** Each trial is run through a dropout of every
length from one epoch to two past its own drop, each from the saved state:
held means symbol lock stayed up through the dropout and 60 ms after it.

<!-- async-dsss-pool:hold:start -->

| Es/N0 | draws excluded: not settled | held 2 ms            | held 5 ms            | held 10 ms           | held 15 ms           | held 20 ms           | held 25 ms          | held 30 ms          | trials where a longer one held after a shorter fell |
| ----- | --------------------------- | -------------------- | -------------------- | -------------------- | -------------------- | -------------------- | ------------------- | ------------------- | --------------------------------------------------- |
| 10 dB | 0 of 20 (0.00–0.16)         | 20 of 20 (0.84–1.00) | 19 of 20 (0.76–0.99) | 18 of 20 (0.70–0.97) | 19 of 20 (0.76–0.99) | 15 of 20 (0.53–0.89) | 9 of 20 (0.26–0.66) | 0 of 20 (0.00–0.16) | 8                                                   |
| 5 dB  | 0 of 20 (0.00–0.16)         | 20 of 20 (0.84–1.00) | 17 of 20 (0.64–0.95) | 16 of 20 (0.58–0.92) | 13 of 20 (0.43–0.82) | 2 of 20 (0.03–0.30)  | 2 of 20 (0.03–0.30) | 0 of 20 (0.00–0.16) | 11                                                  |

<!-- async-dsss-pool:hold:end -->

The hold is not one number per draw. In many trials a longer dropout held
after a shorter one fell (the last column): the lock average, an exponential
average over 30 symbols, sinks under the detector's drop level in the
dropout and climbs back too late after it, and where it lands depends on the
noise of those few milliseconds. So the hold is reported as a fraction per
length, never as an edge.

### 6.2 A receiver through a signal's life

The validator's lifecycle stories (`--telemetry DIR`): two of §6.3's
arrival trials, each run on past its own end as one receiver's whole life.
Its first second is the trial sample for sample, and the table holds each
story to its trial. Then the signal is cut for 10, 20 and 50 ms at 1.0, 1.3
and 1.6 s, every cut mid-data, and leaves for good at 2.0 s; the run ends
at 2.4 s. Each figure is the receiver's own telemetry from that run, drawn
by `scripts/plot_capture.py`. **Grey is where the signal was off**, read
from the stimulus the validator records beside the receiver's probes
(`stim.on`), not drawn from the schedule above. `stim.on` is emitted every
block from the first, so the shared time axis starts at the first block; the
receiver's own traces start where its live chain starts, not at the arrival
(none of them reports before then; the search's `rx.acq.*` are captured, not
drawn).

<!-- async-dsss-pool:stories:start -->

| story            | Es/N0 | seed | carrier    | arrival | symbol lock after arrival |
| ---------------- | ----- | ---- | ---------- | ------- | ------------------------- |
| `lifecycle-10db` | 10 dB | 1    | +2395.3 Hz | 19.5 ms | 110.5 ms                  |
| `lifecycle-5db`  | 5 dB  | 13   | +2587.8 Hz | 19.1 ms | 153.2 ms                  |

![lifecycle-10db](async-dsss-receiver-measurements/lifecycle-10db.png)

![lifecycle-5db](async-dsss-receiver-measurements/lifecycle-5db.png)

<!-- async-dsss-pool:stories:end -->

At 10 dB symbol lock rides out the 10 and 20 ms fades, falls in the 50 ms
one and comes back after it, and falls for good at the departure, as do the
carrier and code flags; the code flag falls in every fade. At 5 dB symbol
lock rides out only the 10 ms fade. The demodulator's timing flag
(`demod.sync.locked`) falls in none of them: it stays up through every fade
and long after the signal has gone (#2409).

The record's run at `9c386aad5` had a third story,
`lifecycle-5db-no-lock`: seed 5 at 5 dB, whose refine seed was 444 Hz off,
further than the carrier loop pulls in, so the carrier loop never declared
and symbol lock never came, while the code loop tracked and the timing flag
came up and stayed up. Its figure is in that commit. Since the `Dll`'s
output is divided by a slowly tracked level (#2495), that draw's seed lands
106 Hz off and it locks in 296 ms, and no 5 dB arrival trial of this run
misses, so this run has no story that never locks.

### 6.3 Arrival to tracking, and to symbol lock

The validator's `arrival` trials: noise alone for a uniform 0 to 20 ms, so
the signal starts at any sample of an epoch and any code phase against the
feed, then the signal at a carrier uniform over ±1/T_E, for 2 s after it
arrives. Times are from the arrival sample, to the first epoch the receiver
reads tracking and to the first after which symbol lock is up.

<!-- async-dsss-pool:arrival:start -->

| Es/N0 | tracking: draws; min / median / max after arrival | symbol lock: draws; min / median / max          | locked 2 s after arrival | data flips |
| ----- | ------------------------------------------------- | ----------------------------------------------- | ------------------------ | ---------- |
| 10 dB | 20 of 20 (0.84–1.00); 43.5 / 44.6 / 47.3 ms       | 20 of 20 (0.84–1.00); 55.6 / 77.2 / 219.5 ms    | 20 of 20 (0.84–1.00)     | 0.47–0.56  |
| 5 dB  | 20 of 20 (0.84–1.00); 79.4 / 86.3 / 100.8 ms      | 20 of 20 (0.84–1.00); 119.1 / 288.6 / 1640.5 ms | 20 of 20 (0.84–1.00)     | 0.47–0.56  |

<!-- async-dsss-pool:arrival:end -->

**What decides the lock: the refine stage's carrier.** The same trials, by
how far the refine stage's carrier estimate, read when the receiver first
tracks (`get_doppler_hz()`, frozen from then), lands from the truth: the
residual the carrier loop must pull in. That loop's acquisition bound is
`bn / m`, 60 Hz at this front end, and `costas_pullin.c` measures it acquiring
every draw inside the bound, still reliably to twice it, and dead by four
times (`async_dsss_receiver_core.h`); doppler#982 found the refine handing
over outside it. The whole receiver is more forgiving than the loop alone:
lock time grows with the seed error, and the 200–300 Hz row still locks, past
four times the bound and slowly. The seed-edge block below gives the largest
locked error and counts the draws at 250 Hz or more, of which this run has
none. The error is read when
tracking starts, which need not be the residual the loop finally pulls in;
`rx.car.nco` (#2412) now shows what the loop pulls in, and read as a residual
it is not yet measured (doppler#2409).

<!-- async-dsss-pool:seed:start -->

| refine seed error | locked, 10 dB                      | locked, 5 dB                        |
| ----------------- | ---------------------------------- | ----------------------------------- |
| 0–100 Hz          | 16 of 16 (0.81–1.00), median 74 ms | 10 of 10 (0.72–1.00), median 157 ms |
| 100–200 Hz        | 4 of 4 (0.51–1.00), median 165 ms  | 8 of 8 (0.68–1.00), median 482 ms   |
| 200–300 Hz        | —                                  | 2 of 2 (0.34–1.00), median 1424 ms  |
| ≥ 300 Hz          | —                                  | —                                   |

<!-- async-dsss-pool:seed:end -->

<!-- async-dsss-pool:seed-edge:start -->

| refine seed error, the sweep's arrival trials | 10 dB              | 5 dB               |
| --------------------------------------------- | ------------------ | ------------------ |
| largest seed error that locked                | 146.9 Hz (seed 10) | 239.1 Hz (seed 17) |
| draws at ≥ 250 Hz that locked                 | 0 of 0             | 0 of 0             |
| largest seed error, locked or not             | 146.9 Hz (seed 10) | 239.1 Hz (seed 17) |

<!-- async-dsss-pool:seed-edge:end -->

### 9.1 What a receiver costs

The C benches, `jm_bench.h`'s wall clock over its rounds (min, mean and max
per row), each round a whole dwell (the engine) or a block of samples (the
receiver). The engine's work per 2,046-sample epoch depends on its tile count
and its coherent depth, not on the chip rate, so a row timed at another chip
rate is this design's state by its tiles: one tile is `acq::native` (3.069
Mcps, no Doppler search), ±1/T_E is the 3-tile `op5M_U5k`, and its slow-time
search is that row at D = 154, deeper than the 94 this design's 500 Hz/s
rate allows, so it bounds it. The engine rows are sized at the bench's own
C/N0, 37.31 dB-Hz (`bench_acq_core.c`), which sets their dwell, not their
cost per sample. The tracking row is the receiver bench's held cell receiver
at 1,023 chips, which that bench reads as the searching flavor's steady
state. The real-time factor is the mean per sample times 6.138 MSa/s; the
four-thread row is wall time, the CPUs it spends are more. The machine's
load either side of the bench is in the stamp.

<!-- async-dsss-pool:cost:start -->

| receiver state                                        | bench row                                        | ns a sample, mean (min–max) | × real time at 6.138 MSa/s |
| ----------------------------------------------------- | ------------------------------------------------ | --------------------------- | -------------------------- |
| tracking                                              | `async_dsss_receiver::steps[cell,sf=1023,5Mcps]` | 11.1 (11.0–11.6)            | 0.07                       |
| searching one tile, one-epoch coherent dwells         | `acq::native_nc90`                               | 22.4 (22.3–22.8)            | 0.14                       |
| searching ±1/T_E (3 tiles), one-epoch coherent dwells | `acq::op5M_U5k_nc225`                            | 36.6 (36.5–37.1)            | 0.22                       |
| searching ±1/T_E, slow time over D = 154              | `acq::op5M_U5k_D154_t1_nc1`                      | 88.0 (87.6–88.6)            | 0.54                       |
| the same, four threads                                | `acq::op5M_U5k_D154_t4_nc1`                      | 50.8 (43.6–56.8)            | 0.31 on four threads       |

<!-- async-dsss-pool:cost:end -->

### 9.2 The pool as built

The same run's pool bench (twelve slots, one emitter tracked, the searcher's
31-epoch window) and the engine at the pool as built's design point, ±50 kHz, at the ends of its chip-rate range: 21
tiles at 5 Mcps with D = 154, 53 at 2 Mcps with D = 61. Each is at the rate it
was timed at; a threaded row is wall time.

<!-- async-dsss-pool:pool:start -->

| per push                                   | bench row                                        | timed at | ns a sample, mean (min–max) | × real time at that rate |
| ------------------------------------------ | ------------------------------------------------ | -------- | --------------------------- | ------------------------ |
| one receiver, tracking                     | `async_dsss_receiver::steps[cell,sf=1023,5Mcps]` | 10 MSa/s | 11.1 (11.0–11.6)            | 0.11                     |
| the pool, 12 slots, one emitter tracked    | `async_dsss_pool::push[12 slots, serial]`        | 10 MSa/s | 104.0 (44.8–959.9)          | 1.04                     |
| the same, across the machine's cores       | `async_dsss_pool::push[12 slots, all cores]`     | 10 MSa/s | 107.4 (44.1–1342.3)         | 1.07                     |
| its searcher at ±50 kHz, 21 tiles, D = 154 | `acq::op5M_U50k_D154_t1_nc1`                     | 10 MSa/s | 530.3 (526.8–537.5)         | 5.30                     |
| the same, eight threads                    | `acq::op5M_U50k_D154_t8_nc1`                     | 10 MSa/s | 141.2 (127.8–160.1)         | 1.41                     |
| its searcher at ±50 kHz, 53 tiles, D = 61  | `acq::op2M_U50k_D61_t1_nc1`                      | 4 MSa/s  | 2150.2 (2140.3–2180.4)      | 8.60                     |
| the same, four threads                     | `acq::op2M_U50k_D61_t4_nc1`                      | 4 MSa/s  | 605.8 (592.6–644.4)         | 2.42                     |

<!-- async-dsss-pool:pool:end -->

The pool's mean push carries its searcher's dwells: its fastest push is the
receivers' work alone, and its slowest is a dwell (the min and max in the
row). The bench's rounds are not a whole number of dwells, so the mean is
approximate to within one dwell's share. So a mean near 1x real time does not
say the pool keeps up: between runs the mean moves by that share while
the fastest push, the receivers' own work, holds still (a same-host,
interleaved comparison across two earlier runs of this record moved it under
1%, #2484). Read the fastest push for the receivers' cost and the slowest for
a dwell's.

### 9.3 What was measured (2026-11-01) — the pinned bench, before the one search

`native/benchmarks/async_dsss_pool/bench_async_dsss_pool_core.c`, built
Release (`-O3 -DNDEBUG`, native off) and run by
`make bench BENCH_ARGS="--c-only async_dsss_pool"` on a Snapdragon X2 machine
(aarch64, WSL2). The §1 point: the CCSDS default Gold code
(`dp_gold_create(934, 350, 567, 73, 10)`) at 5 Mcps, 3,000 sym/s, noise
from the shipped awgn at 11 MSa/s through one `RateConverter` to 10 MSa/s
inside the timed push, the receivers at `spc` 2, `code_only_s` 500/3000 and
`doppler_rate` 500, which gave D = 150 at both spans. One push is one
dwell, 337,590 input samples; 10 rounds after 2 lead dwells, the minimum
kept, every receiver asserted to have searched every sample. ns per input
sample, and the load at 11 MSa/s (1 is exactly real time):

<!-- async-dsss-pool:pool-bench-before:start -->

| search span, receivers, threads | bench row                    | ns a sample, min | load (1 = real time) |
| ------------------------------- | ---------------------------- | ---------------- | -------------------- |
| one tile (±2,444 Hz), 1, 1      | `push[native,n=1,threads=1]` | 37.13            | 0.41                 |
| one tile, 4, 1                  | `push[native,n=4,threads=1]` | 126.84           | 1.40                 |
| one tile, 4, 4                  | `push[native,n=4,threads=4]` | 101.79           | 1.12                 |
| ±50 kHz, 1, 1                   | `push[full,n=1,threads=1]`   | 317.22           | 3.49                 |
| ±50 kHz, 4, 1                   | `push[full,n=4,threads=1]`   | 1263.96          | 13.90                |

Run at `d431a56cd`, a commit on main, with this branch's bench uncommitted on top (a dirty tree), 2026-11-01 11:50 UTC (18 threads): it cannot be re-taken exactly (doppler#2735). Kept from its jm bench snapshot as `pool-bench-before.json`; the toolchain was not recorded.

<!-- async-dsss-pool:pool-bench-before:end -->

Four receivers cost 3.42 searches at one tile and 3.98 at ±50 kHz. An
earlier run of the same rows at one epoch deep (no `code_only_s`, D = 1)
gave 20.7, 60.8, 88.6, 121.2 and 450.8 ns, there four threads slower than
one; that run's output was not kept.

### 9.4 What was measured (2026-11-01) — where one search's time goes

Both tables in this section are transcribed from one interactive run whose
output was not kept, at the same pre-rebase commit as §9.3: unlike every
other table on this page they are not rendered from committed data, and
cannot be re-taken at that code (doppler#2735).

One receiver alone, the one-tile search of §9.3 (D = 150), no front end, fed
one dwell from Python on the Snapdragon X2 machine: 11.60 ms a dwell, 37.8 ns a
receiver sample. Under
`valgrind --tool=callgrind --toggle-collect=dp_async_dsss_receiver_steps`
the dwell is 205.0 M instructions; by function, exclusive:

| function                          | share | what it is                                          |
| --------------------------------- | ----- | --------------------------------------------------- |
| `passg`                           | 39.9% | pocketfft's generic pass: the factor 31 of 2,046    |
| `pass11`                          | 22.4% | the factor 11 of 2,046                              |
| `pass5f`, `pass3f`, `pass4f`, ... | ~21%  | the rest, mostly the 300-point slow-time transforms |
| `acq_tile_decide`                 | 4.1%  | the detection                                       |

The dwell runs about 600 code-period transforms (300 forward, 300 inverse)
and 2,046 slow-time transforms of 300 points. doppler's `FFT`, in place,
cf32, the best of five runs of 2,000:

| points | factors         | µs a transform | ns a point |
| ------ | --------------- | -------------- | ---------- |
| 2,046  | 2 · 3 · 11 · 31 | 9.89           | 4.83       |
| 2,048  | 2^11            | 1.99           | 0.97       |
| 2,100  | 2² · 3 · 5² · 7 | 5.72           | 2.72       |
| 2,058  | 2 · 3 · 7³      | 6.59           | 3.20       |
| 4,096  | 2^12            | 3.99           | 0.97       |
| 150    | 2 · 3 · 5²      | 0.42           | 2.78       |
| 160    | 2^5 · 5         | 0.26           | 1.61       |

### 9.5 What was measured (2026-11-01) — the pinned bench, one search

The same bench and rows as §9.3, after the controller took the one search
(#2731) and the decision pass's peak scan was cut: a pool of N idle
receivers runs one search, so the rows no longer scale with N.

<!-- async-dsss-pool:pool-bench:start -->

| search span, receivers, threads | bench row                    | ns a sample, min | load (1 = real time) |
| ------------------------------- | ---------------------------- | ---------------- | -------------------- |
| one tile (±2,444 Hz), 1, 1      | `push[native,n=1,threads=1]` | 27.31            | 0.30                 |
| one tile, 4, 1                  | `push[native,n=4,threads=1]` | 27.37            | 0.30                 |
| one tile, 4, 4                  | `push[native,n=4,threads=4]` | 27.43            | 0.30                 |
| ±50 kHz, 1, 1                   | `push[full,n=1,threads=1]`   | 174.92           | 1.92                 |
| ±50 kHz, 4, 1                   | `push[full,n=4,threads=1]`   | 174.86           | 1.92                 |

Run `make bench BENCH_ARGS="--c-only async_dsss_pool"` once the load fell under 2, rows kept by `record.py`, at `dbfc4736b`, no tracked change, 2026-11-02 01:06 UTC (18 threads), load 2.0 / 1.8; GNU 15.2.0; glibc 2.43; build Release, flags -O3 -DNDEBUG, native OFF. dbfc4736b is #2731's head before its round-3 review fixes, which touch no timed path (create-time checks, docs, a named padding field in former padding); rebase-merge rewrites the commit either way (doppler#2735).

<!-- async-dsss-pool:pool-bench:end -->

### 9.6 What was measured (2026-11-02) — the search fanned, or serial

Transcribed from one interactive A/B run, like §9.4, not rendered from
committed data; the harness source and every round's output are in
doppler#2744. A is the code #2731 merged: `acq_core.c` is byte-identical at
`230f72b29` on main (rebase-merged from `e031d1338`), and
`async_dsss_pool_core.c` differs only in the comment above
`build_workers`. A has the search serial. B is the same tree with the one
line reverted that makes it serial,
`dp_async_dsss_receiver_set_threads (s->search, threads)`, so the search
fans its tiles across the cores. Each library is `make build`'s
`libdoppler.a`, copied aside, and the harness is linked to each with the
`cc` line in doppler#2744. Both Release
`libdoppler.a`, linked to one scratch harness and run A B A B A B on
the Snapdragon X2 machine (18 threads): a pool of 4 receivers, all idle, fed 300-epoch
pushes of noise, the minimum of 3 pushes, in ns a sample; the cell is the
median of the three rounds.

| geometry         | pool threads | A, serial search | B, fanned search |
| ---------------- | ------------ | ---------------- | ---------------- |
| ±50 kHz, D = 150 | 1            | 190.7            | 195.4            |
| ±50 kHz, D = 150 | 0 (all)      | 194.0            | 286.7            |
| ±50 kHz, D = 1   | 0 (all)      | 44.8             | 352.6            |
| 3 tiles, D = 1   | 0 (all)      | 10.5             | 107.3            |

The pool's scene example (one-epoch pushes), B A B A, rebuilding the
extension each time: 12.96 and 13.65 s fanned, 8.09 and 8.10 s serial, the
figure byte for byte the same. At one pool thread the two are the same code,
and they read the same.

This harness is not §9.5's bench: one receiver against four, the bench's own
stimulus and build, so its 174.92 ns and this table's 190.7 are different
quantities, not a drift. It also corrects an earlier reading of the same
harness, taken once and not interleaved, before `dp_acq_set_threads` was
capped at `window_bins`: the fan won by 4% at D = 150 (204.7 against
196.2 ns). Why the fan loses now, and what a standalone engine's default
should be, is doppler#2744.

### 9.7 What was measured (2026-11-02) — the search fanned, on two machines

This entry corrects §9.6, which measured one machine. It is not rendered
from committed data: every row below is a table from the two-commit A/B tool (#2770,
K = 5, `BENCH_ARGS="--c-only async_dsss_pool"`, B / A of each side's best
pass) or an alternated timing of the pool's scene example, and both are in
#2773.

- **S** is main (`13d0cba44`) plus full-span pool rows at 2, 4, 8 and all
    threads, with the search serial.
- **R** is S with the search on the pool's requested count, capped at one
    worker a tile. It is what #2773 ships.

| workload                                          | bench box (`cachyos-x8664-ai465`, bare metal) R / S | WSL2 dev box R / S                           |
| ------------------------------------------------- | --------------------------------------------------- | -------------------------------------------- |
| pool, ±50 kHz (21 tiles), 2 / 4 / 8 threads       | 0.580 / 0.399 / 0.349                               | 0.664 / 0.708 / 0.807                        |
| pool, ±50 kHz, all cores                          | 0.347                                               | **1.271**                                    |
| pool, any row at 1 thread                         | TIE                                                 | TIE                                          |
| scene example (±5 kHz, 5 tiles, one-epoch pushes) | 0.96 (6.79–7.04 s against 7.10–7.44 s)              | **≈1.8** (12.92–13.80 s against 7.07–7.57 s) |

**One epoch deep (D = 1).** The same pair with the pool bench at D = 1 (no
code-only window, no rate), K = 5. Each push is one epoch, so each wake-up
hands out one lag inverse a tile.

| D = 1 workload                 | bench box R / S | WSL2 R / S        |
| ------------------------------ | --------------- | ----------------- |
| pool, ±50 kHz, 4 / all threads | 0.473 / 0.466   | **1.867 / 5.165** |
| pool, 3 tiles, 4 / all threads | 0.841 / 0.854   | **3.527 / 3.257** |
| pool, any row at 1 thread      | TIE             | TIE               |

**What it changes.** §9.6's "the fan loses" was one machine's answer. On
bare metal the fan wins on every row and on the scene. On WSL2 it wins at 2
to 8 workers on the full span, but loses where each wake-up hands out
little work: the per-epoch stage, one lag inverse a tile, on the scene, at
all cores, and at D = 1, by up to 5.2×. With the D = 1 rows in view, the
owner held R (2026-11-02) for #2775's rule per stage: fan the heavy
block-end column stage, and keep the per-epoch stage serial.

**A cap on tile count was measured and rejected.** C is R with at most one
worker per 4 tiles in `dp_acq_set_threads`:

- it fixed WSL2: all cores 0.702, the scene tied;
- but acq's own rows lost: `op5M_U5k_D150_t4_nc1` went **1.696×** slower
    (3 tiles, D = 150, now serial) and `op5M_U50k_D150_t8_nc1` 1.019×.

The work per tile, not the tile count, decides the fan. That is #2775's
proposal, a rule per stage.

**A caution for WSL2 verdicts.** On WSL2, rows whose code is the same on
both sides read up to 6.5% apart. That is a checkout bias above
the A/B tool's 1% floor (doppler#2769), so WSL2 is read here only for
the large effects.

### 9.8 What was measured (2026-11-03) — the per-epoch fan, by caller

This entry corrects §9.7's last finding: neither the tile count nor the work
per tile decides the per-epoch fan. The same workload gets opposite verdicts
on the two machines. From §9.7's own rows and #2775's split:

| workload                                | tiles a worker | bench box                          | WSL2       |
| --------------------------------------- | -------------- | ---------------------------------- | ---------- |
| acq `op5M_U5k_D150_t4_nc1`, inline      | 1              | **1.191×** (split), **1.696×** (C) | 0.555      |
| pool, 3 tiles, D = 1, 4 threads, fanned | 1              | 0.841                              | **3.527×** |
| pool, ±50 kHz, D = 1, 4 threads, fanned | 5.25           | 0.473                              | **1.867×** |

Bare metal wants the fan at one tile a worker, and WSL2 refuses it at five.
What separates them is the host's wake-up cost, which no rule over the
workload can see (doppler#2778 proposes measuring it).

So the fan is the caller's: `dp_acq_state_t.epoch_fan`, on by default. A
standalone `acq` fans every stage, as before. The pool clears it on its
search, which then runs its once-an-epoch stages inline and fans its
once-a-block ones only at D > 1. `make bench-ab` against main at
`140c7e1df`, B / A of each side's best pass:

| workload                                    | bench box, K = 5 then K = 7 | WSL2, K = 5 then K = 7 |
| ------------------------------------------- | --------------------------- | ---------------------- |
| pool, ±50 kHz, D = 150, 2 / 4 / all threads | 0.681 / 0.544 / 0.521       | 0.660 / 0.532 / 0.472  |
| pool, 3 tiles, D = 150, all threads         | 0.707                       | 0.800                  |
| pool, every D = 1 row                       | TIE (0.988–0.999)           | TIE or FASTER          |
| acq, every row                              | TIE or FASTER, both runs    | see below              |

The bench box's one flag, `native_nc90` at 1.012 on a 1% band, read 1.005
on the rerun. WSL2 flagged a different acq row on each run
(`op2M_U50k_D60_t4_nc1` 1.075 and `op5M_U5k_D150_t4_nc1` 1.076, then
`op5M_U50k_D150_t8_nc1` 1.090, which had read 0.970), and none twice. A
standalone engine runs main's stages, and `dp_acq_state_t` keeps its size
and every offset (`epoch_fan` fills the padding after `threads`), so only
code layout moved. The owner ruled on repeats: a WSL2 row blocks only when
it is slower twice.

The pool's code is the split's, so the scene timing is §9.7's split run on
the same code: tied on the bench box (7.09–7.46 s), 0.96–0.98 on WSL2.

______________________________________________________________________

### 12.1 What was measured (2026-09-02) — step 8, the budget

Three component benches gained operating-point rows and were run on an
8-core build box, one core, minimum of rounds (`bench_ddc_core`,
`bench_acq_core`, `bench_async_dsss_receiver_core`; `make bench` runs all
three; the rows are `rate=0.77`, `op5M_*`/`op2M_*` and `*,op5M`):

| stage                                   | ns per sample      | of one core, operating | of one core, 30 MSa/s floor |
| --------------------------------------- | ------------------ | ---------------------- | --------------------------- |
| front-end DDC, 13 → 10 MSa/s            | **13.6** per input | 0.18                   | 0.41                        |
| searcher, 5 Mcps, ±50 kHz, **21** tiles | **214** per output | **2.14**               | 4.9                         |
| searcher, 2 Mcps, ±50 kHz, **53** tiles | **523** per output | **2.09**               | 4.8                         |
| searcher, 5 Mcps, ±5 kHz, 3 tiles       | 36 per output      | 0.36                   | 0.83                        |
| searcher, 2 Mcps, ±5 kHz, 7 tiles       | 75 per output      | 0.30                   | 0.69                        |
| one receiver, tracking (warm), 5 Mcps   | **44** per output  | 0.44                   | 1.0                         |
| one receiver, cold (search + refine)    | 89 per output      | —                      | —                           |

Seven things this settles, and one it corrects:

- **The arbitrary-ratio front end is 4.2× the integer cascades** — 13.6 ns
    against 2.4–4.0 for rates 0.05–0.5 — so choosing 13 MSa/s to force it
    (§6.4) priced the front end at its real cost; it is still under a fifth
    of a core at the operating point.
- **The searcher over ±50 kHz does not fit on one core at any chip rate:
    2.1× real time at both ends of the range.** Its cost is ~10 ns per tile
    per output sample, and the tile count rises exactly as the rate falls,
    so the tile-samples per second — and the core count — are the same at 2
    and 5 Mcps. That confirms §6.4's arithmetic and turns its third bullet
    into a requirement: **the tiles must be partitioned across cores**,
    three at the operating point, five at the floor, before any margin.
    The tiles are independent inverse FFTs off one shared forward FFT, so
    the split is either inside the engine (a parallel-for over tiles per
    epoch, which keeps one forward FFT) or across engines each given a slice
    of the uncertainty (which repeats the forward FFT per slice but needs
    no threading inside the engine and matches the "processes as needed"
    shape of §1.1). **Measured, the same day:** one engine over a third of
    ±50 kHz (`op5M_U17k`, 7 tiles; `op2M_U17k`, 19) costs 75 and 192 ns
    per output sample, so three of them are 225 and 576 against the single
    engine's 213 and 520 — **6% and 11% for the slice**, the forward FFT
    repeated per slice being worth about one tile. **Superseded
    (2026-09-03): the split is a roll per thread inside the engine, on
    persistent workers** — see the bullet below §2.3 and §8.2. The slice
    was the shape to take while the only parallel-for created its workers
    per call at ~15 µs each (`burst-bank.md` §10.4) against a 205–512 µs
    epoch — 25–60% of the work for eight workers. A persistent pool pays
    that once.
- **Doppler pre-compensation is worth 6–7× on the searcher** — 0.36 and
    0.30 of a core over ±5 kHz — and nothing on anyone else. With it the
    searcher fits on one core with room; without it the partition above is
    mandatory.
- **One tracking receiver is 0.44 of a core, and receivers add.** The
    pool of twelve is 5.3 cores at the operating point and 12 at the floor
    — the largest single line in the budget. Run as concurrent processes on
    the 8-core box, the warm row went from 43 ns alone to 46 with four
    running and 46–55 with eight (the top of that spread is the core the
    operating system was also using), so **cores add nearly linearly** for
    the receivers and the memory system is not the limit at this scale.
- **The population, one process, ±50 kHz, 5 Mcps: about 7.6 cores** at
    the operating point (0.18 + 2.14 + 12 × 0.44), **17.5 at the floor**;
    with pre-compensation 5.8 and 13.4. At the 2× margin §6.4 asks for,
    that is 15 and 35 cores without pre-compensation, 12 and 27 with. The
    server "will have a lot"; this is what a lot means.
- **Correction:** the engine's tile rule gives **21** tiles at 5 Mcps over
    ±50 kHz, not the 23 this page derived from `burst-bank.md`'s channel
    formula; the table in §6.1 now carries the engine's number. Nothing
    else moved.

\*Note, 2026-10-17 (bf0926ee1, #2398): the bench's receiver rows (warm 44 ns, cold
89 ns) and the `op5M` rows were cut, so the `*,op5M` rows above no longer exist. The
current population budget is in the parallel record, §6–§7.

\*Note, 2026-10-17: §1.1 is not a section of the design page; the "processes as
needed" shape named here is the engine's parallel-for (§2.3).

Not measured here: the searcher with the peak list (it does not exist;
the pick is one pass over the surface and will not move the ~10 ns per
tile), a replica subtraction (no replica output yet), and the whole
population as one run with its detection count beside the rate — that
needs the orchestrator, and is what step 8 still owes.

### 12.2 What was measured (2026-09-02) — step 1, the floor

`native/validation/acq_emitter_floor.c` (`make validate-c`; its `--check`
is in the C suite): one emitter rendered by the shipped continuous-DSSS
synth (`wfm_synth`, the generator wfmgen uses) on the engine's own
single-look surface at the operating point, ±50 kHz, Gold-1023 (CCSDS
#365), read back from `mag_buf` after the dwell and binned outside the
one-tile × one-chip exclusion zone. Everything in dB below the emitter's
peak:

| emitter                            | same tile, other lags               | worst cell, any tile                                                 | **worst cell at another code phase**   | CFAR reference |
| ---------------------------------- | ----------------------------------- | -------------------------------------------------------------------- | -------------------------------------- | -------------- |
| tile-centred, no data transition   | **−23.9** (the Gold bound, exactly) | −21.0 (far tiles)                                                    | **−21.0**                              | −32.9          |
| centred, a transition in the epoch | −18.7                               | **0.0** — an equal twin two tiles away; the reported tile is one off | **−16.0**                              | −28.8          |
| half a tile off centre, no data    | −18.2                               | −9.5 (two tiles away)                                                | **−16.1**                              | −28.8          |
| half a tile off, a transition      | −14.6                               | **0.0** — twins two *and* three-plus tiles away                      | **−12.8** (5 Mcps), **−11.9** (2 Mcps) | −25.2          |

\*Note, 2026-11-01 (#2731): since the padded lag grid (#2731's
`feat(acq,dsss)!` commit) the surface is read on 2,048 columns of the
2,046-sample period, and the first row's same-tile floor reads **−23.2**,
not the Gold −23.9: between samples the zero-padded interpolation reads
above the sampled bound. The `--check` now holds every off-zone cell of the
emitter's tile and the two beside it under the engine's per-cell model
(`dp_acq_sidelobe_ratio()`), on rule 2's scale: least margin +0.65 dB
centred and +0.61 dB half a tile off, over 6,129 cells each. With a data
transition in the epoch the model, one clean period, does not bound the
surface (a cell reads 20.4 dB above it; doppler#2734). It pins the floor at
−23.19 ± 0.3 dB as a regression pin. The table above is the 2026-09-02 run
on whole samples.

The two chip rates agree to 0.1 dB except in the last row, where the
lower rate's narrower tiles spread the split emitter further. With noise,
one strong emitter moves the CFAR reference by 0.18 dB at 55 dB-Hz and by
nothing measurable at 45 and 40.

Four things this settles:

- **The design number is −13 dB, not −24.** The Gold bound holds exactly
    where it applies — full period, zero Doppler, no data — and that is the
    spot check. But the searcher looks at every epoch, an emitter's data
    puts a transition in 55% of them at 1.8 epochs per symbol, and it sits
    anywhere in its tile; in those cases the worst cell at *another code
    phase* is 16 dB down, and with both at once 12 to 13 dB. So a second
    emitter more than about 13 dB weaker than the strongest, less the
    detection margin, is under the strong one's floor and is the
    cancellation branch's (§9); §6.3's fork is at −13 dB.
- **One emitter can make more than one peak, and tile distance does not
    bound it.** A transition in the epoch splits an emitter into equal
    twins, two tiles apart when centred and three or more when it is also
    off centre; a half-tile offset alone puts a −9.5 dB sidelobe two tiles
    away. Every one of them is at the emitter's own code phase. The peak
    list therefore needs a rule beside the zone that keys on **code
    phase**, not tile distance: a peak within one chip of an already-listed
    peak's code phase is a candidate twin. Two real emitters *can* share a
    code phase at different Dopplers, so the twin is not dropped on one
    epoch — it is held, and the next epochs decide: a twin moves with the
    transition's position and vanishes in the emitter's data-free window,
    a real emitter stays put. That is a two-epoch rule, and it belongs in
    §7.1.
- **The reference does not hide the weak emitter; the sidelobes do.** A
    strong emitter leaves the CFAR reference where the noise put it, so a
    weak emitter's gate is unchanged; what stops it being a peak is the
    strong one's cells standing over it. That is why removing the strong
    emitter (cancellation) is the only fix on that branch, as §6.3 argued.
- **Where the peak list is taken matters.** In an emitter's own data-free
    window the *other* emitters are still carrying data, so −13 to −16 dB
    is the operating floor everywhere; the data-free window buys the
    emitter its own clean, single peak, not a clean surface.

### 12.3 What was measured (2026-09-02) — step 6, the release

`native/validation/async_dsss_receiver_release.c` (`make validate-c`; its
`--check` is in the C suite): the receiver as built, tracking one emitter
from the shipped continuous-DSSS synth at the operating point (5 Mcps,
2700 sym/s asynchronous BPSK, PRBS data) with the shipped `awgn` at two
C/N0s, fed one epoch (0.2 ms) at a time with both lock flags read after
every block. Once tracking with symbol lock held for 200 blocks, one event
per trial; 30 trials per event, 10 of 3 s for the on-time.

| C/N0 (Es/N0)       | event           | code lock off                   | symbol lock off            | both off                    | back by 1.5 s (code / symbol) |
| ------------------ | --------------- | ------------------------------- | -------------------------- | --------------------------- | ----------------------------- |
| 45 dB-Hz (10.7 dB) | switch-off      | 1.8 ms                          | 25 ms (max 38)             | 25 ms, stays off            | 0 / 0 of 30                   |
|                    | 10 dB fade, 1 s | 1.8 ms                          | 44 ms (max 83)             | for 0.99 s                  | 30 / 29                       |
|                    | 20 dB fade, 1 s | 1.8 ms                          | 26 ms                      | for 1.47 s                  | 29 / 27                       |
|                    | π/2 phase step  | 164 ms median, 783 max          | held in 29 of 30           | never                       | 29 / 30                       |
|                    | nothing, 30 s   | off 0.6% of blocks, 79 dips     | never                      | never                       |                               |
| 40 dB-Hz (5.7 dB)  | switch-off      | already off                     | 20 ms (max 34)             | 20 ms, stays off            | 0 / 0                         |
|                    | 10 dB fade, 1 s | already off                     | 22 ms                      | for 1.09 s                  | 0 / 23                        |
|                    | 20 dB fade, 1 s | already off                     | 20 ms                      | for 1.48 s                  | 2 / 17                        |
|                    | π/2 phase step  | already off                     | 9 ms, held in 17 of 30     | ≤ 52 ms                     | 2 / 30                        |
|                    | nothing, 27 s   | off **96%** of blocks, 466 dips | 0.5% of blocks, 4 episodes | 0.5%, longest run **36 ms** |                               |

What it settles, and what it overturned:

- **Code lock is not a presence flag.** At Es/N0 10.7 dB it dips for a
    block or two three times a second on a healthy signal; at 5.7 dB it is
    off 96% of the time while the receiver is tracking and decoding. It
    drops on a 10 dB fade in the same 2 ms as on a switch-off, and a phase
    step that symbol lock rides takes it down 160 ms later. It is the
    `Dll`'s per-decision CFAR flag on prompt power, and it does exactly
    that. The page's original rule — release on code lock — would have
    released on every fade and, near the floor, continuously.
- **Symbol lock is the stable one.** Never a dip in 30 s at 10.7 dB; four
    episodes in 27 s at 5.7 dB, the longest 36 ms. It drops 20–45 ms after
    a switch-off or the start of a fade, and stays down for the fade's
    length.
- **The rule is both flags down for longer than the fade.** A switch-off
    holds both down indefinitely; a 1 s fade holds both down for 1.0–1.5 s
    and then brings them back at 10.7 dB (less reliably at 5.7 dB, where
    symbol lock returned in 17–23 of 30 within the watch); a healthy
    signal's longest both-down run is 36–52 ms. Two seconds separates
    those with a margin of forty on the healthy side and two on the fade
    side, and costs under 1% of the shortest on-time. The confirm
    interval is a time, and the fade sets it — not a verify count.
- **The replica's gate is symbol lock.** A gate on code lock would drop
    the replica, and raise the searcher's floor, three times a second.
- **A recovered receiver is the same assignment.** After a fade both
    flags return on the same receiver with the same code phase — the
    emitter never restarted — so a release that fires during a fade would
    hand a fresh receiver an emitter one is already tracking. That is the
    false release the interval is sized against.

**After the fix (§3.7, §12.4) — the same sweep, the receiver's detector
sized and symbol-aided:**

| C/N0 (Es/N0)       | event           | code lock off        | symbol lock off            | both off         | back by 1.5 s (code / symbol) |
| ------------------ | --------------- | -------------------- | -------------------------- | ---------------- | ----------------------------- |
| 45 dB-Hz (10.7 dB) | switch-off      | **3.5 ms** (max 4.3) | 25 ms                      | 25 ms, stays off | 0 / 0 of 30                   |
|                    | 10 dB fade, 1 s | 3.7 ms               | 44 ms                      | for 0.56 s       | **30** / 29                   |
|                    | 20 dB fade, 1 s | 3.5 ms               | 26 ms                      | for 1.12 s       | 29 / 27                       |
|                    | π/2 phase step  | **held, 30 of 30**   | held in 29 of 30           | never            | 30 / 30                       |
|                    | nothing, 30 s   | **never**            | never                      | never            |                               |
| 40 dB-Hz (5.7 dB)  | switch-off      | **11.5 ms** (max 15) | 20 ms                      | 20 ms, stays off | 0 / 0                         |
|                    | 10 dB fade, 1 s | 12 ms                | 22 ms                      | for 0.99 s       | **30** / 23                   |
|                    | 20 dB fade, 1 s | 11.5 ms              | 20 ms                      | for 1.48 s       | 24 / 17                       |
|                    | π/2 phase step  | **held, 30 of 30**   | 9 ms, held in 17 of 30     | never            | 30 / 30                       |
|                    | nothing, 27 s   | **never**            | 0.5% of blocks, 4 episodes | never            |                               |

Code lock is the presence flag the page first wanted, once its looks are
sized and symbol-aligned: off within 4 ms of a switch-off at 10.7 dB and
12 ms at the floor, held through a phase step in every trial, back after
every fade at 10.7 dB and after 24 of 30 deep fades at the floor, and not
one dip in 57 s of on-time across both C/N0s. Symbol lock is now the one
that moves on a carrier disturbance. The rule of §10 keeps its shape —
both flags down for longer than the fade — because a fade still takes both
down for its duration; what the fix buys is a clock that starts within
milliseconds of a real loss and never starts on a healthy signal.

Not measured yet: the false-release
rate over a whole on-time — the 15-minute maximum of §6.1 — rather than
half a minute (the both-down rate at 5.7 dB is 0.5% of blocks in runs of
tens of milliseconds; whether a run ever reaches seconds is what fifteen
minutes would say), and any of this on the hand-off-mode receiver, which
does not exist.

\*Note, 2026-10-17: the fix is 0b49f4b9b (feat(dll): symbol-period-aided lock looks,
and the receiver sizes its detector). The two tables above are the sweep before and
after it; the rule of §10 was measured on the post-fix table.

**Measured again, from drawn starts (2026-12-24).** Every trial above began
its emitter at the first sample of a code period and of a symbol, a phase the
search's grid hits exactly, so no trial had a hand-over error. The starts are
now drawn over 100 symbols and the crossing neighbor sends its own payload.
On the receiver as it was, many fades did not come back. As shipped they all
do when the receiver is told its carrier, and most do not when it is not told
([§12.34](#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds)).
Back by 1.5 s, code / symbol, of 30:

| C/N0 (Es/N0)       | event           | before, not told | #4055's first hold, not told | shipped, told | shipped, not told |
| ------------------ | --------------- | ---------------- | ---------------------------- | ------------- | ----------------- |
| 45 dB-Hz (10.7 dB) | 10 dB fade, 1 s | 19 / 19          | 30 / 30                      | **30 / 30**   | 11 / 11           |
|                    | 20 dB fade, 1 s | 15 / 15          | 30 / 30                      | **30 / 30**   | 12 / 12           |
| 40 dB-Hz (5.7 dB)  | 10 dB fade, 1 s | 11 / 11          | 30 / 30                      | **30 / 30**   | 11 / 11           |
|                    | 20 dB fade, 1 s | 11 / 11          | 30 / 30                      | **30 / 30**   | 10 / 10           |

[#4055](https://github.com/doppler-dsp/doppler/issues/4055)'s first hold kept
the seed's code rate until the loop had settled. This emitter has no Doppler
and an exact clock, so the seed's rate is the right one, and every fade came
back. A real clock is off, and there that hold lost more than it saved, so a
receiver that is not told its carrier holds its loop's own rate
([#4090](https://github.com/doppler-dsp/doppler/issues/4090)). These fades
start soon after the lock, while that rate still swings. The "before" column
is the receiver just before #4055's fix, not a release. Against the
release before it (22cff8a82), on the same input samples and about 1,000 seeds
a cell, the untold receiver at 19e2a8034 brings back 1,240 of 3,996 of these
fades, where the release brought back 1,665
([#4103](https://github.com/doppler-dsp/doppler/issues/4103)). The full table of
`validate_async_dsss_receiver_release` prints both cases; `--check` holds the
one with the carrier.

The other events were the same trial for trial before and with that first hold:

| C/N0 (Es/N0)       | event         | code lock off    | symbol lock off     | both off         | back (code / symbol) |
| ------------------ | ------------- | ---------------- | ------------------- | ---------------- | -------------------- |
| 45 dB-Hz (10.7 dB) | switch-off    | 3.3 ms (max 4.3) | 30 ms (max 50)      | 30 ms, stays off | 0 / 0 of 30          |
|                    | pi/2 step     | held, 30 of 30   | held in 20 of 30    | never            | 30 / 30              |
|                    | live crossing | held, 26 of 30   | held in 13 of 30    | run 2.3 ms       | 30 / 27              |
|                    | nothing, 30 s | never            | never               | never            |                      |
| 40 dB-Hz (5.7 dB)  | switch-off    | 10.8 ms (max 15) | 23 ms (max 42)      | 23 ms, stays off | 0 / 0 of 30          |
|                    | pi/2 step     | held, 30 of 30   | 10 ms, held in none | never            | 30 / 30              |
|                    | live crossing | held, 16 of 30   | held in 5 of 30     | run 4.8 s        | 28 / 21              |
|                    | nothing, 30 s | never            | never               | never            |                      |

### 12.4 What was measured (2026-09-02) — the DLL's telemetry, and the aid

The receiver's DLL alone (`bn 0.002, segments 4`), fed the shipped synth's
continuous DSSS at the operating point with a `Telemetry` context attached
(`receiver_lock_demo.py`'s pattern), 2 s per run; `code.lock` against its
threshold, `code.locked`, the discriminator and the tracked rate, for three
detectors on the same signal
(`src/doppler/dsss/tests/characterization/dll_lock/`):

| Es/N0   | detector                        | per-look Es/N0 | looks  | R vs eta       | miss per decision | off     | drops per s | code rate |
| ------- | ------------------------------- | -------------- | ------ | -------------- | ----------------- | ------- | ----------- | --------- |
| 10.7 dB | 20 partials (default)           | 2.1 dB         | 20     | 9.5 vs 8.7     | 5.1%              | 1.4%    | 4.5         | 1.000000  |
|         | partials sized (`det_n_noncoh`) | 2.1 dB         | 25     | above          | 1.7%              | 0.4%    | 1.0         | 1.000000  |
|         | **symbol-aided, sized**         | 10.7 dB        | **3**  | well above     | **0.0%**          | 0.1%    | **0**       | 1.000000  |
| 5.7 dB  | 20 partials (default)           | −2.9 dB        | 20     | **7.5 vs 8.7** | 86%               | **97%** | 11          | 1.000000  |
|         | partials sized                  | −2.9 dB        | 161    | 22 vs 20       | 2.2%              | 1.6%    | 0.5         | 1.000000  |
|         | **symbol-aided, sized**         | 5.7 dB         | **10** | well above     | **0.4%**          | 0.2%    | **0**       | 1.000000  |

What it settles:

- **The loop was never the problem.** In every run the tracked code rate
    is 1.000000 within 3 ppm and the discriminator is zero-mean with no
    drift, including the run where the flag read "unlocked" 97% of the
    time. §12.3's chatter and 96% were the detector's default integration
    — 20 quarter-epoch partials, 1 ms, sized for nothing — sitting under
    its own threshold at the floor and grazing it at 10.7 dB.
- **Sizing alone fixes the 96%; the aid fixes the margin.** Sized
    partials need 161 looks at the floor and still miss 2% of decisions;
    the symbol-aided look needs 10 and misses 0.4%, with the statistic
    well clear of its threshold at both C/N0s and no drop in 2 s.
- **The hysteresis is now a budget.** At the aided miss rate,
    `det_verify_count(0.01, 1e-6)` gives three consecutive misses to drop,
    which the receiver sets; at two, the floor's 0.4% would have produced
    a false drop about every four minutes of decisions.
- **What this does to the release rule (§10).** Code lock is a usable
    presence flag again — §12.3's post-fix sweep shows it off within 4–12
    ms of a switch-off, held through a phase step in every trial, and not
    dipping once in 57 s of on-time. The both-flags-down rule stands
    because a fade still takes any CFAR flag down for its duration; what
    changes is that the "both down" clock now starts within milliseconds
    of a real loss and never on a healthy signal.

\*Note, 2026-10-17: the characterization's README re-runs this table; its symbol-aided
look at 40 dB-Hz misses 1.0% of decisions, against the 0.4% above.

### 12.5 What was measured (2026-09-02) — the discriminator on the aided window

`native/validation/dll_aid_jitter.c` (`make validate-c`; its `--check` is
in the C suite): the receiver's DLL alone (`bn 0.002`, half-chip spacing,
four partials per epoch) fed the shipped synth's continuous DSSS at the
operating point with the shipped `awgn`, one epoch per call, its tracked
code phase against the generator's after every block; the per-epoch
look-back and the symbol-aided window on the same stream. One seed per
cell, 12 000 epochs measured after 3 000 settling, so a ratio is good to
about 8%.

| C/N0 (Es/N0) | jitter, per-epoch | jitter, aided | ratio | pull-in from 0.25 / 0.5 / 0.75 chip, per-epoch | aided           |
| ------------ | ----------------- | ------------- | ----- | ---------------------------------------------- | --------------- |
| 50 (15.7 dB) | 0.0078 chips      | 0.0062        | 0.79  |                                                |                 |
| 45 (10.7 dB) | 0.0132            | 0.0136        | 1.03  | 179 / 234 / 251 ms, 10 of 10 each              | 145 / 202 / 222 |
| 42 (7.7 dB)  | 0.0173            | 0.0225        | 1.30  |                                                |                 |
| 40 (5.7 dB)  | 0.0208            | 0.0289        | 1.39  | 249 / 298 / 328 ms, 10 of 10 each              | 204 / 238 / 258 |
| 38 (3.7 dB)  | 0.0341            | 0.0371        | 1.09  |                                                |                 |
| 36 (1.7 dB)  | 0.0421            | 0.0524        | 1.25  |                                                |                 |
| 34 (−0.3 dB) | 0.0606            | 0.0650        | 1.07  |                                                |                 |

Neither loop lost the code in any cell, and both read a code rate of
1.000000. Both discriminators zero at the same code phase (−0.004 chips,
clean, both).

What it settles:

- **Above 45 dB-Hz the aided loop is tighter, and the reason is the
    look-back.** On a data-free stream the per-epoch loop reads 0.0060
    chips at 50 dB-Hz; with data, 0.0088. Its handling of the transitions
    — a window borrowed from the previous epoch at the previous phase, and
    a transition in the first partial that no candidate can exclude — is
    what sets its jitter there. The aided window pays nothing for the data.
- **At the floor the noise sets the jitter, and the aided window's unused
    partials cost.** The window is six of the 7.24 partials a symbol
    spans; the transition partial and the slack are left out. With the
    hypothesis pinned at the truth the aided loop reads 0.025 chips at 40
    dB-Hz, with its own argmax 0.027–0.030, the per-epoch loop 0.022. A
    power EMA four times longer, or a window one partial shorter, moves
    it by less than the trial spread; a hypothesis a partial off reads
    0.04–0.06. So the loss is the window, not its choice.
- **Pull-in is 15–20% faster in every cell**, and the loop gain is the
    same: under a 100 ppm code-rate step the two modes' integrators agree
    to under 1% of the step mid-transient (`test_dll_core.c` §6c), where a
    filter left at its per-epoch gains reads 1.8× slower.
- **What it means for the receiver: hundredths of a chip either way.** A
    0.03-chip RMS code error is under 0.1 dB of despreading loss. The
    receiver keeps the one declaration — the symbol period aids the looks
    and the loop — and the number to beat, should this be revisited, is
    0.022 chips at 40 dB-Hz.

### 12.6 What was measured (2026-09-02) — steps 2–4, the peak list

`native/validation/acq_peak_list.c` (`make validate-c`; its `--check` is
in the C suite): the continuous engine at 5 Mcps, ±50 kHz (21 tiles),
sized by its own physics at a design C/N0 (15 looks per dwell at 45
dB-Hz), one shipped synth per emitter with PRBS data at 2700 sym/s, the
shipped `awgn` at the strong emitter's C/N0, `max_peaks = 4`; 200 scenes
per cell, two dwells each and the second scored, since the two-epoch rule
lists a same-code-phase emitter from the second dwell on.

**Step 2, separability** (two equal emitters at 45 dB-Hz; P(both listed)):

| Δτ \\ Δf | 0.5 tile | 1 tile | 2 tiles | 4 tiles |
| -------- | -------- | ------ | ------- | ------- |
| 0.5 chip | 0.00     | 0.00   | 1.00    | 1.00    |
| 1 chip   | 0.00     | 0.07   | 1.00    | 1.00    |
| 2 chips  | 0.95     | 1.00   | 1.00    | 1.00    |
| 4 chips  | 0.94     | 1.00   | 1.00    | 1.00    |

Inside one tile and one chip the two are one peak, as §7.1 says the zone
makes them; outside it both are listed in every dwell, including the
same-code-phase pairs the twin rule holds for one dwell. Half a tile off
costs 5%, the straddle. Every listed peak was on its emitter's tile and
within a chip of its code phase; no false peak in 3 200 dwells.

**Step 3, the knee** (strong emitter fixed, weak stepped down 4 tiles and
100 chips away, the engine sized at the *weak* emitter's C/N0 so the floor
decides rather than the sizing; the weak emitter alone as the control):

| strong   | spread | weak C/N0 | looks  | P(weak, with strong) | P(weak alone) |
| -------- | ------ | --------- | ------ | -------------------- | ------------- |
| 55 dB-Hz | 3–15   | 52–40     | 2–88   | 0.98–1.00            | 1.00          |
|          | 18     | 37        | 256    | 1.00                 | 1.00          |
|          | **21** | 34        | 256    | **0.12**             | 0.66          |
|          | 24     | 31        | 256    | 0.00                 | 0.03          |
| 45 dB-Hz | 0–9    | 45–36     | 15–256 | 1.00                 | 0.99–1.00     |
|          | 12     | 33        | 256    | 0.24                 | 0.27          |
|          | 15     | 30        | 256    | 0.01                 | 0.00          |

The knee is where the two curves part: at a 55 dB-Hz strong emitter,
between 18 and 21 dB of spread — deeper than §12.2's −13 to −16 dB
single-look floor, because the non-coherent sum favours the weak
emitter's consistent peak over the strong one's data-dependent sidelobes.
At 45 dB-Hz the weak emitter is noise-limited before the floor reaches
it: the two curves fall together from 12 dB, and no floor-limited miss is
seen down to 33 dB-Hz. The fork of §6.3 stays at −13 dB as the single-look
worst case; a receiver that integrates buys a few dB past it.

**Step 4, pfa under the list** (pure noise, engine sized at 45 dB-Hz,
configured pfa 1e-2, 20 000 dwells): reported dwells 0.0091 / 0.0102 /
0.0085 at `max_peaks` 1 / 4 / 8, one peak per reported dwell — the list
does not change the false-alarm rate, and on the same noise the same
dwells report at 1 and at 4 (the `--check` pins that). With one strong
emitter present at 45 dB-Hz, false peaks at other code phases run at
0.0005 per dwell, the configured 1e-3 pfa or under; the emitter is listed
in 2 000 of 2 000 dwells with no twin listed.

**What it settles, and the one thing it raised:**

- The zone is the resolution and costs nothing outside it; the twin rule
    costs one dwell for a real same-code-phase emitter and nothing else.
- The rule's table must carry every pick of the previous dwell, listed or
    held: two equal emitters at one code phase swap places as the
    strongest, and holding only the held ones listed both in 30% of dwells
    (measured before the fix; 100% after).
- **Under long non-coherent integration a strong emitter's same-code-phase
    sidelobes persist and pass the rule.** At 256 looks (52 ms) a 55 dB-Hz
    emitter lists 1.8 twins per dwell at its own code phase on other tiles:
    the sum averages the data-free window away, so "still there next
    dwell" no longer separates a twin from a second emitter. A power
    rule would — a same-code-phase peak more than the floor below its
    parent is the parent's, and an emitter that far under is the
    cancellation branch's anyway (§6.3) — and it is open
    ([#1190](https://github.com/doppler-dsp/doppler/issues/1191)). At the
    operating point's 15 looks no twin was listed in 2 000 dwells.

\*Correction, 2026-10-17: the link above names #1191, the power rule. #1190 is the
blob-guard fix, which the link text carried in error. The issue is still open.

______________________________________________________________________

### 12.7 What was measured (2026-09-05) — step 11, the block-coherent searcher

`native/validation/acq_block_coherent.c` (`make validate-c`; its `--check`
is in the C suite): the continuous engine with the depth its window buys —
813 whole code-only epochs at 5 Mcps and 324 at 2 (§2.1), the rate bound
of 500 Hz/s deciding: **D = 154 and 61**, a **31.7 Hz row** — over ±50 kHz
(21 and 53 tiles), one emitter from the shipped synth at tile 5 plus a
quarter row, sized for one look, the surface read back through §2.4's
tap in the gate's own units. Everything in dB below the emitter's peak,
cells outside the exclusion zone, by Doppler-row distance; `other` is
the worst cell at another code phase.

**The floor and the straddles** (clean, 5 Mcps; 2 Mcps agrees to 1 dB):

| block                       | peak/gate  | `conc` | row 1 | row 2    | row 3+ | **other** |
| --------------------------- | ---------- | ------ | ----- | -------- | ------ | --------- |
| aligned — pure code         | 1874 / 5.4 | 0.92   | −14.0 | −16.9    | −20.8  | **−21.0** |
| one transition mid-block    | 1121 / 5.4 | 0.49   | −5.8  | **−0.0** | −11.4  | −20.9     |
| PRBS data, the whole block  | 106 / 5.4  | 0.04   | −1.1  | −2.9     | −0.0   | −20.5     |
| the window's edge mid-block | 420 / 5.4  | 0.43   | −10.1 | −8.2     | −8.2   | −20.9     |

Five things this settles:

- **The aligned block gives the transition-free floor, −21 dB at another
    code phase** — the number §12.7 expected, and 8 dB below the −13
    the single-look surface has under data (§12.2). Inside the emitter's own
    column the slow-time transform's rectangular window puts its first
    sidelobe at −14 dB one row out; a taper would trade that for a wider
    main lobe, and nothing here needs it.
- **A block that straddles a data transition splits the emitter into
    twins.** One transition mid-block halves the peak and puts an equal
    copy two rows away at the same code phase; the reported row is one off
    the truth (32 Hz). That is §12.2's twin rule again at the row scale —
    at the emitter's own code phase, so the two-epoch rule and the
    concentration see it, and the floor at other code phases is untouched.
- **A block inside the data section is a weak, smeared copy, still at its
    code phase.** PRBS data through the whole block spreads the emitter over
    every row of its column at −1 to −3 dB of the peak, which itself is
    25 dB below the aligned block's (about `10·log10 D` and the data's
    spectrum) — a copy a real C/N0 leaves under the floor, and the
    assigned table excludes in any case (§2.3).
- **The window's edge mid-block — the maintainer's case — is half of
    each.** Half pure code, half data: the peak is 13 dB down, the column
    spread at −8 to −10 dB, and the peak is exactly at the emitter's code
    phase (47 for that block's chip offset). The edge falls at no chip
    phase (§5.4), so one block per window sees this at each end.
- **The concentration is the discriminator.** 0.92 aligned, 0.49 for the
    twins, 0.43 at the edge, 0.04 under data: a second emitter is a second
    column and leaves its neighbour's column alone, so a low `conc` at one
    code phase is one emitter's splatter and never two emitters. The engine
    emits it as `acq.conc` (§2.4), for the strongest pick only; the pool
    does not read it — the list carries no per-peak concentration, and the
    pool keys its zone on the code axis alone (§8.2, §12.14).

\*Note, 2026-10-17: §5.4 is §5 of the design page, which gives the edge's phase.

**Pfa per block** (pure noise, D = 16, 21 tiles, 300 blocks): configured
0.10, realized **37 of 300 = 0.12** (expected 30 ± 5); configured 0.20 over
400 blocks, 85 (80 ± 8). The slow-time axis is interpolated twofold and the
maximum runs over the interpolated surface, so the gate is priced over every
row of it, in every tile (doppler#2218). Priced over the native rows, as it was
until then, the same runs read 64 of 300 and 37 of 100, which is
1 − (1 − pfa)^2 within a sigma both times. The `--check` holds the realized
rate at the configured one over 400 blocks. The native pricing, put back,
fired 127 of them, past the band's edge (104) by about 2.5 of its own sigma,
so the check detects it rather than pinning one draw. The exact guard
is the cell count, pinned to the band mask in `test_acq_core.c`.

**Sensitivity** (5 Mcps, one look, 20 trials, realized Pd and the mean
peak-to-gate ratio):

| D   | 30 dB-Hz   | 34 dB-Hz   | 38 dB-Hz   | 42 dB-Hz   |
| --- | ---------- | ---------- | ---------- | ---------- |
| 1   | 0.00 (0.8) | 0.00 (0.8) | 0.00 (0.8) | 0.00 (0.8) |
| 16  | 0.00 (0.9) | 0.00 (0.9) | 0.35 (1.0) | 1.00 (1.5) |
| 154 | 0.90 (1.2) | 1.00 (1.7) | 1.00 (2.7) | 1.00 (4.3) |

A single epoch over ±50 kHz detects nothing to 42 dB-Hz with one look;
D = 16 turns on between 38 and 42; **D = 154 is on at 30**. From 16 to
154 the knee moves about 9 dB for 9.8 dB of depth — the depth buys what
it says, less the straddle. What the operating point buys against the
epoch-by-epoch searcher of §12.1 is therefore not one number but the
whole gap between "never" and 30 dB-Hz at one look; and sized at the
45 dB-Hz of §12.6, the engine's own sizer buys **15 non-coherent looks
at D = 1 and one at D = 154** (measured on the same code and span). Its cost per epoch, and how the fan
across threads takes it, is §12.8.

### 12.8 What was measured (2026-09-05) — step 13, the searcher's cost with D, and the fan

`bench_acq_core` (`make bench`), on a 20-core Ryzen AI 9 465, minimum of
15 pushes; the searcher's cost in ns per output sample and as a multiple
of real time, the roll per thread (§2.3) at 1, 2, 4 and 8 threads:

| row (±50 kHz)                    | 1 thread        | 2          | 4              | 8          |
| -------------------------------- | --------------- | ---------- | -------------- | ---------- |
| 5 Mcps, 21 tiles, D = 1          | 174 (1.75×)     | 98 (0.98×) | 58 (0.58×)     | 50–60      |
| 5 Mcps, 21 tiles, **D = 154**    | **624 (6.2×)**  | 398 (4.0×) | **288 (2.9×)** | 258 (2.6×) |
| 5 Mcps, ±5 kHz, 3 tiles, D = 154 | 95 (0.95×)      |            | 53 (0.53×)     |            |
| 2 Mcps, 53 tiles, **D = 61**     | **2293 (9.2×)** |            | 892 (3.6×)     |            |

Four things this settles:

- **The fan works, and it is Amdahl's.** At `D = 1` four threads buy
    3.0× — about 88% of the work is in the tiles — and eight buy little
    more; the searcher over ±50 kHz that was 1.75× real time on one core
    is 0.58 on four. The pool's hand-off per push is not visible at this
    granularity (an epoch is 0.2 ms; the D = 1 rows are 254-epoch pushes).
- **The depth costs 3.6× per sample serially, and the transforms are not
    why.** The design estimated the slow-time transform "of the order of
    the epoch transform it sits behind" — it is, but the per-cell passes
    around it are not: the magnitude of every cell, the CFAR reference over
    the whole surface, the mask copy and the list's scans grow with the
    surface, 13.2 M cells per block at the operating point against 43 k per
    epoch at `D = 1`, and they run **after** the fan, serially. That is
    why four threads buy only 2.2× at `D = 154` (72% fanned) — and inside
    the fanned block-end loop the scatter folds a row index per **cell**
    and the column gather strides by `code_bins`. Both are named in
    [#1243](https://github.com/doppler-dsp/doppler/issues/1243) with the
    fix: the magnitude, the reference and the list per tile with a serial
    merge; a per-tile row table; a chunked gather.
- **Pre-compensation is worth what §12.1 said.** Over ±5 kHz the
    `D = 154` searcher is 0.95× real time on one thread and 0.53 on four.
- **The low chip rate is the worst case, by more than before.** 53 tiles
    of `D = 61` rows is the same 13 M cells per block for 61 epochs instead
    of 154, so the per-cell passes cost 2.5× more per sample: 9.2× real
    time on one thread, 3.6× on four. The fix above is what brings it in.

What the budget said (§6.4: 100 ns per output sample per core, half as
the margin): at the operating point the block searcher on four threads
was 288 ns of wall per sample, about 1150 core-ns — a quarter of a
48-core server's budget, beside twelve receivers at 44 each (§12.1). It
fit; it was not comfortable, and #1243 was the next thing to attack.

\*Note, 2026-10-17: #1243 is closed (17230fd25); its fix is the next subsection.

**#1243, measured the same day, same box, same rows.** The per-cell
passes now run per tile on the pool and merge serially in tile order;
the block-end scatter reads a per-tile row table instead of folding a
row index per cell; the column gather goes 32 columns at a time so a
cache line of the block serves eight columns instead of one. The surface
and the hits are byte-identical at any thread count, as before, with a
second emitter in the comparison so the list's second scan is part of it.

| row (±50 kHz)                    | 1 thread        | 2          | 4              | 8              |
| -------------------------------- | --------------- | ---------- | -------------- | -------------- |
| 5 Mcps, 21 tiles, D = 1          | 174 (1.74×)     | 97 (0.97×) | 59 (0.59×)     | 55–62          |
| 5 Mcps, 21 tiles, **D = 154**    | **523 (5.2×)**  | 283 (2.8×) | **164 (1.6×)** | 125–138 (1.3×) |
| 5 Mcps, ±5 kHz, 3 tiles, D = 154 | 80 (0.80×)      |            | 35 (0.35×)     |                |
| 2 Mcps, 53 tiles, **D = 61**     | **2010 (8.1×)** |            | 580 (2.3×)     |                |

- **The fan is now 92% of the work at `D = 154`** (four threads buy
    3.2×, eight 4.2×), up from 72%; the serial cost fell 16% (the row
    table and the chunked gather), the four-thread cost 43%. `D = 1` is
    unchanged to the nanosecond: its passes were 43 k cells per epoch,
    never the cost.
- **What is left is the transforms.** At the operating point the block
    is 21 tiles × 2046 columns of a 308-point slow-time transform plus
    154 × 21 inverse transforms of 2046 points; the passes around them
    are now a fraction of that on any thread count. 308 = 4·7·11 is not
    a smooth length; bounding `D` to a 5-smooth number below the window's
    is the one lever left in the engine, unmeasured.
- **The budget:** four threads at 164 ns of wall per sample is about
    656 core-ns — 14% of a 48-core server's budget at the operating point,
    beside twelve receivers at 44 each; over ±5 kHz, 0.35× real time on
    four threads. Comfortable. Bit-identity across thread counts is
    pinned in `test_acq_core.c` and the C suite runs under TSan.

### 12.9 What was measured (2026-09-06) — step 12, the tracker through the window

`native/validation/tracker_through_window.c` (`make validate-c`; its
`--check` is in the C suite): the hand-off receiver, seeded by the shipped
searcher's first hit on the same received blocks (the pool's own path,
§8.2), tracking one emitter from the shipped synth with its own window
(450 code-only symbols of every 4950 on the data clock: a 167 ms window in
a 1.83 s frame) at the operating point and the shipped `awgn`, fed one
epoch (0.2 ms) at a time, both lock flags read after every block, the
release clock at the design's 2 s. Once tracking with symbol lock held for
200 blocks, ten windows per trial, three trials per C/N0; per window the
fraction of blocks with each flag off, the longest both-off run, whether
`lost` fired, and the pull-in after the data resumes. Three
conditions: no Doppler, and [the specification](async-dsss-receiver.md#5-the-pool-n-receivers-one-search)'s two worst cases through the shipped
`doppler_channel`, apart, since they do not coincide on a pass — the
offset (20 ppm of a 2.5 GHz carrier, 50 kHz, the chip clock dilated with
it) and the rate (500 Hz/s from zero).

\*Note, 2026-10-17: the harness's receiver is the searching flavour
(`tracker_through_window.c:27`); the hand-off flavour was retired in 9ddb8a3af.
`dp_acq_build_handoff()` still builds the seed (`acq_core.c:2841`).

| condition, C/N0 (Es/N0) | settled            | window blocks | code lock off | symbol lock off    | both off | release | pull-in after the window |
| ----------------------- | ------------------ | ------------- | ------------- | ------------------ | -------- | ------- | ------------------------ |
| static, 45 dB-Hz (10.7) | 3 of 3, 68 ms      | 24 435        | **0**         | **0**              | 0        | never   | none needed              |
| static, 40 dB-Hz (5.7)  | 3 of 3, 110–163 ms | 24 435        | **0**         | 1.5% (two windows) | 0        | never   | 6 ms                     |
| offset, 45 dB-Hz        | 3 of 3, 76–81 ms   | 24 435        | **0**         | **0**              | 0        | never   | none needed              |
| offset, 40 dB-Hz        | 3 of 3, 0.30–2.8 s | 24 436        | **0**         | **0**              | 0        | never   | none needed              |
| rate, 45 dB-Hz          | 3 of 3, 68–70 ms   | 24 435        | **0**         | **0**              | 0        | never   | none needed              |
| rate, 40 dB-Hz          | 3 of 3, 145–172 ms | 24 435        | **0**         | **0**              | 0        | never   | none needed              |

(Measured with the hand-over fix of #1249 below and the object's default
refine length. The first run took the offset and the rate together and,
before the fix, settled 2 of 3 at 45 dB-Hz and 0 of 3 at 40.)

What it settles:

- **The window costs the tracker nothing.** Code lock never drops in a
    window, at either C/N0, with or without the ramp: the symbol-aided
    detector's looks are as good on a constant symbol as on data. Symbol
    lock holds too — the phase-lock statistic `cos(2φ)` reads a constant
    symbol as locked, and the symbol clock coasts 167 ms without a
    transition and picks the data up with no pull-in at all (the one
    dip, at the floor, is the flag's own chatter: 3.6% of that frame's
    data blocks were off too, §12.3's 0.5% under a different seed). The
    release never fires. The expectation that the symbol flag "may drop
    and recover within its dwell" was pessimistic; nothing here needs a
    rule loosened or a detector fixed.
- **The pool must seed from the searcher, not from the truth.** The
    harness first seeded the hand-off receiver with the stimulus's own
    chip phase; through the channel the received code is five chips late
    (the resampler's delay), the code loop sat outside its pull-in and
    nothing downstream locked. `dp_acq_build_handoff()` of the searcher's
    hit — measured on the received stream — is the seed, and with it the
    same trials lock in 70–280 ms.
- **What the ramp found was a hand-over defect, not a window one
    ([#1249](https://github.com/doppler-dsp/doppler/issues/1249)).** From
    the searcher's seed at 20 ppm with the 500 Hz/s ramp on top (the first
    run took the specification's two worst cases together, which a pass never does) the
    chain settled in 2 of 3 trials at 45 dB-Hz and 0 of 3 at 40, the
    searching flavor alike. The
    refine → track hand-over re-seeded the live chain with the seed's code
    phase, rounded to whole code periods — zero net advance only on an
    undilated clock. At 20 ppm the code runs 100 chips/s ahead: 1.2 chips
    over the 12 ms refine at 45 dB-Hz, 5 over the 53 ms refine at 40, and a
    Dll seeded 1.5 chips off never pulls in; the trial that lost at 45
    dB-Hz was 1.45 chips off, the one that won 1.13. (The refine-stage
    Dll's own tracked phase is not the answer either: at the floor it
    wanders 13 chips over the same 53 ms.) The hand-over now advances the
    seed's phase by the refined Doppler's dilation over the refine's whole
    periods: 45 dB-Hz under the ramp settles 10 of 10 seeds in 70 ms, and
    `test_async_dsss_receiver_core` pins it at the specification's 20 ppm with the
    floor's refine length, where the old hand-over was 5 chips off.
- **What remains at the floor is the offset case, and it is the estimate,
    not the window ([#1252](https://github.com/doppler-dsp/doppler/issues/1252)).**
    the specification's two worst cases do not coincide — the largest Doppler is at the
    horizon where the rate is nil, the largest rate at closest approach
    where the Doppler is nil — so they are measured apart. The rate (500
    Hz/s from zero) is no problem: 10 of 10 seeds settle at both C/N0s,
    113–432 ms at the floor. The offset (50 kHz) settles 10 of 10 in 80 ms
    at 45 dB-Hz but 9 of 10 at 40, in 0.3–3.6 s, several past the 2 s
    release clock — the code loop locked from the first block, the carrier
    slow to follow. The refine lands the Doppler 200–460 Hz low on every
    seed with the floor's dwell (a bias, worse than the shortest dwell's
    ±20 Hz), and loop 1 — `bn` 0.04, 195 Hz at the code-period
    cadence, a measured pull-in bound of 60 Hz — then acquires it slowly
    or not at all, at 17 dB of loop SNR (15.5 after the squaring loss)
    where the rule wants 20. Narrowing the loop toward the rule is measured
    to cost the floor entirely (under the combined stress: `bn` 0.02, 10 of
    10 at 45 dB-Hz and **0 of 10** at 40; 0.01, 6 and 0), so the two rules
    conflict as built and the way out is the estimate the loop starts
    from. (This paragraph called the floor's dwell "18 blocks"; it is 7 —
    §12.10 measured the margin → dwell table. And §12.10 found the bias
    was the harness's own configuration, not the estimator's.)

______________________________________________________________________

### 12.10 What was measured (2026-09-06) — the refine's Doppler on its own

**Harness:** `native/validation/refine_bias.c` (`validate_refine_bias`;
`--check` is a ctest entry). A static capture from the shipped C stimulus
(`dp_dsss_capture`: Gold-1023 at 5 Mcps, 2700 sym/s async BPSK, a fixed
carrier offset of ±1500 Hz, AWGN from the C/N0), the hand-off receiver
seeded with the stimulus's chip phase and the truth plus a chosen error,
fed one epoch at a time until `get_tracking()` first reads 1, and
`get_doppler_hz()` read there. The error of that reading against the
truth, over 10 noise seeds per point: the mean is the bias, the standard
deviation the noise. Three axes — the seed's error (0, ±500, ±1100,
±2000 Hz) at the floor's dwell, the dwell through the design margin at a
fixed +1100 Hz, and the **despread stream** the refine estimates on:
`refine_max_error_db` sets the collection Dll's dumps per epoch through
`dp_dll_lookback_segments()`, and the shipped default (0.5 dB, eleven dumps,
53.8 kHz) was compared with 100 dB (one dump, the 4.9 kHz epoch rate),
which `objects/async_dsss_receiver.toml` records as retired because a
stream below the 2700-baud data lobe's own width aliases any residual.

**The finding before the measurement:** every C harness and test of this
receiver — `tracker_through_window.c`, the hand-over test, all fourteen
`create()` calls in `test_async_dsss_receiver_core.c` — passed the retired
100 dB, positionally, and had since the default moved. The measurement
behind #1252 was taken on that stream. Both are now on 0.5 dB.

**Bias vs the seed's error, at 45 dB-Hz, margin 19 dB (7 blocks, 42 ms),
truth +1500 Hz** (mean ± sd over 10 seeds; the −1500 Hz rows are alike):

| seed error | shipped (11 dumps) | retired (1 dump) |
| ---------- | ------------------ | ---------------- |
| 0          | −11 ± 77 Hz        | −17 ± 45 Hz      |
| +500       | −16 ± 77           | **+140** ± 47    |
| −500       | −10 ± 76           | **−150** ± 61    |
| +1100      | −26 ± 77           | **+351** ± 115   |
| −1100      | +14 ± 90           | **−367** ± 125   |
| +2000      | −53 ± 79           | **+752** ± 91    |
| −2000      | +26 ± 70           | **−787** ± 99    |

**Bias vs dwell, at +1100 Hz** (the margin → dwell table is the same on
both streams; `det_n_noncoh()` sizes it from the derated C/N0 alone):

| margin | dwell    | shipped      | retired       |
| ------ | -------- | ------------ | ------------- |
| 14 dB  | 2 blocks | −31 ± 210 Hz | +341 ± 184 Hz |
| 17     | 4        | −17 ± 117    | +357 ± 189    |
| 19     | 7        | −26 ± 77     | +351 ± 115    |
| 22     | 18       | −21 ± 36     | +329 ± 87     |
| 25     | 55       | −20 ± 26     | +368 ± 95     |

- **On the retired stream the bias is a third of the seed's error, in the
    seed's direction, at every dwell.** ±0.35 × the error, the same with
    the truth at −1500 Hz, the same at 2 blocks and at 55: the refine
    removes two thirds of the residual and hands over the rest. That is
    the aliasing the manifest describes, not the template's edge and not
    the accumulation; and it is #1252's 200–460 Hz at the searcher's
    ~1.1 kHz seed. A two-pass refine on this stream would converge
    geometrically; the shipped stream does not need it.
- **On the shipped stream the estimate is unbiased** — within ±60 Hz at
    every seed error out to ±2000 Hz at the floor's dwell, inside loop
    1's 60 Hz pull-in — and its noise falls with the dwell as an average
    should (77 Hz at 7 blocks, 36 at 18, 26 at 55); at 40 dB-Hz the
    7-block point is −74 ± 152 Hz and 18 blocks give −59 ± 71. A residual
    −20 Hz survives long dwells; nothing downstream notices.
- **The floor's dwell is 7 blocks, not 18.** Margin 19 dB at 45 dB-Hz
    (the hand-over test's stand-in for 14 at 40) sizes 7; 18 needs 22 dB.
    The test's comment, #1252 and §12.9 all said 18.
- **What the shipped stream did at the floor was the searcher's seed,
    not the refine ([#1254](https://github.com/doppler-dsp/doppler/issues/1254),
    §12.11).** With the window harness on 0.5 dB, the offset case at 45
    dB-Hz settled 10 of 10 in 76–81 ms, as before; at 40 dB-Hz it settled 2
    of 10 at the shipped margin, 4 at 17 dB, 6 at 19 and 6 at 22 (122
    blocks, 0.7 s) — every failure a give-up, the refine's detector not
    firing within the dwell and the hand-over the unrefined seed, 1.1 kHz
    off, which loop 1 can never acquire. The same seeds failed at every
    dwell, so it was not the averaging; the frame's window was not it
    either (disabled: 1 of 10). On the retired stream the detector always
    fired, because the aliasing folds the whole data lobe into the band —
    which is why #1252 saw slow locks and not give-ups.

______________________________________________________________________

### 12.11 What was measured (2026-09-06) — the searcher's seed under the dilated clock

**Where the give-up came from.** The refine's detector statistic at the
floor's hand-over was noise-like on every failing seed (1.15–1.30 against
a 1.69 gate, the peak at a random lag), while at 45 dB-Hz it was 8.3 at
the right lag after two blocks. A static capture at 40 dB-Hz with an exact
seed fires 10 of 10 at 7 blocks, so two variables separated the stimuli:
the seed's chip phase and the dilation. The seed's phase alone, on the
static capture (`validate_refine_bias` with the seed offset, 40 dB-Hz, the
shipped stream): 0 and 0.25 chip off fire 10 of 10; 0.5 chip, 5 of 10;
0.75 chip and beyond, none — the refine Dll's pull-in is under half a
chip, and from a chip off it sits where it was seeded (its own lock
statistic reading 5–8 regardless). The searcher's seed's error through
the channel, measured at 45 dB-Hz where the live chain converges to the
truth: +0.05 chip on every seed; at 40 dB-Hz, on the one seed that
eventually settled, **+0.91 chip**.

**Why: the dwell's centroid.** The continuous searcher decides a hit on a
non-coherent sum over `n_noncoh` epochs — 15 at 45 dB-Hz (3.1 ms), 88 at
40 (18 ms) — and the code phase it reports is that sum's peak, the phase
at the *middle* of the dwell. The hand-off applies it at the dwell's
*end*. Under 20 ppm the code moves 100 chips/s, so the seed is late by
the drift over half the dwell: 0.15 chip at 45 dB-Hz (inside the
pull-in), 0.9 at the floor (past it, and exactly the +0.91 measured). The
same class as #1249, one hand-over earlier; and it is why the retired
1-dump refine "worked" — its Dll wanders chips across the code and crosses
the truth, and its aliasing folds the whole lobe into the band, so its
detector fired on a seed a chip off and handed over a biased estimate
instead of none.

**The fix.** `dp_acq_build_handoff()` takes the RF carrier (0.0 = no
coupling) and advances the hit's phase by `doppler_hz_est / carrier_freq_hz × n_noncoh × coherent_bins × code_len / 2` chips — the
drift over half the dwell — folded with `dp_fmod_pos()`. The searching
receiver passes its own `carrier_freq_hz`; the hand-off flavor's holder
passes the same carrier it gives the receiver. The formula and its sign
are pinned in `test_acq_core` (positive Doppler, fast chip clock,
advances). Measured after it, the window harness's offset case at 40
dB-Hz on the shipped stream and margin:

|                    | before       | after                      |
| ------------------ | ------------ | -------------------------- |
| seed error (chips) | +0.91        | +0.16, −0.30, +0.29, −0.06 |
| settled, of 10     | 2            | **10**, in 114–205 ms      |
| 45 dB-Hz, of 10    | 10, 76–81 ms | 10, unchanged              |

`test_async_dsss_receiver_core`'s hand-over test now runs both operating
points — 45 dB-Hz with margin 19 and the 40 dB-Hz floor with the shipped
14 — and asks every seed to lock the code and decode; with the carrier
zeroed at the receiver's call site the floor's seeds go red and the 45
dB-Hz ones survive, which is why the floor is in the test. The rate case
and the static condition are unchanged.

**What this left open.** The block-coherent searcher (§12.7) had been
measured with the Doppler *rate* but never through a dilated chip clock:
at 20 ppm its D = 154 epochs (31 ms) coherent sum spans 3 chips of code
drift — §12.12 measured it and gave the engine the code-rate hypothesis
([#1256](https://github.com/doppler-dsp/doppler/issues/1256)); the carrier
now lives on the engine (`set_carrier_freq_hz`), one declaration for the
hand-off's advance and the block's alignment. And
the Python lag → phase helper `doppler.dsss.handoff.dll_init_chip_from_acq`
restated `dp_acq_build_handoff()`'s fold and did not carry the advance; it is
retired, and every hit carries `chip_phase` from the one C helper
([#1257](https://github.com/doppler-dsp/doppler/issues/1257)).

\*Note, 2026-10-17: `dp_acq_build_handoff()` takes no carrier now (`acq_core.c:2841`):
the carrier is on the engine (`dp_acq_set_carrier_freq_hz`, §12.12), and the advance is
`acq_handoff_chip_phase` (`acq_core.c:73`). Both issues are closed (#1256, #1257).

______________________________________________________________________

### 12.12 What was measured (2026-09-06) — the block-coherent searcher under the dilated clock

**Harness:** the `dilated` section of `native/validation/acq_block_coherent.c`
(`--check` on ctest). One aligned block of a clean emitter at the specification's
Doppler, 20 ppm of 2.5 GHz = 50 kHz, three ways: the synth's own carrier
offset with the code standing still; the synth at baseband through the
shipped `doppler_channel`, the chips dilated with it (100 chips/s at
5 Mcps); and the same, the engine told the carrier. Per depth D of 1, 16
and the window's 154: the peak against the gate, `conc`, the peak's
width along the code axis, and the hand-off's chip phase raw and with
the half-dwell advance. Then the depth's realized Pd, 20 trials per
C/N0, noise from the shipped awgn after the channel.

| D   | code                  | peak/gate      | `conc` | width    | drift/block |
| --- | --------------------- | -------------- | ------ | -------- | ----------- |
| 1   | still                 | 40 / 4.7       | 0.97   | 0.5 chip | 0           |
| 1   | dilated               | 34 / 4.7       | 0.98   | 1.0      | 0.02 chip   |
| 16  | still                 | 273 / 5.1      | 0.86   | 0.5      | 0           |
| 16  | dilated               | 256 / 5.1      | 0.87   | 0.5      | 0.33        |
| 16  | dilated, carrier told | 262 / 5.1      | 0.86   | 0.5      | 0.33        |
| 154 | still                 | 2065 / 5.4     | 0.85   | 0.5      | 0           |
| 154 | dilated               | **459** / 5.4  | 0.72   | **3.0**  | 3.15        |
| 154 | dilated, carrier told | **1462** / 5.4 | 0.85   | 1.0      | 3.15        |

| D = 154, realized Pd (mean peak/gate) | 34 dB-Hz       | 38 dB-Hz   | 42 dB-Hz   |
| ------------------------------------- | -------------- | ---------- | ---------- |
| still                                 | 1.00 (1.7)     | 1.00 (2.7) | 1.00 (4.2) |
| dilated                               | **0.00** (0.9) | 0.65 (1.0) | 1.00 (1.4) |
| dilated, carrier told                 | 1.00 (1.5)     | 1.00 (2.5) | 1.00 (3.9) |

- **Told nothing, the depth is gone at 20 ppm.** Across a D = 154 block
    the code drifts 3.15 chips; the coherent sum at any fixed lag sees the
    emitter for a third of the block, so the peak is 13 dB down and three
    chips wide, and at 34 dB-Hz — where §12.7's aligned floor detects
    every block — it detects none. D = 16 (a third of a chip) loses
    0.6 dB; a single epoch nothing. The pool's searcher, as measured in
    §12.7, had this loss hidden in it.
- **The code-rate hypothesis is the tile's own frequency.** A window
    tile at `signed_r` bins of `fs/nx` implies a chip clock dilated by
    `f_tile / carrier`, `signed_r × fs / carrier` samples of drift per
    epoch (0.041 at 50 kHz). `acq_tile_epoch` shifts each epoch's
    correlation along the code axis to the block's middle — a linear
    phase over the signed frequency index on the tile's product before
    its inverse transform, exact for a fractional shift, one complex
    multiply per bin — so the slow-time transform sums a standing peak.
    The sign was measured, not derived: the other one doubles the smear
    (6 chips, 247). No new search dimension: the hypothesis rides the
    tile.
- **Told the carrier, the block reads as a still one.** 1462 against
    2065 is 3.0 dB, of which 1.4 dB is the channel's own resampler
    (the D = 1 row shows it, and the peak's width of a chip instead of
    half), so the alignment leaves about 1.6 dB — the emitter sits a
    quarter row off its tile's centre, and a tile's hypothesis is one
    number for its ±2.4 kHz. `conc` is the still block's; Pd at 34 dB-Hz
    is 20 of 20 at 1.5× the gate against the still 1.7×.
- **The hand-off is the block's end within a tenth of a chip.** With the
    epochs aligned to the block's middle the peak IS the middle (raw
    385.00 against the D = 1 start of 383.50 plus 1.58), and the
    half-dwell advance of #1254 — `coherent_bins` was already in its
    formula — lands 386.57 against a truth of 386.65 at the block's end.
    Told nothing, the smeared peak's argmax wandered (385.50) and the
    advanced seed was 0.4 chip off, inside the refine's pull-in only by
    luck.
- **One declaration.** The carrier moved from `dp_acq_build_handoff()`'s
    argument (#1258, the previous PR) to the engine:
    `dp_acq_set_carrier_freq_hz()`, a jm method with a read-back property,
    drives both the block's alignment and the hand-off's advance. Config,
    not running state: it is not in the blob, so a resumed engine wants it
    set again by its holder. The searching receiver sets it from its own
    `carrier_freq_hz`; the hand-off flavor's holder sets it on the searcher
    it seeds from, as the window harness does.

\*Note, 2026-10-17: the hand-off flavour is retired (9ddb8a3af); a holder that seeds from
a searcher sets the carrier on that searcher.

______________________________________________________________________

### 12.13 What was built (2026-09-06) — the pool, §8.2

[`native/src/async_dsss_pool/`](https://github.com/doppler-dsp/doppler/tree/35d8049a2/native/src/async_dsss_pool) (`AsyncDsssPool`, Python glue only): one
searcher, `n_slots` hand-off receivers created idle, the assigned table,
the event log by attachment, exactly the object of §8.2 — and nothing
about the waveform or the population baked in: 28 create parameters, every
default the operating point of §6.1, the searcher's and the receivers' own
passed through untouched. The carrier is told to the searcher as well as
the receivers (§12.11, §12.12), and the table's rows advance by the same
dilation while a receiver still refines, so the exclusion zone is keyed on
where the emitter IS. The composition serializes as a whole (its own
counters and the table, then the searcher's blob and every receiver's).

**What `test_async_dsss_pool_core` pins**, on the shipped C stimulus (one
capture per emitter, summed; the continuous engine at D = 1 over ±6 kHz;
pfa 1e-3; a 0.3 s release interval): one emitter takes exactly one slot
however many dwells hit it — the zone drops its own — with the seed at
its row and within the searcher's half-chip cell; it tracks with code
lock, the live Doppler converged within 100 Hz, the symbols readable by
slot; off the air it is lost and released, and back on the air it is a
new detection into a free slot; two emitters two rows apart hold one slot
each, both locked, with nothing dropped; a one-slot pool holds one of them
and counts the other dropped every dwell; every counted transition
reaches the log, seeded → tracking → lost → released in order; across
threads the assignments, the counts and every receiver's symbols are
bit-identical; and a mid-stream split resumes bit for bit in a fresh pool,
the envelope and a foreign slot count rejected.

Two things the build found:

- **The searcher's false alarms are part of the lifecycle.** At pfa 1e-3
    a noise peak seeds a free slot every few hundred milliseconds, the
    receiver refines to nothing, reports tracking on noise, and is
    released one interval later: a false alarm costs a slot for
    `lost_confirm_s`, which is the release headroom of §8.2's twelve
    slots for ten emitters. Every expectation is therefore about the
    emitter's slot, never an exact count of slots.
- **An unlocked carrier loop free-runs, and the table must not key on
    it ([#1261](https://github.com/doppler-dsp/doppler/issues/1261),
    fixed).** With the refine's shortest dwell (2 blocks at 47 dB-Hz and
    the shipped margin, ±200 Hz) a hand-over past loop 1's pull-in
    (measured: 1847 Hz for a 1500 Hz emitter) leaves the receiver
    code-locked — the code loop is non-coherent — with the carrier
    unlocked on every block (symbol lock down, `lock_metric` at zero) and
    loop 1 wandering 800 Hz in a second. That is not loop 2 decoding, as
    first read: it is a degraded receiver, and `degrade` is the event it
    logs. At D = 1 the zone is 4.9 kHz wide and nothing notices; at the
    pool's D = 154 it is 31.7 Hz, and a row keyed on the wander would let
    the searcher's next hit on the same emitter look new. Two fixes: the
    receiver's `status().doppler_hz` is the whole carrier estimate — loop
    1 plus what loop 2 has taken up beyond it, the sum
    `configure_chain_raw()` already re-seeds from — and the pool refreshes
    a row's Doppler only while `locked` holds and its chip phase only
    while `code_locked` does, keeping the last locked value (the seed's
    row, until the first lock) otherwise. `test_async_dsss_pool_core`
    pins it on the reproducing stimulus: the status wanders 843 Hz off
    with the carrier unlocked on 4858 of 4858 tracking blocks and the row
    stays the seed's; at pfa 1e-3 the same emitter locks and the row
    follows within 100 Hz.

\*Note, 2026-10-17: the pool's receivers are cell receivers (9ddb8a3af). The row-coordinate
pin is [`test_async_dsss_pool_core.c:289–292`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/tests/async_dsss_pool/test_async_dsss_pool_core.c#L289-L292). `_test_table_holds_the_locked_doppler`, the
test that reproduced #1261, was deleted in 9ddb8a3af.

**Next:** the lifecycle soak (§12.14) — the shipped synth with the
window, the block-coherent searcher at D = 154, several emitters at
random Dopplers through the channel, arrivals and departures — is the
measurement that certifies the pool. **Done, §12.14.**

### 12.14 What was measured (2026-09-06) — step 7, the lifecycle soak

[`async_dsss_pool_soak.c`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/async_dsss_pool_soak.c) (`make validate-c`; its
`--check` is in the C suite): per emitter one shipped continuous-DSSS
synth with the window (450 of 4950 symbols, Gold-1023 at 5 Mcps, 2700
sym/s PRBS BPSK) through the shipped `doppler_channel` at its own Doppler
drawn within ±20 ppm of 2.5 GHz, no rate, from a random burn-in of up to a
frame; visibility a gain of 1 or 0 at the sum; the shipped awgn at 45 and
40 dB-Hz. One `AsyncDsssPool` at the operating point — `code_only_epochs`
813 so D = 154 (31.7 Hz rows), 500 Hz/s, ±50 kHz, `max_peaks` 16, twelve
slots, the carrier told, a 2 s release interval, the machine's 20
threads — fed one epoch at a time with the event log attached. Emitter 0
always on; nine more with on-times uniform in 15–30 s and off-times in
4–8 s (the design's 5–15 minutes scaled thirty-fold; the pool's maximum
on-air time 35 s, so the always-on emitter is released for its on-time and
re-acquired). An emitter's slot is the one whose seed is at its code phase
within a chip of the synth's own clock through the channel's documented
mapping (`k(1+d) − delay`, plus the burn-in) and within one native tile of
its Doppler — a tile, not a row, for the first reason below. The `--check`
is two emitters for 16 s at 45 dB-Hz: the always-on one released for its
on-time and re-acquired, the other leaving, released, returning and
re-acquired.

**What the soak found before it could run — the zone (fixed).** The first
run filled all twelve slots in 0.4 s with one emitter on the air. A
tracked emitter's *data* blocks are §12.7's smeared copy — at 45 dB-Hz
still over the gate, C/N0 estimated at 30–33 dB-Hz, at the emitter's own
code phase within 0.3 chip and hundreds of Hz off in Doppler, a different
row every block — and the zone of §7.1, one row by one chip, is the
width of one emitter's *main lobe*, 31.7 Hz at this depth. Every such hit
looked new and seeded a fresh receiver onto the same emitter (each pulled
in and reported tracking); the true aligned hit, when its window came,
found no slot. The searcher's list carries no per-peak concentration to
tell the copy from a whole emitter, and a strong emitter's coherent tile
sidelobes at its own phase would read concentrated anyway; so the pool's
zone is now **the code axis alone** — a hit within one chip of a live
row's code phase is that emitter's own at any Doppler. Pinned in
`test_async_dsss_pool_core` with the cost stated: a second emitter within
a chip of a live one is not seen until the first leaves (a pair the
surface could not tell apart within a tile in any case, and the
searcher's own twin rule already holds a same-phase peak at any tile as
suspect). After the fix every seed of the two-minute runs was an
emitter's own or a noise false alarm; none a duplicate of a healthy
receiver's emitter.

**The run**, 43 stints per C/N0 (38 scored; the five cut by the run's end
before the design's own acquisition bound are not):

|                                                                     | 45 dB-Hz                   | 40 dB-Hz                    |
| ------------------------------------------------------------------- | -------------------------- | --------------------------- |
| stints missed                                                       | 0                          | 0                           |
| arrival → held, min / mean / max                                    | 0.00 / 0.04 / 0.17 s       | 0.00 / 0.24 / 1.24 s        |
| arrival → tracking, mean / max                                      | 0.05 / 0.18 s              | 0.29 / 1.30 s               |
| seed error, worst                                                   | 1296 Hz, 0.30 chip         | 4877 Hz, 0.29 chip          |
| held, of on-air blocks after first tracking                         | 0.9965                     | 0.9994                      |
| tracking with code lock, of held blocks                             | 0.9908                     | 0.9957                      |
| departure → release, min / mean / max                               | 2.02 / 3.07 / 6.81 s (24)  | 2.01 / 2.71 / 5.44 s (30)   |
| released later than the interval + 0.5 s, or not at all             | **23** of 38               | **18** of 38                |
| stints re-locked by their own receiver on return                    | 7                          | 1                           |
| false releases (`lost` while on the air)                            | **1**                      | **1**                       |
| double assignments (two receivers code-locked on one emitter)       | **1**, for 3.0 s           | 0                           |
| seeds matching no emitter                                           | 1                          | 11                          |
| hits dropped for want of a slot                                     | 2                          | 0                           |
| most slots assigned                                                 | 12                         | 12                          |
| log: seeded / tracking / degrade / lost / released (lost + on-time) | 49 / 49 / 47 / 33 / 33 + 9 | 57 / 57 / 255 / 43 / 43 + 6 |

- **Nothing is missed and the assignment is fast.** At 45 dB-Hz the
    emitter's own data-block copy seeds it in the first block or two
    (0.04 s mean, 0.17 s worst) — the window is not waited for; a
    receiver seeded from a copy hundreds of Hz off pulls in through the
    refine's range. At 40 dB-Hz the copy is under the gate more often
    than not and the window matters: 0.24 s mean, 1.24 s worst, under the
    frame the design allows. A seed at the tile's edge (4.9 kHz) still
    pulled in.
- **The release fires late — the open finding.** After a departure both
    flags drop within milliseconds, exactly as §12.3 measured, and then
    the *code* flag comes back for a block on noise about once a second
    (103 restarts of the release clock in the 45 dB-Hz run, 63 at 40,
    every one `code 1 sym 0`); `adr_release_clock()` restarts on either
    flag, so the interval runs from the last flicker and the release
    comes at 2.0–6.8 s for a 2 s interval, more than half of them past
    the interval plus half a second, and seven emitters at 45 dB-Hz came
    back inside their own receiver's overrun interval and were re-locked
    by it (the recovered assignment of §12.3, only unintended). §12.3's
    harness watched 1.5 s after switch-off and could not see it. The
    mechanism, read and not yet measured on its own: the Dll's lock look
    is the max over the symbol-scale windows of §3.7, and its threshold is
    sized for one cell at pfa 1e-3 with two verifies, so the false-lock
    rate on noise is the max's, not the cell's. The fix is the detector's,
    proven first in `async_dsss_receiver_release.c` with a longer watch
    on noise ([#1264](https://github.com/doppler-dsp/doppler/issues/1264)).
    **Fixed, §12.15:** the looks overlapped — a decision read the same
    noise `n` times; the threshold was right.
- **Two receiver failures in 76 stints.** At each C/N0 one receiver lost
    a healthy emitter and was released `lost` — a false release; at 45
    dB-Hz that receiver's carrier loop wandered 1.3 then 2.7 kHz off
    while its code flag stayed up and its Dll walked 150 chips off the
    code under the wrong aid, so the emitter's next aligned hit was a new
    seed and two receivers reported code lock on one emitter for 3 s
    until the first was released. The second seed is the recovery §10
    describes; the first receiver's code flag on a walked-off code is
    the same false-lock finding as above, seen with the emitter present
    ([#1265](https://github.com/doppler-dsp/doppler/issues/1265); fixed,
    §12.16 — the hand-over, not the receiver).
- **The pool holds.** Never past twelve; at 40 dB-Hz eleven noise seeds
    (0.09 per second against the configured 0.03 and #1064's 0.06), each
    refining to nothing, "tracking" with both flags down and released an
    interval later, as §12.13 said; two hits dropped at 45 dB-Hz while
    twelve slots held ten emitters and two departed ones inside their
    overrun intervals — this soak's churn is a departure every few
    seconds against the design's one a minute, and the headroom is the
    design's. The two hundred and fifty-five `degrade` events at 40 dB-Hz
    are the flags' chatter at the floor, none of it a release.

### 12.15 What was measured (2026-09-06) — the code flag on noise, #1264

**The mechanism was not the one §12.14 read.** The Dll's symbol-aided
detector (§3.7) keeps `Q = ⌈P⌉` timing hypotheses, eight here, each an
EMA of its own windows' power, and takes its looks from the best one. The
guess was that a threshold sized for one cell could not carry the max of
eight. Measured on pure noise with the Dll alone, configured exactly as
the receiver configures it (pfa 1e-3, `n_looks` from `det_n_noncoh` at
the design C/N0), the max costs almost nothing — the mean statistic is 8%
above √(2n) — and the tail is what breaks: **1.7e-2 exceedances per
decision at 45 dB-Hz and 4.2e-2 at 40 for a configured 1e-3, 0.65 and 0.5
false locks per second**, against 1.9e-3 and none for the unaided
detector on the same noise. The cause is the looks, not the threshold. On
a signal the best hypothesis holds and its windows are a symbol apart;
on noise it flips between neighbours whose windows share five of six
partials, and a decision's three looks then read the same noise three
times — a χ² of two degrees of freedom scaled by three against a gate
sized for six, whose tail at the gate is 2.4e-2. The receiver's rule
restarts its release clock on either flag (§10), so every such lock cost
an interval.

**The fix is one comparison in `aid_look()`:** a window that overlaps the
last look's is not a look (`aid_last_end`, running state, blob v10).
Nothing changes with a signal present. On noise: **2.1e-3 per decision
at 45 dB-Hz, 2.5e-3 at 40, 2.9e-4 at pfa 1e-4, and no lock in twenty
seconds** at any of them — the unaided detector's own realized rate,
which is #1064's factor of two over the configured one. Pinned twice:
`test_dll_core` 6b′ feeds the aided detector forty thousand epochs of
noise and asks the exceedance rate within four times pfa and no lock
(without the guard: 1.6e-2 and six locks);
`validate_async_dsss_receiver_release --check` now watches eight seconds
of noise after the switch-off — four release intervals — and asks that
neither flag return (without the guard: 6 and 11 returns in the two
trials). §12.3's table gains the row, 30 trials per C/N0:

| C/N0     | over 240 s of noise after the switch-off | code lock returned | symbol lock returned |
| -------- | ---------------------------------------- | ------------------ | -------------------- |
| 45 dB-Hz | 8 s × 30                                 | once (0.004 per s) | never                |
| 40 dB-Hz | 8 s × 30                                 | never              | never                |

The healthy-signal rows are unchanged: code lock off in no block of the
on-time at either C/N0, drop time 3.5 and 10.8 ms after a switch-off.

**The soak, re-run on it (§12.14's stimulus and scoring, ten emitters,
120 s at each C/N0):** departure → release **2.02 / 2.03 / 2.04 s** at
45 dB-Hz and 2.01 / 2.02 / 2.04 at 40 (was 2.0–6.8 s), no release late,
no false release, no emitter re-locked by a receiver that should have let
it go, one restart of a release clock in four minutes of noise (was 166),
and the check pins the interval plus half a second on every host again.
Nothing else moved: nothing missed, arrival → held 0.05 s mean at 45
dB-Hz and 0.30 at 40, tracking with code lock on 99.6% and 99.7% of held
blocks. One event is left, and it is
[#1265](https://github.com/doppler-dsp/doppler/issues/1265)'s: at 45
dB-Hz one receiver still walks off its emitter mid-stint while its code
flag holds, a second is seeded, and both report code lock for 1.6 s —
understood and fixed in §12.16.

### 12.16 What was measured (2026-09-06) — the hand-over that never pulled in, #1265

**Interference first, and ruled out.** The soak's trace now logs every
crossing of two on-air emitters' code phases within two chips, with their
Doppler difference and relative chip rate — the one way one emitter's
full peak reaches another's prompt correlator. Around the failing stint
(emitter 1's third, 55.7–77.5 s at 45 dB-Hz) every crossing was fast, 30
to 127 chips per second and under 0.3 s, with the other emitter at least
6 kHz away, none at the seed's moment; and no slow crossing (under 5
chips per second) happened anywhere in four minutes at either C/N0.

**The hand-over.** The event log had the number: seeded from a data-block
hit +594 Hz off, the receiver reported *tracking* 12 ms later with its
carrier estimate **−506 Hz** off the truth; symbol lock came and went,
the estimate wandered to −1.4 kHz by 61 s and −2.7 kHz by 75 s, while the
code loop stayed on the emitter's phase throughout (its chip rate was
emitter 1's 37.3 chips per second), and a second receiver was seeded
when a code-flag dip left the row's phase stale. §12.10 had measured the
refine at the pool's shipped margin — 14 dB at 45 dB-Hz sizes a
**two-block** dwell — at **−31 ± 210 Hz**: −506 is a 2.4σ draw, and one
such draw in 49 hand-overs is the 1.6% it predicts. The dwell is sized
by `det_n_noncoh` for *detection* at the derated C/N0, which needs fewer
blocks the higher the C/N0, while the estimate's noise the tracking
chain has to pull in from — a few hundred Hz — does not shrink with it.

**Confirmed by the wrong fix.** The soak with `--refine-margin 22` (18
blocks, 36 Hz): at 45 dB-Hz the double is gone and every stint holds
symbol lock (0.9925 of held blocks), tracking 0.14 s later. At 40 dB-Hz
the same margin derates to 18 dB-Hz and sizes one to four seconds of
dwell, during which the row's phase — advanced on the seed's Doppler
error, hundreds of Hz for a data-block seed, a chip a second — drifts
out of the zone; the next hit seeds a second receiver and 661 545
blocks read two receivers code-locked on one emitter. The lever is a
floor on the dwell in blocks, not a detection margin.

**The fix:** `refine_min_blocks`, default 7 (42 ms, §12.10's floor
dwell, 77 Hz), applied when the refine chain is built and clamped by the
give-up cap; `set_refine_min_blocks()` on the receiver and on the pool.
Pinned in `test_async_dsss_receiver_core`: the default receiver's dwell
at 45 dB-Hz reads 7, 2 with the floor removed (proven red without it),
the cap with a floor above it. The pool's #1261 reproduction removes the
floor explicitly, because with it the wander it pins never happens.

**The soak on it**, ten emitters, 120 s at each C/N0:

|                                           | 45 dB-Hz                        | 40 dB-Hz                  |
| ----------------------------------------- | ------------------------------- | ------------------------- |
| double assignments                        | **0** (was 1, 1.6 s)            | 0                         |
| false releases                            | 0                               | 0                         |
| tracking with symbol lock, of held blocks | **0.9968** (was 0.9910)         | 0.9841                    |
| arrival → tracking, mean / max            | 0.09 / 0.21 s (was 0.06 / 0.18) | 0.35 / 1.30 s (unchanged) |
| departure → release, min / mean / max     | 2.02 / 2.09 / 3.82 s            | 2.01 / 2.02 / 2.04 s      |
| stints missed                             | 0                               | 0                         |

The one 3.82 s release is §12.15's residual: the code flag still returns
on noise at 0.004 per second, and one return inside the interval restarts
the clock once — the rule's own worst case at that rate, two intervals,
which is what the soak now bounds (two returns inside one interval is a
1e-4 event per departure). The sweep is green at both C/N0s.

### 12.17 What was measured (2026-09-06) — step 7's duration and step 8's population: ten minutes, the heap, and the budget

**The run.** The soak of §12.14 with `--duration 600 --events`: ten
emitters for ten minutes at each C/N0, 192 stints each (187 scored; the
five cut by the run's end are not), on the machine's twenty threads.

|                                                                     | 45 dB-Hz                         | 40 dB-Hz                          |
| ------------------------------------------------------------------- | -------------------------------- | --------------------------------- |
| stints scored as missed                                             | **1** (the alias, below)         | **2** (the alias, twice)          |
| false releases (`lost` while on the air)                            | 0                                | 0                                 |
| arrival → held, min / mean / max                                    | 0.00 / 0.05 / 0.73 s             | 0.01 / 0.30 / 1.59 s              |
| arrival → tracking, mean / max                                      | 0.10 / 0.78 s                    | 0.35 / 1.64 s                     |
| held, of on-air blocks after first tracking                         | 1.0014                           | 1.0006                            |
| tracking with code lock, of held blocks; with symbol lock           | 0.9981; 0.9963                   | 0.9953; 0.9710                    |
| departure → release, min / mean / max (n)                           | 2.02 / 2.06 / 4.44 s (181)       | 2.01 / 2.03 / 4.45 s (181)        |
| releases past the interval + 0.5 s; absent                          | 3; **1** (the flag, below)       | 1; 0                              |
| double assignments (two receivers code-locked on one emitter)       | **1**, 0.14 s                    | **3**, 5.6 + 7.6 + 7.4 s          |
| seeds matching no emitter                                           | 2                                | 47                                |
| on-time releases; most slots assigned                               | 17; 11                           | 16; 12                            |
| log: seeded / tracking / degrade / lost / released (lost + on-time) | 213 / 213 / 188 / 187 / 187 + 17 | 255 / 255 / 1328 / 231 / 231 + 16 |

The population holds for ten minutes as it did for two: nothing false,
nothing dropped, the release at the interval in 360 of 362 departures.
Three things ten minutes found that two could not, each read from the
event log at its moment:

- **The tile-edge alias — a seed one tile off, and what it costs.**
    Emitter 3 sits at +12 288 Hz, 68 Hz inside the edge of a 4 888 Hz
    tile. Its eleventh stint (297.7–326.1 s) was seeded at **297.723 s at
    both C/N0s** from the row at **+7 394.9 Hz — exactly one tile low** —
    and at 40 dB-Hz its sixth (145.4 s) likewise, the same 7 394.9 each
    time: the neighbouring tile sees the emitter's energy folded to its
    own edge and the pick reported that tile's row. The refine pulled
    4.9 kHz in and the receiver tracked the emitter with both flags up
    (+12 285 Hz, C/N0 read 38 dB-Hz) until it left; the score, which
    accepts a seed within one tile of the truth (§12.14), called the stint
    **missed** and the seed one that matched no emitter — all three
    misses of the run, and the pool missed none of them. What the alias
    does cost is at 40 dB-Hz: the pool advances a live row's code phase
    on the seed's Doppler until the loop locks, and a Doppler a tile wrong
    is 9.8 chips per second of phase error, so the row leaves its own
    one-chip zone inside the refine's dwell and the next hit seeds a
    second receiver — 145.443 and 145.537 s, 94 ms apart, both at
    +7 394.9 Hz. One of the three 40 dB-Hz doubles (7.6 s, emitter 2 at
    the same +7 394.9) is this; §12.16's floor did not remove it because
    the seed is not noisy, it is wrong by a tile. The pick should report a
    peak in the tile that owns it, and the score should accept a tile's
    edge; filed as #1270 and fixed at the pick (§12.18). **The other two
    doubles (5.6 and 7.4 s) are not the alias**: emitters 1 and 7 were
    seeded from a data block 658 and 806 Hz off, and each receiver
    reported tracking 53 ms later at the seed's own frequency — the
    refine had not moved it — and held code lock without symbol lock
    (0.45 and 0.00 of its held blocks) until the emitter's next aligned
    hit seeded a second receiver, which did pull in. §12.16's hand-over
    that never pulled in, at 40 dB-Hz and a data-block seed, twice in
    187 stints (#1273).
- **One receiver's code flag on noise, 250 times the rate.** Emitter 1
    left at 432.41 s; its receiver (slot 9) reported both flags down at
    once, and then its code flag returned **six times in seven seconds**
    — 433.8, 434.1, 434.7, 435.4, 437.2 and 439.1 s, every one `code 1   sym 0` with the emitter off the air — each restarting the release
    clock, so the release never came: the emitter returned at 439.52 s
    into its own receiver (the seventh flicker, at 439.6 s, is the real
    lock), and the fresh seed the searcher made for it held a second slot
    for 0.14 s. §12.15's 0.004 per second is the population's mean over
    the run; this receiver ran at one per second for seven seconds, once
    in 181 departures. Filed as #1271.
- **The heap read +53 and +38 KiB over ten minutes, and nothing leaked
    — two accountings, neither the pool's.** The watch of §5.1 (a sample
    a second, re-based at each slot's first tracking) grew by 16 KiB in
    thirty seconds and 53 in six hundred, and every candidate measured
    0 B in isolation — the event log over a thousand events, a receiver
    through seed, track and reset. The first part is glibc's **tcache**:
    freed chunks kept per thread and counted by `mallinfo2` as in use,
    filling for as long as the run meets a size it has not seen; with
    `glibc.malloc.tcache_count=0` the same run reads +32 KiB, and the
    soak now re-execs itself once with that tunable. The second part
    was found by shape: the +32 came in two clusters, +11 KiB over
    225–240 s and +20 over 440–500 s, in steps of 1.2 then 2.4 KiB at
    seeds, flat for the 180 s between through forty seeds, identical to
    0.1 KiB between a 300 s and a 600 s run — and not the allocator's
    arenas either (counted through `malloc_info`: twenty from the
    warm-up on, none created later). It was **the harness's own stint
    records**, an array per emitter that doubled at the ninth and
    seventeenth stint, 8 then 16 records of about 150 bytes; ten
    emitters cycling every 19–38 s reach their ninth stint together near
    225 s and their seventeenth near 450 s. The records are now sized
    for the run before the base is taken, and the ten-minute run then
    reads **+1.6 KiB at most at 45 dB-Hz and +0.0 at 40** — §5.1's
    requirement, held at ten minutes (the run's remaining failures are
    #1270's and #1271's). The resident
    high-water mark is reported and no longer gated: the same stimulus
    read +1.7 MiB on one run and +0.0 on the next, and the 30 s and
    600 s runs settled at +2.5 to +5.9 MiB, no larger for twenty times
    the length — a process-wide number that moves with twenty workers'
    schedule, not with time.

**The budget, the population as one run (step 8).** `--budget --duration 60`: the summed stimulus carried to 13 MSa/s, the shipped `DDC` bringing
it back to two samples per chip on the arbitrary-ratio path §6.4 forces,
the pool taking the block, the time inside each measured — on this box's
twenty threads, nothing else running, ten emitters at each C/N0 and all
ten tracked (19 stints scored, none missed, the release at 2.02–2.04 s).

|                                                     | 45 dB-Hz  | 40 dB-Hz  |
| --------------------------------------------------- | --------- | --------- |
| inside the DDC, of real time at 13 MSa/s            | 0.32      | 0.32      |
| inside `push()`, of real time                       | 3.80      | 2.16      |
| the chain, of real time at 13 MSa/s                 | **4.12**  | **2.48**  |
| the same chain fed 2.31× faster, the 30 MSa/s floor | **9.51**  | **5.71**  |
| emitters tracked, of ten; stints scored; missed     | 10; 19; 0 | 10; 19; 0 |

**The requirement is missed by its own words** — under 0.5 at both was
the target, and the chain runs at 4.1× real time at the operating point
and 9.5× at the floor, on twenty threads of one box (§6.1's server has
48 cores; this is not that machine, and one process is not the
"processes as needed" of §1.1). The stage that owns the excess is
named by §12.8: the block searcher at `D = 154` is 2.6–2.9× real time on
four to eight threads, most of the pool's 3.8, and its per-cell passes —
the mask copy, the list's scans, the column gather striding by
`code_bins` — are where §12.8 says the depth's cost is; the receivers
are the rest, and the front end is the 0.32 the DDC's serial path costs
here (§12.1's bench priced it 0.18 of a core at the minimum of rounds;
this is a run's mean). Two things this run does not settle: the pool
costs 1.8× more of real time at 45 dB-Hz than at 40 for the same
population and the same count tracked, unattributed here; and the number
is one box's — the fraction scales with the threads the searcher's roll
is given (§12.8's fan), so what the server does with 48 is a measurement
on the server. Step 8's next thing to attack is the searcher's depth.

\*Note, 2026-10-17: which stage owns the excess in this run is not measured; the budget run
did not split the chain's time by stage. §12.8 measured the block searcher alone after
17230fd25 at 1.3–1.6× real time on four to eight threads, against the 2.6–2.9× this
entry first wrote.

______________________________________________________________________

### 12.18 What was measured (2026-09-07) — the tile-edge alias, #1270

**The ambiguity, measured on the pool's grid** (one emitter through the
channel, code-only, the carrier told, one look per block, at 45 dB-Hz;
`validate_acq_block_coherent`'s edge run and a probe on its stimulus):

| emitter Doppler       | position       | hand-offs a tile off, of 57 | true row over the aliased row |
| --------------------- | -------------- | --------------------------- | ----------------------------- |
| 12 220 Hz             | on the edge    | **27**                      | +0.00 dB                      |
| 12 288 Hz (emitter 3) | 68 Hz inside   | **10**                      | +0.03 dB                      |
| 12 400 Hz             | 180 Hz inside  | 0                           |                               |
| 12 100 Hz             | 120 Hz outside | 0                           |                               |

The surface holds the two hypotheses at the same row index of adjacent
tiles and cannot tell them apart: each tile is the shared epoch spectrum
rolled by whole bins of one span (4 888 Hz), so an edge emitter carries
half a span of residual inside the epoch in both neighbours, the same
sinc loss to 0.03 dB, and the slow-time transform folds the rest modulo
the epoch rate. The band is about ±100 Hz around each of the twenty
edges. Emitter 3's seeds in §12.17 were three draws of this one in six.

**The fix, and its proof.** The pick is now asked at the row's frequency
(§2.3, `acq_resolve_tile_alias`): three hypotheses per listed peak on the
block's raw epochs. With it, none of 59 decided blocks is a tile off at
either C/N0, on the edge or 68 Hz inside, the worst error 5 Hz. The
code-rate walk's sign was checked by flipping it: at ±46 436 Hz (the
edge nearest ±50 kHz) and 36 dB-Hz the flipped walk hands off 13 of 29
a tile away, the shipped one none; at 40 dB-Hz 2 of 29 against none.
Data-only blocks (PRBS through the whole block) hand off one or two picks
in forty, 20 kHz — four tiles — from the emitter: §12.7's smeared copies,
not this mechanism, and a ±1 tile test does not move them. The blob
grows by the raw block (5% at `D = 154`), version 4, so a mid-block
resume decides as the unbroken run would; `test_acq_core`'s split found
that before the blob carried it.

**The ten-minute soak on it** (the same stimulus as §12.17): no stint
scored missed at either C/N0 (was 1 and 2); the 45 dB-Hz half otherwise
identical to the block, #1271's receiver included; at 40 dB-Hz the
doubles fall from 20.6 s of shared code lock to 13.0 s — the alias's
7.6 s gone, the two data-block seeds that never pulled in (#1273)
untouched, as they should be.

______________________________________________________________________

### 12.19 What was measured (2026-09-07) — the receiver that followed a neighbour, #1271

**The mechanism, read from the trace.** After emitter 1 left at 432.41 s
of the 45 dB-Hz soak, its receiver's code phase advanced at 44.8 chips
per second where it had tracked at 37.3, its both-down clock reset every
20–130 ms, and every one of its sixteen code-flag returns sat within
0.5 chip of slot 0's live phase — emitter 0, always on, 3.8 kHz above
its carrier, whose chips run at exactly 44.8 per second. The
free-running code loop had captured the neighbour's code and followed
it, the code flag flickering on a carrier 3.8 kHz wrong. Departed
receivers in general free-ran at up to ±90 chips per second (median
+40) — every one of them sweeping through every live emitter's phase —
and this one happened to meet one crossing slowly enough (7.5 chips per
second relative) to pull in.

**The fix: the loops hold (§10).** Once locked, both flags down hold
both loops at the state marked with both flags up, the detectors still
looking; one flag down is a degrade and the loops run. Three things the
first cuts got wrong and the harnesses caught: a hold taken at the
flag's drop keeps the 23 ms of noise-driven updates before it (+2.4
chips per second); a hold of the last steer's full output keeps its
proportional term — a phase correction for one interval — as a rate (+14
chips per second), so the hold is the filter's integrator alone, marked
while both flags are up; and a code loop held on the symbol flag alone
cannot ride out two live emitters crossing each other's code phase —
the ten-minute soak on that cut had emitter 8's receiver both-down 0.8 s
before its emitter left and emitter 4's doubled, where the run before
it had neither. The harness's `cross-on` event (475 Hz off, 0.95 chips
per second, the emitter staying on) measures it: held on the symbol
flag, both flags stay down for the remaining 7.7 s of the watch in every
settled trial at both C/N0s; held on both flags, over thirty trials code
lock holds in 25 of 30 at 45 dB-Hz (five dips of 155 ms) and 29 of 29 at
40, the flags are never down together for more than 5.5 ms, and every
receiver has both flags at the end — a few on the neighbour rather than
their own (mean rate +0.25 and +0.13 chips per second against the
neighbour's 0.95): two equal signals within half a chip and 475 Hz are
one peak to the loops, #1275's regime, not the hold's.

**Proven on the release harness's new `cross` event**: a second emitter
through the channel at CROSS_PPM of the carrier, on the air throughout,
its burn-in chosen so its code phase meets the departed receiver's
0.6 s after the switch-off; measured, the code flag's returns over the
8 s watch and the receiver's chip rate over the watch's last two
seconds (a receiver that follows runs at the neighbour's rate):

| neighbour                | coast: returns (3 seeds) | coast: rate      | free-running: returns | free-running: rate         |
| ------------------------ | ------------------------ | ---------------- | --------------------- | -------------------------- |
| 3.8 kHz off, 7.6 chips/s | 0, 0, 0                  | 0.00             | 1, 0, 1               | drifting, 2–6 chips/s      |
| 2 kHz off, 4 chips/s     | 8, 8, 10 (the crossing)  | **0.00**         | **232, 241, 252**     | **4.00 — the neighbour's** |
| 1 kHz off, 2 chips/s     | 6, 0, 14                 | 0.00, 2.00, 0.00 | 1, 0, 3               | 2.00 — the neighbour's     |
| 500 Hz off, 1 chip/s     | followed, symbol lock    | 1.01             | followed, symbol lock | 1.01                       |

The `--check` pins the 2 kHz row by the chip rate after the crossing (under 1;
4.00 without the coast; [§12.34](#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds) has the spread over 3,300 seeds). The last two
rows are #1275: within a kilohertz and a chip or two a second the
carrier loop pulls the neighbour in and to the receiver it is a return;
of the order of 1e-3 per departure with ten emitters over ±50 kHz, and
the pool's to tell apart. Over the harness's thirty trials per event the
hold costs nothing §12.15 measured: at 45 dB-Hz the switch-off's code
flag returns **0 times in 240 s** of noise (was 0.004 per second), the
fades come back 30/30 and 29/30, the phase step holds code lock 30/30;
at 40 dB-Hz one return in 240 s, the fades 30/30. The crossing at 2 kHz
and 4 chips per second blips the code flag about seven times per pass
and is followed on one trial in 28 at 45 dB-Hz and one in 29 at 40 — the
tail of the same band #1275 names.

**The ten-minute soak on it** (the stimulus of §12.17): at 45 dB-Hz no
stint missed, no false or absent release, **no double** (was one of
0.14 s), the release 2.02 / 2.04 / 4.46 s over 183 departures with one
restart of the clock in the whole run (was sixteen on one receiver), and
the #1271 receiver released 2.0 s after its emitter left; at 40 dB-Hz the
two #1273 doubles and nothing else, the release 2.01 / 2.03 / 4.45 s. The
cut that held on the symbol flag alone had, on this same stimulus,
emitter 8's receiver both-down 0.8 s before its emitter left and a new
0.15 s double on emitter 4 at the live crossing of §12.19's third lesson;
the rule as shipped has neither.

______________________________________________________________________

### 12.20 What was measured (2026-09-08) — the searcher's surface as a code tracker

**Harness:** [`acq_surface_jitter.c`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/acq_surface_jitter.c) (`make validate-c`;
its `--check` is in the C suite), beside `dll_aid_jitter.c` and in its
shape. The question it answers came out of the cancellation discussion:
the searcher computes every emitter's code phase and Doppler at full
price every dwell, and each hand-off receiver then re-derives the same
position with its own DLL. The surface's cells sit on the DLL's own
half-chip grid, so the normalised `(L − E) / (L + E)` at an emitter's
cell *is* the DLL's discriminator, integrated over a 31.5 ms dwell instead
of an epoch. If it reads the code phase as well as the loop does, the
searcher can own the position and a receiver keeps only what lives at
symbol rate.

**Method.** The pool's own engine — ±50 kHz, 21 tiles, D = 154 with the
carrier told, `interp` 2, so 6468 rows of 15.9 Hz — fed one emitter from
the shipped synth at the operating point (PRBS data, the 450-of-4950
code-only window) through the shipped `doppler_channel` at 0 and 18 ppm
of 2.5 GHz, noise from the shipped `awgn` after the channel. Its surface
is read through the sink every decided dwell **at the cell nearest the
truth**, the cell a locked tracker would be holding, so the number is
the discriminator's noise and not a detector's; the truth is the synth's
clock through the channel's mapping at the dwell's middle (§12.11). The
discriminator's characteristic across the cell (its S-curve, ten bins)
and the truth's constant are calibrated once on a clean, code-only,
dilated sweep and inverted per dwell. Dwells whose block lies inside the
window are scored apart from dwells under data; under data the tile's
rows are summed as power (Parseval: the per-epoch non-coherent sum,
which the surface still holds when the coherent peak is spread across
the rows). 800 dwells per cell, 59 of them in the window.

**Calibration, clean at 18 ppm, 200 dwells:** the surface's chip axis
is the truth's mapping to −0.003 chip with no drift (0.00016 chip per
dwell over the sweep); the S-curve is monotone across the cell, its
slope through the origin −0.314 chip per unit on the truth's row and
−0.208 on the tile summed (the sign is the column convention; a
triangular chip would give 0.5, and the channel's resampler widens the
pulse to a chip, §12.12); inverted on its own sweep it reads the truth
to **0.0011 chip RMS**. So the discriminator's shape is not the limit.

**Per-dwell error at the truth's cell** (chips; 59 window and 741 data
dwells per row; the DLL column is §12.5's closed-loop per-epoch jitter):

| C/N0, ppm | window: E/L bias, σ | window: Doppler σ | data: tile-sum bias, σ | data: argmax within a chip | DLL, §12.5 |
| --------- | ------------------- | ----------------- | ---------------------- | -------------------------- | ---------- |
| 45, 0     | −0.002, **0.015**   | 0.2 Hz            | −0.170, 0.008          | 100%                       | 0.013      |
| 45, 18    | −0.006, **0.015**   | 0.4 Hz            | −0.003, **0.085**      | 100%                       | 0.013      |
| 40, 0     | −0.006, **0.026**   | 0.3 Hz            | −0.213, 0.009          | 57%                        | 0.021      |
| 40, 18    | −0.007, **0.026**   | 0.8 Hz            | −0.002, **0.116**      | 57%                        | 0.021      |

The three-point parabola on the same cells, the calibration-free
alternative, reads 0.26 chip in the window and half a chip at 0 ppm: the
pulse is not a parabola, and an interpolated peak without its S-curve is
not a code phase. The Doppler rows carry a +3.7 Hz bias at 0 ppm that is
absent at 18 ppm, a quarter of a row, not explained here.

What it settles, and what it leaves:

- **In the window the surface reads the code phase as well as the DLL,
    and the Doppler with it.** 0.015 against 0.013 at 45 dB-Hz and 0.026
    against 0.021 at 40, and these are single-dwell reads with no loop
    behind them, where the DLL's numbers are closed-loop at `bn 0.002`
    (about 50 ms of averaging); a filter over two dwells sits under the
    loop. The Doppler comes with it at under a hertz, which the DLL does
    not give and the receiver's carrier loop exists to find. The idea has
    legs where the searcher is coherent.
- **Under data the truth's row is empty and the tile's sum is the
    read.** A data-modulated block spreads the emitter across its tile's
    rows (§2.3), so the coherent discriminator reads 0.1 chip of noise;
    the rows summed as power read the phase at 0.085 chip per dwell at
    45 dB-Hz and 0.116 at 40, unbiased over a sweep. Between windows the
    code drifts at a known rate — the row's Doppler to a hertz is 0.002
    chip per second of rate error — so a tracker dead-reckons on the
    Doppler and corrects on these reads; over the 1.66 s between windows
    that is 53 of them.
- **The tile-summed S-curve is not one curve.** At 0 ppm, with the truth
    held at one sub-cell offset, the tile's sum reads 0.17 and 0.21 chip
    biased with the S-curve calibrated at 18 ppm, at 0.008 of scatter: the
    summed pulse's shape moves with the residual drift the tile's own
    code-rate hypothesis leaves, which is zero at 0 ppm and up to a
    quarter chip per block at a tile's edge. A tracker on this read needs
    the S-curve at its working drift, or a read the drift does not shape —
    the engine holds the block's raw epochs, and a prompt re-summed at
    the tracked rate is one. Open.
- **A detector would lose the emitter between windows at the floor.**
    The surface's own maximum is the emitter in every window dwell, and
    under data in 100% of dwells at 45 dB-Hz but **57%** at 40: a tracker
    that re-found the peak each dwell would leave the emitter 43% of the
    time at the floor. The cell has to be held, which is what a
    discriminator is for.
- **Not measured here:** a closed loop (no loop is built; these are the
    measurement's noise and bias, which bound what a loop can do), the
    symbol-rate detector a receiver would keep, pull-in, and two emitters
    in one tile.

______________________________________________________________________

### 12.21 What was measured (2026-09-08) — the coherent discriminator on the engine's complex intermediates

**What was built.** Three reads of what the block-coherent engine
already holds per cell before a magnitude is taken, declared on the
manifest so the Python face follows, each a copy in the engine's own
size and 0 where the engine has none: `dp_acq_surface_complex()`, the
coherent dump the last dwell was decided on (a non-coherent dwell is a
power sum and reads 0); `dp_acq_block_prompt(tile, col)`, one cell's column
of the last whole block — the D per-epoch complex correlations at that
code phase, rolled to the tile's centre and shifted to the block's
middle by the tile's code-rate hypothesis, the despread stream at epoch
rate; `dp_acq_block_raw()`, the block's D epochs as pushed, for a
re-correlation at any phase, rate or symbol boundary the engine's grid
does not have. `test_acq_core` pins the modulus against `mag_buf`, the
maximum against the reported cell, the raw block against the pushed
samples, the prompt's column as the largest over every column of the
tile, and 0 on a partial block and out-of-range indices; the column and
raw sabotages were watched go red.

**What was measured.** §12.20's harness, [`acq_surface_jitter.c`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/acq_surface_jitter.c), with
three reads added at the same cell, the truth's: the coherent
discriminator `Re(conj(P) (L − E)) / |P|²` on the complex surface's
truth row, calibrated and inverted through its own S-curve like the
magnitude one; the same formed per epoch from the block's prompt column
at the three cells and summed over the block, `Σ Re(conj(P_k)(L_k − E_k)) / Σ |P_k|²` — data-invariant, since an epoch's three cells carry
the same symbol — which is the read under data; and a linear phase fit
along the prompt column, de-rotated first by the Doppler a tracker
holds, unsquared in the window and on P² under data. 800 dwells per
cell, 59 in the window; the clean calibration reads the coherent
S-curves to the same 0.001 chip as the magnitude one.

**Per-dwell error at the truth's cell** (chips; the DLL column is §12.5's
closed-loop per-epoch jitter; the magnitude reads are §12.20's):

| C/N0, ppm | window: magnitude E/L σ | window: **coherent** σ | data: magnitude tile-sum σ | data: **per-epoch coherent** bias, σ | DLL   |
| --------- | ----------------------- | ---------------------- | -------------------------- | ------------------------------------ | ----- |
| 45, 18    | 0.015                   | **0.012**              | 0.085                      | −0.004, **0.031**                    | 0.013 |
| 40, 18    | 0.026                   | **0.021**              | 0.116                      | −0.003, **0.065**                    | 0.021 |
| 45, 0     | 0.015                   | 0.012                  | 0.008 (biased −0.17)       | −0.040, 0.010                        | 0.013 |
| 40, 0     | 0.026                   | 0.021                  | 0.009 (biased −0.21)       | −0.095, 0.015                        | 0.021 |

The Doppler from the de-rotated phase fit reads the rows' own number in
the window at 45 dB-Hz (0.5 Hz against 0.4) and 30 Hz under data; at 40
dB-Hz the fit's unwrapping fails at 3 dB of per-epoch SNR (33 Hz in the
window against the rows' 0.8), so the rows are the Doppler estimator
and the fit is not. The fit's residual is 0.33 rad per epoch in the
window at 45 dB-Hz: the carrier phase noise a symbol detector would see
per epoch, before any symbol-length integration.

What it settles, and what it leaves:

- **The coherent read is the better one everywhere, and under data it
    is the read.** In the window it takes 16 to 18% off the magnitude
    jitter, to 0.012 at 45 dB-Hz against the DLL's 0.013, per single
    dwell with no loop. Under data the per-epoch coherent discriminator
    reads 0.031 chip per dwell where the magnitude tile-sum read 0.085,
    unbiased over a sweep — the quadrature noise the magnitude kept is
    gone, and the epochs sum with their signs intact.
- **What separates it from the loop under data is the epoch, not the
    read.** 0.031 per 31.5 ms dwell is 0.025 at the DLL's averaging, twice
    the loop's 0.013. The DLL's discriminator runs on the symbol-aided
    window, six of a symbol's 7.24 partials with the transition partial
    left out (§12.5); the epoch-dot runs on whole epochs, and at 1.83
    epochs per symbol 55% of them straddle a transition and partly cancel
    (§12.2). The block's raw samples are now exposed for exactly this: a
    symbol-aligned re-correlation on `block_raw` at the tracked phase is
    the DLL's own window, on the searcher's timing, and it is the next
    number to take.
- **The normalisation is SNR-dependent, as a normalised discriminator's
    is.** At 0 ppm, with the truth held at one sub-cell offset near the
    cell's edge, the epoch-dot reads 0.04 chip biased at 45 dB-Hz and 0.10
    at 40, with 0.01 of scatter: `Σ |P_k|²` carries the noise power, so the
    gain calibrated clean shrinks with C/N0 and the read falls short of
    the offset. Over a sweep the bias averages out and hides in the σ. A
    tracker wants the gain at its C/N0 — the engine's own `noise_est` is
    the correction — or an unnormalised loop whose gain is set by the
    prompt's tracked amplitude.
- **The window's Doppler belongs to the rows; the phase belongs to the
    column.** The rows read the frequency to under a hertz at both C/N0s
    (§12.20); the column's phase fit matches them only where the
    per-epoch SNR lets it unwrap. What the column uniquely gives is the
    phase itself, 0.33 rad per epoch at 45 dB-Hz.
- **Not measured here:** a closed loop, the symbol-aligned re-correlation
    on the raw block, the detector's decisions, two emitters in one tile.

______________________________________________________________________

### 12.22 What was measured (2026-09-08) — the symbol-aligned re-correlation on the raw block

**What was built.** The read §12.21 said was owed: the DLL's own
symbol-aided window, on the searcher's timing, run over the block's raw
samples. No new correlator — the shipped `Dll`, its loop held
(`set_coast`), the dilation as a rate aid from the held Doppler, the
symbol window on, fed the block wiped of the held Doppler by the shipped
`LO`, as a receiver's Costas wipes it before its DLL, and **put at the
cell's phase at every block's start**. That last needed one primitive the
loop did not have, `dp_dll_set_code_phase(chips)`: the NCO moved, nothing
else touched, the other half of the coast for a holder on another clock.
It also found two defects on the coast itself, fixed here: `steer()`
returned before computing the discriminator, so a coasting loop's `.e`
probe read 0 for as long as it coasted; and the header's `dp_dll_update()`,
the `segments == 1` path and a second copy of the same discriminator and
steer, had no hold at all and kept steering with `coast` set. Both hold
after `last_error` now, pinned in `test_dll_core`; the duplication is
[#1280](https://github.com/doppler-dsp/doppler/issues/1280).

**Two things the build measured on the way.** A coasting loop drifts on
its 32-bit NCO's quantisation of the rate aid: **−1.88 chips per second**
at 18 ppm, 0.06 chip per block, so the correction is per block and not
per second. And the DLL's 256-chip partials integrate 2.3 cycles of the
emitter's 45 kHz carrier when the block is not wiped, a 17 dB loss a
clean stream survives and a noisy one does not: un-wiped, the running
loop read locked 0% at 45 dB-Hz with its discriminator scattering to
the clamp, and its converged phase sat 2.7 chips from the cell; wiped,
it locks 100% of the time and converges 0.002 chip from the cell at both
C/N0s, which is the receiver's own case and the harness's check that its
loop is the receiver's before the coasting read is scored.

**The measurement.** The S-curve of the held loop's discriminator over
its seed offset, ten clean runs across the cell on the data stream:
monotone, zero at +0.03 chip, 1.6 per chip, 0.04 of scatter within a
block. Then, at every dwell of §12.20's runs, the loop put at the truth's
cell plus 0.1 chip at the block's start, fed the wiped block, and the
mean of its discriminator over the block inverted through the curve:

| C/N0, ppm | data: coasting DLL bias, σ | data: per-epoch coherent σ (§12.21) | data: magnitude σ (§12.20) | window: coasting DLL σ | DLL closed loop (§12.5) |
| --------- | -------------------------- | ----------------------------------- | -------------------------- | ---------------------- | ----------------------- |
| 45, 18    | +0.003, **0.014**          | 0.031                               | 0.085                      | 0.015                  | 0.013                   |
| 40, 18    | −0.010, **0.026**          | 0.065                               | 0.116                      | 0.025                  | 0.021                   |
| 45, 0     | +0.046, 0.013              | 0.012 (biased −0.05)                | 0.008 (biased −0.17)       | 0.012                  | 0.013                   |
| 40, 0     | +0.026, 0.025              | 0.018 (biased −0.11)                | 0.009 (biased −0.21)       | 0.023                  | 0.021                   |

What it settles:

- **The searcher-timed tracker reads the code phase under data as well
    as the loop does.** 0.014 chip per 31.5 ms block at 45 dB-Hz and
    0.026 at 40, against the closed loop's 0.013 and 0.021 — the same
    window, the same discriminator, on the searcher's timing instead of
    the loop's, with no loop closed and the phase put back once a block.
    The 0.031 the per-epoch coherent read left on the table (§12.21) was
    the epoch straddling a symbol, as said; the symbol window recovers it.
- **What the tracker is, then.** A searcher that lists and holds cells,
    and per held cell: a coasting DLL corrected once a block from the cell
    and reading between, fed the block wiped at the row's Doppler, whose
    prompt at symbol rate is the detector's input. No refine, no hand-off,
    no lock detector deciding presence, no loop pulling in from a seed.
    Every part of it is a shipped object; what §12.20 to §12.22 measured
    is that the parts read as well as the loop they replace.
- **The 0 ppm bias is the S-curve's, not the read's.** Calibrated at 18
    ppm, where the held loop drifts 0.06 chip across a block, the curve's
    zero carries half that; at 0 ppm the aid is zero, the NCO is exact
    and nothing drifts, and the read sits 0.03 to 0.05 chip off. A
    tracker calibrates at its working drift, or corrects the aid's
    quantisation once it is measured.
- **Not measured here:** the correction closed on the searcher's cell
    rather than the truth's (§12.20's argmax holds the emitter in every
    window dwell and under data at 45 dB-Hz; at 40 the cell must be held,
    and this read is what holds it), two emitters, and the symbol detector
    on the prompt.

______________________________________________________________________

### 12.23 What was measured (2026-09-08) — the correction closed on the searcher's own cell

**What was built.** §12.22's read, with the truth taken out of the loop.
[`acq_surface_jitter.c`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/acq_surface_jitter.c) gains a held mode: the tracker acquires at the
first window dwell from the surface alone — the argmax cell, the
calibrated E/L on its row for the phase within the cell, the parabola
over the rows for the Doppler, which is also the code rate since the
chips dilate with the carrier — and from there dead-reckons the held
phase across each block on that rate, puts the coasting DLL at it plus
the seed offset, feeds the block wiped at the held Doppler, and corrects
the held phase by the whole of what the loop read, once the symbol aid
has settled (six blocks). The DLL and the wipe open at acquisition; the
truth is consulted only to score, as the phase the tracker held at each
block's middle. The calibration constants (`c0`, the DLL's convention,
the S-curves) are the clean sweep's, as a tracker would carry them.
800 dwells per row, 25 s; the same seeds' truth-cell runs sit beside
them.

**The measurement** (chips; the truth-cell column is §12.22's read on a
fresh seed, the DLL column §12.5's closed loop):

| C/N0, ppm | acquired: chips, Hz from the truth | data: held phase bias, σ | window: held σ | worst error | left the cell | truth-cell read σ    | DLL   |
| --------- | ---------------------------------- | ------------------------ | -------------- | ----------- | ------------- | -------------------- | ----- |
| 45, 18    | +0.006, +0.5                       | −0.004, **0.014**        | 0.013          | 0.046       | never         | 0.014                | 0.013 |
| 40, 18    | +0.011, +0.7                       | +0.012, **0.027**        | 0.025          | 0.099       | never         | 0.026                | 0.021 |
| 45, 0     | +0.017, +3.6                       | −0.040, 0.014            | 0.020          | 0.074       | never         | 0.013 (biased +0.05) | 0.013 |
| 40, 0     | +0.027, +3.5                       | −0.026, 0.026            | 0.028          | 0.089       | never         | 0.025 (biased +0.03) | 0.021 |

Under data at 40 dB-Hz the surface's own maximum was the emitter in 58%
of dwells (§12.20's 57%); the held tracker was within a tenth of a chip
in every one of them.

What it settles:

- **Closed on its own cell, the tracker holds the emitter at the loop's
    jitter and never loses it.** 0.014 chip per block at 45 dB-Hz and
    0.027 at 40 against the closed loop's 0.013 and 0.021, over 799
    blocks per row, the worst excursion under a tenth of a chip — where
    a detector re-finding the peak would have left the emitter 42% of
    the time at the floor. The searcher-timed tracker of §12.22 is now
    measured whole: acquisition, dead reckoning, the correction, and
    nothing of the truth in it.
- **The held phase carries the read's noise, because the correction is
    the whole read.** The held σ equals the truth-cell read's σ in every
    row: put at the read, the phase inherits it. A tracker that wants to
    sit under the loop filters the correction — a gain `g` on it leaves
    `g / (2 − g)` of the read's variance and lets the dead reckoning
    carry the rest, which the Doppler's under-a-hertz read allows
    (0.001 chip per second of rate error at 0.5 Hz). Not measured; the
    gain is the tracker's one design parameter.
- **The held phase sits at minus the read's bias.** The correction drives
    the read to its calibrated zero, so the held phase settles at the
    negative of §12.22's bias: −0.004 against +0.003 at 45 dB-Hz and
    18 ppm, +0.012 against −0.010 at 40, and at 0 ppm the S-curve's
    0.03–0.05 chip with its sign reversed. The 0 ppm bias is the
    calibration's (§12.22), and calibrating at the working drift removes
    it from the held phase the same way.
- **The Doppler seed's row bias is harmless.** At 0 ppm the parabola
    over the rows reads +3.6 Hz, §12.20's unexplained quarter-row; as a
    rate that is 0.007 chip per second, 0.0002 per block, which the
    correction absorbs without trace.
- **The gate.** `--check` at 45 dB-Hz and 18 ppm: the tracker acquires
    within a tenth of a chip and 20 Hz, never leaves the cell, and holds
    the phase within twice the loop's jitter without bias. Sabotaged by
    reversing the correction's sign (the held phase walks a chip off in
    both classes) and by dropping the dead reckoning (at 18 ppm the
    phase falls 2.8 chips behind per block); both go red.
- **Not measured here:** the filtered correction, two emitters in one
    tile, and the symbol detector on the prompt.

______________________________________________________________________

### 12.24 What was measured (2026-09-08) — the filtered correction

**What was built.** §12.23's tracker with a gain on its correction:
the held phase moves by `g` times what the coasting DLL read, once a
block, and the dead reckoning on the held Doppler carries the rest. A
first-order loop on a white read keeps `g / (2 − g)` of the read's
variance; the harness prints that prediction from the gain-1 row beside
each measured one. Gains 1, 1/2, 1/4 and 1/8 at 18 ppm, both C/N0s, the
same seeds as §12.23, 800 dwells each.

**The held phase under data, per block** (chips; the prediction is
`sqrt(g / (2 − g))` of the gain-1 σ; the excess is what is left in
quadrature):

| gain | 45 dB-Hz: σ, predicted, excess | worst | 40 dB-Hz: σ, predicted, excess | worst | left the cell |
| ---- | ------------------------------ | ----- | ------------------------------ | ----- | ------------- |
| 1    | 0.0144, 0.0144, —              | 0.046 | 0.0272, 0.0272, —              | 0.099 | never         |
| 1/2  | 0.0087, 0.0083, 0.0026         | 0.031 | 0.0167, 0.0157, 0.0057         | 0.062 | never         |
| 1/4  | 0.0064, 0.0054, 0.0034         | 0.022 | 0.0114, 0.0103, 0.0049         | 0.045 | never         |
| 1/8  | **0.0052**, 0.0037, 0.0037     | 0.018 | **0.0082**, 0.0070, 0.0043     | 0.034 | never         |

The bias is the gain's to leave alone: −0.004 at 45 dB-Hz and +0.012
at 40 at every gain, §12.23's S-curve zero. The window class reads the
same curve (0.0128 → 0.0046 at 45 dB-Hz, 0.0249 → 0.0071 at 40).

What it settles:

- **The filtered tracker sits under the loop it replaces.** At gain 1/8
    the phase held on the searcher's own cell is 0.0052 chip at 45 dB-Hz
    and 0.0082 at 40, against the closed DLL's 0.013 and 0.021 — 2.5
    times under it at both — with the worst excursion in 25 s under
    0.035 chip and the cell never left. The correction's time constant
    is eight blocks, a quarter of a second, which the dead reckoning
    carries without trace: at the Doppler the surface read (0.7 Hz off
    at 40 dB-Hz), the rate error is 0.0003 chip per block and its lag
    at gain 1/8 is 0.002 chip.
- **The read is white to gain 1/2, and below that a floor shows.** The
    measured σ follows the first-order line at gains 1 and 1/2 and then
    leaves it: the excess in quadrature is 0.0035 chip at 45 dB-Hz and
    0.0045 at 40 at gains 1/4 and 1/8, nearly the same at the two C/N0s
    where the read's noise differs by two. So it is not the noise; it is
    a component of the read that wanders slower than the filter's time
    constant and is tracked rather than averaged. Its source is not
    measured here. Two candidates, unranked: the calibrated S-curve's
    residual shape (ten bins across the cell, interpolated, the loop's
    zero read to 0.04 within a block), and the symbol window's boundary
    walking through the block — 154 epochs are 84.1 symbols, so the
    window's phase against the block's edges advances a tenth of a
    symbol per block and comes round every ten. A tracker that wants
    the last factor of two finds out which.
- **The gate.** `--check` runs gains 1 and 1/4 at 45 dB-Hz and 18 ppm:
    the filtered tracker never leaves the cell and holds the phase under
    three quarters of the unfiltered jitter (0.0050 against 0.0132 on
    the check's 137 blocks), without bias. Sabotaged by ignoring the
    gain; red.
- **Not measured here:** the floor's source, a gain under 1/8 (the floor
    says it buys nothing further), the Doppler refreshed from the window
    dwells, two emitters in one tile, and the symbol detector on the
    prompt.

______________________________________________________________________

### 12.25 What was measured (2026-09-09) — the DLL's one steer, and the read a holder corrects on

**What was built.** The searcher-timed receiver's build (§12.23–12.24's
tracker as a mode of `async_dsss_receiver`, [#1283](https://github.com/doppler-dsp/doppler/issues/1283))
starts from three `Dll` primitives. First, [#1280](https://github.com/doppler-dsp/doppler/issues/1280):
the discriminator, its clamp, the probe and the coast hold existed twice —
the full-epoch path's inline `dp_dll_update()` and the partial-correlation
core's private `steer()` — and §12.22's coast fix had reached them one at
a time. Both now call one `dp_dll_steer()`. Their control laws were found to
differ as well: with the same loop filter, the full-epoch loop applies the
integrator as a code-rate ratio and the proportional term as chips per
epoch, the partial loop applies the filter's whole output as chips over
`sps` — gains `sf·sps` apart on the integrator and `sps` on the
proportional term. Each is pinned by its own tests and the `Dll` report,
so the two gain tables stay as data the one steer reads, and reconciling
them is [#1284](https://github.com/doppler-dsp/doppler/issues/1284), a
certified-behaviour change on its own. Second, `dp_dll_take_error()`: every
steer adds its clamped discriminator to a running sum, coasting or not;
take returns the count and the sum and zeroes them. Third, a held loop
takes a new rate aid at once — `dp_dll_set_rate_aid()` only stored the aid
for the next steer to fold in, and a coasting loop has no next steer, so
it kept the aid it was held with (the harness never met this: it set the
aid once, before coasting; a receiver refreshing the Doppler it holds
would). Pinned in `test_dll_core` parts 9 and 10, each sabotaged red
(no accumulation; no zero on take; no recompute when held; the
accumulator dropped from the blob).

**What was measured.** §12.22's harness read the coasting DLL's
discriminator through its telemetry probe, which is each epoch's LAST
steer; the product reads the per-steer sum. The two, side by side on the
same blocks at 45 dB-Hz (`--check`, 136 data dwells):

| ppm | probe mean, σ per block | per-steer mean, σ per block | steers per block |
| --- | ----------------------- | --------------------------- | ---------------- |
| 0   | −0.1877, 0.0241         | −0.1880, 0.0232             | 85.1             |
| 18  | −0.1081, 0.0220         | −0.1091, 0.0211             | 85.0             |

The per-steer mean is the probe's to 0.001 in mean and 4% lower in
scatter (the probe samples 154 last-steers per block, the sum averages
the 85 steers themselves). §12.22–12.24's calibration and gains transfer
to the product's read as they stand. The `Dll` benchmark: 31.7 MSa/s
before the one steer, 31.6 after — noise.

What it settles: the correction a holder applies is one primitive with
one home, read the way the loop itself would have filtered it; the two
loops' gains are named as different and tracked, not unified by accident.
Not measured here: the reconciliation of #1284.

______________________________________________________________________

### 12.26 What was measured (2026-09-09) — the cell mode, the shipped object on the harness

**What was built.** §12.22–12.24's tracker as a mode of
`async_dsss_receiver`, `CellAsyncDsssReceiver` (`create_cell`), by
turning stages off rather than by a second object (the plan of
[#1283](https://github.com/doppler-dsp/doppler/issues/1283), the
decision of §11.1): no refine, the `Dll` held from the first sample and
never closing its own loop, a held code phase kept in double,
dead-reckoned on the carrier loop's Doppler and corrected once every
`correct_periods` code periods by a gain in chips times the coasting
`Dll`'s interval-mean discriminator (`dp_dll_take_error()`, §12.25's read).
Gain 1 through `pullin_intervals` (the seed's residual), the design gain
1/8 after; with the code flag down the phase only dead-reckons. Past the
`Dll` — the symbol path, the symbol lock, the release rule, the status
record — the hand-off flavour's verbatim. Four things the plan had wrong,
each found by a measurement that went red and corrected in the build:

- **The carrier loop runs; it is not frozen.** The plan wiped the stream
    on a frozen LO at the seed's Doppler and left the residual to
    `MpskReceiver`, folding it back above a threshold. Measured on the specification's
    500 Hz/s ramp: `MpskReceiver`'s 27 Hz loop alone lost the symbol lock
    on 40 intervals of 48, BER 0.45. The pre-despread loop 1 of the
    hand-off flavour runs unchanged, held on both flags down as there,
    and refreshes the `Dll`'s rate aid every period; there is no fold
    and no `fold_hz`. Running, the ramp is followed to 3 Hz at its end
    with the symbol flag never down.
- **Never a phase kick at a period boundary.** The plan put the `Dll` at
    the corrected phase with `dp_dll_set_code_phase()` once an interval. A
    receiver fed whole periods is always at a boundary, a kick there
    lands on the code's wrap, and moved across it the `Dll`'s partial
    bookkeeping emits or skips a period's partials: a symbol slip every
    few intervals on the specification's geometry, where the hand-off flavour on the
    same capture decoded clean
    ([#1287](https://github.com/doppler-dsp/doppler/issues/1287)).
- **The make-up is a rate bias every period, not over the interval.** The
    first replacement spread what the `Dll` had to make up across the
    next interval as a rate aid. That bias is a few parts in 10⁷ —
    0.075 chip over 154 periods — under the code NCO's 32-bit rate step,
    and the `Dll`'s phase sawtoothed 0.06 chip about the held one on this
    harness. Steered every period (the held phase dead-reckoned to the
    period's end against the `Dll`'s own, as a bias on the next period's
    aid — the way its own loop steers), the same step is half a
    thousandth of a chip.
- **The gain is in chips.** The read is in the discriminator's units, `2   − spacing` per chip of offset; the correction divides by that slope
    so a gain of 1 puts the phase at the read.

Pinned by six C tests, each sabotaged red eight ways (the correction's
sign; the dead reckoning dropped; the correction applied on noise with
the flag down; the carrier frozen; the make-up dropped; the gain
ignored; the held phase left out of the blob; the `Dll`'s own loop
closed). On the receiver's own tests (the release harness's synth →
`doppler_channel` → `awgn`, 45 dB-Hz, 18 ppm, truth from the synth's
clock), 450 intervals:

| gain | held phase bias, σ, worst (chips) | flags   | symbols |
| ---- | --------------------------------- | ------- | ------- |
| 1    | +0.0087, 0.0137, 0.048            | 1, 1, 1 | 11998   |
| 1/8  | +0.0087, **0.0033**, 0.018        | 1, 1, 1 | 11998   |

The bias is the channel's mapping, the same at both gains. Switched
off, the receiver is lost after 31 intervals of the release clock's 57
and its held phase is 0.003 chip from the hold point 160 intervals on
(0.015 at switch-off). the specification's 500 Hz/s ramp: the truth 1232 Hz at the
end, the status 1229, the symbol flag never down after the pull-in,
6650 symbols at BER 0. Speed: `bench_async_dsss_receiver_core`'s cell
row is 28.70 ns per input sample in tracking at the operating point
against the hand-off flavour's warm row at 28.71 — the same, since
loop 1 runs in both and the refine is in neither's steady state.

\*Note, 2026-10-17: both rows named above were cut from the bench in bf0926ee1 (#2398);
§6 of the parallel record has the current rate.

**What was measured.** The shipped object on §12.20's harness: the
held mode's private DLL, LO and bookkeeping replaced by one
`CellAsyncDsssReceiver` fed the epochs the engine is pushed, seeded from
the surface at the first window dwell as the held mode is (the pool's
seed: the phase at the dwell's end in the `Dll`'s convention, the row's
Doppler), its phase read off `status()` at each dwell against the truth,
its symbols scored against the synth's payload by `dp_ber_measure` on
one alignment. Beside it the hand-off flavour on the same seed and
stream — the parity reference — and the harness's own held mode
(§12.24). 18 ppm, 800 dwells (25 s), both C/N0s; the phase under data
(740 dwells):

| flavour                  | 45 dB-Hz: bias, σ, worst   | flags      | 40 dB-Hz: bias, σ, worst   | flags      | left the cell |
| ------------------------ | -------------------------- | ---------- | -------------------------- | ---------- | ------------- |
| harness held mode, g=1/8 | −0.0035, 0.0047, 0.015     | —          | +0.0125, 0.0068, 0.037     | —          | never         |
| **cell, g=1/8**          | −0.0036, **0.0056**, 0.019 | 1.00, 1.00 | −0.0036, **0.0082**, 0.033 | 1.00, 0.99 | never         |
| cell, g=1                | −0.0036, 0.0143, 0.053     | 1.00, 1.00 | −0.0034, 0.0268, 0.085     | 1.00, 0.99 | never         |
| hand-off (closed `Dll`)  | −0.0037, 0.0105, 0.039     | 1.00, 1.00 | −0.0041, 0.0219, 0.074     | 1.00, 0.99 | never         |

The decode, on the same records (the window opens past the receiver's
settling; theory is BPSK at the payload's Es/N0):

| flavour     | 45 dB-Hz (Es/N0 10.7 dB, theory 6.5e-7) | 40 dB-Hz (Es/N0 5.7 dB, theory 3.3e-3) |
| ----------- | --------------------------------------- | -------------------------------------- |
| cell, g=1/8 | 1 error in 66767 bits, 0 slips          | 0.31 — 4 cycle slips; ~1% between them |
| cell, g=1   | 1 error in 66767 bits, 0 slips          | 0.42 — 3 cycle slips                   |
| hand-off    | 0 errors in 66671 bits, 0 slips         | 0.22 — 2 cycle slips; ~1% between them |

What it settles:

- **The shipped cell mode holds the phase the harness's held mode
    held.** 0.0056 chip at 45 dB-Hz and 0.0082 at 40 against §12.24's
    0.0052 and 0.0082 — the same read through the product's carrier loop
    and per-period rate steer instead of the harness's calibrated
    S-curve and per-block kick — and 1.9× and 2.7× under the hand-off
    flavour's closed `Dll` on the same seed (0.0105 and 0.0219), never
    leaving the cell, both flags up. The constant gain against §12.24's
    calibrated S-curve is not the floor's source: the excess in
    quadrature over first order is the same (0.0037 there, 0.0040 here).
- **At 45 dB-Hz both flavours decode at theory** with no cycle slip in
    25 s; the check's 137 dwells give 0 errors in 11469 bits for the
    cell.
- **At 40 dB-Hz the receiver's carrier slips cycles, in both flavours.**
    A BER of 0.3 with the EVM at the SNR (−5.6 dB at Es/N0 5.7) is not a
    decoder: rescored in 500-symbol chunks on the one alignment, the
    record is at 1% between whole stretches that are inverted — 180°
    slips of the carrier, 4 in 25 s for the cell mode (3 at gain 1) and
    2 for the hand-off flavour on the same stream, at the ~5 dB Es/N0 floor
    the loop's bandwidth comment already names. The same receiver decoded
    its own C test at 40 dB-Hz over 2549 symbols, a record too short to
    meet one. The 1% between slips against theory's 0.3% is the second
    part of the same finding. Neither is the cell mode's: it is the
    carrier path both flavours share, and it is a live emitter's decode
    at the pool's lower operating point —
    [#1289](https://github.com/doppler-dsp/doppler/issues/1289).
    The harness now counts slips beside every BER, so a 0.3 cannot read
    as a decoder again; the cell gate at 45 dB-Hz requires 0.
- **The gate.** `--check` (137 dwells, 45 dB-Hz, 18 ppm) runs the cell
    mode at the design gain: it never leaves the cell, holds the phase
    within twice the closed loop's jitter without bias (0.0043), under
    three quarters of the harness held mode's gain-1 jitter on the same
    stream (§12.24's filtered gate, now carried by the product; the held
    mode's own gain-1/4 stream no longer runs in the check), both flags
    up, decodes the payload with no cycle slip. The hand-off reference
    runs in the full sweep only. Both cuts are the coverage job's: the
    instrumented build runs this check at twenty times its Release cost
    against a job already at 80% of its cap on `main`
    ([#1292](https://github.com/doppler-dsp/doppler/issues/1292)), where
    one more stream is a quarter of an hour. Sabotaged red twice: the
    receiver's symbols negated from the record's midpoint on — the
    counter reads 1 slip, the BER 0.55, and both the decode and the slip
    gate fail; and the product run at gain 1 — 0.0140 against the held
    mode's 0.0129, the filtered gate alone fails.
- **Not measured here:** the slip rate as a curve in C/N0 (one stream at
    one point below the floor is a count, not a rate), two emitters in
    one tile, and the pool on cell receivers (§12.27).

______________________________________________________________________

### 12.27 What was measured (2026-09-10) — the pool on cell receivers

**What was built.** `CellAsyncDsssPool` (`async_dsss_pool_create_cell`,
[#1283](https://github.com/doppler-dsp/doppler/issues/1283)'s PR 3): the
pool of §8.2 over `n_slots` cell receivers instead of hand-off ones, by the
DDC/MatchedDDC rule — a second constructor over one core, `push()`, the
table, the zone, the transitions, the releases and the blob's shape
shared verbatim, the flavour keying the blob. Each receiver's correction
interval is the searcher's own depth `D`, the timing §12.22–12.26 measured.
The constructor refuses a searcher a cell receiver cannot take: `D = 1`
(no searcher timing), and a Doppler row wider than four times loop 1's
pull-in bound — named once now, `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`,
`bn · chip_rate / (2 · code_len)` = 97.8 Hz at 5 Mcps over Gold-1023, the
`costas_pullin.c` line reliable to twice — so that a seed half a row off
lands inside it (`D ≥ 13` here; the operating point's 154 gives 31.7 Hz
rows). Three C tests (refusals; the lifecycle on two thread counts; the
flavour-keyed round trip) on a windowed fixture at `D = 16`, and four
Python tests.

\*Note, 2026-10-17: `CellAsyncDsssPool` was the view of 61469f44c; 9ddb8a3af retired it,
and the one constructor is the cell one. The hand-off path's retirement is §12.28.

**Two things the searcher hands a cell receiver that the row does not
bound**, found by the soak's check on its first run and fixed at their
owners:

- **A data-block seed.** At 45 dB-Hz an emitter's first seed is
    routinely §12.14's smeared copy — the hand-off check's own stints read
    +781 and +245 Hz — which a hand-off receiver's refine pulls in and a
    cell receiver's loop 1 (98 Hz, dead by four) cannot. The cell receiver
    then held **code** lock (the code loop needs no carrier) and never
    symbol lock, 0.75 of its held blocks against the hand-off's 0.99, and
    the emitter was double-held for 29632 blocks (2932 both code-locked).
    Fixed in the receiver, as decided: the pull-in estimates the seed's
    residual on the **live chain's own despread stream** — the hand-off's
    estimator (`carrier_acq`, the PSDMF on what the `RateConverter` hands
    `MpskReceiver`, at the refine's resolution) with no second chain — and
    folds it into loop 1 once, `MpskReceiver` re-centred; tracking follows
    the pull-in intervals and the fold. A first try, "a seed with no flag
    by twice the pull-in is lost", was wrong on the measurement: the code
    flag came up. And the estimate alone was not enough at 40 dB-Hz: the
    first cell sweep doubled emitter 8 for 10223 blocks on an 822 Hz
    data-block seed (code lock 0.86 of held against the hand-off's 0.996
    on the same stint). The estimator was cleared — probed on synthetic
    despread BPSK at both rates at 40 dB-Hz it fires 20 of 20 with 100 Hz
    of scatter — so what it was fed was the difference: the hand-off's
    refine wipes with a *frozen* carrier, while the cell's loop 1 was
    running through the pull-in with a residual past its bound, wrapping
    its discriminator and smearing the stream. Loop 1 is now held at the
    seed's frequency until the fold, as the refine's wipe is. Receiver
    blob v6 (the estimator a child of the cell blob; `cell_refined`).
- **A frozen row.** The table refreshed a tracking row from its locked
    loop and kept it otherwise; a cell receiver reports tracking through
    its pull-in, and a row frozen there at 20 ppm leaves the one-chip zone
    within a block (100 chips/s of dilation), so the emitter's next hit
    seeded a second receiver. The pool now advances a row on the seed's
    dilated clock until its code flag has been up once, whatever the
    receiver's state (`had_code`, pool blob v2).

**What was measured.** The lifecycle soak of §12.14–12.17, both flavours
on the same stimulus — ten emitters at their own Doppler within ±20 ppm
of 2.5 GHz, arriving and leaving on their own schedules, 120 s at each
C/N0, the pool at `D = 154`, twelve slots, twenty threads — and the same
gates. The cell pool at the design gain 1/8 after four pull-in
intervals; the hand-off pool as shipped:

| C/N0, flavour | stints (scored) | missed / false / late | double-held blocks (both code-locked) | arrival → tracking, mean / max | code lock of held | symbol lock of held | departure → release, max | heap after warm-up |
| ------------- | --------------- | --------------------- | ------------------------------------- | ------------------------------ | ----------------- | ------------------- | ------------------------ | ------------------ |
| 45, hand-off  | 43 (38)         | 0 / 0 / 0             | 0 (0)                                 | 0.09 / 0.21 s                  | 0.9981            | 0.9968              | 2.07 s                   | +0.8 KiB           |
| 45, **cell**  | 43 (38)         | 0 / 0 / 0             | 0 (0)                                 | 0.09 / 0.21 s                  | 0.9982            | 0.9969              | 2.15 s                   | +0.1 KiB           |
| 40, hand-off  | 43 (38)         | 0 / 0 / 0             | 0 (0)                                 | 0.35 / 1.30 s                  | 0.9973            | 0.9842              | 2.04 s                   | +0.8 KiB           |
| 40, **cell**  | 43 (38)         | 0 / 0 / 0             | 9032 (0)                              | 0.35 / 1.30 s                  | 0.9954            | 0.9813              | 2.04 s                   | −0.1 KiB           |

Every gate passes on both flavours at both C/N0s (the validator's thirty
limits, equal by design, 2.5 of its report). The budget twin (§12.17's
measurement: the shipped DDC from 13 MSa/s in front of the pool, the
check's two emitters, twenty threads):

| flavour  | inside `push()` | of real time at 13 MSa/s (DDC + pool) | at the 30 MSa/s floor |
| -------- | --------------- | ------------------------------------- | --------------------- |
| hand-off | 47.1 s          | 3.219 (0.279 + 2.941)                 | 7.43                  |
| cell     | 47.3 s          | 3.160 (0.206 + 2.954)                 | 7.29                  |

What it settles:

- **At 45 dB-Hz the cell pool is the hand-off pool.** The same 43
    stints, the same seeds to the hertz (the searcher is the same), the
    same arrival-to-tracking (0.09 s mean, 0.21 s max), code and symbol
    lock of held to the fourth digit, nothing missed, released or doubled.
    The estimate on the live chain gives the cell receiver the refine's
    pull-in without the refine's chain.
- **At 40 dB-Hz the gates hold and one stint does not.** Emitter 8's
    first stint, seeded 822 Hz off from a data block read at 28.6 dB-Hz:
    the cell receiver held code lock on 0.86 of its blocks and symbol lock
    on 0.82 where the hand-off's refine pulled the same seed in
    (0.996 / 0.980), and the emitter's next hit seeded a second receiver
    for 9032 blocks — the first code-unlocked throughout, so the
    both-locked gate passes and the recovery is the design's. One of 38
    stints; the population's numbers move in the third digit (0.9954
    against 0.9973 code, 0.9813 against 0.9842 symbol). The estimator was
    cleared and loop 1 is held; whether the fold gave up at nine blocks on
    that copy or landed a draw past the loop's line is not carried by the
    status record — the gap [#1273](https://github.com/doppler-dsp/doppler/issues/1273)
    names for the refine, now with the cell's instance on it.
- **The cell pool costs what the hand-off pool costs.** 2.954 against
    2.941 of a core per second of signal on the same threads: loop 1, the
    `Dll`, the `RateConverter` and `MpskReceiver` run in both, and the
    refine chain the cell mode does not build is not in either's steady
    state. A seed's estimate is the refine's estimator on a stream the
    live chain already produces.
- **The gates.** `--check --cell` and its budget twin run in the ordinary
    C suite beside the hand-off's pair; the validator runs both flavours
    and gates them alike. Sabotaged red: the fold skipped (the far seed of
    the receiver's test holds code lock and never symbol lock; the cell
    soak doubles emitter 0 for 29632 blocks); the row advance dropped (the
    same double, before the estimate existed); the refusals dropped
    (`D = 1` and the 407 Hz row create).
- **Not measured here:** the fold's outcome on a 40 dB-Hz data-block seed
    (#1273); the 600 s soak on the cell flavour; two emitters within a
    chip. The hand-off path's retirement is PR 4 (§12.28).

\*Note, 2026-10-17: `--cell` is not a flag any more. `--check` remains, with `--events`,
`--duration` and `--budget` ([`async_dsss_pool_soak.c:1350–1356`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/async_dsss_pool_soak.c#L1350-L1356)).

______________________________________________________________________

### 12.28 What was measured (2026-09-10) — the pull-in as a curve, the 600 s soak, the retirement

**What was asked.** §12.27 left one stint at 40 dB-Hz where the cell
receiver's estimate did not pull a data-block seed in and the hand-off's
refine did, and two measurements were owed before deleting the hand-off
path: the pull-in as a curve rather than a count, and the 600 s soak at
the floor on both flavours — the run #1273 was found on.

**The curve** (`validate_receiver_pullin`, deleted with the cell mode in
`3a02d6820`): one emitter at the operating
geometry through the channel at its own Doppler, noise after; for each seed
offset in carrier a fresh receiver of each flavour seeded from the truth a
tenth of a chip off in code, from a point inside the data (where the
searcher's data-block copy seeds, §12.14), fed 1 s, scored by both flags
up with the status Doppler within a row of the truth; ten draws per point,
both signs. At 45 dB-Hz both flavours pull in every draw to 1500 Hz. At
40 dB-Hz, with the cell's estimator at the refine's dwell (nine blocks):

| offset Hz | hand-off (refine chain), pulled in / t_lock | cell (live-chain estimate), pulled in / t_lock | cell, dwell ×2 |
| --------- | ------------------------------------------- | ---------------------------------------------- | -------------- |
| 0         | 10 / 10, 0.140 s                            | 10 / 10, 0.041 s                               | 10 / 10        |
| 100       | 10 / 10, 0.168 s                            | 9 / 10, 0.161 s                                | 10 / 10        |
| 200       | 10 / 10, 0.151 s                            | 10 / 10, 0.301 s                               | 10 / 10        |
| 400       | 10 / 10, 0.178 s                            | 7 / 10, 0.206 s                                | 10 / 10        |
| 600       | 10 / 10, 0.213 s                            | 7 / 10, 0.296 s                                | 10 / 10        |
| 800       | 10 / 10, 0.200 s                            | 7 / 10, 0.230 s                                | 10 / 10        |
| 1000      | 10 / 10, 0.225 s                            | 8 / 10, 0.255 s                                | 10 / 10        |
| 1500      | 9 / 10, 0.312 s                             | 10 / 10, 0.434 s                               | 9 / 10         |

The shortfall from 100 Hz on — inside loop 1's own bound — says it was the
estimate's noise pushing seeds out, not its range: the estimator was
cleared in §12.27 on synthetic despread BPSK at both rates, so the
difference is the feed, `sps` (8) samples per symbol on the live chain
against the refine's 4 at the same resolution. Doubling the dwell closes
the curve to the refine's at every point, 10 of 10 to 1000 Hz and 9 of 10
at 1500 as the refine, with the same lock times (0.17–0.26 s against
0.15–0.23), for 40 ms more per seed at 45 dB-Hz (0.11 s against 0.07 to
both flags). That is the rule now: the cell's estimator dwell is the
refine's scaled by the ratio of the two feeds' sample rates — derived from
what can move, not a constant. The `--check` gates every draw to 800 Hz at
45 dB-Hz.

**The 600 s soak at 40 dB-Hz**, both flavours on the same stimulus (ten
emitters, 187 stints scored, the run #1273 was found on):

| flavour  | missed / false / late | double-held blocks (both code-locked) | arrival → tracking, mean / max | code lock of held | symbol lock of held | released past two intervals | heap     |
| -------- | --------------------- | ------------------------------------- | ------------------------------ | ----------------- | ------------------- | --------------------------- | -------- |
| hand-off | 0 / 0 / 0             | **84071 (63667)** — the gate fails    | 0.36 / 1.70 s                  | 0.9966            | 0.9755              | 1                           | +0.8 KiB |
| **cell** | 0 / 0 / 0             | **0 (0)**                             | 0.41 / 1.76 s                  | 0.9954            | 0.9808              | 2                           | +0.3 KiB |

What it settles:

- **The hand-off flavour's own failure mode does not transfer.** Over
    600 s at the floor the hand-off pool doubles two stints for 12.7 s
    both code-locked — #1273 exactly, a data-block seed its refine leaves
    at the seed's frequency — and fails its own gate; the cell pool doubles
    nothing, every gate holds, and its symbol lock of held is the higher
    (0.9808 against 0.9755). The 120 s stint of §12.27 was the estimate's
    noise at the refine's dwell, and the rule above removes it. With the
    curve and the soak at the floor, the case that §12.27 left at parity
    is stronger: the cell mode is the better receiver at 40 dB-Hz on the
    one count that was open, and equal on the rest.
- **What the retirement removed.** The hand-off constructor and its view,
    the blob's hand-off byte (receiver blob v7), the pool's hand-off
    constructor and refine arguments, `set_refine_min_blocks` and its
    read-back, the `CellAsyncDsssPool` view (the one constructor is the
    cell one), the soak's second path and its two ctest twins, the
    validator's second flavour, the hand-off reference in the jitter
    harness and the bench; the refine validators seed the searching
    flavour, whose refine chain is the same code. Net over the code and
    its tests: 35 files changed, 958 insertions(+), 5535 deletions(-). The base receiver keeps its
    refine for its own search.
- **What it cost.** 40 ms per seed at 45 dB-Hz (the doubled dwell); a
    windowed waveform with `D ≥ 13` as the pool's floor — the gallery
    example moved to a 20-of-270-symbol window at `D = 16`, on the raw
    synth engine because the compose `Synth` cannot yet set the window
    ([#1294](https://github.com/doppler-dsp/doppler/issues/1294)); and
    #1261's reproduction, the refine's hand-over past loop 1's pull-in,
    which the cell receiver cannot produce (stated in the assertion
    ratchet's ignore list).
- **The gates.** `validate_receiver_pullin --check` (45 dB-Hz, 0/400/800
    Hz, six draws each, every draw; deleted with the cell mode in
    `3a02d6820`); the soak's check and budget twin on
    the one path; the receiver's tests (a seed sixteen bounds off pulled
    in, red with the fold skipped); the pool's tests on the windowed
    fixture at `D = 16`; both faces of the gallery example self-validating
    on the window.
- **Not measured here:** the fold's outcome on the one 40 dB-Hz seed of
    §12.27 (it no longer reproduces at the scaled dwell); the 600 s soak at
    45 dB-Hz; the compose `Synth` window (#1294).

\*Correction, 2026-10-17: the 35 files, +958/−5535 above match neither scope of
9ddb8a3af. The commit is 55 files, +1182/−6103 (`git show --stat`); its code scope
(`native`, `src`, `objects`) is 37 files, +962/−5539. The pool's `set_refine_min_blocks`
and its read-back were removed, and the pool test asserts its absence
([`test_async_dsss_pool.py:261`](https://github.com/doppler-dsp/doppler/blob/35d8049a2/src/doppler/dsss/tests/test_async_dsss_pool.py#L261)). `AsyncDsssReceiver` keeps `set_refine_min_blocks`
(`objects/async_dsss_receiver.toml:298`).

______________________________________________________________________

### 12.29 What was measured (2026-10-20) — the crossing `cross-on` did not watch, #2513

**What was asked.** #2495 made the Dll divide its output by a slowly
tracked level instead of each period's own magnitude, and the release
validator's `cross-on` row (§12.19) moved with it. At 45 dB-Hz, code lock
held through the watch fell from 25 to 19 of 30, and code-flag returns rose
from 6 to 20. [#2513](https://github.com/doppler-dsp/doppler/issues/2513)
asked which had changed: the receiver or the measurement.

**The level reaches the code loop by one path: the hold (§10).** The
evidence comes from scratch copies of the receiver and the Dll at
3a02d6820. They take the level's period count at run time, separately for
the refine Dll and the tracking Dll, and can switch the hold off. At the
shipped settings they reproduce both sweeps byte for byte.

- **The refine Dll's level changes nothing:** every block of every seed is
    bit-identical.
- **With the hold off,** the code-lock flag is the same on every block of
    all 30 seeds at either level.
- **With the hold on,** every code-loop departure begins at a hold entry
    that symbol lock decided. On 3 seeds it decided whether the loops held.
    On 6 it decided which point they restored: the hold point is marked only
    while both flags are up, and here it was marked 5 ms to 1.9 s earlier
    at one level than at the other.

**The row's watch was opened by symbol lock.** The event fired at the
first block after T_OFF_S at which symbol lock had held for 200 blocks.
Symbol lock is down through the whole overlap at both levels: from 1.8 to
2.6 s it is off in 99.5–100% of blocks, and the neighbour is within a chip
from 1.55 to 3.65 s. The event therefore fired 0.23–1.64 s late, after the
crossing at 2.6 s, on 29 and 30 of 30 seeds. The slow level brings symbol
lock back sooner: over 3.0–3.2 s it is off in 82% of blocks against 97%.
Its watch therefore opened 0.18 s earlier on average, nearer the neighbour,
and counted the flag's chatter as it returned. Over one fixed window
(2–4 s), code lock dropped 28 times at the slow level against 22 at the
per-period divisor, and 27 against 27 with the hold off. Detail:
[#2513](https://github.com/doppler-dsp/doppler/issues/2513#issuecomment-6296734451).

**The fix** is in `async_dsss_receiver_release.c`:

- **Each crossing fires at T_OFF_S exactly,** and a receiver that has not
    settled by then is not settled.
- **cross-on's phases meet 2.0 s after the event** (`CROSS_ON_AFTER_S`).
    The neighbour is 1.9 chips away when the watch opens, and 3.8 chips away
    when the watch's rate window opens.
- **`--check` asserts that both crossings lie inside their watches.** It
    goes red with `CROSS_ON_AFTER_S` at the old 0.6.

**Re-measured.** These are the full sweep's `cross-on` rows. The
per-period divisor is the same validator relinked against a Dll built with
`DP_DLL_OUT_LEVEL_PERIODS 1`. Every row without a neighbour is byte-identical
to the sweep before the fix.

| C/N0     | Dll level      | settled | code held | code returns | symbol held | symbol returns | longest both-off | both back | end on the neighbour |
| -------- | -------------- | ------- | --------- | ------------ | ----------- | -------------- | ---------------- | --------- | -------------------- |
| 45 dB-Hz | slow (shipped) | 30/30   | 20/30     | 17           | 0/30        | 45             | 6.5 ms           | 30/30     | 9/30                 |
|          | per-period     | 30/30   | 21/30     | 15           | 0/30        | 33             | 7.8 ms           | 30/30     | 8/30                 |
| 40 dB-Hz | slow (shipped) | 27/30   | 10/27     | 29           | 0/27        | 65             | 82.5 ms          | 27/27     | 4/27                 |
|          | per-period     | 27/30   | 10/27     | 30           | 0/27        | 60             | 100.3 ms         | 27/27     | 3/27                 |

"End on the neighbour" counts the trials whose chip rate over the watch's
last two seconds lies within half of the neighbour's 0.95 chips per second.

#2495 does not move code lock through a live crossing. Symbol lock drops
in every trial at both C/N0s, 1.0–1.1 s into the watch, as the neighbour
comes within a chip: the two emitters' independent data add in the despread
output. At the slow level its flag returns more often as it comes back.

**What this corrects in §12.19.** Its `cross-on` numbers watched the
separation, not the crossing. With the crossing inside the watch:

- **Code lock dips** in 10 of 30 trials at 45 dB-Hz and 17 of 27 at 40, not
    in 5 and none. The dips come about 1 s after the phases meet, as the
    peaks separate.
- **The flags are never down together** for more than 6.5 ms at 45 dB-Hz
    and 82.5 ms at 40.
- **Every receiver has both flags at the end.** Some end on the neighbour,
    which is #1275's regime: 9 of 30 at 45 dB-Hz and 4 of 27 at 40.

The `cross` row moved for the same reason. An instrumented copy of the
validator on `main` reproduces its `cross` rows byte for byte. On it, every
settled trial switched off at T_OFF_S except three. Those switched off
after the neighbour had crossed at 2.6 s, so their own emitter was still on
during the crossing: a live crossing, not a departed receiver's. They are
the trials the fix counts as not settled.

- **At 45 dB-Hz,** the late trial was seed 110, switching off at 4.206 s.
    It followed the neighbour at +4.01 chips per second, the row's one
    follower (code back 1/28, mean rate +0.14). Now 27 settle by T_OFF_S and
    none follows.
- **At 40 dB-Hz,** the late trials were seeds 107 and 110, at 3.425 s and
    3.333 s. Neither followed. Now 28 settle where `main` counted 30 (224 s
    of watch instead of 240), and none comes back, as before.

______________________________________________________________________

### 12.30 What was measured (2026-11-19) — the carrier window at the 415.1 floor, ruling 5's evidence

The owner's ruling 5 makes the `code_period` carrier window the receiver's one mode. This is the measurement behind it, recorded once; the certification's error-rate rows run `code_period` alone.

**Producer:** `validate_async_dsss_receiver_ber --window-comparison --emit`, the error-rate harness as committed in the commit that adds this section. Its block is `src/doppler/dsss/tests/validation/async_dsss_receiver/data/window_comparison.txt`. The run uses the spec rows' pool: the 415.1 scene with three emitters (−900, +100 and +1,100 Hz, 0, 300 and 600 chips apart) into a pool of four receivers at 11 MSa/s, both windows on the same draws, 30 draws of 4 s at Es/N0 4 dB. "Clean" is over the receivers that did not slip.

| carrier | window        | held     | slipped      | clean SER | clean loss |
| ------- | ------------- | -------- | ------------ | --------- | ---------- |
| 2.2 GHz | `partials`    | 89 of 90 | 6 of 89      | 2.39e-2   | 1.08 dB    |
| 2.2 GHz | `code_period` | 89 of 90 | 3 of 88      | 2.24e-2   | 0.97 dB    |
| 2.8 GHz | `partials`    | 90 of 90 | **41 of 89** | 9.82e-2   | 4.79 dB    |
| 2.8 GHz | `code_period` | 90 of 90 | **10 of 90** | 2.53e-2   | 1.19 dB    |

At the 4 dB floor the `partials` window slips four times as often at 2.8 GHz, and its unslipped receivers still lose 4.8 dB. The `code_period` window is the better mode at the floor, but it is not slip-free either: 10 of 90 at 2.8 GHz and 3 of 88 at 2.2 GHz are the floor's open slip finding.

### 12.31 What was weighed (2026-11-21) — the carrier's window before the hypothesis settles

Paper only; nothing here was built or run. The design page's §4.10, D0,
proposed forming the carrier error on the symbol aid's window. That left a
rule for the symbols before the aid's EMAs settle. Two were written up,
and one more was set aside. The owner ruled that the carrier loop does not
switch (2026-11-21: "There should be no switching in the carrier loop;
always on"). That kept the first, which is now the design page's rule.

- **The aid's window from the first look.** Kept; the design page states
    it.
- **The look-back's window until code lock declares, then the aid's.** Not
    carried: it is a switch. Its condition was `code.locked`, D5's
    det-sized decision, which comes after `n · n_up` looks: 38 symbols
    (12.7 ms) at 2.2 GHz and 46 (15.3 ms) at 2.8 at the floor's sizing,
    inside the carrier's pull-in. The switch would step the cadence from `T`
    to `T_sym`, so the bandwidth in hertz steps by `K/P` (×0.955 and ×0.75).
    The error would step by up to the residual frequency across the two
    windows' offset, at most one epoch: 4.3° at the 37.6 Hz bound. Costas has
    no run-time `tsamps` change, so the switch needed a setter that re-times
    the filter and rescales the integrator, as `set_update_period()` does for
    the Dll: a change to the general object. Until the switch, the carrier
    would also carry the look-back's choice on its own noise.
- **Per-partial before the switch.** Never proposed. It is the retired
    `partials` form, which slips 41 of 89 bursts at 2.8 GHz in §12.30's
    comparison.

### 12.32 What was measured (2026-11-21) — step 2's rows; control (b) failed, so "works" in them is not a verdict

**Read the control verdicts first.** Control (a), the noise alone, passed. Control (b), the carrier loop opened, failed. With the first loop at bandwidth 0, seed 1 at 10 dB static reads `works` 1 at both carriers. This run's `works` column therefore does not tell a working receiver from this broken one (§4.11 C17), and none of its `works` counts is a verdict.

**Producer.** `integ/async-rx` at `5e9b56301`, built on swiftgo, clean tree; `V = validate_async_dsss_receiver_pullin`. All runs are static (`--rate 0`), and every receiver is built at the floor's C/N0.

- Rows: `$V --emit --fc F --esn0 E --rate 0 --draws 60 --shard i/16` for F ∈ {2.2, 2.8}, E ∈ {4, 10}, i ∈ 0..15. The guideline arm is D3's own bandwidth; the comparison arm adds `--bn-carrier 0.04`. Their `# pullin` sections are [run415/pullin_rows.csv](async-dsss-receiver-measurements/run415/pullin_rows.csv), 480 rows with the arm in the first column.
- Control (a): `$V --emit --fc F --esn0 E --rate 0 --draws 1 --no-emitter [--bn-carrier 0.04]`, one draw per cell and arm.
- Control (b): `$V --telemetry DIR --draw F,10,0,1 --bn-carrier 0 --expect-broken`, run on the comparison arm's lowest working seed at each 10 dB cell (seed 1 at both).
- The control rows are [run415/controls.csv](async-dsss-receiver-measurements/run415/controls.csv), and the harness's printed verdicts are [run415/verdicts.txt](async-dsss-receiver-measurements/run415/verdicts.txt).
- Summaries: `record_415.py handover` over each arm's rows.
- No capture was taken: the run stops before its captures when a control fails.

**The controls.**

| control                                                      | cells                                   | verdict                                                                                                             |
| ------------------------------------------------------------ | --------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| (a) the noise alone                                          | 2.2 and 2.8 GHz, 4 and 10 dB, both arms | 8 of 8 pass: no flag sustains                                                                                       |
| (b) the first carrier loop open (bn 0, pull-in 0 Hz), seed 1 | 2.2 GHz 10 dB                           | **fail**: `works` 1; hand-over +21.27 Hz; 2,504 carrier slips; the carrier flag never sustains; 9 errors in 176,133 |
| (b)                                                          | 2.8 GHz 10 dB                           | **fail**: `works` 1; hand-over −40.30 Hz; 4,742 carrier slips; the carrier flag never sustains; 8 errors in 176,129 |

The 2.8 GHz rows of control (a)'s comparison arm read bn 0.0094, not 0.04: `--bn-carrier` is applied on entry to tracking, and those receivers never tracked.

**The summaries, per cell and arm.**

- "Outside" is against the arm's acquisition bound, `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`: 18.8 Hz for the guideline arm at both carriers; 62.9 Hz (2.2 GHz) and 80.0 Hz (2.8 GHz) for the comparison arm. A separate figure, the reliable pull-in, is twice that bound (`native/validation/costas_pullin.c`: reliable to twice, dead by four): 37.7 Hz for the guideline arm, and 126 / 160 Hz for the comparison arm.
- Times are median / 90th percentile / worst.
- Flags are counted by C1: never sustained / sustained and changed / sustained and clean.
- The hand-over errors are the same in both arms, since the seeds and the refine are the same.

| cell          | arm (bn) | hand-over error, Hz  | outside; of those pulled in | `t_car_s`; never       | pull-in after hand-over, s; never | sym     | code   | car     | demod   | sync    | carrier slips / data slipped | `works` |
| ------------- | -------- | -------------------- | --------------------------- | ---------------------- | --------------------------------- | ------- | ------ | ------- | ------- | ------- | ---------------------------- | ------- |
| 2.2 GHz 4 dB  | 0.0120   | 54.6 / 104.5 / 402.9 | 48 of 60; 45                | 0.88 / 3.23 / 8.87; 3  | 0.59 / 2.01 / 6.64; 3             | 3/29/28 | 0/2/58 | 3/12/45 | 3/26/31 | 0/50/10 | 27 / 6                       | 4       |
| 2.2 GHz 4 dB  | 0.04     | 54.6 / 104.5 / 402.9 | 21 of 60; 18                | 0.28 / 0.41 / 0.70; 3  | 0.01 / 0.09 / 0.38; 3             | 3/41/16 | 0/4/56 | 3/52/5  | 3/16/41 | 3/51/6  | 8 / 4                        | 1       |
| 2.2 GHz 10 dB | 0.0120   | 21.3 / 82.0 / 115.9  | 30 of 60; 30                | 0.22 / 1.03 / 2.42; 0  | 0.03 / 0.64 / 1.66; 0             | 0/14/46 | 0/0/60 | 0/0/60  | 0/17/43 | 0/0/60  | 4 / 2                        | 40      |
| 2.2 GHz 10 dB | 0.04     | 21.3 / 82.0 / 115.9  | 9 of 60; 9                  | 0.17 / 0.19 / 0.21; 0  | 0.00 / 0.02 / 0.03; 0             | 0/0/60  | 0/0/60 | 0/0/60  | 0/0/60  | 0/0/60  | 0 / 0                        | 58      |
| 2.8 GHz 4 dB  | 0.0094   | 20.6 / 110.2 / 351.1 | 32 of 60; 31                | 0.47 / 4.15 / 20.37; 1 | 0.09 / 2.74 / 13.66; 1            | 1/18/41 | 0/4/56 | 1/59/0  | 1/22/37 | 0/46/14 | 19 / 6                       | 0       |
| 2.8 GHz 4 dB  | 0.04     | 20.6 / 110.2 / 351.1 | 7 of 60; 7                  | 0.28 / 0.42 / 2.80; 0  | 0.00 / 0.05 / 2.64; 0             | 0/60/0  | 0/4/56 | 0/60/0  | 0/47/13 | 0/44/16 | 37 / 22                      | 0       |
| 2.8 GHz 10 dB | 0.0094   | 19.1 / 54.3 / 173.9  | 30 of 60; 30                | 0.21 / 0.60 / 5.72; 0  | 0.03 / 0.32 / 3.73; 0             | 0/4/56  | 0/0/60 | 0/0/60  | 0/6/54  | 0/1/59  | 1 / 0                        | 53      |
| 2.8 GHz 10 dB | 0.04     | 19.1 / 54.3 / 173.9  | 1 of 60; 1                  | 0.17 / 0.17 / 0.22; 0  | 0.00 / 0.01 / 0.06; 0             | 0/0/60  | 0/0/60 | 0/0/60  | 0/0/60  | 0/2/58  | 0 / 0                        | 57      |

**The shards that exited 1.** 22 of 128 exited 1, all on the 10 dB cells' own claims (`check_cell()`), counted per failed check:

| cell          | arm    | "every draw's link works" | "aligns at the start" | "holds that alignment" | "the meter syncs at the end" | "its error rate is under the bound" |
| ------------- | ------ | ------------------------- | --------------------- | ---------------------- | ---------------------------- | ----------------------------------- |
| 2.2 GHz 10 dB | 0.0120 | 20                        | 2                     | 2                      | 2                            | 2                                   |
| 2.8 GHz 10 dB | 0.0094 | 7                         | 1                     | 0                      | 1                            | 0                                   |
| 2.2 GHz 10 dB | 0.04   | 2                         | 0                     | 0                      | 2                            | 0                                   |
| 2.8 GHz 10 dB | 0.04   | 3                         | 0                     | 0                      | 1                            | 0                                   |

**Recomputed under C17 (2026-11-21), from these same rows and with no rerun.** "Works" with every one of the five flags sustained (`t_car_s`, `t_demod_s` and `t_sync_s` not NaN, beside the symbol's and code's it already required), by `record_415.py handover` at the commit that adds this paragraph:

| cell          | arm (bn) | `works`, as printed | `works`, every flag sustained |
| ------------- | -------- | ------------------- | ----------------------------- |
| 2.2 GHz 4 dB  | 0.0120   | 4 of 60             | 4 of 60                       |
| 2.2 GHz 4 dB  | 0.04     | 1 of 60             | 1 of 60                       |
| 2.2 GHz 10 dB | 0.0120   | 40 of 60            | 40 of 60                      |
| 2.2 GHz 10 dB | 0.04     | 58 of 60            | 58 of 60                      |
| 2.8 GHz 4 dB  | 0.0094   | 0 of 60             | 0 of 60                       |
| 2.8 GHz 4 dB  | 0.04     | 0 of 60             | 0 of 60                       |
| 2.8 GHz 10 dB | 0.0094   | 53 of 60            | 53 of 60                      |
| 2.8 GHz 10 dB | 0.04     | 57 of 60            | 57 of 60                      |

No count moves: every row that worked had all five flags sustained. Control (b)'s two rows move from 1 to 0, since their carrier flag never sustains. The first table stays above as it was printed. Whether these counts can be read as a verdict waits on the controls rerun under the fixed criterion.

### 12.33 What was measured (2026-11-21) — step 2's controls under C17, the captures, and the lead figures

**Read the control verdicts first.** Under C17's criterion (every one of the five flags sustained) the controls pass, 13 of 13: [run415/controls2/verdicts.txt](async-dsss-receiver-measurements/run415/controls2/verdicts.txt), rows in [run415/controls2/controls.csv](async-dsss-receiver-measurements/run415/controls2/controls.csv). The producer is `integ/async-rx` at `ed98d1fd8` on swiftgo, clean tree, 22:57 to 23:01.

| control                                                      | cells                               | verdict                       | the term that refuses it                                                                  |
| ------------------------------------------------------------ | ----------------------------------- | ----------------------------- | ----------------------------------------------------------------------------------------- |
| (a) `--no-emitter`, both arms                                | 2.2 and 2.8 GHz, 4 and 10 dB        | 8 of 8 pass: no flag sustains | —                                                                                         |
| (b) `--bn-carrier 0 --expect-broken`, seed 1                 | 2.2 and 2.8 GHz, 10 dB              | 2 of 2 pass: `works` 0        | the carrier flag never sustains; code and symbol sustain; SER 9 / 176,133 and 8 / 176,129 |
| (ii) `--bn-carrier 0 --expect-broken --carrier-null`, seed 1 | 2.2 and 2.8 GHz 10 dB, 2.2 GHz 4 dB | 3 of 3 pass: `works` 0        | the symbol flag never sustains; code and symbol never sustain; SER 0 / 0                  |

Control (ii) required a symbol error rate at chance. It cannot be read from these rows: the error meter never aligned, so no symbol was scored (0 / 0). The flags' part of the requirement holds.

**Where the files are.** This run is of a receiver older than the 2026-12-25 release's. Its figures and capture sidecars are no longer in the tree; the links below open them at `6c2b2e0d9`, that release's commit and the last to hold them. The rows and the controls stay here.

**The captures.** `run415_pick.py capture` chose them from the 480 rows of §12.32 by the draw rule's five categories, with C17's "works": per cell and arm, the lowest seed that works, that has a flag change after it sustained, that has a flag that never sustains, that slips (`car_slips > 0`), or that hands over outside the guideline arm's `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ` (18.8 Hz). The 30 draws are captured whole with `$V --telemetry DIR --draw F,E,0,SEED [--bn-carrier 0.04]`, and all 30 wrote. The list is [run415/captures/list.txt](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/captures/list.txt), with the empty categories in [run415/captures/empty.txt](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/captures/empty.txt). The sidecars (`.tlm-meta`, `.rules.csv`) are under [run415/captures/](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/captures/list.txt). The 5.2 GB of `.tlm` records stay on swiftgo under `~/bench-work/implementer/logs/run415/cap`.

| cell          | arm       | works | changes | never | slips | outside |
| ------------- | --------- | ----- | ------- | ----- | ----- | ------- |
| 2.2 GHz 4 dB  | guideline | 9     | 1       | 3     | 2     | 1       |
| 2.2 GHz 4 dB  | 0.04      | 9     | 1       | 3     | 3     | 1       |
| 2.2 GHz 10 dB | guideline | 1     | 6       | empty | 11    | 1       |
| 2.2 GHz 10 dB | 0.04      | 1     | empty   | empty | empty | 1       |
| 2.8 GHz 4 dB  | guideline | empty | 1       | 34    | 1     | 1       |
| 2.8 GHz 4 dB  | 0.04      | empty | 1       | empty | 1     | 1       |
| 2.8 GHz 10 dB | guideline | 1     | 3       | empty | 37    | 1       |
| 2.8 GHz 10 dB | 0.04      | 1     | 2       | empty | empty | 1       |

**The lead figures.** One complete guideline-arm draw per cell: category 1 (works) where there is one, else category 5. They are drawn by `scripts/plot_capture.py` at `e6715d9d1`, with the command lines built by [run415/figs2.py](async-dsss-receiver-measurements/run415/figs2.py) from the draw's capture, its row and its `rules.csv`. Every page has the same parts:

- a caption generated from the row: cell, arm, seed and category; the hand-over error against `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`; `t_pull_s` and `t_car_s`; the slips; and "the error meter never aligned: scored 0" first where that is so;
- units on every axis (`--scale`): the carrier loop in Hz at 11 MSa/s beside `truth.hz`, the truth's phase error in degrees, the code loop's control and aid in chips/s, the demodulator's carrier in Hz at its 24 kSa/s input;
- a running mean of 64 records over each noisy error (`--mean`);
- the hand-over, `t_pull_s` and `t_car_s` as vertical lines (`--vline`);
- `rx.coast` and `rx.hold` panels. `rx.hold` is 1 while both flags are up, the hold snapshot refreshed, and not a held loop (§4.11 C18). With `carrier_freq_hz` set it stays 0 since [#4086](https://github.com/doppler-dsp/doppler/issues/4086): the code loop's hold point is then the seed's.

Each loop has a whole-draw page and a page from the hand-over to the end of the pull-in. Each detector has a whole-draw page with its thresholds as labelled lines, and a zoom page, 300 updates wide, at the flag's first change after it sustained, where there is one.

**2.2 GHz 4 dB, seed 9 (works).** Pages: [det-1-symbol](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-1-symbol.png), [det-2-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-2-carrier-zoom.png), [det-2-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-2-carrier.png), [det-3-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-3-code.png), [det-4-demod-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-4-demod-carrier-zoom.png), [det-4-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-4-demod-carrier.png), [det-5-sync-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-5-sync-zoom.png), [det-5-sync](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/det-5-sync.png), [loop-1-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-1-carrier-pullin.png), [loop-1-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-1-carrier.png), [loop-2-code-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-2-code-pullin.png), [loop-2-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-2-code.png), [loop-3-demod-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-3-demod-carrier-pullin.png), [loop-3-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-3-demod-carrier.png), [loop-4-timing-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-4-timing-pullin.png), [loop-4-timing](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-4-9/loop-4-timing.png).

| detector   | up      | down    | n_up | n_down | looks | alpha       | loop bn   |
| ---------- | ------- | ------- | ---- | ------ | ----- | ----------- | --------- |
| sym        | 0.5     | 0.3     | 30   | 15     | 0     | 0.0333333   | nan       |
| car        | 0.85    | 0.78    | 8    | 32     | 0     | 0.1         | 0.0119907 |
| code       | 8.87409 | 8.87409 | 2    | 3      | 22    | 0.000976563 | 0.002     |
| demod      | 0.3     | 0.24    | 8    | 32     | 0     | 0.05        | 0.01      |
| demod_sync | 0.311   | 0.311   | 2    | 6      | 133   | 0           | 0.005     |

**2.2 GHz 10 dB, seed 1 (works).** Pages: [det-1-symbol](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-1-symbol.png), [det-2-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-2-carrier-zoom.png), [det-2-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-2-carrier.png), [det-3-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-3-code.png), [det-4-demod-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-4-demod-carrier-zoom.png), [det-4-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-4-demod-carrier.png), [det-5-sync-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-5-sync-zoom.png), [det-5-sync](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/det-5-sync.png), [loop-1-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-1-carrier-pullin.png), [loop-1-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-1-carrier.png), [loop-2-code-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-2-code-pullin.png), [loop-2-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-2-code.png), [loop-3-demod-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-3-demod-carrier-pullin.png), [loop-3-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-3-demod-carrier.png), [loop-4-timing-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-4-timing-pullin.png), [loop-4-timing](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.2-10-1/loop-4-timing.png).

| detector   | up      | down    | n_up | n_down | looks | alpha       | loop bn   |
| ---------- | ------- | ------- | ---- | ------ | ----- | ----------- | --------- |
| sym        | 0.5     | 0.3     | 30   | 15     | 0     | 0.0333333   | nan       |
| car        | 0.85    | 0.78    | 8    | 32     | 0     | 0.1         | 0.0119907 |
| code       | 8.87409 | 8.87409 | 2    | 3      | 22    | 0.000976563 | 0.002     |
| demod      | 0.3     | 0.24    | 8    | 32     | 0     | 0.05        | 0.01      |
| demod_sync | 0.311   | 0.311   | 2    | 6      | 133   | 0           | 0.005     |

**2.8 GHz 4 dB, seed 1 (no draw works; outside the bound).** Pages: [det-1-symbol-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-1-symbol-zoom.png), [det-1-symbol](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-1-symbol.png), [det-2-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-2-carrier-zoom.png), [det-2-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-2-carrier.png), [det-3-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-3-code.png), [det-4-demod-carrier-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-4-demod-carrier-zoom.png), [det-4-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-4-demod-carrier.png), [det-5-sync-zoom](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-5-sync-zoom.png), [det-5-sync](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/det-5-sync.png), [loop-1-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-1-carrier-pullin.png), [loop-1-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-1-carrier.png), [loop-2-code-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-2-code-pullin.png), [loop-2-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-2-code.png), [loop-3-demod-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-3-demod-carrier-pullin.png), [loop-3-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-3-demod-carrier.png), [loop-4-timing-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-4-timing-pullin.png), [loop-4-timing](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-outside-2.8-4-1/loop-4-timing.png).

| detector   | up      | down    | n_up | n_down | looks | alpha       | loop bn   |
| ---------- | ------- | ------- | ---- | ------ | ----- | ----------- | --------- |
| sym        | 0.5     | 0.3     | 30   | 15     | 0     | 0.0333333   | nan       |
| car        | 0.85    | 0.78    | 8    | 32     | 0     | 0.1         | 0.0094213 |
| code       | 8.56749 | 8.56749 | 2    | 3      | 20    | 0.000976563 | 0.002     |
| demod      | 0.3     | 0.24    | 8    | 32     | 0     | 0.05        | 0.01      |
| demod_sync | 0.311   | 0.311   | 2    | 6      | 133   | 0           | 0.005     |

**2.8 GHz 10 dB, seed 1 (works).** Pages: [det-1-symbol](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/det-1-symbol.png), [det-2-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/det-2-carrier.png), [det-3-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/det-3-code.png), [det-4-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/det-4-demod-carrier.png), [det-5-sync](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/det-5-sync.png), [loop-1-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-1-carrier-pullin.png), [loop-1-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-1-carrier.png), [loop-2-code-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-2-code-pullin.png), [loop-2-code](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-2-code.png), [loop-3-demod-carrier-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-3-demod-carrier-pullin.png), [loop-3-demod-carrier](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-3-demod-carrier.png), [loop-4-timing-pullin](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-4-timing-pullin.png), [loop-4-timing](https://github.com/doppler-dsp/doppler/blob/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs/G-works-2.8-10-1/loop-4-timing.png).

| detector   | up      | down    | n_up | n_down | looks | alpha       | loop bn   |
| ---------- | ------- | ------- | ---- | ------ | ----- | ----------- | --------- |
| sym        | 0.5     | 0.3     | 30   | 15     | 0     | 0.0333333   | nan       |
| car        | 0.85    | 0.78    | 8    | 32     | 0     | 0.1         | 0.0094213 |
| code       | 8.56749 | 8.56749 | 2    | 3      | 20    | 0.000976563 | 0.002     |
| demod      | 0.3     | 0.24    | 8    | 32     | 0     | 0.05        | 0.01      |
| demod_sync | 0.311   | 0.311   | 2    | 6      | 133   | 0           | 0.005     |

**Every capture's pages.** All 30 captured draws are drawn with the same page set, 477 pages. The four lead draws' pages are in the tree at `6c2b2e0d9` ([run415/figs](https://github.com/doppler-dsp/doppler/tree/6c2b2e0d96ddc731a78eaf2da7e8febadc99da4a/docs/design/async-dsss-receiver-measurements/run415/figs)). The other 26 draws' pages (81 MB) are on swiftgo, and [run415/figs-index.csv](async-dsss-receiver-measurements/run415/figs-index.csv) gives each one's draw, arm, category, cell, seed, where it is and its page list. Any of them is drawn again from its capture by [run415/figs2.py](async-dsss-receiver-measurements/run415/figs2.py), run from the tree:

```text
.venv/bin/python figs2.py RUN_DIR OUT_DIR DRAW   # e.g. G-slips-2.8-10-37
```

The captures themselves are reproducible from the commit and the seed: `validate_async_dsss_receiver_pullin --telemetry DIR --draw F,E,0,SEED [--bn-carrier 0.04]` on `integ/async-rx` at `ed98d1fd8`, the build the controls passed on.

______________________________________________________________________

### 12.34 What was measured (2026-12-24) — the rate a dropout holds

**The cause ([#4055](https://github.com/doppler-dsp/doppler/issues/4055)).** Release trials at 45 dB-Hz with a 20 dB fade came back 30 of
30 or 0 of 30 by the emitter's start alone. The hand-over's code phase is on
the search's half-chip grid, so it is up to a quarter of a chip off, and the
code loop's integrator swings while it pulls that in. Both lock flags were
already up, so the hold point was marked in the swing: the replica ran off at
1.5 to 1.8 chips/s for the whole fade. Holding the seed's rate instead, as an
experiment, brought every trial back.

**At the 415.1-B-1 point**, 60 trials a cell: the signal cut for 1 s, the
noise on, at a set time after the hand-over. A trial whose symbol lock is down
at the cut is left out, and the cell says how many are in. A cell is

<!-- docs-snippet: no-exec=needs the C validators built, and a cell takes minutes -->

```sh
build/native/validation/validate_async_dsss_receiver_lock --longdrop \
  --esn0 4 --after 0.12 --drop 1 --trials 60
```

Back of the trials in, before the fix → after it, which here still held the
loop's rate once it had settled:

| cut after the hand-over | 2.2 GHz 4 dB  | 2.8 GHz 4 dB  | 2.2 GHz 10 dB | 2.8 GHz 10 dB | 2.2 GHz 20 dB | 2.8 GHz 20 dB |
| ----------------------- | ------------- | ------------- | ------------- | ------------- | ------------- | ------------- |
| 0.05 s                  | 30 → 30 of 30 | 19 → 34 of 34 | 46 → 49 of 49 | 23 → 52 of 52 | 54 → 56 of 56 | 36 → 54 of 54 |
| 0.12 s                  | 29 → 60 of 60 | 15 → 59 of 59 | 41 → 60 of 60 | 23 → 60 of 60 | 49 → 60 of 60 | 28 → 60 of 60 |
| 0.33 s                  | 26 → 60 of 60 | 44 → 60 of 60 | 54 → 60 of 60 | 59 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 |
| 0.52 s                  | 60 → 60 of 60 | 51 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 |
| 0.80 s                  | 54 → 60 of 60 | 55 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 |
| 1.20 s                  | 60 → 60 of 60 | 51 → 60 of 60 |               |               |               |               |
| 1.50 s                  | 60 → 60 of 60 | 56 → 56 of 60 |               |               |               |               |
| 1.80 s                  | 60 → 60 of 60 | 52 → 52 of 60 |               |               |               |               |
| 2.10 s                  | 59 → 59 of 60 | 56 → 56 of 60 |               |               |               |               |
| 2.40 s                  | 60 → 60 of 60 | 58 → 58 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 | 60 → 60 of 60 |

- **Every dropout that starts before the loop has settled comes back.** The
    settling time at the design C/N0 is 1.3 s at 2.8 GHz and 2.0 s at 2.2 GHz
    (the design page's [§10](async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone)).
    The replica drifts 0.01 to 0.03 chip rms over the 1 s, where it drifted up
    to 1.07.
- **Past the settling time the two builds hold the same rate**, and what is
    left is the loop's own noise: 0.13 to 0.15 chip rms over the 1 s at 2.2 GHz
    and 4 dB, and 0.19 to 0.25 at 2.8 GHz, where 2 to 8 of 60 are lost. With
    the carrier's aid the seed's rate is the better one to hold; without it
    only the integrator knows the clock.

**With the aid, the seed's rate for good
([#4086](https://github.com/doppler-dsp/doppler/issues/4086)).** The same
command at 4 dB, cut after 5 s, 100 draws a cell on the same seeds, the
receiver as shipped and with the loop's settled rate held, as the table above
did (`make validate-async-receiver-hold`, the report's section 2.11, whose
control now holds the loop's last rate):

| carrier | scene         | back of 100, settled rate → the seed's | drift, chips rms, settled rate → the seed's |
| ------- | ------------- | -------------------------------------- | ------------------------------------------- |
| 2.2 GHz | plain         | 99 → 100                               | 0.134 → 0.011                               |
| 2.2 GHz | +11 Hz/s      | 100 → 100                              | 0.140 → 0.014                               |
| 2.2 GHz | −11 Hz/s      | 100 → 100                              | 0.131 → 0.012                               |
| 2.2 GHz | +0.01 chips/s | 99 → 100                               | 0.140 → 0.014                               |
| 2.2 GHz | −0.01 chips/s | 99 → 100                               | 0.132 → 0.013                               |
| 2.8 GHz | plain         | 93 → 100                               | 0.238 → 0.017                               |
| 2.8 GHz | +11 Hz/s      | 93 → 100                               | 0.264 → 0.018                               |
| 2.8 GHz | −11 Hz/s      | 93 → 100                               | 0.248 → 0.021                               |
| 2.8 GHz | +0.01 chips/s | 90 → 100                               | 0.251 → 0.020                               |
| 2.8 GHz | −0.01 chips/s | 93 → 100                               | 0.242 → 0.019                               |

No draw came back with the settled rate and was lost with the seed's.

At a cut after 0.3 or 1 s the two rules hold the same thing, and all of the
1,999 trials that had symbol lock came back.

**And a neighbor crossing at the 415.1-B-1 point.** The emitter is gone for
good, cut 5 s after the hand-over. A second one with the same code and the
same C/N0 starts at the cut, a fixed offset away in carrier, so its code phase
drifts across the held replica and meets it 0.5 s after the cut. Followed is
tracking the neighbor 4 s after the cut, `lost_confirm_s` at 2.0 s. With the
aid alone held:

| offset  | crossing    | 2.2 GHz 10 dB | 2.8 GHz 10 dB | 2.2 GHz 4 dB | 2.8 GHz 4 dB |
| ------- | ----------- | ------------- | ------------- | ------------ | ------------ |
| 1.5 kHz | 2.2 chips/s | 66 of 66      | 40 of 40      | 1 of 74      | 2 of 50      |
| 2 kHz   | 2.9 chips/s | 82 of 82      | 50 of 50      | 0 of 81      | 0 of 70      |
| 3 kHz   | 4.4 chips/s | 0 of 57       | 0 of 50       | 0 of 70      | 0 of 50      |

The same 740 draws ran with the loop's rate held as well, settled and last: 28
were followed only then and 2 only with the aid alone. The harness was a
throwaway one, so no command reprints this table.

**Without the aid, the loop's rate from the first lock
([#4090](https://github.com/doppler-dsp/doppler/issues/4090)).** The rule the
first table measured waits, without a carrier, until the code flag has been up
for the loop's settling time, and holds the seed's rate until then. The seed's
rate is off by the whole of the clock's offset, so that was a loss against the
receiver before #4055. The same 60 draws a cell, carriers over ±1,500 Hz,
4 dB, a 1 s cut, the receiver not told its carrier
(`--longdrop --no-aid --esn0 4 --after S --drop 1 --trials 60`). A cell is the
trials back, waiting for the settling → holding the loop's rate at once, which
is shipped. Both were run before the carrier's phase was kept through a coast
(the next entry), which moves a cell by a trial or two:

| cut after the hand-over | 2.2 GHz       | 2.8 GHz       |
| ----------------------- | ------------- | ------------- |
| 0.12 s                  | 16 → 30 of 44 | 13 → 21 of 51 |
| 0.3 s                   | 16 → 20 of 60 | 16 → 24 of 60 |
| 0.5 s                   | 18 → 26 of 60 | 18 → 43 of 60 |
| 0.8 s                   | 17 → 51 of 60 | 17 → 55 of 60 |
| 1.2 s                   | 15 → 59 of 60 | 17 → 52 of 60 |
| 1.6 s                   | 18 → 59 of 60 | 51 → 51 of 60 |
| 2.0 s                   | 43 → 59 of 60 | 54 → 54 of 60 |
| 3.0 s                   | 57 → 57 of 60 | 55 → 55 of 60 |

- **What stays lost:** without a carrier, a dropout in the first half second
    comes back in 164 of 335 trials. With the carrier all of them do.
- **The one place the settling rule was better** is a carrier within 300 Hz of
    nominal, where the seed's rate is nearly right, and a cut in the first
    0.8 s: 118 of 126 back, against 95 of 126 now. Beyond 300 Hz it was 13 of
    329, against 175 now.

**The carrier's phase through a dropout
([#4091](https://github.com/doppler-dsp/doppler/issues/4091)).** Entering a
coast, the receiver went back to the carrier loop's state of the last period
with both flags up, its oscillator's phase included. That phase is tens of
milliseconds old by then, so the carrier jumped by whatever it had turned in
between. Two ways not to, on the same 60 draws a cell, all with the carrier's
aid: the oscillator runs on from the phase it has (shipped), or from the held
phase carried forward at the held frequency, which uses no noise. The median
return to both flags, ms, as it was → present phase / carried phase:

| dropout | 2.2 GHz 4 dB    | 2.8 GHz 4 dB    | 2.2 GHz 10 dB | 2.8 GHz 10 dB |
| ------- | --------------- | --------------- | ------------- | ------------- |
| 50 ms   | 103 → 65 / 65   | 107 → 68 / 68   | 77 → 65 / 65  | 68 → 55 / 55  |
| 200 ms  | 92 → 92 / 91    | 139 → 100 / 100 | 79 → 67 / 67  | 74 → 74 / 74  |
| 1 s     | 115 → 127 / 117 | 120 → 106 / 107 | 78 → 77 / 77  | 80 → 81 / 81  |

All 2,160 came back. The phase error going into the coast was 48 to 54 degrees
rms, which is a phase drawn at random on a loop that squares; it is 7 to 19
with the present phase and 6 to 17 with the carried one. The two tie, so the
receiver takes the simpler. A 50 ms dropout gains 13 to 39 ms. At 1 s nothing
is gained: the frequency the loop held is a few tenths of a hertz off, and by
then the phase is anywhere. On the report's 500 one-second draws a carrier,
paired, the return is 1.2 ± 3.7 ms later at 2.2 GHz and 6.2 ± 4.3 ms sooner at
2.8 (one standard error). The comparison was a throwaway build, so no command
reprints the first and last column of a cell; the present phase is
`--longdrop --esn0 E --after 1 --drop S --trials 60`.

**What counts as run.** This is the settling rule's record; the rule went with
#4090. Its first form counted every code period
the loops had run, with or without a signal. With 1.4 to 3.8 s of noise after
the seed, then the signal a quarter of a chip off and cut 0.15 s later, 4 of 14
came back. Counting only while the code flag is up, from its last rise, all 14
do.

**A neighbor crossing a departed receiver's code phase** ([§12.19](#1219-what-was-measured-2026-09-07-the-receiver-that-followed-a-neighbour-1271),
2 kHz off, 4 chips/s, 45 dB-Hz). It was followed now and then because the
receiver held a rate it had not settled on, and that rate can be near the
neighbor's. Trials that had settled, of 3,300 seeds, and of 1,000 with the
coast taken out:

| receiver                          | trials | followed | chip rate after, chips/s | code flag returns          |
| --------------------------------- | ------ | -------- | ------------------------ | -------------------------- |
| every period counted              | 2,757  | 12       | up to 4.03               | up to 26, or 359 to 390    |
| counted while the code flag is up | 2,757  | **0**    | 0.60 or less             | up to 26                   |
| no coast                          | 846    | 846      | 3.93 or more             | 74 to 395, but on 2 trials |

On 11 of those 12 seeds the receiver before the fix followed too; the twelfth
did not settle. The chip rate separates the two kinds of receiver and the
flag's returns do not, so `validate_async_dsss_receiver_release --check` holds
the rate, under 1 chip/s.

**In a pool, a forced ghost is held longer.** The loss release used to free a
receiver on a strong emitter's sidelobe while that emitter was still on the
air, because the receiver ran off in short dropouts on a rate it had not
settled on. Nothing in the release rule told a ghost from a weak emitter then
either. A ghost forced at k = 2 and 2.8 GHz, freed within 20 s, of 100 draws
on one tree:

| rule                                                    | freed |
| ------------------------------------------------------- | ----- |
| before the fix                                          | 76    |
| every period counted                                    | 28    |
| counted while the code flag is up                       | 0     |
| the same, but short drops of the flag do not restart it | 5     |

With the count as shipped, over all k, 99 of 100 were held 10 s after the seed
at 2.2 GHz and 93 of 100 at 2.8 GHz; the ghost rule released the other 8
(`data/forced.csv` of the pool's report). The carrier's aid held for good
(#4086) changes none of it: a forced ghost's code flag never stays up for the
settling time, so its hold was the seed's already, and the sweep's three files
came out the same byte for byte.

Every one was seeded on the sidelobe by hand. Left to its own search a pool
took a ghost in 0 of 120 runs. The owner chose the third rule, with the
release rule unchanged; telling a ghost from a weak emitter is
[#3263](https://github.com/doppler-dsp/doppler/issues/3263).

### 12.35 What was measured (2026-12-24) — a signal's life, on the code epoch

One emitter's life at the 415.1-B-1 point: noise, arrival, three fades (10, 20
and 50 ms) and departure, at 4 and 10 dB Es/N0 and both carriers. Every probe
the receiver has is recorded, beside the truth of the emitter that was rendered
([#4079](https://github.com/doppler-dsp/doppler/issues/4079)). The axis is the
code epoch, `rx.epoch.n`, with the time on top. Grey is where the signal is
off, and the dotted lines are the changes of state.

<!-- docs-snippet: no-exec=needs the C validators built; writes the figures below -->

```sh
python docs/design/async-dsss-receiver-measurements/record_415.py lifecycle \
  docs/design/async-dsss-receiver-measurements/run415/lifecycle
```

**4 dB, 2.8 GHz.**

![Flags, state, search and refine fill, code and carrier error, symbol lock and symbols over 10,398 code epochs at 4 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db.png)

The order a signal raises the flags in, and drops them, is the strip on top:
the code lock first, then the carrier's, the symbol lock and the demodulator's
carrier together, and the timing last. The two short fades drop no flag that
holds the loops, so they never coast. The 50 ms fade does: both the code and
the symbol lock are down for its end, and the carrier's frequency stands still
until the code lock returns. Its phase runs on through the coast, with no step
at either end ([§12.34](#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds)).
After the departure the oscillator goes on at the held frequency, and its phase
leaves the emitter's by what that is off: 3 degrees in 0.3 s here, half a turn
at 2.2 GHz, where the loop happened to hold a frequency 1 Hz high.

`rx.hold` stays 0 throughout: with the carrier's aid the code loop's hold point
is the seed's ([§10](async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone)).

**The same at 10 dB, and at 2.2 GHz at both levels.**

![The same life at 10 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-10db.png)

![The same life at 4 dB and 2.2 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db-lo.png)

![The same life at 10 dB and 2.2 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-10db-lo.png)

**What the refine looks at.** The fine estimate is made from sums of the
despread signal, 5 a code epoch at both carriers, each the mean of 2 of the
epoch's 10 segments. Squaring them takes the data off and leaves a tone at
twice the carrier's error. The figure adds the squared sums up epoch by epoch
(top) and gives the peak the shipped `PolynomialPhaseEstimator` reads in the
sums so far (middle). The bottom is the squared sums' spectrum at the decision,
which the script computes, since the estimator reports its peak and not the
spectrum. At 4 dB:

![The refine's squared sums added up, their spectral peak against the threshold epoch by epoch, and the spectrum at the decision, both carriers](async-dsss-receiver-measurements/run415/lifecycle/refine.png)

| capture       | sums  | an epoch | epochs | estimate, Hz | peak, dB | threshold, dB |
| ------------- | ----- | -------- | ------ | ------------ | -------- | ------------- |
| 2.2 GHz, 4 dB | 3,440 | 5        | 688    | -2.6         | 22.7     | 14.5          |
| 2.8 GHz, 4 dB | 4,690 | 5        | 938    | -2.1         | 23.4     | 14.5          |

**Stage by stage, 4 dB and 2.8 GHz.** The search:

![Every probe of the search at 4 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db-search.png)

The code loop:

![Every probe of the code loop at 4 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db-code.png)

The two carrier loops:

![Every probe of the two carrier loops at 4 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db-carrier.png)

The symbols, their timing and their level:

![Every probe of the demodulator's timing, level and symbol lock at 4 dB and 2.8 GHz](async-dsss-receiver-measurements/run415/lifecycle/lifecycle-4db-symbols.png)

**What no figure draws**, each with its reason. The command refuses a probe
that is neither drawn nor on this list:

| probe                                        | why not                                                    |
| -------------------------------------------- | ---------------------------------------------------------- |
| `rx.epoch.n`, `rx.epoch.t`                   | the axis itself                                            |
| `rx.sym.t`                                   | places the symbols on the axis                             |
| `stim.on`                                    | the grey                                                   |
| `rx.ref_fine.i`, `.q`                        | the sums the refine figure is made from                    |
| `rx.ref_fine.hz`, `.snr_db`, `.thr_db`, `.n` | one record a seed: in the refine figure and its table      |
| `rx.phase.car`, `truth.car`                  | phases that wrap; `err.car_deg` is one against the other   |
| `rx.phase.code`, `truth.code`                | phases that wrap; `err.code_chip` is one against the other |

**The axis is the emitter's code.** While the receiver tracks, every one of
32,582 closes is within 0.003 chip of the receiver's own code measured against
the emitter's, and over 2.6 s the count is within one of the time gone by in
nominal periods. The report's section 2.12
(`async_dsss_receiver/results.md`) makes that check on every push.

### 12.36 What was measured (2026-12-25) — how much later the symbol lock comes

The symbol lock decides once a block of symbols
([#4040](https://github.com/doppler-dsp/doppler/issues/4040)), so it says yes and
no later than the running average did. Both at the 415.1-B-1 point.

**The first lock after a hand-over**, ms, as median / 90th percentile / worst of
60 noise draws, the same draws before (8e96e7335) and after (19e2a8034). The
scene is the
[lifecycle demo's](../gallery/async-dsss-receiver-lifecycle.md): a first
arrival, then a return after a reset. Every draw locks in both, and the
hand-over is at the same instant in all 480 pairs.

| carrier, Es/N0 | acquisition | before        | after          | paired, median (worst) |
| -------------- | ----------- | ------------- | -------------- | ---------------------- |
| 2.2 GHz, 10 dB | first       | 31 / 45 / 83  | 77 / 77 / 102  | +46 (+51)              |
| 2.2 GHz, 10 dB | return      | 11 / 11 / 12  | 64 / 64 / 64   | +53 (+54)              |
| 2.2 GHz, 4 dB  | first       | 36 / 71 / 115 | 64 / 78 / 152  | +34 (+99)              |
| 2.2 GHz, 4 dB  | return      | 11 / 23 / 60  | 64 / 64 / 64   | +53 (+54)              |
| 2.8 GHz, 10 dB | first       | 11 / 12 / 12  | 66 / 66 / 66   | +55 (+55)              |
| 2.8 GHz, 10 dB | return      | 16 / 18 / 20  | 66 / 66 / 66   | +50 (+55)              |
| 2.8 GHz, 4 dB  | first       | 60 / 78 / 99  | 79 / 105 / 131 | +39 (+89)              |
| 2.8 GHz, 4 dB  | return      | 22 / 34 / 52  | 66 / 66 / 79   | +43 (+55)              |

The lock needs about 64 ms of blocks however strong the signal is, so the fast
cases lose the most.

**After a dropout**, from the report's `data/sweep.txt` before (9ccd58b3e) and
after (cff319239), the same 20 draws a cell, median ms. The after column also
holds the kept carrier phase of
[#4091](https://github.com/doppler-dsp/doppler/issues/4091), which is why short
dropouts at 4 dB lose nothing.

| carrier, Es/N0 | both flags down | back after 50 ms | back after 200 ms |
| -------------- | --------------- | ---------------- | ----------------- |
| 2.2 GHz, 10 dB | 27 → 34         | 33 → 61          | 22 → 70           |
| 2.2 GHz, 4 dB  | 22 → 32         | 68 → 65          | 79 → 93           |
| 2.8 GHz, 10 dB | 25 → 32         | 25 → 60          | 23 → 69           |
| 2.8 GHz, 4 dB  | 19 → 30         | 74 → 65          | 95 → 86           |
