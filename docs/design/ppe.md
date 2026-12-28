---
description: "the feedforward frequency/chirp-rate estimate a burst gets exactly one of: why the search is two-dimensional and coherent, why the transform is 4x its input, and why the caller strips the modulation"
---

# The Polynomial-Phase Estimator — the reasoning

**Scope:** why `PolynomialPhaseEstimator` (`ppe`) has the shape it does — a
coherent two-dimensional search rather than a loop, one knob spanning
near-static Doppler through severe LEO chirp, and a transform four times
larger than its input. Not how to use it: that is the
[API reference](../guide/dsss-receivers.md) and the object's own certification,
`src/doppler/estimation/tests/validation/ppe/results.md`, which is where every
number quoted below was measured.

______________________________________________________________________

## 1. The problem: one shot, no second chance

A tracking loop earns its estimate over time. It can start wrong, because the
error it makes on the first sample is fed back and walked out over the next
thousand. That trade — accept a transient, buy accuracy — is the whole reason
a loop exists, and it is unavailable to a burst receiver.

A burst is over before a loop has converged. `BurstDemod` gets **one**
frequency estimate per burst and there is no residual-walking stage behind it:
whatever the estimate is wrong by, the whole burst is demodulated wrong by. So
the estimator has to be right the first time, from the segment in hand, which
makes it feedforward and by-value — stateless, with `reset()` a documented
no-op, because an estimate depends only on the samples handed to that call.

That framing sets the bar. The question is not "does it converge" but "how
close is a single shot, and at what SNR does it stop being close".

______________________________________________________________________

## 2. Why two dimensions

A signal with a constant frequency offset has linear phase. A signal seen
across a satellite pass does not: the range rate itself changes, so the phase
is quadratic and the frequency **ramps**. Fitting a constant frequency to a
ramping one smears the energy across bins, and the smear is what destroys the
estimate — not noise.

So the model is polynomial phase to second order: a frequency `f`
(cycles/sample) and a chirp rate `r` (cycles/sample²). The estimator searches
both:

> For each chirp-rate hypothesis `r_i`, dechirp the segment by
> `exp(-j·π·r_i·m²)` and take its FFT. The true `(r, f)` is the peak of the
> resulting (chirp-rate × frequency) surface.

Dechirping by the *correct* rate makes the phase linear again, which is
exactly the condition under which an FFT concentrates the energy into one bin.
Every wrong rate leaves residual curvature and a lower, wider peak. The search
is therefore a **matched filter** over the two-parameter family, and it is
fully coherent — which is what makes it optimal in the estimator sense, and
what makes it hold at low SNR rather than falling off a cliff (§5).

**`max_rate = 0` is not a special case, it is the degenerate one.** The rate
axis collapses to a single hypothesis, the search becomes a single FFT, and
the returned rate is forced to *exactly* `0.0` — a caller may test it for
equality. One knob therefore spans the whole range from near-static Doppler to
a severe LEO chirp, with the cost paid only where the dynamics demand it: the
work is linear in the number of rate hypotheses.

**A long search is made in two passes.** The full row, a transform padded 4×
and the height of every peak in it, is what the estimate needs from the winning
rate. The others only have to be ruled out, and a transform of a little over
twice the segment does that: it samples the same spectrum at fewer points, so a
row's height is off only by what the parabola misses between them. Every rate is
screened that way. They then get their full rows from the highest screened down,
until one screened more than 0.25 dB under the best full row so far. The bar is a
full row, because the parabola can put a screened height some dB too high where a
null is beside the peak. The best of these is taken with
its two neighbours, whose full rows the interpolation needs anyway, and where a
neighbour is the higher the search moves to it. The estimate comes from full rows
alone. It differs from the whole surface's only where the best rate screened more
than 0.25 dB under its own full row, and no step of that climb reached it.

**The 0.25 dB is measured, because the bound would undo the search.** A spectrum of `n`
samples read at `M` points can peak over its highest sample by at most
`-20 log10 cos(π(n-1) / 2M)`, which is 3 dB at twice the length. In noise nearly
every rate is within 3 dB of every other, so that margin would compute nearly
every full row. `validate_ppe_screen` makes the estimate both ways and prints how
far under the best rate read, how often the answers differ, and how many full
rows each margin needs:

| margin             | most full rows of 1,085, noise alone | against every row in full |
| ------------------ | -----------------------------------: | ------------------------- |
| 3.01 dB, the bound |                                1,085 | always equal              |
| 0.25 dB            |                                   87 | equal as below            |

How often the answers differ, on noise with and without a tone over the whole
segment, and with a tone there for only a half to a twelfth of it, whose
peak is wider:

