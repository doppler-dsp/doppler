---
description: "the design of the async DSSS receiver at the CCSDS 415.1-B-1 point: what it must do, how it does it, every size and where it is computed, and the measurements it is held to"
---

# AsyncDsssReceiver at CCSDS 415.1-B-1: the design, and what it is measured against

`AsyncDsssReceiver` takes complex samples and returns the symbols of one
continuous DSSS signal. It searches for the signal, refines what it found,
and tracks it until the signal goes. This page covers one receiver at one
operating point. Many receivers on one capture are
[the pool](async-dsss-receiver.md#5-the-pool-n-receivers-one-search)'s.

This page is written before the measurements, and the receiver is measured
against it. It uses three kinds of number and says which is which:

- **required**: set by the standard or by the owner, with its source;
- **derived**: computed from the requirements, with the function that
    computes it;
- **measured**: printed by a committed tool, which is linked. One not taken
    yet reads **TBD**, and [the plan](#4-the-measurement-plan) names what
    will fill it.

## 1. What the receiver must do

The link is the forward command channel of CCSDS 415.1-B-1, BPSK, with no
ranging and no error-correcting code.

| given              | value                                                                                                | source                                                                                                   |
| ------------------ | ---------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| carrier            | 2.2 to 2.8 GHz                                                                                       | owner                                                                                                    |
| spreading code     | Gold, 1,023 chips                                                                                    | 415.1-B-1 table 4-1                                                                                      |
| chip rate          | carrier × 31 / 21,216: 3.2146 to 4.0913 Mcps                                                         | 415.1-B-1 table 4-1                                                                                      |
| symbol rate        | 3,000 sym/s, within 1 ppm, on no relation to the code                                                | owner                                                                                                    |
| capture            | complex samples at a rate Fs with no simple ratio to the chip rate; certified at 10, 11 and 12 MSa/s | owner: the figure is arbitrary, the missing ratio is the point                                           |
| frequency offset   | within ±1,500 Hz                                                                                     | owner, from 415.1-B-1 §7.4.1                                                                             |
| frequency rate     | 11 Hz/s, the largest left after the link's own Doppler compensation                                  | [derived](async-dsss-receiver.md#18-the-dynamics-the-receiver-is-specified-for) from the passes in scope |
| weakest signal     | Es/N0 4 dB, a C/N0 of 38.77 dB-Hz                                                                    | owner                                                                                                    |
| between two frames | code alone, 275 symbols (91.7 ms)                                                                    | [proposed](#5-what-is-not-decided)                                                                       |
| frame              | 144 known symbols, then one TC frame of 8 to 1,024 octets                                            | 231.0-B-4, 232.0-B-4; [field by field](async-dsss-receiver.md#14-the-stimulus-one-period)                |

These numbers are installed once, in [`ccsds_415.h`][point], and
[`Ccsds415Receiver`][point] is the receiver built from them. Fs is the one
number a caller brings. Today that class has no argument for it and is
fixed at 11 MSa/s; it is to take one ([#3999][ifs]).

The requirements. Each is a question of its own, asked over its own trials,
and a failure of one is never counted in another:

| #   | requirement                                                                                   | limit                                     | source                | shown by                       |
| --- | --------------------------------------------------------------------------------------------- | ----------------------------------------- | --------------------- | ------------------------------ |
| R1  | **Acquire**: code lock, on the right frequency, within 20 s of arrival, anywhere in ±1,500 Hz | probability at least 0.9                  | 415.1-B-1 §7.4.1      | [M1](#4-the-measurement-plan)  |
| R2  | **Do not invent signals**: on noise alone, never report one as tracked                        | TBD, a rate                               | owner                 | [M3](#4-the-measurement-plan)  |
| R3  | **Do not refuse real ones**: a signal at the floor is not turned away after a hit             | at most 1%                                | [#3791][i3791]        | [M2](#4-the-measurement-plan)  |
| R4  | **Hold**: no carrier slip and no false drop after lock                                        | none seen; the rate is TBD                | owner                 | [M4](#4-the-measurement-plan)  |
| R5  | **Find the frames**: from what the frame carries, not from the truth                          | TBD, a miss rate and a false rate         | owner                 | [M5](#4-the-measurement-plan)  |
| R6  | **Decode**: symbol error rate within 1 dB of the BPSK bound                                   | 1 dB, at 99% confidence                   | owner, [#3157][i3157] | [M6](#4-the-measurement-plan)  |
| R7  | **Get the sign right**: the polarity declared is the one sent, and is known soon after lock   | TBD: wrong signs, and the time to know it | owner                 | [M8](#4-the-measurement-plan)  |
| R8  | **Let go**: after the signal goes, say so                                                     | TBD, a time                               | owner                 | [M9](#4-the-measurement-plan)  |
| R9  | **Be decoding in time**: from arrival to correct symbols                                      | TBD, a time                               | owner, [#3157][i3157] | [M11](#4-the-measurement-plan) |

R1's right frequency is this page's own addition: the standard asks for code
lock. R6 is over the symbols of signals that were acquired and aligned, and its
Es/N0 is the source's: what the capture's bandwidth loses counts against
the 1 dB. A signal
never acquired is R1's failure, not a bit error.

## 2. How it does it

[![Block diagram of the receiver: search, refine, track, demodulate, hold and release](../assets/async_dsss_receiver_415_blocks.svg)](../assets/async_dsss_receiver_415_blocks.svg)

*The whole receiver. Click it for full size. Solid lines carry samples,
dashed lines carry control. Only one of search, refine and track runs at a
time, and each reads the capture itself.*

A box or an outline named `Correlator`, `Dll` or the like is that library
component. A box in plain words outside an outline is the receiver's own code.

A receiver is built once, for its weakest signal, and is not re-sized when
a stronger one arrives. All sizes below are derived at construction from the
[given](#1-what-the-receiver-must-do) rows; [section 3](#3-the-sizes) lists
them.

Every size has a symbol, in the text and in the diagram, and the symbol's
format says what fixes it:

- *italic*: **set**, by the signal, the capture or an argument;
- **bold**: **derived** when the receiver is built;
- `code`, underlined in the diagram: a **constant** in the code.

[Section 3](#3-the-sizes) says what each one is, its rule, and its value
across the band.

Three facts of the signal shape everything:

- **Code and carrier move together.** Both come from one clock, so a
    carrier offset gives the code's rate offset exactly. Once the carrier is
    known, the code loop is told its rate.
- **The sample clock is on its own too.** *Fs* has no simple ratio to the
    chip rate, so the samples land everywhere on a chip, and no block of
    samples is a whole number of code periods. At 11 MSa/s and
    2.2 GHz, for example, **T** is 3,500.64 samples.
    Tracking keeps its code phase in the code loop's own counter and closes
    each sum on that, never on a sample count. The search needs whole
    periods, and resamples to get them. After the code is removed, every
    rate and size comes from the code and the symbols. What *Fs* still sets is
    how much of the signal's bandwidth the capture holds.
- **The data clock is on its own.** A symbol is 1.05 to 1.33 code periods
    long, so symbol edges slide through the code. A code period holds at
    most one edge, so a stretch of one code period with no edge in it is
    always near by. This is why the receiver refuses a symbol shorter than
    a code period.

### 2.1 Search

**The search detects a signal and estimates its code phase and Doppler.** It
does both on one two-dimensional block. Each code period, an **epoch**, is a
row of **N** samples, and the rows are stacked one after another as they
arrive until there are **D**. Along a row, fast time, is where the code is.
Down a column, slow time, is how the carrier turns from epoch to epoch.
Working along the rows and then down the columns turns the block into a
surface of Doppler against delay, over every code phase and all of
±1,500 Hz. A signal is a peak on it, and the peak's place is the estimate.

1. **Resample** so that a code period at the nominal chip rate is exactly
    **N** samples, a power of two, so that every transform is fast. The
    resampler does not follow Doppler: at ±1,500 Hz the code slides 0.1
    chip, 0.2 of a sample, over a block (derived), and the hand-off allows
    for it. Refining and tracking do not use this resampler: they read the
    capture.
1. **Stack** the epochs into the block as they arrive.
1. **Correlate each row** with the code as soon as it is complete: the row's
    FFT, times conj(FFT(code)), then the IFFT, which is the correlation at
    each of the **N** delays. The code's spectrum is computed once, at
    construction. The delay is the code phase. Nothing is gained by waiting
    for the block, so the push that completes it has only the columns and the
    decision left ([#3972][i3972]).
1. **Transform each column**, the **D** epochs at one delay, padded with zeros
    to 2**D** bins. It adds the epochs coherently at every Doppler. The padding
    halves the bin spacing, so a signal between two bins loses less.
1. **Detect.** Compare the largest value with the mean of the whole
    surface. This is one detection test, made once every **D** epochs, about
    45 ms. *Pfa* is the chance that a test on noise alone declares a signal,
    [below](#false-detections).
1. **Estimate.** Take the strongest peak that is not another one's sidelobe.
    Its column is the code phase and its row the Doppler.

<a id="false-detections"></a>

**On noise alone the search declares a signal about once in 45 s.** That is
**D** × **T** / *Pfa*: one test every 45 ms, each with a chance of 10⁻³. A
false detection costs the refine about 0.2 s, and then the search resumes.
Measured: 242 in 10,800 s of noise, one in 45 s, and none reached tracking
([M3](#4-the-measurement-plan)).

*Pfa* covers the whole test, not one point of it. A test takes the largest of
**N** delays × the padded Doppler rows within ±1,500 Hz: 2,048 × 277 = 567,296
trials at 2.2 GHz, and 2,048 × 273 = 559,104 at 2.8 GHz. The rows outside
±1,500 Hz, out of 2**D**, are not tested and not counted. Each trial gets
1 − (1 − *Pfa*)^(1/trials), Šidák's rule ([`det_pfa_cell()`][detpfa]).

Neighboring trials are correlated: the padding makes rows between the
independent ones, and there are two delays a chip. The rule counts every
trial as if it were independent, which for Gaussian noise can only make the
true rate lower than *Pfa*, never higher. The measured rate is 1.02 × 10⁻³ a
test (0.90 to 1.16, 95%), so the correlation costs too little to see here.

**The block is as long as the code-only gap can guarantee.** Data edges
break a coherent sum, so the block is sized to fall wholly inside the gap
wherever the gap starts. A gap that always holds **G** whole periods fits a
block of **D** wherever it starts if 2**D** − 1 ≤ **G**. **D** is the largest such number
with a fast transform. Blocks do not overlap. The longest frame period is
2.87 s, so 20 s holds at least six whole gaps, and each is a chance to
acquire (derived).

**The band edge is the hard case.** One pass over ±1,500 Hz loses
sensitivity away from zero, because the signal turns within **T**, and **T** is
longest at the bottom of the band ([values](#3-the-sizes)). There the edge
is also only 71 Hz from where frequencies fold onto each other, so
a signal there can be reported one code rate, 3,142 Hz, away. The search's
own predicted detection probability averages over the band and does not show
either effect, so [M1](#4-the-measurement-plan) measures the edge by itself.

### 2.2 Refine

A search hit places the frequency within about 11 Hz, half a search bin,
unless it folded at the band edge ([above](#21-search)). The
carrier loop can take only [about as much](#3-the-sizes) without
slipping, which leaves no margin. So the receiver measures again before it
tracks.

It removes the carrier at the search's frequency, keeps the code aligned
with a loop of its own, and makes one estimate over **R** blocks of *B* / *V*
symbols: short sums, **K** to a code period, squared so that the data drops
out, then one transform. Its length, **R**, is derived so that the hand-over
lands inside the carrier loop's reach with probability 0.99 at the floor.

The receiver's other estimator, [`CarrierAcquisition`][ca], is for signals
this one cannot serve, such as QPSK. It is not built here: at the
floor, over the errors the search produces, this one never needed it in
8,000 hits ([M13](#4-the-measurement-plan)).

**If the estimate does not pass its own noise test, the hit is refused**, counted, and the search
restarts where tracking would have begun, at the next block boundary. The
signal the refine used is not searched again ([#3791][i3791]). Tracked on
the search's frequency alone, such a hit could leave a receiver sitting on
noise. That noise test is what
[M2](#4-the-measurement-plan) and [M3](#4-the-measurement-plan) measure.

### 2.3 Track

In the order a sample meets them:

1. **Remove the carrier**, sample by sample. The carrier loop updates once a
    code period, on the strongest one-period stretch of that period, which
    is one with no data edge in it. Squaring makes it blind
    to the data. Its bandwidth is derived to hold a loop SNR of 20 dB at the
    floor, squaring loss included.
1. **Remove the code.** The code loop ([`Dll`][dll]) correlates in *S*
    parts a code period, and takes its rate from the carrier.
1. **Find the stretch without an edge.** ⌈**P**⌉ timing guesses, one
    for each place the symbol edge can fall among the parts, each add
    up ⌊**P**⌋ − 1 parts, and are averaged over `A` symbols. The strongest steers the code loop and feeds the code
    lock.
1. **Feed-forward AGC, then resample.** Each part is divided by the mean
    magnitude of the one-period prompt windows over about `E` periods, then
    resampled to *U*·*Rs*. It measures its own input, so there is no loop to
    settle, and it sets the amplitude the demodulator expects at any input
    gain. The noise tap is not used here, only by the code lock.
1. **Demodulate** with [`MpskReceiver`][mpsk], the library's own, at *U*
    samples a symbol. Its [design page](mpsk.md) says how it works. What this signal needs of
    it is a timing detector that gives zero when two symbols are equal, so
    that it coasts through the code-only gap without drifting on noise.

**The replica costs 0.39 dB**, because the samples land everywhere on its
sloped chip edges (derived, for this code and square chips, at any
*Fs* whose samples cover the chip evenly within one sum). It is inside
R6's 1 dB.

**The sign.** BPSK leaves the sign unknown by half a turn. The gap is all
zeros, so the receiver reads the sign there: over the last `W` decisions,
fewer than 17 changes and a clear majority mean the gap. It corrects the sign
from that symbol on, and checks again at every gap.

**Its threshold is sized for less loss than R6 allows.** The count of 17 is
derived for a symbol error rate of 1.9%, and holds the chance of missing one
all-gap window under 5 × 10⁻⁴. At the floor, a receiver that loses the full
1 dB makes 2.3% (derived), and one window is then missed more often than
that ([#3996][iref]). A gap offers 150 windows, one a symbol, so the
sign is found later rather than not at all.
[M8](#4-the-measurement-plan) measures the delay and the wrong signs.

### 2.4 Lock, hold and release

Five flags say what is locked: code, carrier, symbols, and the demodulator's
carrier and timing. The code flag and the symbol flag decide everything
below; the other three are only reported. The code and carrier flags are derived for this point
from a stated false-alarm and detection probability. **The symbol flag and
the demodulator's carrier flag are constants with no stated rates, and its
timing flag is derived for 10 dB and another pulse**
([#3143][i3143]), so R4 has no derived limit yet.

The code flag compares the winning timing guess with a **noise tap**, the
same signal correlated at a code phase where the code is not. The phase is
drawn at random every code period, in whole chips, and never within the
early-late spacing plus 2 chips of the peak. So the average is over the
whole off-peak code, and no one sidelobe or interferer can sit in it. The
draw is from a fixed seed: the same samples give the same lock.

**One flag down, the loops run.** That is a weak or disturbed signal, and the
loops have to follow it.

**Both down, the loops coast.** The carrier loop and the code loop stop
updating, and run on at the frequency, phase rate and code rate they had when
both flags were last up. Nothing measured since then steers them, so they do
not wander off on noise. The flags keep looking, and when either comes back
up both loops run again. Before the first lock nothing coasts: the loops are
still pulling in. The demodulator's own loops are not held.

**Down for longer than `lost_confirm_s`, the signal is let go.** What follows
depends on `reacquire`:

| `reacquire`      | what is timed                                     | what happens                                                                              |
| ---------------- | ------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| off, the default | both flags down                                   | the receiver reports the signal lost, and waits; the caller's `reset()` starts the search |
| on               | the symbol flag down, even if the code flag is up | the receiver starts the search itself                                                     |

The time counts from the hand-over too, so a signal that never locks is also
let go. `lost_confirm_s` is the caller's number, and 0 turns this off. While
`reacquire` is off, a lock on the wrong frequency is never left
([#3092][i3092]).

## 3. The sizes

The symbols' formats are [section 2](#2-how-it-does-it)'s. A row with no
symbol is a value the text or the plan quotes. The search depth, the
carrier lock's count and the reference window were read back from a receiver
built at each carrier.

| size                                               | 2.2 GHz     | 2.8 GHz     | rule                                                                                                                                                                                                               | computed by                                            |
| -------------------------------------------------- | ----------- | ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------ |
| *Fs*, capture rate, MSa/s                          | 11          | 11          | the capture's; 10 and 12 are [to be certified](#4-the-measurement-plan) too                                                                                                                                        | [`ccsds_415.c`][pointc]                                |
| *Rs*, symbol rate, a second                        | 3,000       | 3,000       | the signal's                                                                                                                                                                                                       | [`ccsds_415.c`][pointc]                                |
| chip rate, Mcps                                    | 3.2146      | 4.0913      | carrier × 31 / 21,216                                                                                                                                                                                              | [`dp_ccsds_415_chip_rate()`][point]                    |
| **T**, code period or epoch, µs                    | 318.24      | 250.05      | 1,023 / chip rate                                                                                                                                                                                                  | -                                                      |
| *S*, tracking correlator, sums a code period       | 4           | 4           | an argument, set by the point; not derived ([#4011][i4011])                                                                                                                                                        | [`ccsds_415.c`][pointc]                                |
| **P**, tracking correlator, sums a symbol          | 4.19        | 5.33        | *S* / (*Rs* × **T**): ⌈**P**⌉ = 5 and 6 guesses of ⌊**P**⌋ − 1 = 3 and 4 sums                                                                                                                                      | [`Dll`][dll]                                           |
| **N**, search, samples an epoch                    | 2,048       | 2,048       | the capture's own period length if it is a whole number, else a power of two                                                                                                                                       | `dp_correlator_search_period()`, [the engine][corr]    |
| **G**, whole periods always in the gap             | 287         | 365         | ⌊gap / T⌋ − 1                                                                                                                                                                                                      | [`create()`][rx]                                       |
| **D**, search block, epochs                        | 144         | 180         | the largest with 2**D** − 1 ≤ **G**, then the next length down with a fast transform (183 becomes 180). The frequency rate sets a second bound, 1 / (**T**√(2 × rate)): 670 and 853 at 11 Hz/s, so it does not act | [`create()`][rx], [the engine][corr]                   |
| search block, ms                                   | 45.8        | 45.0        | D × T                                                                                                                                                                                                              | the same                                               |
| search bin, Hz                                     | 21.8        | 22.2        | 1 / (D × T)                                                                                                                                                                                                        | the same                                               |
| search loss at ±1,500 Hz, dB                       | 3.5         | 2.1         | the signal's turn within T                                                                                                                                                                                         | derived                                                |
| from ±1,500 Hz to the fold, Hz                     | 71          | 500         | 1 / (2T) − 1,500                                                                                                                                                                                                   | derived                                                |
| *Pfa*, search, chance a test on noise declares     | 10⁻³        | 10⁻³        | one test every **D** epochs, over [all its trials](#false-detections)                                                                                                                                              | [`create()`][rx], [the engine][corr]                   |
| **Q**, refine correlator, sums a code period       | 10          | 10          | the fewest that keep the loss to a data edge within 0.5 dB: ⌈1 / (1 − 10^(−0.05))⌉                                                                                                                                 | [`dp_dll_lookback_segments()`][dll]                    |
| **K**, fine estimate, sums a code period           | 5           | 5           | the least divisor of **Q** with **K** / (4**T**) above the largest error a hit can have, 3,000 Hz                                                                                                                  | [`dp_async_dsss_receiver_fine_design()`][rx]           |
| *B* and *V*, refine block and its samples a symbol | 64, 4       | 64, 4       | 16 symbols; both are arguments, set by the point and not derived ([#4011][i4011])                                                                                                                                  | [`ccsds_415.c`][pointc]                                |
| **R**, refine, blocks                              | 40          | 44          | the fewest that put the hand-over in reach with probability 0.99, at 11 Hz/s                                                                                                                                       | [`dp_async_dsss_receiver_fine_design()`][rx]           |
| refine, ms                                         | 213         | 235         | **R** × *B* / (*V* × *Rs*)                                                                                                                                                                                         | the same                                               |
| carrier loop bandwidth, an update                  | 0.00993     | 0.00744     | loop SNR 20 dB at the floor                                                                                                                                                                                        | [`dp_async_dsss_receiver_carrier_bn()`][rx]            |
| carrier loop's reach without a slip, Hz            | 11.9        | 11.4        | the loop's mean response, [worst start](async-dsss-receiver.md#410-the-tracking-stage)                                                                                                                             | [pull-in `--design`][pullin]                           |
| **L**, carrier lock, code periods                  | 34          | 43          | 10⁻³ false, 0.99 detected                                                                                                                                                                                          | [`dp_async_dsss_receiver_carrier_lock_n_noncoh()`][rx] |
| code lock, symbols                                 | 22          | 20          | 10⁻³ false, 0.99 detected; on noise it [measures](async-dsss-receiver.md#410-the-tracking-stage) 1.7 to 2.2 × 10⁻³                                                                                                 | [`create()`][rx]                                       |
| code loop bandwidth, an update                     | 0.002       | 0.002       | constant, inside the 20 dB rule                                                                                                                                                                                    | [`ASYNC_DSSS_RX_DLL_BN`][rx]                           |
| demodulator carrier, timing bandwidth              | 0.01, 0.005 | 0.01, 0.005 | constants; the timing one is not derived for its detector                                                                                                                                                          | [`ASYNC_DSSS_RX_DEMOD_BN_*`][rx]                       |
| `W`, decisions read for the sign                   | 126 of 275  | 126 of 275  | constant, shorter than the gap                                                                                                                                                                                     | [`ASYNC_DSSS_RX_REF_SPAN`][rx]                         |
| *U*, demodulator, samples a symbol                 | 8           | 8           | an argument, set by the point; not derived ([#4011][i4011])                                                                                                                                                        | [`ccsds_415.c`][pointc]                                |
| `E`, periods averaged for the AGC                  | 32          | 32          | constant, inside a derived band of 16 to 40                                                                                                                                                                        | `DLL_OUT_LEVEL_PERIODS`, [`Dll`][dll]                  |
| `A`, symbols averaged for a timing guess           | 32          | 32          | constant, no stated reason ([#4011][i4011])                                                                                                                                                                        | `DLL_AID_EMA_SYMBOLS`, [`Dll`][dll]                    |
| `Y`, symbols averaged for the symbol flag          | 30          | 30          | constant, no stated rates ([#3143][i3143])                                                                                                                                                                         | [`ASYNC_DSSS_RX_LOCK_DWELL`][rx]                       |

## 4. The measurement plan

Rules for every row:

- **One question, its own trials.** Acquiring, finding frames and decoding
    are never mixed in one number.

- **Nothing is guessed.** Alignment is detected or refused through
    [`dp_ber_test.h`][ber]. No tool takes the best of a limited search.

- **Every limit has a failing case**, a run that must break it.

- **Both carriers, and the 4 dB floor**, in every row unless it says why
    not. Moving cells run at 11 Hz/s.

- **The result goes in the [certified report][report]**, with the command,
    the commit and the seeds.

- **One interval.** A rate is judged by the two-sided 95% Wilson interval
    the tools share ([`dp_wilson()`][stats]), and a limit is **shown** when
    the whole interval is inside it. R6 is judged at 99%, as required. No
    failures in 381 trials shows a rate under 1%, in 3,838 under 0.1%.
    "Not shown to be broken" is a regression check for CI and is never
    reported as the limit being met.

| #   | measures                                                                          | over                                                                                                                                                                                                    | tool                                  | limit                                                              | today                                                                                                                                                                                        |
| --- | --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- | ------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| M1  | time to code lock, and the frequency error at lock (R1)                           | 60 arrivals a cell, uniform in ±1,500 Hz; and 60 at the band edge alone                                                                                                                                 | [pull-in][pullin]                     | 0.9 in 20 s: 59 of 60 shows it at 95%                              | time asserted by the full sweep. Not the edge cell, nor the frequency: a hit folded by 3,142 Hz would go unseen. Moving cells default to ±400 Hz/s and need `--dynamics pass`                |
| M2  | hand-over error, and real signals refused (R3)                                    | 2,000 hits a cell at 4 dB, static and 11 Hz/s                                                                                                                                                           | [refine]                              | refused at most 1%; error inside the loop's reach at 0.99          | error printed, not asserted. Refusals are asserted as not shown over 1%, a regression check; the plan is to show it                                                                          |
| M3  | noise reported as a signal (R2): hits, hand-overs, locks, and how long each lasts | noise alone, the receiver's own search                                                                                                                                                                  | [refine], [pull-in][pullin]           | TBD                                                                | hits: 242 in 10,800 s over both carriers, 1.02 × 10⁻³ a test (0.90 to 1.16, 95%) against *Pfa* = 10⁻³, not asserted yet ([#4042][i4042]); none reached tracking. Locks printed, not asserted |
| M4  | slips and false drops after lock (R4)                                             | locked signals, for a pass's length                                                                                                                                                                     | [pull-in][pullin]                     | none seen; the rate TBD                                            | slips asserted over 60 s draws; false drops not                                                                                                                                              |
| M5  | frames missed, and found where there is none (R5)                                 | locked signals; the 144 known symbols are the marker                                                                                                                                                    | none yet, [#3978][i3978]              | TBD                                                                | nothing                                                                                                                                                                                      |
| M6  | loss against the BPSK bound (R6)                                                  | acquired and aligned symbols; 4 to 7 dB at 4,000 errors a point, 4 dB at 1,000 in CI                                                                                                                    | [error rate][berv]                    | 1 dB at 99%                                                        | holds at all eight points: 0.69 to 0.78 dB, 0.85 dB at most ([#3157][i3157]); 501 of 501 bursts locked, none slipped                                                                         |
| M7  | where the loss comes from, stage by stage                                         | as M6, with each stage at truth in turn                                                                                                                                                                 | [loss], [#3156][i3156]                | none: it explains M6                                               | the tool runs at a retired point                                                                                                                                                             |
| M8  | wrong signs; the time from lock to the sign being known (R7)                      | locked signals, every gap; the two counted apart                                                                                                                                                        | [error rate][berv], [payload]         | TBD                                                                | right on the draws run; no rate                                                                                                                                                              |
| M9  | time to report a signal gone, and to lock after a dropout (R8)                    | settled signals, cut mid-frame                                                                                                                                                                          | [lock]                                | TBD                                                                | printed, no limit; the release tool runs at another point                                                                                                                                    |
| M10 | a data clock 1 ppm off                                                            | as M6, at ±1 ppm                                                                                                                                                                                        | none yet                              | R6's                                                               | nothing                                                                                                                                                                                      |
| M11 | time from arrival to correct symbols (R9)                                         | the signals of M1, each decoded, aligned as in M6                                                                                                                                                       | [pull-in][pullin]                     | TBD                                                                | lock times printed; correct symbols not                                                                                                                                                      |
| M12 | that the capture rate is free                                                     | M1 and M6 at 4 dB, at Fs of 10 and 12 MSa/s beside the 11 of every other row, at both carriers: 2.44 to 3.73 samples a chip. M6 prints the capture's own loss beside the receiver's                     | [pull-in][pullin], [error rate][berv] | R1's and R6's, at each rate                                        | cannot run: the receiver's class, the test signal and both tools are fixed at 11 MSa/s ([#3999][ifs])                                                                                        |
| M13 | that the refine's one estimate is enough                                          | both of the receiver's estimators on the same hits, errors from the search's own hits, 4 and 3 dB, both carriers, static and 11 Hz/s, 2,000 a cell; weaker signals and wider errors as characterization | [refine], [#4006][i4006]              | none right by the other estimator alone at 4 dB, with its interval | 8,000 of 8,000 right at 4 dB, the other never needed: at most 0.05%, 95%, and 7,999 of 8,000 at 3 dB. The search's worst error was 1,495 Hz. To be in the report with its command            |

**Speed** is a benchmark, not a limit: the receiver's rows in the
[published benchmarks](../benchmarks.md), in input samples a second.

## 5. What is not decided

The owner's. Each is a TBD above or changes a row:

1. **R2**: how often may noise be reported as a signal?
1. **R4**: what chance of a slip or a false drop, over a pass? The
    [proposal][i3143] is 10⁻³ over 600 s, for all flags together.
1. **R5, R7**: the miss and false rates for frames; how often the sign may be
    wrong, and how soon it must be known.
1. **R9**: how soon after arrival must it be decoding?
1. **R8**: how soon must a lost signal be reported?
1. **R6 above 7 dB**: does 1 dB hold at 10 dB too? It is measured first.
1. **The gap's length.** 275 symbols is twice what the search's model needs.
    At 2.2 GHz it holds exactly the periods the block needs and no more.
1. **`reacquire` by default.**
1. **Other signals on the same code**: is one receiver certified alone, or
    with others present?

[ber]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/tests/dp_ber_test.h
[berv]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/async_dsss_receiver_ber.c
[ca]: https://github.com/doppler-dsp/doppler/tree/v0.92.0/native/inc/doppler/carrier_acq
[corr]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/src/correlator/correlator_core.c
[detpfa]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/inc/doppler/detection/detection_core.h
[dll]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/inc/doppler/dll/dll_core.h
[i3092]: https://github.com/doppler-dsp/doppler/issues/3092
[i3143]: https://github.com/doppler-dsp/doppler/issues/3143
[i3156]: https://github.com/doppler-dsp/doppler/issues/3156
[i3157]: https://github.com/doppler-dsp/doppler/issues/3157
[i3791]: https://github.com/doppler-dsp/doppler/issues/3791
[i3972]: https://github.com/doppler-dsp/doppler/issues/3972
[i3978]: https://github.com/doppler-dsp/doppler/issues/3978
[i4006]: https://github.com/doppler-dsp/doppler/issues/4006
[i4011]: https://github.com/doppler-dsp/doppler/issues/4011
[i4042]: https://github.com/doppler-dsp/doppler/issues/4042
[ifs]: https://github.com/doppler-dsp/doppler/issues/3999
[iref]: https://github.com/doppler-dsp/doppler/issues/3996
[lock]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/async_dsss_receiver_lock.c
[loss]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/async_dsss_receiver_loss.c
[mpsk]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/inc/doppler/mpsk_receiver/mpsk_receiver_core.h
[payload]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/payload_ber_trial.c
[point]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/inc/doppler/ccsds/ccsds_415.h
[pointc]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/src/ccsds_415/ccsds_415.c
[pullin]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/async_dsss_receiver_pullin.c
[refine]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/validation/async_dsss_receiver_refine.c
[report]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md
[rx]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h
[stats]: https://github.com/doppler-dsp/doppler/blob/v0.92.0/native/tests/dp_stats_test.h
