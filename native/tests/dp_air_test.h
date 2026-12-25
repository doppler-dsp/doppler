/**
 * @file dp_air_test.h
 * @brief A scene of continuous-DSSS emitters on the air, at any input rate,
 *        with the truth a measurement subtracts.
 *
 * The receiver's use case (docs/design/async-dsss-receiver.md, the
 * 415.1-B-1 point) is an arbitrary input rate that is deliberately not a
 * multiple of the chip rate: 11 MSa/s against 3.2147 or 4.0913 Mcps, 3.42
 * or 2.69 samples a chip. No shipped generator renders a fractional number
 * of samples a chip, so the scene is the front end's own model, written
 * once here rather than once per test, validator and bench:
 *
 *   emitter k: wfm_synth (continuous DSSS, its data PRBS, its code-only
 *              window) at `spc` whole samples a chip
 *           -> a fixed-ratio RateConverter to `fs`   (the front end)
 *           -> a DopplerChannel at its carrier       (time base + carrier)
 *           -> times its amplitude, summed
 *   plus     the shipped awgn, sized by dp_awgn_amplitude_for_snr()
 *
 * Every stage is a shipped object; nothing here renders a chip, a phase or a
 * noise sample by hand.
 *
 * ## The front end's band
 *
 * The RateConverter is the band limit, and `spc` decides which band. Its
 * one resampler stage is a 60 dB Kaiser bank whose pass and stop edges are
 * 0.4 and 0.6 of the SLOWER side's rate. At 4 samples a chip it decimates
 * to `fs`: it passes to 0.4 fs and stops from 0.6 fs, a front end's
 * anti-alias filter about the output's own Nyquist -- the model -- and at
 * both 415.1 carriers that is one stage, whose delay is published
 * (dp_RateConverter_get_group_delay()). At 2 it interpolates from the
 * generation rate, and the held chips' images inside its transition band
 * come through: at 11 MSa/s the scene then keeps 0.9993 of the chip power,
 * where 4 keeps 0.946 (2.2 GHz) and 0.917 (2.8 GHz) (test_dp_air.c). From
 * 1 to 8 the plan at both carriers is that one Resampler (test_dp_air.c), so
 * the code truth below has its delay. DP_AIR_SPC is 4.
 *
 * ## Level
 *
 * The noise is sized for a unit-power emitter at `ref_cn0_dbhz` over `fs`;
 * each emitter is scaled to its own `cn0_dbhz` against it, so a level is
 * always a C/N0, both rails counted (#689). It is the emitter's C/N0 at the
 * antenna, before the front end: the band keeps the chip spectrum's
 * in-band fraction, 0.946 at 2.2 GHz and 0.917 at 2.8 GHz for a brickwall
 * at fs/2 and 11 MSa/s (0.24 and 0.38 dB less), a little more through the
 * resampler (test_dp_air.c).
 *
 * ## Truth
 *
 * dp_air_truth() says, for receive sample `k`, the carrier phase the
 * channel applied there (dp_doppler_channel_phase(), the channel's own closed
 * form) and the code phase the emitter's chips are at: the receive time
 * mapped back through the channel's dilation and delay
 * (dp_doppler_channel_excess(), dp_doppler_channel_get_delay_samples()), the
 * converter's group delay and the emitter's lag, onto the synth's own chip
 * clock. A receiver's ".phase.car" and ".phase.code" probes, stamped at the
 * same sample, are compared against these.
 *
 * The truth is not bit-identical across the refactor that added the carrier
 * track: under -ffast-math the reassociated closed forms move code_chips and
 * tx_chips by at most 1.5e-11 chips. A bound, not a defect; the stream itself
 * is byte-identical.
 *
 * Which truth fields are exact. The level (level_db) is a closed form of the
 * timeline: exact. `on` only says that the emitter's set time hasn't passed.
 * It can be 1 before its first chip; symbol is -1 until then
 * (doppler#3502). Two things about the code fields must not be run
 * together:
 *
 * - **Which symbol a chip is: exact.** `symbol` is the one the synth sends on
 *   the whole chip floor(tx_chips), by the synth's own symbol clock and its
 *   own stored chips a symbol (dp_air_chip_symbol(), doppler#3498). The
 *   synth turns symbol only on a whole chip, so a symbol lasts to the end of
 *   its last chip. The truth names that one chip, on an edge the new one. It
 *   does not say which symbol has more energy in a band-limited sample, which
 *   near an edge holds both. The stored rate's edges need not be the exact
 *   ratio's (doppler#3497). Under -ffast-math the same division can round
 *   differently in two places, so the rate is read from the synth.
 * - **Which chip a receive sample holds (tx_chips, code_chips, and so
 *   `symbol` there): NOT exact** (doppler#3499). The closed forms use the
 *   requested rates, and what renders the scene steps in rounded ones:
 *   - the generator's converter keeps a 32-bit step, cut to a whole w from
 *     the exact s. At ratio = fs / (spc x chip_rate) that is s = 2^32 /
 *     ratio inputs an output when ratio >= 1, else s = ratio 2^32 outputs
 *     an input. What is sent drifts by chip_rate (s - w) / s chips a second:
 *     OLDER than the truth at ratio >= 1, NEWER under it. So it depends on
 *     `spc`, sign included. At fs 10, 11 and 12 MHz, spc 1 to 8 and both
 *     415.1 carriers, the plan is one Resampler and the drift is
 *     DP_AIR_CONVERTER_DRIFT, below: one row per spc, with its sign and
 *     units. test_dp_air.c reads that same table and holds each value to a
 *     built converter's step. Another rate, carrier or plan has its own:
 *     use the formula on its actual step;
 *   - each step of the channel may drop up to 2^-32 of an input sample: what
 *     is sent may be OLDER, at most chip_rate 2^-32 chip a second (7.48e-4
 *     at 2.2 GHz and 9.53e-4 at 2.8). Not proven for a changing track;
 *   - track integration, the filters and arithmetic have no bound yet, so
 *     there is no total. The 1.5e-11 above is not one: it only says how far
 *     -ffast-math moves the truth's own arithmetic.
 *   A test that needs the chip at a sample leaves out what its own bound, at
 *   its own spc, says those errors could move, and prints how much that is.
 *   What test_dp_air.c holds, and no more: the symbol of a chip, against
 *   integers and the rendered signal; the converter's step at spc 1 to 8
 *   over the inputs it runs, exact; the channel's resampler at a constant
 *   Doppler of 0 and both ends of the span, within its bound over 2,000,000.
 *   The code phase the truth gives is held to the received signal's by the
 *   correlation's symmetry about it, which a flipped Doppler sign breaks.
 *   NOT held: the whole received position against one worked out without
 *   this truth, a changing track's drift, and a truth that leaves the
 *   channel's drift out (the renders are too short to show it).
 *
 * At a received sample, `symbol` is the generator's symbol only for the chip
 * given by the truth. Its received position has no total error bound. It
 * must not decide an edge case, including pull-in's data flag
 * (doppler#3503), unless the caller has a separate bound. Its one-chip direct
 * rule doesn't provide one. An alignment search that starts from it needs a
 * range that covers that error. code_chips and tx_chips compared with a
 * receiver's code phase carry the drift above into the comparison.
 *
 * Chip 0 begins half a synth sample before the synth's first sample, like
 * every chip (below): `symbol` and the code phase start there. The carrier
 * fields
 * (car_hz, car_cycles) are exact to the track, or to the create-time form for
 * a straight line. But under a carrier TRACK the carrier the channel applies
 * is read off its resampler's position, which steps in 2^-32 of an input
 * interval, so the realised carrier is within DP_CCSDS_415_FC_LO * 2^-32 Hz
 * (0.51 Hz at 2.2 GHz, 0.65 Hz at 2.8 GHz) of car_hz, and car_cycles drifts by
 * at most that many cycles a second. That bound is the channel's own,
 * test_doppler_channel_core.c section 8b; test_dp_air.c section 7 holds the
 * residual to it. So carrier PHASE from this truth is not exact, and a scorer
 * must classify on carrier in Hz, where the bound is small against the
 * resolution.
 *
 * Allocates; dp_air_free() releases.
 */