| sizes                              | noise, whole tones | tones partly there |
| ---------------------------------- | -----------------: | -----------------: |
| the two a 415.1 hand-over searches |         0 of 6,000 |         0 of 2,000 |
| at most, 95 %                      |            0.064 % |             0.19 % |
| 512 samples                        |     1 of 1,500,000 |       3 of 500,000 |
| at most, 95 %                      |           0.0004 % |           0.0018 % |

The first pair is `--draws 1000 --seed 77`, the second `--short --draws 25000 --seed 77`. The four that differ have a peak at most 0.1 dB lower, up to 32 rates
from the best one's.

A miss costs little by construction. The rate returned instead has a full row at
least as high as the bar, and the best one read more than 0.25 dB under it.
So its peak is lower than the best by less than what the best read low by, less
0.25 dB. The two were level, and the noise chose. `bench_ppe_core` has the times,
at the hand-over's sizes, for a clean tone, which needs the fewest full rows. The
harness times the draw that needed the most.

**What a search costs is the estimator's to say.** `dp_ppe_cost()` answers in
transform points, before anything is built: every rate at the first pass's
length and every rate again in full, or up to eight rates, in full only. No
input takes more, since a rate gets one full row at most. A tone or noise takes
far less, but a pulse takes it all: one strong sample has a flat spectrum at
every chirp rate, so none can be ruled out. `validate_ppe_screen` runs such a
pulse on the grids of two receivers and checks that it takes the points stated.
At 859 rates over 25,808 samples that is 1.57 × 10^8 points and 1.4 to 1.9 s on
one x86-64 core, and noise alone 0.23 s. The cost never falls as the segment or
the span grows, so a designer can bisect on it. `AsyncDsssReceiver` refuses a
hand-over by it.

______________________________________________________________________

## 3. The grid is coarse; the refinement is what makes it accurate

Both axes are searched on a grid and then refined sub-grid by parabolic
interpolation through the peak and its two neighbours. This is the decision
that makes the object affordable, and it is worth being explicit about why,
because the two axes get there differently.

**The rate axis** is genuinely coarse. At the certification's geometry, 53
hypotheses span ±5·10⁻⁵, a step of 1.92·10⁻⁶ — and the measured worst error
across five true rates is **0.000 of a step**. The refinement is doing the
work; the grid only has to be fine enough to put the true rate inside the
parabola's basin. The hypothesis count is forced **odd**, so a zero rate lands
on a node rather than straddling two.

**The frequency axis** is refined the same way, but it is also **zero-padded
4×** before the transform — `nfft = 4 · next_pow_two(max_len)`. Padding buys no
information, so the reason is not resolution but *conditioning*: parabolic
interpolation assumes the peak is locally parabolic, and it is a better
assumption on a finely sampled main lobe than on a coarse one. The inputs here
are short — preamble partials, symbol streams — which is precisely where a
next-pow2 transform samples the main lobe with too few points for the parabola
to be a good fit.

Measured against the segment's own FFT bin (`1/L` — what a caller gets with no
refinement at all), the error across a full bin is **0.00e+00 bins**,
noiseless, at every one of eight offsets.

> **The 4× is a memory decision too, and it was mis-documented.** `nfft` sizes
> three buffers, so the footprint is four times what "next pow2" suggests. The
> header said next-pow2 for as long as the object existed; a caller budgeting
> from it was out by 4×. Corrected during certification (finding `nfft_field_comment_wrong`) — and the
> reason it is called out here rather than quietly fixed is that the same 4× is
> what buys §3's accuracy. It is a trade, not an implementation detail.

______________________________________________________________________

## 4. The caller strips the modulation

The estimator searches for a *tone* under a chirp. A modulated stream has no
tone, so something must remove the modulation first — and that something is
the caller, deliberately, because only the caller knows which case it is in.

| case               | what the caller does                                   | cost                                              |
| ------------------ | ------------------------------------------------------ | ------------------------------------------------- |
| **data-aided**     | multiply by the conjugate of the known symbols         | none — full SNR retained                          |
| **non-data-aided** | raise an M-PSK stream to the M-th power (BPSK: square) | squaring loss, and the estimate comes back scaled |

The M-th-power trick is the one with a trap in it. Raising to the M-th power
multiplies the phase by M, which multiplies **both** `f` and `r` by M — so a
BPSK caller must halve both results. Putting that halving inside the estimator
would be wrong: the estimator cannot know whether it was handed a squared
stream or a clean tone, and a function that silently halves a correct answer is
worse than one that documents the convention.

______________________________________________________________________

## 5. The envelope

