---
description: "the Viterbi, the node sync it needs first, and the lock detector's two error probabilities: why the code's transparency means polarity cannot be resolved by the decoder"
---

# The FEC Receive Half

The decoder, the synchronization it needs first, and the lock it owes its
caller.

When this page was written `ccsds_tm/` encoded and decoded nothing, so nothing
could measure a coded link and coding gain was unquotable. It is phase 1 of
[Adding an Algorithm](../dev/contributing/adding-algorithms.md) for the other half; §7 is
the sequence and **every step of it is now built**, with §8 holding what the
last one measured.

It exists because the receive chain is **not the encoder run backwards**. Two
things about it were guessed wrong in a first sketch and corrected by
measurement before any C was written; §4 is both.

______________________________________________________________________

## 1. The use case

A CADU arrives as channel symbols and a caller wants frames. Between those two
points sit four stages, and only one of them is arithmetic anybody argues
about:

| stage          | what it needs                                          | exists?                                |
| -------------- | ------------------------------------------------------ | -------------------------------------- |
| soft demapping | per-bit LLRs from the constellation                    | `mpsk_soft_demap`                      |
| node sync      | which symbol starts a `(C1, C2)` pair                  | `dp_node_sync_scan` (§9 of viterbi.md) |
| inner decode   | soft-decision Viterbi, K = 7, r = 1/2                  | `dp_viterbi_decode`                    |
| ASM search     | the marker in the **decoded** bits, and its complement | `dp_syncword_search`                   |
| derandomise    | XOR the sequence the link chose (10.4.1 or 10.4.2)     | involutive — the same call             |
| outer decode   | R-S (255,223) E = 16, de-interleaved                   | `dp_ccsds_tm_rs_decode_block`          |

Every row was a "no" when this table was written. They landed bottom-up in the
order §7 gives, and the chain behind the Viterbi is `dp_wfm_frame_check()` over
`dp_ccsds_tm_frame_describe()`; `dp_frame_reader_push()` adds the marker search.

The order is not the encoder's reversed, and the reason is the ASM: it is
inserted *third* on transmit and covered by the inner code, so a receiver must
**Viterbi-decode first and look for the marker in the decoded bits.** That one
fact is what `dp_ccsds_tm_frame_layout_t`'s span-per-stage was built to express, read
right to left.

______________________________________________________________________

## 2. Why soft, and why it came first