#ifndef DP_AIR_TEST_H
#define DP_AIR_TEST_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** The converter's drift (the header's "Truth" section), in 1e-4 chip a
 *  second: + the signal sent is OLDER than the truth says, - it is NEWER.
 *  Block fs (10, 11, 12 MHz), row spc - 1 (samples a chip), columns 2.2 and
 *  2.8 GHz. The one copy: the text points here and test_dp_air.c reads it. */
/* One row to a line: reflowed, a value can land on another row. */
/* clang-format off */
#define DP_AIR_CONVERTER_DRIFT                                               \
  {                                                                          \
    /* 10 MHz: 2.2, 2.8 GHz; spc 1 to 8 (4 is DP_AIR_SPC) */                 \
    { {    6.813,    17.14 },                                                \
      {    6.813,    5.496 },                                                \
      {    6.813,   -0.690 },                                                \
      {   -4.916,   -0.690 },                                                \
      {   -4.916,   -0.690 },                                                \
      {   -9.728,   -0.690 },                                                \
      {   -9.728,   -24.07 },                                                \
      {   -14.54,   -0.690 } },                                              \
    /* 11 MHz: 2.2, 2.8 GHz; spc 1 to 8 (4 is DP_AIR_SPC) */                 \
    { {    20.78,    14.81 },                                                \
      {    7.977,    2.003 },                                                \
      {    3.708,   -0.690 },                                                \
      {   -0.542,   -0.690 },                                                \
      {   -4.916,   -11.32 },                                                \
      {   -0.542,   -0.690 },                                                \
      {   -0.542,   -4.233 },                                                \
      {   -0.542,   -0.690 } },                                              \
    /* 12 MHz: 2.2, 2.8 GHz; spc 1 to 8 (4 is DP_AIR_SPC) */                 \
    { {    16.13,    7.824 },                                                \
      {    2.156,    7.824 },                                                \
      {    6.813,   -0.690 },                                                \
      {   -4.916,   -0.690 },                                                \
      {   -4.916,   -3.937 },                                                \
      {   -4.916,   -0.690 },                                                \
      {   -6.921,   -10.43 },                                                \
      {   -4.916,   -0.690 } }                                               \
  }
/* clang-format on */