The header's claim was "matched-filter optimal, holds at low SNR". Nothing
measured it until certification, and the envelope is what a caller sizing a
burst preamble actually needs — how long a preamble must be for the estimate to
be good enough is a question about this table, not about the algorithm.

| input SNR (dB) | median error (bins) | worst of 8 (bins) |
| -------------- | ------------------- | ----------------- |
| +30            | 0.0005              | 0.0008            |
| +20            | 0.0004              | 0.0062            |
| +10            | 0.0041              | 0.0183            |
| 0              | 0.0192              | 0.0502            |
| −10            | 0.0486              | 0.1382            |

It **degrades rather than breaks**: at 0 dB input SNR the estimate is still
inside 0.05 of a bin over eight noise draws, and at −10 dB it is inside 0.14.
The estimate stays on the right peak and loses precision, which is the
signature of a coherent search — the failure mode of an *incoherent* one is to
pick a different peak entirely, and there is no graceful version of that.

**`snr_db` is post-integration, and that matters more than it looks.** The
field is a peak-to-mean taken *after* the coherent transform, so it carries the
processing gain: on identical input it grows with segment length (23.9 dB at
L=256, 29.9 dB at L=1024 — quadrupling adds 6.03 dB against the ideal 6.02).
A caller thresholding on it as though it were an input-referred SNR is
comparing an integrated number against an un-integrated one, and will read the
same signal as stronger simply for having handed over a longer segment. To ask
whether there was a signal at all, compare it with the value noise reaches at
that length ([§6](#6-what-noise-alone-reads)).

______________________________________________________________________

## 6. What noise alone reads

`snr_db` is a peak over a whole spectrum, and noise has a peak too. A caller
that wants to know whether there was a tone at all needs the value noise
passes with a chosen probability. `noise_threshold_db(n, pfa)` is that value
([#3293](https://github.com/doppler-dsp/doppler/issues/3293)).

**It is not one cell a sample.** The obvious count is `n` separate bins, each
exponential, so `t = ln(n / pfa)` bin means. The search looks at more than
that: the window makes neighbouring frequencies move together, and the zero
padding and the parabola read the maximum wherever it falls between bins. The
receiver's hand-over used the obvious count and passed noise 1.7 to 1.9 times
as often as designed.

**The count, derived.** Along frequency the windowed noise is a smooth random
process, and its maximum passes `t` about as often as the process crosses `t`
going up. Rice's formula gives that rate from the window alone, and the
chirp-rate axis adds the two-dimensional form of the same thing:

- cells: `2·√(π·t)·s + 4π·(2t − 1)·s·q·max_rate`
- the probability: `pfa = 1 − exp(−cells·e^(−t))`
- `s` and `q` are the standard deviations of the sample index and of half its
    square, weighted by the squared window. For this window `s` is `0.133·n`,
    which makes the count about `1.9·n` at a `pfa` of 10⁻³.
- `snr_db` is measured against the mean of the dB, which sits 2.51 dB
    (`10·γ/ln 10`) under the dB of the mean, so the threshold is
    `10·log10(t) + 2.51`.

`dp_ppe_noise_cells()` is the count, and `dp_ppe_noise_design()` the threshold
without an estimator to ask, for a designer weighing lengths. The async
receiver's hand-over uses both: the threshold for its check, and the count for
the chance that noise somewhere else outreads the signal.

**What it delivers** is measured in
[section 2.9 of the report](https://github.com/doppler-dsp/doppler/blob/v0.95.0/src/doppler/estimation/tests/validation/ppe/results.md),
by `native/validation/ppe_noise_threshold.c`, at a `pfa` of 10⁻³:

- Gaussian noise at 3,352 and 4,692 samples: within 10% of `pfa`.
- Squared Gaussian noise at the same lengths, what a BPSK caller's squaring
    leaves: under `pfa`.
- A short segment passes more often. `snr_db` is taken against the mean of
    the segment's own spectrum, and the fewer the samples the more that mean
    varies.
- With a chirp-rate search the count includes the rates, but how close it is
    is printed there and not certified.

______________________________________________________________________

## 7. What an estimate is worth, before it is made

A caller choosing a segment length asks two things: how often will the
estimate be right, and how close. `performance()` answers both from the
window and the search, so a receiver does not keep a model of its estimator
([#4098](https://github.com/doppler-dsp/doppler/issues/4098)). With `ρ` the
segment's SNR, its length times one sample's less the chirp loss, and `p` the
window's peak-bin share:

- **A wrong peak**, `p_wrong`: noise reads higher somewhere else. Half of
    `e^(−pρ/2)` times the noise cells of [§6](#6-what-noise-alone-reads), read
    at the peak's own level. It is a union bound: close where it is small,
    well above the real rate where it is large, and never above 1.
- **A missed peak**, `p_miss`: the right peak under the threshold,
    `1 − Q₁(√(2pρ), √(2t))`. `snr_db` is taken against the mean of the whole
    spectrum, so two things move that level. The tone's own lobe lifts it,
    which matters over few samples, and it scatters from segment to segment.
    Both are in the number.
- **The frequency error**, `freq_sd`: the bound for a rectangular window,
    raised by this window's variance ratio. It holds for a steady tone and no
    rate search, and is too small otherwise. `test_ppe_core.c` measures it at
    -11 dB a sample. A chirp nobody searches: 1.5 times under at 1 dB of
    chirp loss, 4.6 times at 3 dB. A rate search over 512 samples: 4.6 times,
    because `freq_norm` is the first sample's frequency and the rate's error
    is in it, and 1.3 times mid-segment.
- **The chirp loss**, `chirp_loss_db`: the window's coherent sum over the
    chirp, when no rate search takes it out.

`dp_ppe_performance_design()` is the same answer without an estimator, and
`dp_ppe_meets()` the yes or no a search over lengths needs. The latter reads a
4,096-point window in place of a longer one, 0.01 dB either way, and builds
the full one only when the two disagree. The async receiver's hand-over sizes
its dwell with both. They read the same `PPE_WINDOW_DB` the estimator applies.
One number does not follow it: `PPE_LEVEL_VAR`, the variance of the mean level,
is worked out for the 50 dB window.

What it delivers is measured in section 2.10 of the object's certification
report, `src/doppler/estimation/tests/validation/ppe/results.md`.

______________________________________________________________________

## 8. Where it sits

`ppe` is the **feedforward** branch of the burst chain. Its counterpart is
[`BurstDespreader`](dsss-burst-receiver.md), which closes carrier and code
loops across the burst — better, when the burst is long enough to converge, and
unavailable when it is not. `BurstDemod` takes the feedforward branch for
exactly that reason, and drives `ppe` once per burst.

The composition it serves, and the `search → refine → demod` shape that
surrounds it, are on the
[DsssBurstReceiver page](dsss-burst-receiver.md). The naming — why
`PolynomialPhaseEstimator` rather than the shorter `ChirpEstimator` — is
§4.2 of the [API Taxonomy](api-taxonomy.md).

______________________________________________________________________

## 9. The C surface

`dp_ppe_spectrum()` is one row of the search, for a caller to look at. It runs
the transform `dp_ppe_estimate()` runs, on the same window, so a figure of what
the estimator saw is not a second copy of it.

<!-- docs-snippet: skip=declarations quoted from ppe_core.h, not a compilable program -->

```c
typedef struct
{
  double freq_norm; /* frequency, cycles/sample, in [-0.5, 0.5)  */
  double rate_norm; /* chirp rate, cycles/sample^2               */
  double snr_db;    /* winning-row peak-to-mean (rough estimate) */
} dp_ppe_result_t;

dp_ppe_state_t *dp_ppe_create (size_t max_len, double max_rate);
void         dp_ppe_destroy (dp_ppe_state_t *state);
void         dp_ppe_reset (dp_ppe_state_t *state);   /* documented no-op */
dp_ppe_result_t dp_ppe_estimate (dp_ppe_state_t *state, const float _Complex *x,
                           size_t n);
double dp_ppe_noise_threshold_db (const dp_ppe_state_t *state, size_t n,
                                  double pfa);
/* without an estimator, for a designer */
double dp_ppe_cost (size_t max_len, double max_rate);
double dp_ppe_noise_cells (size_t n, double max_rate, double t);
double dp_ppe_noise_design (size_t n, double max_rate, double pfa,
                            double *t);
/* what an estimate is worth, before it is made */
dp_ppe_performance_t dp_ppe_performance (const dp_ppe_state_t *state,
                                         size_t n, double snr_db,
                                         double rate_norm, double pfa);
dp_ppe_performance_t dp_ppe_performance_design (size_t n, double snr,
                                                double rate, double max_rate,
                                                double pfa, size_t n_short);
int dp_ppe_meets (size_t n, double snr, double rate, double max_rate,
                  double pfa, size_t n_short, double p_right);
```

`n` must lie in `[4, max_len]`; out of range zeroes every field rather than
returning an error, so a caller that ignores the bound reads zeros rather than
garbage. The object is stateless and by-value — the measure-suite pattern —
and composes `fft_core` plus the `spectral_core` window and peak-finding free
functions rather than carrying its own.