A hard-decision Viterbi throws away most of the gain the code exists to
deliver — at 3 dB Eb/N0, two orders of magnitude, and below about 3 dB it is
worse than no coding at all. The measurements are in
[The Viterbi Decoder](viterbi.md) §5, which owns them; they are the reason
[Soft Decisions for M-PSK](mpsk.md#97-soft-decisions) landed before this page rather than
after it.

______________________________________________________________________

## 3. The shape

```text
symbols --> [node sync] --> [Viterbi K=7 r=1/2] --> bits --> [ASM search]
                 ^                   |                            |
                 |                   v                            v
            re-encode  <------  decisions                    polarity
            disagreement                                     resolved
                 |
                 v
             [lockdet]  --> locked / not
```

**Node sync, the re-encode metric, and lock detection are one mechanism**, not
three. Decode, re-encode the decisions, and compare against what arrived. That
comparison needs no truth — it scores the decoder's own output against its own
input, so it works on a real capture — and it answers all three questions at
once: which grouping is right, whether the decoder is locked, and what the
channel symbol error rate is.

This is the **re-encoding method**, and it has a literature: Mengali,
Pellizzoni and Spalvieri,
*[Soft-Decision-Based Node Synchronization for Viterbi Decoders](https://ieeexplore.ieee.org/document/412728/)*,
IEEE Trans. Commun. **43**(9), pp. 2532–2539, September 1995. They derive the
optimum in-sync/out-of-sync discriminator for a soft received sequence, find
it too complex for practice, and give a suboptimum algorithm that is a
modified re-encoding method implementable outside the decoder. **§6 unknown 1
is that this design does not implement their statistic and has not evaluated
it** — the hard count is chosen for being the cheapest form that measured no
worse, not for being better.

`lockdet` is the library's shipped hysteretic detector and this feeds it
rather than growing a private one, for the reason
[the campaign records](lock-detect.md): a second lock rule is a second thing
to size, calibrate and get wrong.

______________________________________________________________________

## 4. What the prototype settled about the CHAIN

Throwaway, in scratch, **not committed**. It decoded symbols dumped from the
**shipped** `dp_conv_encode` rather than from a re-derivation of it, so every
number below is measured against the encoder that will be on the other end.

The decoder's own results — that the trellis reproduces the shipped encoder,
the traceback depth, the coding gain — belong to
[The Viterbi Decoder](viterbi.md) and are not repeated here. What follows is
what the prototype said about the chain, and both of them **refuted** a first
sketch.

### The two things it refuted

**Polarity cannot be resolved by the decoder, so node sync must not try.**
The first sketch had node sync searching four hypotheses — symbol phase ×
polarity — and picking the best. It cannot work, because
[the code is transparent](viterbi.md): an inverted symbol stream is an exact
codeword of the inverted bit stream, so both polarity hypotheses score
identically by construction.

So the re-encode metric reads the *same* under both polarities, and the
prototype shows it doing exactly that:

| hypothesis          | 2 dB       | 5 dB       |
| ------------------- | ---------- | ---------- |
| phase 0, polarity + | **0.1193** | **0.0548** |
| phase 0, polarity − | 0.1197     | 0.0532     |
| phase 1, polarity + | 0.2112     | 0.1991     |
| phase 1, polarity − | 0.2142     | 0.2051     |

**Phase separates by roughly 2× and 4×; polarity does not separate at all.**
A four-way search would have been choosing polarity from a 0.0004 difference,
i.e. from noise, and would have looked like it worked about half the time.

**Therefore: node sync resolves PHASE only (two hypotheses), and polarity is
resolved downstream by the ASM correlation, which must test the marker AND its
complement.** That is why real CCSDS receivers correlate for both, and it is
another consequence of the ASM sitting inside the inner code rather than in
front of it.

______________________________________________________________________

## 5. Sizing the detector — and BOTH ways it can be wrong

A hysteretic detector has two error probabilities and they cost different
things:

|                    | what it is                        | what it costs                                                      |
| ------------------ | --------------------------------- | ------------------------------------------------------------------ |
| **P_false_lock**   | declare in-sync while out of sync | frames never arrive; the receiver looks alive and produces nothing |
| **P_false_unlock** | drop sync while genuinely in sync | a re-acquisition and a frame outage, **for no reason**             |

The second is the one a working link actually suffers and the one nobody
sizes. Both are computable once the statistic's distribution over a decision
window is measured, so it is measured.

**The statistic over a window, at 2 dB Eb/N0, 400 trials:**

| window   | in-sync         | out-of-sync     | gap / σ |
| -------- | --------------- | --------------- | ------- |
| 64 bits  | 0.2766 ± 0.0228 | 0.3608 ± 0.0486 | 3.70    |
| 128 bits | 0.2206 ± 0.0205 | 0.3271 ± 0.0451 | 5.20    |
| 256 bits | 0.1750 ± 0.0132 | 0.2959 ± 0.0369 | 9.13    |

The in-sync mean falls with the window because a traceback of 60 leaves most
decisions inside the edge transient at 64 bits — the statistic is measuring
the harness there, not the link. **256 bits is where the separation stops
being marginal.**

### The operating point

**Window = 500 channel symbols, threshold = 100 disagreements (20 %).** Given
from operational experience rather than derived here — so what it buys is
measured, which is what turns a working number into a recorded one. 1000
trials per cell:

| Eb/N0 | theory `p_s`·500 | in-sync count | out-of-sync count | P_false_unlock | P_false_lock |
| ----- | ---------------- | ------------- | ----------------- | -------------- | ------------ |
| 1 dB  | 65.5             | 66.6 ± 10.6   | 125.5 ± 22.8      | 0.015          | 0.127        |
| 2 dB  | 52.0             | 52.5 ± 7.1    | 126.3 ± 24.2      | < 1e-3         | 0.133        |
| 3 dB  | 39.4             | 39.7 ± 6.0    | 126.8 ± 24.4      | < 1e-3         | 0.155        |
| 4 dB  | 28.2             | 28.4 ± 5.2    | 125.6 ± 25.1      | < 1e-3         | 0.166        |
| 5 dB  | 18.8             | 18.8 ± 4.4    | 124.5 ± 26.2      | < 1e-3         | 0.188        |

Three things this says, and only one of them was expected:

1. **The in-sync statistic IS the channel symbol error rate**, to within a
    count: 66.6 against 65.5 predicted, 18.8 against 18.8. §3's claim that the
    same number serves as sync metric, lock statistic and channel quality is
    not a convenience — it is the same quantity three times.
1. **Against false UNLOCK the threshold is excellent**: 1.5 % at 1 dB and
    below the 1e-3 resolution from 2 dB up. It sits ~7σ above the in-sync mean
    at 2 dB, which is why.
1. **Against false LOCK a single window is marginal** — 12.7 % to 18.8 %,
    because the out-of-sync distribution is ~125 ± 25 and the threshold is
    about **1σ below its mean**. Note it barely moves with Es/N0: an
    out-of-sync decoder is finding a path through what is effectively noise,
    so its disagreement rate is a property of the code and not of the channel.

**That asymmetry is the argument for hysteresis, not against the threshold.**
`lockdet` requires a run of consistent looks before it moves, and k
consecutive windows drive a 15 % per-window false lock to 15 %^k — 0.3 % at
k = 3. Holding lock and acquiring it are different jobs with different error
budgets, and this operating point is sized for the first; the second is what
the up-counter is for.

### 5.1 The statistic is the plain COUNT, and that is settled

Acquisition is a comparator — decode under both phase hypotheses and take the
lower count — and it is reliable well before the operating window. Wrong phase
chosen, 1000 trials, single shot with no hysteresis:

| window          |             | 1 dB   | 2 dB       | 3 dB   |
| --------------- | ----------- | ------ | ---------- | ------ |
| 64 symbols      | 32 bits     | 0.1530 | 0.0740     | 0.0310 |
| 128 symbols     | **64 bits** | 0.0820 | **0.0090** | 0.0010 |
| 256 symbols     | 128 bits    | 0.0290 | 0.0020     | 0.0000 |
| **500 symbols** | 250 bits    | 0.0080 | **0.0000** | 0.0000 |

**At the 500-symbol operating point the count picks the right phase in 1000 of
1000 trials from 2 dB up**, and at 64 bits it is already at 0.9 % single-shot.
So the soft-decision statistic is **not needed here**: Mengali et al. matter
where a synchronizer must declare on far less data than this one has, and this
one has 500 symbols. Three ad-hoc comparators measured within noise of each
other (§6), and the count is the cheapest — no multiplies, and the same number
already serves as the lock statistic and the channel quality readout.

Note the units, because they decide the answer: **64 channel symbols is not
enough** (7.4 % at 2 dB) while **64 decoded bits** — twice the symbols — is.

### A harness artifact that looked like a result

The first run of this table put the in-sync count **45 % above** the
theoretical symbol error rate (95 against 65.5 at 1 dB, 55 against 18.8 at
5 dB) and every number was internally consistent. The cause was the
measurement window overlapping the streaming decoder's **undecided tail** — a
traceback of 60 leaves the last 60 bits undecided, and they were inside the
window. It was measuring the harness, not the link, and it would have been
recorded as "the statistic runs above `p_s`, and the gap widens with SNR",
which is a plausible-sounding finding about nothing. The assertion that the
window lies inside the decided region is now part of the measurement.

______________________________________________________________________

## 6. The unknowns — named now, measured in phase 7

1. ~~**The discriminator's form.**~~ **SETTLED: the plain disagreement
    count.** §5.1 is the evidence.

1. **P_false_lock under hysteresis.** §5 measures a single window; what a
    caller acquires with is `lockdet`'s run-length, and the geometric estimate
    (15 %^k) assumes independent windows, which consecutive windows of a
    streaming decoder are not. Measure it rather than multiply it.

1. **How long node sync takes to declare** — §5's windows say 256 bits
    separates cleanly; what a caller needs is the acquisition time including
    hysteresis.

1. **Whether the ASM search wants the soft symbols or the decoded bits.**
    Decoded bits are simpler and are what the layering implies. A soft
    correlation is stronger and would couple the search to the decoder's
    internals. Unmeasured, so undecided.

1. **The R-S decoder's failure behaviour beyond E = 16.** A (255,223) E = 16
    decoder can *miscorrect* rather than refuse. What it does at 17+ errors is
    a property a caller has to know, and it is measurable against the code
    itself rather than against an implementation.

______________________________________________________________________

## 7. Sequence

1. **The Viterbi**, with node sync over the two phase hypotheses and the
    re-encode metric. External truth is **not** a round trip — that is what
    this whole slice refuses — but `d_free = 10` and the BER curves
    **CCSDS 130.1-G prints**.

1. **R-S decode** — DONE, and it came out one layer lower than this line
    assumed: the algebra is a general Reed-Solomon kernel (`rs/rs_core.h`)
    and CCSDS is a *configuration* of it, the same split `conv` already has.
    Syndromes, Berlekamp-Massey, Chien and Forney, over whatever field, roots
    and stride the code names; `fec` keeps the dual basis and the interleaver,
    which are the standard's and not the code's. External truth is the code's
    own distance — corrects exactly `E`, never recovers the sent word at
    `E+1` — checked at three configurations. See
    [Reed-Solomon](reed-solomon.md).

1. **`dp_wfm_frame_check`** — the chain, over the spans of the description
    the frame was built from, with the marker search resolving polarity.

1. **Coding gain, through the harness that already exists — DONE**, and §8
    is what it found. Coded against uncoded, against 130.1-G. This is the
    measurement the whole slice is for
    and it is also `fec`'s certification evidence — and it is **not** a new
    sweep. [The Receiver Test Harness](rx-test.md) is the inventory of what a
    receiver measurement rests on, and the instrument built on it
    (`dp_rx_test.h`, `rx_battery.c`) already owns the stimulus
    (`wfm_synth` + `doppler_channel`), the statistics with their refusals and
    confidence intervals (`dp_ber_test.h`), and the frame outcomes
    (`frame_meter`). A coded link is a **new operating point and an adapter**,
    the same way a second receiver flavor is — not a second harness.

    rx-test.md §5.3 names the gap this closes from the other side: *"the
    framed generator and the frame-aware measurer have never met"*.
    `ccsds_tm` is the layer that makes the generator produce something the
    measurer was built to score.

    It came out as promised: `native/validation/rx_coding_gain.c` is an
    adapter (`dp_rx_mpsk.h`, shared with `rx_battery.c`) plus an operating
    point that is `DP_RX_ANCHOR` **with one field changed**, so a difference
    from the battery's numbers is the coding or the Es/N0 and cannot be the
    geometry.

______________________________________________________________________

## 8. What the coding gain measurement found

The sweep, at `I = 5` through `MpskReceiver`, 48 CADUs per point, under the
randomiser 131.0-B-6 makes the default (10.4.1, the 131071-bit sequence):

| Es/N0     | Eb/N0    | channel SER | post-Viterbi BER | frames byte-exact | payload                      |
| --------- | -------- | ----------- | ---------------- | ----------------- | ---------------------------- |
| −3 dB     | 0.59     | —           | —                | 0 / 47            | nothing synchronised         |
| −2 dB     | 1.59     | —           | —                | 0 / 46            | nothing synchronised         |
| −1 dB     | 2.59     | 12.6 %      | 3.2e-02          | 26 / 46           | 3951 errors                  |
| 0 dB      | 3.59     | 8.7 %       | 4.5e-03          | 40 / 46           | 465 errors                   |
| +1 dB     | 4.59     | 6.2 %       | 2.5e-03          | 44 / 46           | 435 errors                   |
| **+2 dB** | **5.59** | **4.0 %**   | **8.5e-06**      | **46 / 46**       | **0 errors in 410 320 bits** |

**The gain is quoted as a lower bound, and the bound is the run length rather
than the code.** Zero errors is not a rate, so the harness takes the exact
95 % upper limit on the BER from zero errors in 410 320 bits
(`dp_ber_confidence`), asks what Eb/N0 an uncoded link would have needed to reach
it (`ber_esn0_db_for_ser`, the library's own closed form inverted), and
subtracts the Eb/N0 this link actually ran at:

> **≥ 4.1 dB at Eb/N0 = 5.59 dB**, with the channel putting one symbol in 25
> wrong before decoding.

130.1-G quotes 7–8 dB at BER 1e-5 for an ideal demodulator; a one-sided bound
from a receiver-in-the-loop run sitting below that is the expected relation,
not a discrepancy. **The rate is part of the answer**: R = 1/2 × 223/255 =
0.4373, so the link is charged 3.59 dB for its redundancy before any gain is
claimed. A coding gain quoted without that term is 3.6 dB that does not exist.

### Why the reported bound moved, and why it is NOT a receiver defect

This section read **≥ 6.1 dB at Eb/N0 3.59 dB** until the randomiser moved.
131.0-B-6 makes 10.4.1's 131071-bit sequence the `shall` and keeps the 255-bit
one only for legacy systems; adopting it moved the cleanest point from 0 dB to
+2 dB and the reported bound with it.

**That is mostly the sweep's grid, not the receiver.** The mechanism was
measured directly ([#866](https://github.com/doppler-dsp/doppler/issues/866),
closed) and it is much smaller than the 2 dB step suggests:

| what                                   | legacy  | B-6         |
| -------------------------------------- | ------- | ----------- |
| transition density, full period        | 50.00 % | **50.00 %** |
| maximum run                            | 8       | 15–16       |
| runs longer than 8, per CADU           | 0       | 20          |
| implementation loss, uncoded isolation | 0.10 dB | 0.12 dB     |

The two sequences have the **same** transition density and the same
run-length distribution below 8 — legacy's is simply truncated there, because
a maximal-length sequence of degree `D` has a maximum run of exactly `D`. The
whole difference is ~20 events per CADU where the timing loop coasts 9–15
symbols instead of ≤ 8, which is **0.2 % of symbols**. Isolated at the anchor
geometry, that costs about **0.02 dB** of implementation loss — B-6 worse in
four of four measured pairs, so the effect is real and its sign is right, but
it is two orders of magnitude short of 2 dB.

What inflates it here is the operating point, and both halves are the
measurement's own shape rather than the receiver's:

- a **concatenated code on its cliff** turns the ~3 % relative change in
    channel SER into a large change in payload errors — the code behaving
    correctly;
- the sweep is sampled on a **1 dB grid**, so the reported clean point moves
    two whole steps. B-6 at +1 dB was already at 1.08e-3 payload BER, so the
    true threshold shift is well under 2 dB and this grid cannot say where.

So the ≥ 4.1 dB below is the receiver's real bound at this geometry, and the
right reading of the move is "a cliff measured coarsely", not "the timing loop
was drawing 2 dB from a randomiser". A finer sweep through the threshold is
what would pin the actual shift; nothing here waits on it.

### Three things only a receiver-in-the-loop run could say

**The uncoded lock detector is not a usable gate for a coded link.** The
binary `locked` flag is asserted 0 % of the time at −3 dB, 23 % at 0 dB, 68 %
at +1 dB and 96 % at +2 dB — while the lock STATISTIC is positive essentially
always and the frames decode byte-exact. The loops are tracking; the
detector's threshold was sized for an uncoded link, and a concatenated link
runs several dB below it by design
([#835](https://github.com/doppler-dsp/doppler/issues/835)).
So the measurement window is the settling budget and
the evidence of lock is that the marker appears and the frames decode — which
is what an attached sync marker is for. Both duty cycles are printed so this
stays a measurement rather than an assumption.

That the duty barely moved across the randomiser change — 24 % → 23 % at 0 dB,
68 % → 68 % at +1 dB — while the payload went from error-free to 465 errors
looks like the detector missing something, and #866 was opened on that
reading. It is not. The carrier lock statistic is `Re((z/|z|)^M)`, normalised
by its own amplitude law so the loop can run with no AGC in front of it, and
the **timing** loop has its own detector besides. Both are means, and the two
waveforms have identical means: measured on the timing loop's own telemetry,
`rx.sync.lock` moves 0.4–0.5 % between them while its *minimum* — a tail
statistic — moves up to 5.4 %, and the de-chattered `rx.sync.locked` stays at
100 % throughout.

So the duty is not failing to report a problem; there is no problem of that
size to report, and the one statistic that saw anything is the one nobody
summarises. A tail-sensitive timing indicator is a reasonable thing to want,
but it is a separate idea from this threshold.

**Slips are real at these Es/N0, and one of them flips the node phase.** Frame
sync loses the marker where it expected it 10 times at −1 dB, 4 at 0 dB and
once at +1 dB, falling to **zero** only at the clean point. A measured slip
moved the stream by an odd number of symbols, which flips the `(C1, C2)` parity and
turns every subsequent bit into noise until node sync is re-run. **A node-sync
object therefore cannot be a one-shot at start of stream** — a constraint §3's
sketch does not state, and the reason the harness decodes in segments.

**The outer code never miscorrected.** A CADU that decodes, reports every
codeword good, and matches no transmitted frame is a Reed-Solomon
miscorrection — the outcome `rs_core.h` warns is possible past `E` and that
no counter in the tree could previously see. Across the whole sweep,
including the two points where nothing synchronised at all: **zero**.

### Node synchronization moved into the library

It was the harness's job for exactly one measurement.
[#834](https://github.com/doppler-dsp/doppler/issues/834) is closed: `viterbi`
owns it now (`dp_node_sync_score` / `dp_node_sync_scan`,
[The Viterbi Decoder](viterbi.md) §9), it uses §3's re-encoding metric rather
than the marker correlation the harness had improvised, and it is scored over
a WINDOW because a slip ends an alignment's validity. Swapping the harness
onto it changed no measured number above — same frames, same bits, same bound
— which is the evidence that the general statistic is at least as good as the
special one.

______________________________________________________________________

## See also

- [Reed-Solomon](reed-solomon.md) — the outer code, step 2 of the sequence
- [Soft Decisions for M-PSK](mpsk.md#97-soft-decisions) — the LLRs this consumes
- [Lock Detection](lock-detect.md) — the detector this feeds
- [Adding an Algorithm](../dev/contributing/adding-algorithms.md) — the lifecycle