/** Emitters a scene holds at most. */
#define DP_AIR_MAX_K 16
/** Whole samples a chip the synth renders at (see "The front end's band"). */
#define DP_AIR_SPC 4u
/** Synth samples rendered per step of the chain. */
#define DP_AIR_CHUNK 4096u

/**
 * A track: the carrier offset and the level of an emitter against time,
 * piecewise linear between knots, held at the last knot after it. The carrier
 * is the offset in Hz at baseband, the Doppler the receiver sees; the level is
 * a change in dB against the emitter's own C/N0. A pass is not a straight line
 * in either, which is why a track replaces the create-time closed form.
 */
typedef struct
{
  const double *t;      /**< knot times, s, increasing, t[0] = 0          */
  const double *f_hz;   /**< carrier offset at each knot, Hz              */
  const double *lvl_db; /**< level change at each knot, dB (0: its C/N0)  */
  size_t        n;      /**< knots, at least 2                            */
} dp_air_track_t;

/** One emitter: its waveform, where it sits on the air, and its level. */
typedef struct
{
  const uint8_t *code;          /**< spreading code, 0/1 chips            */
  size_t         code_len;      /**< chips a period                       */
  double         chip_rate;     /**< chips a second, nominal              */
  double         sym_rate;      /**< data symbols a second, nominal       */
  double         carrier_hz;    /**< RF carrier the Doppler is referred to */
  double         f0_hz;         /**< carrier offset at receive time 0, Hz */
  double         rate_hz_s;     /**< its ramp, Hz/s                       */
  double         cn0_dbhz;      /**< its C/N0, dB-Hz                      */
  size_t         code_only_sym; /**< code-only symbols a frame (0: none)  */
  size_t         frame_sym;     /**< symbols a frame (0: no frame)        */
  size_t         frame_off;     /**< symbols into its frame at its first
                                     chip: the drawn frame start          */
  double         lag_s;         /**< silence before its first chip, s     */
  uint32_t       seed;          /**< its data PRBS                        */
  const uint8_t *bits;          /**< its payload, 0/1, or NULL for PRBS:
                                     one bit per DATA symbol (the window's
                                     symbols take none), sent once. At most
                                     one emitter of a scene may leave it
                                     NULL (dp_air_init())               */
  size_t   n_bits;              /**< payload bits                         */
  unsigned spc; /**< whole samples a chip it is rendered at; 0 means
                     DP_AIR_SPC. To show what the front end's band does:
                     at 2 the converter interpolates and the held chips'
                     images come through its transition band */
  double off_s; /**< the receive time it goes silent, s; 0: it never sets.
                     Its samples from there on are not summed into the scene,
                     so the stream is the one without it, byte for byte */
  const dp_air_track_t *track; /**< NULL: the create-time carrier (f0_hz,
                     rate_hz_s) and level (cn0_dbhz) above. Otherwise the
                     carrier and level follow the track, rendered through
                     dp_doppler_channel_execute_profile(); f0_hz and rate_hz_s
                     are then unused */
} dp_air_emitter_t;

/** A scene: emitters, the rate they are received at, and the noise. */
typedef struct
{
  int              k;            /**< emitters                 */
  double           fs;           /**< receive rate, Hz         */
  double           ref_cn0_dbhz; /**< noise reference          */
  dp_air_emitter_t em[DP_AIR_MAX_K];
  float            amp[DP_AIR_MAX_K];
  double           fs_gen[DP_AIR_MAX_K];     /**< synth rate, Hz   */
  unsigned         spc[DP_AIR_MAX_K];        /**< samples a chip   */
  double           skip_chips[DP_AIR_MAX_K]; /**< frame start */
  size_t           lag[DP_AIR_MAX_K];        /**< silence left, synth
                                                  samples             */
  dp_wfm_synth_state_t       *syn[DP_AIR_MAX_K];
  dp_RateConverter_state_t   *rc[DP_AIR_MAX_K];
  dp_doppler_channel_state_t *ch[DP_AIR_MAX_K];
  float _Complex             *buf[DP_AIR_MAX_K];
  size_t                      len[DP_AIR_MAX_K], cap;
  dp_awgn_state_t            *noise; /**< NULL: no noise               */
  float _Complex             *gen, *mid;
  size_t                      mid_cap;
  double                     *ppm; /**< a track's per-input-sample ppm  */
  size_t                      ch_in[DP_AIR_MAX_K]; /**< input samples
                                                        a track's channel
                                                        has taken       */
  uint64_t *lag_at[DP_AIR_MAX_K]; /**< a track's channel, block by block:
                                       its output count,                */
  double *lag_s[DP_AIR_MAX_K];    /**< and there, the excess delay it has
                                       applied less the track's, s: see
                                       dp_air_note_lag()                */
  size_t   n_lag[DP_AIR_MAX_K], lag_cap[DP_AIR_MAX_K];
  uint64_t n_out; /**< receive samples produced       */
} dp_air_t;

/** Release a scene (safe on a partly built one). */
static inline void
dp_air_free (dp_air_t *a)
{
  for (int i = 0; i < DP_AIR_MAX_K; i++)
    {
      dp_wfm_synth_destroy (a->syn[i]);
      dp_RateConverter_destroy (a->rc[i]);
      dp_doppler_channel_destroy (a->ch[i]);
      free (a->buf[i]);
      free (a->lag_at[i]);
      free (a->lag_s[i]);
    }
  dp_awgn_destroy (a->noise);
  free (a->gen);
  free (a->mid);
  free (a->ppm);
  memset (a, 0, sizeof *a);
}

/* Whether an emitter sends the synth's own PRBS: no payload given, and a
   data symbol in its frame to carry one. */
static inline int
dp_air_sends_prbs (const dp_air_emitter_t *e)
{
  return !e->bits && !(e->frame_sym && e->code_only_sym >= e->frame_sym);
}

/**
 * Build a scene of `k` emitters received at `fs`, the noise sized for a
 * unit-power emitter at `ref_cn0_dbhz` (NAN: no noise). `block` is the
 * most dp_air_next() is asked for at once. Returns 1, or 0 with the scene
 * freed on a refusal from any shipped object, or for a `lag_s` that is not a
 * silence: negative or not a number.
 *
 * Refused too, with the reason printed: two or more emitters left on the
 * PRBS. Every seed starts the synth's one 2^15 - 1 bit sequence somewhere
 * else, so two of them send the same data some symbols apart, and all of it
 * comes round in 10.9 s at 3,000 sym/s. Emitters that share data are not
 * independent signals. An emitter of code alone has no data to share.
 */
static inline int
dp_air_init (dp_air_t *a, const dp_air_emitter_t *em, int k, double fs,
             double ref_cn0_dbhz, uint32_t noise_seed, size_t block)
{
  memset (a, 0, sizeof *a);
  if (k < 0 || k > DP_AIR_MAX_K)
    return 0;
  int prbs = 0;
  for (int i = 0; i < k; i++)
    prbs += dp_air_sends_prbs (&em[i]);
  if (prbs > 1)
    {
      (void)fprintf (stderr,
                     "dp_air_init: %d emitters have no payload and would send "
                     "one PRBS at different shifts; give each its own "
                     "(dp_air_emitter_t.bits, n_bits)\n",
                     prbs);
      return 0;
    }
  a->k            = k;
  a->fs           = fs;
  a->ref_cn0_dbhz = ref_cn0_dbhz;
  a->cap          = block + (size_t)8 * DP_AIR_CHUNK;
  a->gen          = malloc (DP_AIR_CHUNK * sizeof *a->gen);
  a->mid_cap      = (size_t)4 * DP_AIR_CHUNK;
  a->mid          = malloc (a->mid_cap * sizeof *a->mid);
  a->ppm          = malloc (a->mid_cap * sizeof *a->ppm);
  if (!a->gen || !a->mid || !a->ppm)
    goto fail;
  if (!isnan (ref_cn0_dbhz))
    {
      a->noise = dp_awgn_create (
          noise_seed, dp_awgn_amplitude_for_snr (
                          (float)(ref_cn0_dbhz - 10.0 * log10 (fs)), 1.0f));
      if (!a->noise)
        goto fail;
    }
  for (int i = 0; i < k; i++)
    {
      const dp_air_emitter_t *e = &em[i];
      if (!(e->lag_s >= 0.0))
        goto fail;
      a->em[i]     = *e;
      a->spc[i]    = e->spc ? e->spc : DP_AIR_SPC;
      a->fs_gen[i] = (double)a->spc[i] * e->chip_rate;
      a->amp[i]    = (float)pow (
          10.0,
          (e->cn0_dbhz - (isnan (ref_cn0_dbhz) ? e->cn0_dbhz : ref_cn0_dbhz))
              / 20.0);
      a->syn[i] = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, a->fs_gen[i], 0.0,
                                       DP_WFM_SYNTH_SNR_CLEAN, 1, e->seed,
                                       (int)a->spc[i], 15, 0, 0, 0.0);
      a->rc[i]  = dp_RateConverter_create (fs / a->fs_gen[i], 0);
      a->ch[i]  = dp_doppler_channel_create (
          fs, e->carrier_hz, e->track ? 0.0 : e->f0_hz / e->carrier_hz * 1e6,
          e->track ? 0.0 : e->rate_hz_s / e->carrier_hz * 1e6);
      a->buf[i] = malloc (a->cap * sizeof *a->buf[i]);
      if (!a->syn[i] || !a->rc[i] || !a->ch[i] || !a->buf[i]
          || dp_wfm_synth_set_dsss_cont (
                 a->syn[i], e->code, e->code_len, e->chip_rate / e->sym_rate,
                 e->bits ? DP_WFM_DSSS_DATA_BITS : DP_WFM_DSSS_DATA_PRBS,
                 e->bits, e->bits ? e->n_bits : 0)
                 != 0)
        goto fail;
      if (e->frame_sym
          && dp_wfm_synth_set_dsss_window (a->syn[i], e->code_only_sym,
                                           e->frame_sym)
                 != 0)
        goto fail;
      /* The drawn frame start: the synth's first `frame_off` symbols are
         rendered and dropped, whole chips, so its chip counter starts there
         -- which the truth adds back. */
      const double cps   = e->chip_rate / e->sym_rate;
      const size_t chips = (size_t)ceil ((double)e->frame_off * cps);
      size_t       drop  = chips * a->spc[i];
      a->skip_chips[i]   = (double)chips;
      while (drop)
        {
          const size_t m = drop < DP_AIR_CHUNK ? drop : DP_AIR_CHUNK;
          dp_wfm_synth_steps (a->syn[i], a->gen, m);
          drop -= m;
        }
      a->lag[i] = (size_t)llround (e->lag_s * a->fs_gen[i]);
    }
  return 1;
fail:
  dp_air_free (a);
  return 0;
}

/* The segment a time falls in, by bisection: the largest j with t >= t[j]
   (0 before the first knot), for a time before the last knot. It is exactly
   the index the scan `j = 0; while (j + 1 < n && t >= t[j + 1]) j++` ends on
   for knots in increasing order (test_dp_air.c holds the two equal, bit for
   bit, over every knot and the times between). The scan was O(knots) per
   call, once for every input and every output sample of a long scene: a 24 s
   pass has 1,200 knots, and generating it took 65 s of a run that the
   receiver finishes in 1 s. */
static inline size_t
dp_air_track_seg (const dp_air_track_t *k, double t)
{
  size_t lo = 0, hi = k->n - 1;
  while (hi - lo > 1)
    {
      const size_t mid = lo + (hi - lo) / 2;
      if (t >= k->t[mid])
        lo = mid;
      else
        hi = mid;
    }
  return lo;
}

/* A track's carrier offset, Hz, at time t: linear between knots, held at the
   last knot past the end. */
static inline double
dp_air_track_f (const dp_air_track_t *k, double t)
{
  if (t >= k->t[k->n - 1])
    return k->f_hz[k->n - 1];
  const size_t j = dp_air_track_seg (k, t);
  const double w = (t - k->t[j]) / (k->t[j + 1] - k->t[j]);
  return k->f_hz[j] + w * (k->f_hz[j + 1] - k->f_hz[j]);
}

/* A track's level, dB against the emitter's C/N0, at time t (linear in dB). */
static inline double
dp_air_track_lvl (const dp_air_track_t *k, double t)
{
  if (t >= k->t[k->n - 1])
    return k->lvl_db[k->n - 1];
  const size_t j = dp_air_track_seg (k, t);
  const double w = (t - k->t[j]) / (k->t[j + 1] - k->t[j]);
  return k->lvl_db[j] + w * (k->lvl_db[j + 1] - k->lvl_db[j]);
}

/* The carrier phase a track applies by time t, in cycles: the integral of its
   offset, the exact integral of the piecewise-linear track (each segment's
   quadratic). Closed form, no accumulator. */
static inline double
dp_air_track_phase (const dp_air_track_t *k, double t)
{
  double ph = 0.0;
  for (size_t j = 0; j + 1 < k->n; j++)
    {
      const double a = k->t[j], b = k->t[j + 1];
      if (t <= a)
        break;
      const double te = t < b ? t : b;
      const double s  = (k->f_hz[j + 1] - k->f_hz[j]) / (b - a);
      const double d  = te - a;
      ph += k->f_hz[j] * d + 0.5 * s * d * d;
    }
  if (t > k->t[k->n - 1])
    ph += k->f_hz[k->n - 1] * (t - k->t[k->n - 1]);
  return ph;
}

/* The gain a track's level applies to an emitter's amplitude at time t. */
static inline double
dp_air_track_gain (const dp_air_track_t *k, double t)
{
  return pow (10.0, dp_air_track_lvl (k, t) / 20.0);
}

/* ── Where a track's channel really is (doppler#1856) ───────────────────────
 * A channel on a track drifts from the track's own integral, for two causes.
 * Its resampler cuts each output's step to 32 bits, always short: 0.26 Hz of
 * carrier at 2.2 GHz on average (doppler#1856). And it takes the track at its
 * input clock, which the dilation has moved off the receive clock by then.
 * The signal is sound, since carrier, chips and symbols come off one
 * position, so the truth follows the signal: after each block this reads the
 * channel's own position, and dp_air_truth() adds the difference from the
 * track. It is read and not modeled, so it stays right when #1856 is fixed:
 * the first part then reads zero.
 *
 * The next output k = n_out sits on the input timeline at p: the newest
 * sample loaded, plus those still owed to it, plus the accumulator's
 * fraction. Its excess delay is p - k + 1 samples, the expression
 * dp_doppler_channel_execute_profile() turns the carrier by. */
static inline void
dp_air_note_lag (dp_air_t *a, int i)
{
  const dp_doppler_channel_state_t *ch = a->ch[i];
  const dp_resamp_state_t          *rs = ch->rs;
  if (a->n_lag[i] == a->lag_cap[i])
    {
      a->lag_cap[i] = a->lag_cap[i] ? 2 * a->lag_cap[i] : 256;
      a->lag_at[i]
          = dp_xrealloc (a->lag_at[i], a->lag_cap[i] * sizeof *a->lag_at[i]);
      a->lag_s[i]
          = dp_xrealloc (a->lag_s[i], a->lag_cap[i] * sizeof *a->lag_s[i]);
    }
  const int64_t whole = (int64_t)ch->n_in - (int64_t)ch->n_out
                        + (int64_t)rs->ctrl_debt - (int64_t)rs->ctrl_ahead;
  const double  excess
      = ((double)whole + (double)rs->ctrl_phase / 4294967296.0) / a->fs;
  const double t            = (double)ch->n_out / a->fs;
  a->lag_at[i][a->n_lag[i]] = ch->n_out;
  a->lag_s[i][a->n_lag[i]]
      = excess - dp_air_track_phase (a->em[i].track, t) / a->em[i].carrier_hz;
  a->n_lag[i]++;
}

/* That difference at receive sample k, s, linear between blocks and held past
   the last; *slope its rate, s/s. 0 for an emitter with no track. */
static inline double
dp_air_lag (const dp_air_t *a, int i, uint64_t k, double *slope)
{
  const size_t n = a->n_lag[i];
  *slope         = 0.0;
  if (!n)
    return 0.0;
  size_t lo = 0, hi = n - 1;
  if (k >= a->lag_at[i][hi])
    lo = hi ? hi - 1 : 0;
  else
    while (hi - lo > 1)
      {
        const size_t mid = lo + (hi - lo) / 2;
        if (k >= a->lag_at[i][mid])
          lo = mid;
        else
          hi = mid;
      }
  /* before the first block's end: from the stream's start, where it is 0 */
  const int    first = k < a->lag_at[i][0] || n == 1;
  const double k0    = first ? 0.0 : (double)a->lag_at[i][lo],
               y0    = first ? 0.0 : a->lag_s[i][lo],
               k1    = (double)a->lag_at[i][first ? 0 : lo + 1],
               y1    = a->lag_s[i][first ? 0 : lo + 1];
  if (!(k1 > k0))
    return y1;
  const double m = (y1 - y0) / (k1 - k0);
  *slope         = m * a->fs;
  return (double)k >= k1 ? y1 : y0 + m * ((double)k - k0);
}

/** The next `n` receive samples of the scene into `x`; 0 on a refusal. */
static inline int
dp_air_next (dp_air_t *a, float _Complex *x, size_t n)
{
  if (a->noise)
    (void)dp_awgn_generate (a->noise, n, x, n);
  else
    memset (x, 0, n * sizeof *x);
  for (int i = 0; i < a->k; i++)
    {
      while (a->len[i] < n)
        {
          size_t m = DP_AIR_CHUNK / 2;
          if (a->lag[i])
            { /* the emitter's silence ahead of its first chip */
              m = a->lag[i] < m ? a->lag[i] : m;
              memset (a->gen, 0, m * sizeof *a->gen);
              a->lag[i] -= m;
            }
          else
            dp_wfm_synth_steps (a->syn[i], a->gen, m);
          const size_t r    = dp_RateConverter_execute (a->rc[i], a->gen, m,
                                                        a->mid, a->mid_cap);
          const size_t room = a->cap - a->len[i];
          const dp_air_emitter_t *e = &a->em[i];
          if (!e->track)
            {
              if (room < r + 64)
                return 0;
              a->len[i] += dp_doppler_channel_execute (
                  a->ch[i], a->mid, r, a->buf[i] + a->len[i], room);
              continue;
            }
          /* A track: the Doppler of each input sample, from the track at that
             sample's time, through the channel's profile. The channel takes
             every input it is given, so the whole block is consumed. */
          if (room < 2 * r + 64)
            return 0;
          for (size_t q = 0; q < r; q++)
            a->ppm[q]
                = dp_air_track_f (e->track, (double)(a->ch_in[i] + q) / a->fs)
                  / e->carrier_hz * 1e6;
          const int64_t got = dp_doppler_channel_execute_profile (
              a->ch[i], a->mid, r, a->ppm, r, a->buf[i] + a->len[i], room);
          if (got < 0 || dp_doppler_channel_consumed (a->ch[i]) != r)
            return 0;
          a->ch_in[i] += r;
          a->len[i] += (size_t)got;
          dp_air_note_lag (a, i);
        }
      for (size_t j = 0; j < n; j++)
        {
          /* An emitter that has set contributes nothing from its set sample
             on, so the stream equals the one without it, byte for byte. */
          const double ts = (double)(a->n_out + j) / a->fs;
          if (a->em[i].off_s > 0.0 && ts >= a->em[i].off_s)
            continue;
          if (a->em[i].track)
            x[j] += a->amp[i] * dp_air_track_gain (a->em[i].track, ts)
                    * a->buf[i][j];
          else
            x[j] += a->amp[i] * a->buf[i][j];
        }
      a->len[i] -= n;
      memmove (a->buf[i], a->buf[i] + n, a->len[i] * sizeof *a->buf[i]);
    }
  a->n_out += n;
  return 1;
}

/** The chips dp_air_chip_symbol() takes, and the most chips a symbol: a
 *  double holds each one exactly, with room for the clock's own search. */
#define DP_AIR_CHIP_MAX (INT64_C (1) << 50)
/** `symbol` before the emitter's first chip. */
#define DP_AIR_SYMBOL_BEFORE (-1)
/** No symbol: a chip, rate or guess outside the domain, or a symbol the
 *  field it goes to cannot hold. Never a symbol, and never
 *  DP_AIR_SYMBOL_BEFORE. */
#define DP_AIR_SYMBOL_NONE (-2)

/**
 * dp_air_chip_symbol() from a starting guess, `k`. The guess cannot change
 * the answer. Symbols open on the increasing edges dp_wfm_dsss_cont_edge(0)
 * = 0, (1), (2), ..., at least a chip apart as `cps` is at least 1. So
 * exactly one symbol has edge(k) <= n < edge(k + 1), and each loop moves one
 * symbol toward it. A guess `g` symbols off takes `g` steps.
 *
 * DP_AIR_SYMBOL_NONE unless 0 <= n < DP_AIR_CHIP_MAX, 1 <= cps <=
 * DP_AIR_CHIP_MAX, and the guess is from 0 up to where its own edge, k cps,
 * is 2^61. Inside that, every edge the search asks for, k + 1's too, is under
 * 2^62, so no conversion in the clock leaves its type.
 */
static inline int64_t
dp_air_chip_symbol_from (int64_t n, double cps, int64_t k)
{
  if (!(n >= 0 && n < DP_AIR_CHIP_MAX && cps >= 1.0
        && cps <= (double)DP_AIR_CHIP_MAX && k >= 0
        && (double)k * cps <= 0x1p61))
    return DP_AIR_SYMBOL_NONE; /* a NaN or an infinity fails it too */
  while (k && dp_wfm_dsss_cont_edge ((uint64_t)k, cps) > (uint64_t)n)
    k--;
  while (dp_wfm_dsss_cont_edge ((uint64_t)k + 1u, cps) <= (uint64_t)n)
    k++;
  return k;
}

/**
 * The data symbol the synth sends on chip `n`, counted from its first chip:
 * the one whose edges enclose it, edge(k) <= n < edge(k + 1). The edges are
 * dp_wfm_dsss_cont_edge()'s, the clock on which dp_wfm_synth_cont_dsss_chip()
 * turns the data, so this has no division rule of its own. Pass the synth's
 * own `chips_per_symbol`: the same expression, computed again, may differ in
 * its last bit under -ffast-math, and at a tie that is another edge. The
 * quotient here only picks the starting guess. 64-bit throughout:
 * a `long` is 32 bits on some platforms. DP_AIR_SYMBOL_NONE outside
 * dp_air_chip_symbol_from()'s domain.
 */
static inline int64_t
dp_air_chip_symbol (int64_t n, double cps)
{
  /* the domain first: no quotient or conversion of anything outside it */
  if (!(n >= 0 && n < DP_AIR_CHIP_MAX && cps >= 1.0
        && cps <= (double)DP_AIR_CHIP_MAX))
    return DP_AIR_SYMBOL_NONE;
  return dp_air_chip_symbol_from (n, cps, (int64_t)((double)n / cps));
}

/**
 * A symbol for a field that holds at most `most`: `sym` itself from 0 to
 * `most`, else DP_AIR_SYMBOL_NONE. So a symbol too large for the field is
 * refused, never cut to another one or to DP_AIR_SYMBOL_BEFORE.
 */
static inline int64_t
dp_air_symbol_fit (int64_t sym, int64_t most)
{
  return sym >= 0 && sym <= most ? sym : DP_AIR_SYMBOL_NONE;
}

/** What emitter `i` is at receive sample `k`. */
typedef struct
{
  double car_cycles; /**< carrier phase the channel applied, cycles      */
  double car_hz;     /**< the carrier offset there, Hz                    */
  double code_chips; /**< code phase, chips in [0, code_len); NAN before
                          its first chip                                  */
  double tx_chips;   /**< chips the emitter has sent by then (unwrapped) */
  long   symbol;     /**< data symbol sent on chip floor(tx_chips),
                          counted from its frame's start;
                          DP_AIR_SYMBOL_BEFORE before its first chip,
                          DP_AIR_SYMBOL_NONE where a long can't hold it   */
  double level_db;   /**< the track's level change at k, dB (0: no track) */
  int    on;         /**< 1 until the emitter's set time passes; can be 1
                          before its first chip, where symbol is -1       */
} dp_air_truth_t;

/**
 * The truth for emitter `i` at receive sample `k`: the channel's carrier
 * phase there, and the chip it is sending, mapped back through the
 * channel's dilation and delay, the converter's group delay and the
 * emitter's lag. Exact to the shipped objects' own closed forms. The
 * synth's samples are point values, so chip c -- its samples c spc to
 * (c + 1) spc - 1 -- spans (c spc - 0.5, (c + 1) spc - 0.5) samples once
 * the converter interpolates them: chip phase is (sample + 0.5) / spc.
 * test_dp_air.c pins it by the correlation peak's symmetry about it.
 */
static inline dp_air_truth_t
dp_air_truth (const dp_air_t *a, int i, uint64_t k)
{
  const dp_doppler_channel_state_t *ch = a->ch[i];
  const dp_air_emitter_t           *e  = &a->em[i];
  const double                      t  = (double)k / a->fs;
  dp_air_truth_t                    o;
  /* A track's carrier is the integral of its offset, the same closed form the
     channel's own create-time pair gives for a straight line. Its dilation
     is that phase over the carrier. */
  double       slope;
  const double lag = dp_air_lag (a, i, k, &slope);
  const double excess
      = e->track ? dp_air_track_phase (e->track, t) / e->carrier_hz + lag
                 : dp_doppler_channel_excess (ch, t);
  o.car_cycles = e->track
                     ? dp_air_track_phase (e->track, t) + e->carrier_hz * lag
                     : dp_doppler_channel_phase (ch, t);
  o.car_hz = e->track
                 ? dp_air_track_f (e->track, t) + e->carrier_hz * slope
                 : e->carrier_hz
                       * (ch->doppler_ppm + ch->doppler_rate_ppm_s * t) * 1e-6;
  o.level_db = e->track ? dp_air_track_lvl (e->track, t) : 0.0;
  o.on       = e->off_s <= 0.0 || t < e->off_s;
  /* Receive time -> the channel's input time -> the converter's input time
     -> the synth's own sample count, less the emitter's silence. */
  const double t_ch
      = t + excess - dp_doppler_channel_get_delay_samples (ch) / a->fs;
  const double t_gen
      = t_ch - dp_RateConverter_get_group_delay (a->rc[i]) / a->fs_gen[i];
  const double s
      = t_gen * a->fs_gen[i] - (double)llround (e->lag_s * a->fs_gen[i]);
  /* The synth's samples are point values: chip c is samples c spc to
     (c + 1) spc - 1, so as the converter interpolates them the chip spans
     half a sample either side, (c spc - 0.5, (c + 1) spc - 0.5). That holds
     for chip 0: the first chip on the air begins at s = -0.5. */
  o.tx_chips = (s + 0.5) / (double)a->spc[i] + a->skip_chips[i];
  if (o.tx_chips < a->skip_chips[i])
    {
      o.code_chips = NAN;
      o.symbol     = DP_AIR_SYMBOL_BEFORE;
      return o;
    }
  o.code_chips = fmod (o.tx_chips, (double)e->code_len);
  /* the symbol on that whole chip, by the synth's clock and its own cps */
  const int64_t chip = o.tx_chips < (double)DP_AIR_CHIP_MAX
                           ? (int64_t)o.tx_chips
                           : DP_AIR_CHIP_MAX; /* refused below */
  o.symbol           = (long)dp_air_symbol_fit (
      dp_air_chip_symbol (chip, a->syn[i]->chips_per_symbol), LONG_MAX);
  return o;
}

/**
 * Whether any emitter given a payload has run out of it: the synth sends a
 * payload once and then silence (doppler#1718), so a run measured past the
 * end measures nothing. A caller that gives `bits` asserts this is 0
 * after its run.
 */
static inline int
dp_air_data_ended (const dp_air_t *a)
{
  for (int i = 0; i < a->k; i++)
    if (a->em[i].bits && dp_wfm_synth_data_ended (a->syn[i]))
      return 1;
  return 0;
}

/**
 * The bit emitter `i` sends in symbol `n`, counted from its frame's start
 * (dp_air_truth()'s `symbol`), for a payload given as `bits`: 0 in a
 * code-only symbol (the code alone), the payload bit the synth reads there
 * in a data symbol -- one per data symbol before it, the window's taking
 * none -- and -1 past the payload's end (the synth then sends silence) or
 * for a PRBS emitter, whose bits only the synth knows.
 */
static inline int
dp_air_symbol_bit (const dp_air_t *a, int i, long n)
{
  const dp_air_emitter_t *e = &a->em[i];
  if (!e->bits || n < 0)
    return -1;
  size_t p = (size_t)n; /* data symbols before n */
  if (e->frame_sym)
    {
      const size_t f = e->frame_sym, c = e->code_only_sym;
      const size_t q = (size_t)n % f;
      if (q < c)
        return 0;
      p = ((size_t)n / f) * (f - c) + (q - c);
    }
  return p < e->n_bits ? (int)(e->bits[p] != 0) : -1;
}

/**
 * Receive sample at which symbol `n` of emitter `i`'s air timeline is centred:
 * the bisection of dp_air_truth()'s tx_chips against the symbol's centre chip,
 * counted from the emitter's air start (skip_chips). Moved here from the
 * insitu validator so one copy serves every harness; `hi` bounds the search.
 */
static inline double
dp_air_symbol_centre (const dp_air_t *a, long n, double cps, uint64_t hi)
{
  const double target = a->skip_chips[0] + ((double)n + 0.5) * cps;
  uint64_t     lo     = 0;
  while (lo < hi)
    {
      const uint64_t mid = lo + (hi - lo) / 2u;
      /* NaN before the emitter starts is before every symbol */
      if (!(dp_air_truth (a, 0, mid).tx_chips >= target))
        lo = mid + 1u;
      else
        hi = mid;
    }
  return (double)lo;
}

/**
 * 1 when symbol `n` (counted from its frame's start, as dp_air_truth()'s
 * symbol is) is a code-only symbol of emitter `i`, else 0. Reads the emitter's
 * own frame layout, so the gap class is the scenario's, not the receiver's.
 */
static inline int
dp_air_frame_class (const dp_air_t *a, int i, long n)
{
  const dp_air_emitter_t *e = &a->em[i];
  if (!e->frame_sym || n < 0)
    return 0;
  return (size_t)n % e->frame_sym < e->code_only_sym;
}

#endif /* DP_AIR_TEST_H */
