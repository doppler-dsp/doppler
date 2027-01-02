#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/correlation/correlation_core.h"
#include "doppler/correlator/correlator_private.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dll/dll_private.h"
#include "doppler/dp_parallel.h"
#include "doppler/dsss_receiver/bpsk_only_private.h"
#include "doppler/dsss_receiver/sym_hold_private.h"
#include "doppler/frame_reader/frame_reader_private.h"
#include "doppler/lock_combine/lock_combine_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_private.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/util/util_core.h"
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t adr_chain_bound (const dp_async_dsss_receiver_state_t *s,
                               size_t                                x_len);

/* Defined below, beside the refine chain that uses it. */
static dp_carrier_acq_state_t *
adr_new_carrier_acq (const dp_async_dsss_receiver_state_t *s,
                     double                                target_rate);

/* The tracker's symbol period in Dll partials: `segments` partials a code
   period, chip_rate / code_len periods a second, symbol_rate symbols. One
   formula for the build site that sets the period and the checks that
   vouch for it. */
static double
adr_partials_per_symbol (size_t segments, double chip_rate, size_t code_len,
                         double symbol_rate)
{
  return (double)segments * chip_rate / ((double)code_len * symbol_rate);
}

/* @p x to the four digits a limit is printed with (%.4g), never above it. */
static double
adr_round_down (double x)
{
  if (!(x > 0.0) || !isfinite (x))
    return x;
  const double step = pow (10.0, floor (log10 (x)) - 3.0);
  return floor (x / step) * step;
}

/* Refuse an argument: put the sentence at @p why, when the caller gave one,
   and return 0. Good until this thread's next refusal. */
__attribute__ ((format (printf, 2, 3))) static int
adr_refused (const char **why, const char *fmt, ...)
{
  static _Thread_local char buf[320];
  if (why)
    {
      va_list ap;
      va_start (ap, fmt);
      (void)vsnprintf (buf, sizeof buf, fmt, ap);
      va_end (ap);
      *why = buf;
    }
  return 0;
}

/* symbol_rate is outside what a symbol of this code may last: at least one
   code period, and at most DP_DLL_AID_MAX_PERIOD segments. The upper limit is
   rounded down, so that it is taken. The lower one gets no number: a rate
   that slow is far below what the search or the carrier can be sized for. */
static int
adr_symbol_rate_refused (double symbol_rate, double chip_rate, size_t code_len,
                         const char **why)
{
  const double most = chip_rate / (double)code_len;
  if (symbol_rate > most)
    return adr_refused (why,
                        "symbol_rate is %.6g symbols/s and must be at most "
                        "%.6g with this code and chip rate: a symbol lasts "
                        "at least one code period",
                        symbol_rate, adr_round_down (most));
  return adr_refused (why,
                      "symbol_rate is %.6g symbols/s, too low for this code "
                      "and chip rate: raise it",
                      symbol_rate);
}

/* Does the Dll take this code and this split of its period? It is asked once
   more, for one segment, to say which of the two it refused. */
static int
adr_code_loop_ok (size_t code_len, double spc, double spacing, size_t segments,
                  const char **why)
{
  if (dp_dll_params_ok (code_len, spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
                        DP_ASYNC_DSSS_RX_DLL_ZETA, spacing, segments))
    return 1;
  if (dp_dll_params_ok (code_len, spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
                        DP_ASYNC_DSSS_RX_DLL_ZETA, spacing, 1))
    return adr_refused (why, "segments is %zu and must be at least 1",
                        segments);
  return adr_refused (why, "code has %zu chip%s and must have at least 2",
                      code_len, code_len == 1 ? "" : "s");
}

/* Whether a tracker chain at `segments` partials and `sps` samples a symbol
   can be built. Its Dll's arguments are inside dp_dll_params_ok(). sps >= 2,
   since sps = 1 carries no m_out (dsss_receiver_core.c, gh-782). The symbol
   is no faster than a chip, and at most 2^20 partials long at ANY segments:
   that keeps the chain's resampling ratio, sps over the partials, in
   [sps / 2^20, sps * code_len / segments], where a tiny symbol rate had
   underflowed it to 0 and a huge one sized the scratch at ~4e12 samples, both
   aborting. Under 2 partials the tracker keeps per-partial looks; any longer
   period the Dll's aid takes. create() and configure_chain_raw() both refuse
   outside it, so the chain built mid-stream under dp_xnn never meets a
   refusal (doppler#2103). */
static int
adr_track_chain_ok (size_t code_len, double chip_rate, double symbol_rate,
                    size_t segments, size_t sps, double spc, const char **why)
{
  if (sps < 2)
    return adr_refused (why,
                        "sps is %zu and must be at least 2, the samples "
                        "a symbol its last stage works on",
                        sps);
  if (!adr_code_loop_ok (code_len, spc, DP_ASYNC_DSSS_RX_DLL_SPACING, segments,
                         why))
    return 0;
  const double partials
      = adr_partials_per_symbol (segments, chip_rate, code_len, symbol_rate);
  if (symbol_rate <= chip_rate && partials <= DP_DLL_AID_MAX_PERIOD
      && (segments < 2 || partials < 2.0
          || (dp_dll_symbol_period_ok (segments, partials)
              /* set_symbol_period() also refuses a bandwidth whose gains
                 overflow at the period's interval: the same check here,
                 so the hand-off's set can never be refused (#2103). */
              && dp_loop_filter_params_ok (DP_ASYNC_DSSS_RX_DLL_BN,
                                           DP_ASYNC_DSSS_RX_DLL_ZETA,
                                           partials / (double)segments))))
    return 1;
  /* The most segments a symbol this long can be cut into, if any. */
  const double most
      = floor (DP_DLL_AID_MAX_PERIOD * (double)segments / partials);
  if (most >= 1.0 && most < (double)segments)
    return adr_refused (why,
                        "segments is %zu, too many for a symbol of %.6g "
                        "code periods: at most %.0f",
                        segments, partials / (double)segments, most);
  return adr_symbol_rate_refused (symbol_rate, chip_rate, code_len, why);
}

/* MpskReceiver's terminal outputs per symbol (`m_out`) for a chain at
   `sps`: the one rule, dp_mpsk_rx_derive_m_out() (mpsk_rx_loops.h), on the
   complex face's inclusive bound, as DsssReceiver and MpskReceiver itself
   derive it. Even, in [2, 8], since create() refuses sps < 2. */
static int
adr_m_out (size_t sps)
{
  return (int)dp_mpsk_rx_derive_m_out ((double)sps, 0);
}

/* Samples the release clock may reach: the hold time, and before the
 * track's first lock the symbols the symbol lock needs to declare as well.
 * Until then a flag that is down says nothing: a hold time shorter
 * than that would release every signal before it could lock. */
static uint64_t
adr_release_limit (const dp_async_dsss_receiver_state_t *s)
{
  const double rise = s->had_lock
                          ? 0.0
                          : (double)(s->sym_up * s->sym_blk) * s->chip_rate
                                * s->spc / s->symbol_rate;
  return s->fade_hold_samples + (uint64_t)ceil (rise);
}

/* Have the timing loop say when its rate has settled, for the window
 * configured. */
static void
adr_size_settle (dp_async_dsss_receiver_state_t *s)
{
  if (dp_ratesync_loop_configure_settle (&s->rx->l.timing, 1, s->ref_win)
      != DP_OK)
    abort (); /* a bandwidth and a damping the rule accepts */
}

/* The five flags' one answer: four tests, because `symbol_locked` and
 * `demod_carrier_locked` are the demodulator's one. */
static int
adr_all_locked (const dp_async_dsss_receiver_state_t *s)
{
  if (s->state != DP_ASYNC_DSSS_RX_TRACKING || !s->rx
      || !s->rx->l.timing.settled)
    return 0;
  const dp_lock_flag_t f[] = { { &s->dll->lock, 0.0 },
                               { (dp_lockdet_state_t *)&s->car.lockdet, 0.0 },
                               { &s->rx->l.car_lock, 0.0 },
                               { &s->rx->l.timing.lock, 0.0 } };
  return dp_lock_combine (f, sizeof f / sizeof f[0], NULL);
}

/* The code phase the live chain starts from: the seed's, advanced by the
 * clock dilation the Doppler implies over the refine (samples_consumed_refine
 * samples). Off when carrier_freq_hz == 0: no carrier, no dilation. The one
 * formula the hand-off uses, for the refined value and the seed fallback.
 * The Doppler is the one at the refine's end; on a carrier moving at
 * rate_hz_s its mean over the refine, which is what moved the code, is half
 * the refine's drift behind it. */
static double
adr_handover_phase (const dp_async_dsss_receiver_state_t *state,
                    double doppler_hz_est, double rate_hz_s,
                    uint64_t samples_consumed_refine)
{
  /* The nominal advance over the refine first: zero mod code_len when the
     refine consumed whole periods of a whole-sample period (the integer
     case, exactly as before), and the leftover fraction of a period when a
     period is not a whole number of samples. */
  const double chips_elapsed = (double)samples_consumed_refine / state->spc;
  /* Reduced first, so whole periods give exactly 0.0 and the seed passes
     through bit for bit. */
  double phase = dp_fmod_pos (
      state->seed_chip_phase
          + dp_fmod_pos (chips_elapsed, (double)state->code_len),
      (double)state->code_len);
  if (state->carrier_freq_hz > 0.0)
    {
      const double mean_hz
          = doppler_hz_est
            - 0.5 * rate_hz_s * chips_elapsed / state->chip_rate;
      double dilation = mean_hz / state->carrier_freq_hz;
      phase           = dp_fmod_pos (phase + dilation * chips_elapsed,
                                     (double)state->code_len);
    }
  return phase;
}

/* A tracking receiver's code phase at the stream's next sample. The Dll's
 * own phase is at the next sample IT runs, and the live chain runs whole
 * tsamps-sample periods, carrying the rest (car_carry_buf), so the stream's
 * next sample is car_carry_len past it. Fed whole periods (as the pool
 * feeds it) at a whole-sample period the carry is 0; at a fractional period
 * it is a constant remainder, up to a whole period -- at 2.2 samples a chip,
 * 2,140 samples, which read ~50 chips off and let the pool's search re-seed
 * every held signal (#3063) -- and fed arbitrary blocks it is anything.
 * Carried at the rate the code NCO runs, the loop's rate plus the carrier
 * aid (dll_core.h: code_rate excludes the aid). */
static double
adr_live_chip_phase (const dp_async_dsss_receiver_state_t *s)
{
  const double ahead = (double)s->car_carry_len / s->spc
                       * (dp_dll_get_code_rate (s->dll) + s->dll->rate_aid);
  return dp_fmod_pos (dp_dll_get_code_phase (s->dll) + ahead,
                      (double)s->code_len);
}

/* Every state transition goes through here so the two running clocks stay
 * honest: `state_samples` counts from the entry, and the release clock
 * (`both_down_samples`) only ever runs inside tracking. */
static void adr_frames_lost (dp_async_dsss_receiver_state_t *s);

static void
adr_enter (dp_async_dsss_receiver_state_t *s, int state)
{
  /* The signal was let go: a frame under way never ends. */
  if (s->state == DP_ASYNC_DSSS_RX_TRACKING
      && state != DP_ASYNC_DSSS_RX_TRACKING)
    adr_frames_lost (s);
  s->state         = state;
  s->state_samples = 0;
  /* Lost KEEPS the release clock and goes on counting it (the status
   * record's both_down_samples: "in lost it keeps counting -- samples since
   * the flags dropped"); every other entry restarts it. */
  if (state != DP_ASYNC_DSSS_RX_LOST)
    s->both_down_samples = 0;
}

/* The carrier loop's design point and block lock, from the design C/N0.
 * gamma is the update's SNR, C/N0 over a code period. The loop's jitter is
 * the unit denominator's: its error, divided by the slope, has variance
 * (1 + 1/(2 gamma)) / (2 gamma) an update, and the closed loop passes 2 B
 * of it, B the bandwidth it delivers (pin 18 of test_carrier_nda_core.c
 * measures that law), so phase_var = B (1 + 1/(2 gamma)) / gamma. B is the
 * rule's bn through the loop filter's gains at the loop's detector delay
 * (DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY) and unit slope: 1.059 / 1.044 times the
 * rule's at 2.2 / 2.8 GHz and 4 segments at second order, 1.045 / 1.033 at
 * third, where the rule's bn alone gives 1/200 rad^2.
 * The count is the least whose ratio of sums detects at Pd
 * DP_ASYNC_DSSS_RX_CAR_LOCK_PD against the exact threshold at Pfa
 * DP_ASYNC_DSSS_RX_CAR_LOCK_PFA. */
static double
adr_carrier_gamma (double cn0_dbhz, double chip_rate, size_t code_len)
{
  return pow (10.0, cn0_dbhz / 10.0) * (double)code_len / chip_rate;
}

double
dp_async_dsss_receiver_carrier_phase_var (double cn0_dbhz, double chip_rate,
                                          size_t code_len, size_t segments,
                                          int order)
{
  const double g = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  if (!(isfinite (g) && g > 0.0) || segments == 0
      || (order != 2 && order != 3))
    return NAN;
  const double bn
      = dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len);
  dp_loop_filter_state_t  lf;
  dp_state_filter_state_t sf;
  dp_loop_filter_init (&lf, bn, 0.707, 1.0);
  dp_state_filter_init (&sf, bn, 1.0);
  const double delay = DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (segments);
  const double bd = order == 3
                        ? dp_state_filter_loop_bandwidth (3, sf.kp, sf.ki,
                                                          sf.kr, delay, 1.0)
                        : dp_state_filter_loop_bandwidth (2, lf.kp, lf.ki, 0.0,
                                                          delay, 1.0);
  return bd * (1.0 + 1.0 / (2.0 * g)) / g; /* NaN: not stable there */
}

/* The phase variance the ratio-of-sums locks are sized at, for a loop that
 * rests @p rest radians off. The mean of such a ratio is E cos (2 phi), which
 * for a Gaussian phase about @p rest is exp (-2 var) cos (2 rest), so an angle
 * at rest costs a lock what this much more variance would. */
static double
adr_lock_var (double cn0_dbhz, double chip_rate, size_t code_len,
              size_t segments, int order, double rest)
{
  return dp_async_dsss_receiver_carrier_phase_var (cn0_dbhz, chip_rate,
                                                   code_len, segments, order)
         - 0.5 * log (cos (2.0 * rest));
}

static uint32_t
adr_carrier_lock_len (double cn0_dbhz, double chip_rate, size_t code_len,
                      size_t segments, int order, double rest)
{
  const double g = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  const double var
      = adr_lock_var (cn0_dbhz, chip_rate, code_len, segments, order, rest);
  if (!(isfinite (var) && var > 0.0))
    return 0u;
  /* No higher a level than the symbol lock's, or a ramp's few degrees of
     steady lag keep a strong signal under it. */
  return (uint32_t)dp_det_ratio_lock_len (
      g, var, DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, DP_ASYNC_DSSS_RX_CAR_LOCK_PD,
      DP_ASYNC_DSSS_RX_LOCK_UP, (int)DP_CARRIER_NDA_BLOCK_MAX_LEN);
}

uint32_t
dp_async_dsss_receiver_carrier_lock_n_noncoh (double cn0_dbhz,
                                              double chip_rate,
                                              size_t code_len, size_t segments,
                                              int order)
{
  return adr_carrier_lock_len (cn0_dbhz, chip_rate, code_len, segments, order,
                               0.0);
}

/* The share of a rectangular chip's power inside a band of @p spc chip rates:
 * the integral of sinc^2 over +/- spc / 2. C/N0 counts the power that arrived;
 * the samples hold this much of it. */
static double
adr_chip_in_band (double spc)
{
  const int    n = 1000;
  const double h = 0.5 * spc / n;
  double       p = 0.0;
  for (int i = 0; i < n; i++)
    {
      const double x = M_PI * h * (i + 0.5);
      p += 2.0 * h * (sin (x) / x) * (sin (x) / x);
    }
  return p;
}

/* The symbol lock's block and counts at the design C/N0: the shortest block
 * whose misses, two in a row, keep false drops to the budget. @p var is the
 * phase variance on the symbols, the pre-despread carrier loop's: it is the
 * only loop that turns them. A lost signal
 * is then reported within three blocks, the one it ends in being able to
 * pass. 0 when no block will do. */
static int
adr_size_sym_lock (double cn0_dbhz, double symbol_rate, double spc, double var,
                   uint32_t *blk, uint32_t *up, uint32_t *down)
{
  const double g
      = pow (10.0, (cn0_dbhz - DP_ASYNC_DSSS_RX_DEMOD_LOSS_DB) / 10.0)
        / symbol_rate * adr_chip_in_band (spc);
  const double pfa = DP_ASYNC_DSSS_RX_SYM_LOCK_PFA;
  if (!(isfinite (g) && g > 0.0 && isfinite (var) && var > 0.0))
    return 0;
  /* Two misses in a row: the run DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS was counted
     for. The looks in the span depend on the length; it settles at once. */
  int len = 64;
  for (int it = 0, was = 0; it < 3 && len != was; it++)
    {
      was                = len;
      const double looks = DP_ASYNC_DSSS_RX_LOCK_SPAN_S * symbol_rate / len;
      const double miss
          = sqrt (DP_ASYNC_DSSS_RX_LOCK_DROP / DP_ASYNC_DSSS_RX_LOCK_TESTS
                  / DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS / looks);
      len = dp_det_ratio_lock_len (g, var, pfa, 1.0 - miss,
                                   DP_ASYNC_DSSS_RX_LOCK_UP,
                                   (int)DP_CARRIER_NDA_BLOCK_MAX_LEN);
      if (len <= 0)
        return 0;
    }
  *blk  = (uint32_t)len;
  *down = 2;
  *up   = (uint32_t)dp_det_verify_count (
      pfa, DP_ASYNC_DSSS_RX_LOCK_DECLARE * len
               / (DP_ASYNC_DSSS_RX_LOCK_SPAN_S * symbol_rate));
  return 1;
}

/* The two ratio-of-sums locks' lengths and the symbol lock's counts, both
 * sized for the phase noise of a carrier loop of @p order that rests @p rest
 * radians off. 0 when either has no length that does. */
typedef struct
{
  uint32_t car_blk, sym_blk, sym_up, sym_down;
} adr_ratio_locks_t;

static int
adr_size_ratio_locks (double cn0_dbhz, double chip_rate, size_t code_len,
                      size_t segments, double symbol_rate, double spc,
                      int order, double rest, adr_ratio_locks_t *r)
{
  r->car_blk = adr_carrier_lock_len (cn0_dbhz, chip_rate, code_len, segments,
                                     order, rest);
  return r->car_blk != 0u
         && adr_size_sym_lock (cn0_dbhz, symbol_rate, spc,
                               adr_lock_var (cn0_dbhz, chip_rate, code_len,
                                             segments, order, rest),
                               &r->sym_blk, &r->sym_up, &r->sym_down);
}

/* The last sentence adr_rate_why() wrote, and the limit it names: adr_create()
   reads both. */
static _Thread_local char   adr_rate_text[288];
static _Thread_local double adr_rate_most;

/* Why a second-order receiver refuses a rate, with the steepest it takes. */
static const char *
adr_rate_why (double rate_hz_s, double most_hz_s, bool pooled, bool refine)
{
  adr_rate_most = most_hz_s;
  (void)snprintf (
      adr_rate_text, sizeof adr_rate_text,
      "doppler_rate is %.6g Hz/s, steeper than this receiver can hold at this "
      "cn0_dbhz: at most %.0f Hz/s. %s",
      rate_hz_s, floor (most_hz_s),
      pooled   ? "Pre-compensate the signals, or run an AsyncDsssReceiver "
                 "with refine on for each."
      : refine ? "Pre-compensate the signal: a steeper rate needs the fine "
                 "estimate, which this design has none of."
               : "Pre-compensate the signal, or turn refine on.");
  return adr_rate_text;
}

/* Why it refuses a C/N0. */
#define ADR_CN0_WHY                                                           \
  "cn0_dbhz is %g dB-Hz, at which the carrier lock cannot be sized: raise it"
/* The same when the caller gave none, and the rate chose it. */
#define ADR_FLOOR_WHY                                                         \
  "symbol_rate is %.6g symbols/s, too low for the carrier lock at its CCSDS " \
  "415 floor of %.1f dB-Hz: give a higher cn0_dbhz, or raise it"
#define ADR_FLOOR_FINE_WHY                                                    \
  "symbol_rate is %.6g symbols/s, too low for the fine estimate at its "      \
  "CCSDS 415 floor of %.1f dB-Hz: give a higher cn0_dbhz, or raise it"
#define ADR_FLOOR_RATE_WHY                                                    \
  "symbol_rate is %.6g symbols/s, too low for a doppler_rate of %.6g Hz/s "   \
  "at its CCSDS 415 floor of %.1f dB-Hz: give a higher cn0_dbhz, or raise it"
#define ADR_CN0_NAN "cn0_dbhz is %g and must be a finite number of dB-Hz"

/* A design C/N0 any of these receivers can be tried at: the CCSDS 415 floor
   for the symbol rate, what a cn0_dbhz of 0 takes, up to the next tenth. */
static double
adr_floor_cn0 (double symbol_rate)
{
  return ceil (10.0
               * dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, symbol_rate))
         / 10.0;
}

static const char adr_no_memory[] = "out of memory";

/* Why it refuses one its loop holds: the locks, at the angle it rests at. */
static const char adr_rest_why[]
    = "doppler_rate is steeper than this receiver can hold at this cn0_dbhz: "
      "off the signal's phase by what the rate leaves, its locks have no "
      "length that detects it. Lower doppler_rate or raise cn0_dbhz.";

/* The sums the receiver buffers for a dwell of d blocks, and the length its
   estimator is built at: the dwell's and one spare period's. */
static size_t
adr_fine_cap (size_t d, int k, double T, double block_s)
{
  return (size_t)ceil ((double)d * block_s / T + 1.0) * (size_t)k;
}

/* Is an estimate over a dwell of d blocks within
   DP_ASYNC_DSSS_RX_FINE_MAX_POINTS points?
   Asked of the estimator before it is built, so a design no machine can hold
   costs nothing to refuse (doppler#3785). The points never fall as the dwell
   grows, so a dwell that fails this fails it at every longer one. More sums
   than points are refused before the count is cast. Fewer than an estimate
   needs have no cost (NaN): too short, not too costly. */
static int
adr_fine_affordable (size_t d, int k, double T, double max_rate,
                     double block_s)
{
  if (!(((double)d * block_s / T + 2.0) * (double)k
        <= (double)DP_ASYNC_DSSS_RX_FINE_MAX_POINTS))
    return 0;
  return !(dp_ppe_cost (adr_fine_cap (d, k, T, block_s), max_rate)
           > (double)DP_ASYNC_DSSS_RX_FINE_MAX_POINTS);
}

/* The sums a dwell of d blocks gives. */
static size_t
adr_fine_sums (size_t d, int k, double T, double block_s)
{
  return (size_t)llround ((double)k * (double)d * block_s / T);
}

/* Does the estimate of a dwell of d blocks meet p_ho, at one squared sum's
   SNR gs? With the rate axis off (max_rate 0) a tone chirping at r loses the
   window's chirp loss at that length; with it on the estimator searches
   max_rate. The refine Dll's first dump can fall outside the dwell, so the
   right peak has to pass one period of sums short. */
static int
adr_fine_meets (size_t d, int k, double T, double gs, double r,
                double max_rate, double block_s, double pfa, double p_ho)
{
  return dp_ppe_meets (adr_fine_sums (d, k, T, block_s), gs, r, max_rate, pfa,
                       (size_t)k, p_ho);
}

/* Fill out's dwell fields for a dwell of d blocks. */
static void
adr_fine_fill (size_t d, int k, double T, double gs, double r, double max_rate,
               double block_s, double pfa, int m,
               dp_async_dsss_receiver_fine_t *out)
{
  const size_t               n = adr_fine_sums (d, k, T, block_s);
  const dp_ppe_performance_t e
      = dp_ppe_performance_design (n, gs, r, max_rate, pfa, (size_t)k);
  size_t nfft;
  (void)dp_ppe_grid (n, max_rate, &nfft, &out->n_rate);
  out->blocks = d;
  out->n_s    = n;
  out->rho    = e.rho;
  out->p_w    = e.p_wrong;
  out->p_miss = e.p_miss;
  out->thr_db = e.threshold_db;
  out->sd_hz  = e.freq_sd * (double)k / T / (double)m;
}

/* The least dwell that meets p_ho, up to max_blocks; 0 if none. Without a
   chirp loss the rates fall as the dwell grows, so the search doubles to a
   dwell that meets and bisects for the least. With one (the axis off at a
   nonzero rate) the loss can outgrow the gain, so it scans, and only up
   to max_blocks, which its caller has taken from a search that counted
   more points at every length. The doubling ends at a dwell whose estimate
   is not affordable, with that dwell in *over (0 otherwise) and 0 returned:
   so no length past twice an affordable one is ever tried, or allocated
   for. */
static size_t
adr_fine_dwell (int k, double T, double gs, double r, double max_rate,
                double block_s, double pfa, double p_ho, size_t max_blocks,
                int m, dp_async_dsss_receiver_fine_t *out, size_t *over)
{
  *over = 0;
  if (max_rate == 0.0 && r > 0.0)
    {
      for (size_t d = 1; d <= max_blocks; d++)
        if (adr_fine_meets (d, k, T, gs, r, max_rate, block_s, pfa, p_ho))
          {
            adr_fine_fill (d, k, T, gs, r, max_rate, block_s, pfa, m, out);
            return d;
          }
      return 0;
    }
  size_t hi = 1;
  if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
    {
      *over = hi;
      return 0;
    }
  while (!adr_fine_meets (hi, k, T, gs, r, max_rate, block_s, pfa, p_ho))
    {
      if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
        {
          *over = hi;
          return 0;
        }
      if (hi >= max_blocks)
        return 0;
      hi = hi > max_blocks / 2 ? max_blocks : 2 * hi;
    }
  size_t lo = hi / 2; /* fails, or 0 */
  while (hi - lo > 1)
    {
      const size_t mid = lo + (hi - lo) / 2;
      if (adr_fine_meets (mid, k, T, gs, r, max_rate, block_s, pfa, p_ho))
        hi = mid;
      else
        lo = mid;
    }
  if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
    {
      *over = hi;
      return 0;
    }
  adr_fine_fill (hi, k, T, gs, r, max_rate, block_s, pfa, m, out);
  return hi;
}

/* What starting the carrier loop from design @p f, which has no rate, uses of
 * what the loop can start from: the rate itself, and the drift from the
 * middle of the dwell, which is where the estimate's frequency is, to its end,
 * with three standard deviations of the estimate. */
static double
adr_fine_start_share (const dp_async_dsss_receiver_fine_t *f, double rate_hz_s,
                      double T, double block_s, double bn)
{
  const double off
      = 0.5 * rate_hz_s * (double)f->blocks * block_s + 3.0 * f->sd_hz;
  return dp_carrier_nda_start_share (bn, rate_hz_s * T * T, off * T);
}

/* The parts of a period the estimate sums over: the fewest that divide its
   @p segments and cover a seed error of @p e_hz. 0 where none does. All a
   design takes from the segments, and so from refine_max_error_db. */
static int
adr_fine_parts (size_t segments, int m, double T, double e_hz)
{
  for (size_t d = 1; d <= segments; d++)
    if (segments % d == 0 && (double)d / (2.0 * m * T) > e_hz)
      return (int)d;
  return 0;
}

/* The longest dwell, in sums, tried for the value a refusal names. A try
   costs a window as long as the dwell, so this is what keeps a refusal
   quick; where only a longer one would do, the sentence says which way to go
   and no value. */
#define ADR_WHY_SUMS 262144.0

/* That dwell in blocks of @p block_s, at @p k parts a period of @p T. */
static size_t
adr_why_blocks (int k, double T, double block_s, size_t max_blocks)
{
  const double d = ADR_WHY_SUMS * T / ((double)k * block_s);
  return d < (double)max_blocks ? (size_t)d : max_blocks;
}

int
dp_async_dsss_receiver_fine_design (
    double cn0_dbhz, double chip_rate, size_t code_len, double p_flip,
    double symbol_rate, int m, size_t refine_segments, double e_hz,
    double rate_hz_s, double eps_chip, double block_s, double pfa, double p_ho,
    size_t max_blocks, dp_async_dsss_receiver_fine_t *out)
{
  if (m != 2 || !isfinite (cn0_dbhz) || !(chip_rate > 0.0) || code_len == 0
      || !(p_flip >= 0.0 && p_flip <= 1.0) || !(symbol_rate > 0.0)
      || refine_segments == 0 || !(e_hz >= 0.0) || !isfinite (e_hz)
      || !(rate_hz_s >= 0.0) || !isfinite (rate_hz_s)
      || !(eps_chip >= 0.0 && eps_chip < 1.0) || !(block_s > 0.0)
      || !(pfa > 0.0 && pfa < 1.0) || !(p_ho > 0.0 && p_ho < 1.0))
    return DP_ERR_INVALID;
  const double T = (double)code_len / chip_rate;
  const int    k = adr_fine_parts (refine_segments, m, T, e_hz);
  if (!k)
    return DP_ERR_INVALID;
  const double gamma = pow (10.0, cn0_dbhz / 10.0) * T;
  const double rho_r = 1.0 - p_flip / 4.0, kap = 1.0 - p_flip / 3.0;
  const double x    = e_hz * T / (double)k;
  const double sinc = x == 0.0 ? 1.0 : sin (M_PI * x) / (M_PI * x);
  const double g = gamma / (double)k * rho_r * rho_r / kap * (1.0 - eps_chip)
                   * (1.0 - eps_chip) * sinc * sinc;
  const double q = T * symbol_rate / (double)k;
  const double c = 1.0 - q / 3.0, v = (1.0 - 0.4 * q) - c * c;
  const double gs  = c * c * g * g / (4.0 * g + 2.0 + v * g * g);
  out->k           = k;
  out->g           = g;
  out->gamma_sq    = gs;
  out->too_costly  = 0;
  out->start_share = 0.0;
  /* The rate-free dwell's chirp loss, reported; then the two ways to
     meet p_ho under the rate: the axis off, the loss taken at each length
     (A), or the axis on with its rows (B). The shorter dwell is the
     design; a tie keeps the axis off. */
  const double                  r = (double)m * rate_hz_s * (T / k) * (T / k);
  dp_async_dsss_receiver_fine_t a = *out, bb = *out; /* k, g, gamma_sq */
  size_t                        over;
  if (!adr_fine_dwell (k, T, gs, 0.0, 0.0, block_s, pfa, p_ho, max_blocks, m,
                       out, &over))
    {
      out->too_costly = over > 0;
      return DP_ERR_INVALID;
    }
  out->chirp_loss_db
      = dp_ppe_performance_design (out->n_s, gs, r, 0.0, pfa, (size_t)k)
            .chirp_loss_db;
  out->max_rate = 0.0;
  if (r == 0.0)
    {
      out->start_share = adr_fine_start_share (
          out, 0.0, T, block_s,
          dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len));
      return DP_OK;
    }
  /* B first: past its dwell A cannot win, so A scans only that far; nor
     past the dwell whose rows B cannot afford, where the chirp B needs them
     for has already cost A its gain. */
  const size_t db = adr_fine_dwell (k, T, gs, r, r, block_s, pfa, p_ho,
                                    max_blocks, m, &bb, &over);
  /* Affordable all the way: A has one row where B has three or more, so it
     affords the dwell twice B's last; and at one block, the rate-free
     search above did. */
  size_t       none;
  const size_t da    = adr_fine_dwell (k, T, gs, r, 0.0, block_s, pfa, p_ho,
                                       db     ? db
                                       : over ? over
                                              : max_blocks,
                                       m, &a, &none);
  const double chirp = out->chirp_loss_db;
  /* A, only where the carrier loop finds the rate by itself: it starts with
     the whole rate wrong, and a frequency off by the drift over half the
     dwell and the estimate's own error (doppler#4130). */
  const double share
      = da ? adr_fine_start_share (&a, rate_hz_s, T, block_s,
                                   dp_async_dsss_receiver_carrier_bn (
                                       cn0_dbhz, chip_rate, code_len))
           : INFINITY;
  if (!db && !(share <= 1.0))
    {
      out->too_costly = over > 0;
      return DP_ERR_INVALID;
    }
  if (share <= 1.0 && (!db || da <= db))
    {
      *out             = a;
      out->start_share = share;
      out->max_rate    = 0.0;
      out->n_rate      = 1;
    }
  else
    {
      *out          = bb;
      out->max_rate = r;
    }
  out->chirp_loss_db = chirp;
  return DP_OK;
}

double
dp_async_dsss_receiver_carrier_bn (double cn0_dbhz, double chip_rate,
                                   size_t code_len)
{
  /* rho = C/N0 T, T one code period: the update's coherent SNR. The rule's
     loop SNR rho S_L / (2 bn) at DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB is the
     ceiling, counting the squaring loss S_L = 1 / (1 + 1/(2 rho)) of the
     M = 2 detector (the owner's ruling, 2026-11-22); the release's
     bandwidth is the widest taken. */
  const double rho
      = pow (10.0, cn0_dbhz / 10.0) * (double)code_len / chip_rate;
  const double bn
      = rho / (1.0 + 1.0 / (2.0 * rho))
        / (2.0 * pow (10.0, DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB / 10.0));
  return bn < DP_ASYNC_DSSS_RX_BN_CARRIER ? bn : DP_ASYNC_DSSS_RX_BN_CARRIER;
}

/* The carrier loop a receiver with no refine runs, at rest: what its limits
   are asked of. One update a code period. */
static dp_carrier_nda_state_t
adr_second_order_loop (double cn0_dbhz, double chip_rate, size_t code_len)
{
  dp_carrier_nda_state_t car;
  memset (&car, 0, sizeof car);
  dp_carrier_nda_init (
      &car, dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len),
      0.707, 0.0, 8, 1, 2);
  return car;
}

/* The angle a second-order loop rests at under @p doppler_rate, off the
 * signal's phase: what its locks are sized for. */
static double
adr_rest_phase (double cn0_dbhz, double chip_rate, size_t code_len,
                double doppler_rate)
{
  const double                 T = (double)code_len / chip_rate;
  const dp_carrier_nda_state_t car
      = adr_second_order_loop (cn0_dbhz, chip_rate, code_len);
  return dp_carrier_nda_rest_phase (&car, doppler_rate * T * T,
                                    DP_ASYNC_DSSS_RX_CAR_SLOPE);
}

double
dp_async_dsss_receiver_max_doppler_rate (double cn0_dbhz, double chip_rate,
                                         size_t code_len, bool fine)
{
  const double                 T = (double)code_len / chip_rate;
  const dp_carrier_nda_state_t car
      = adr_second_order_loop (cn0_dbhz, chip_rate, code_len);
  return DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE
         * (fine ? 1.0 : DP_ASYNC_DSSS_RX_SEARCH_RATE_SHARE)
         * dp_carrier_nda_max_norm_rate (&car, DP_ASYNC_DSSS_RX_CAR_SLOPE)
         / (T * T);
}

/* Size a converter's cascade buffers now, for the most one period's Dll
 * call can hand it (two epoch ends, `segments` dumps each), so that its
 * first execute, which is inside a push, allocates nothing (doppler#2504).
 * The converter sizes them on use, so this runs it once on zeros; the seed
 * that follows every build resets it. `in` and `out` are the chain's own
 * scratch. */
static void
adr_prime_rc (dp_RateConverter_state_t *rc, size_t segments,
              float _Complex *in, size_t in_cap, float _Complex *out,
              size_t out_cap)
{
  const size_t n = 2 * segments < in_cap ? 2 * segments : in_cap;
  memset (in, 0, n * sizeof *in);
  (void)dp_RateConverter_execute (rc, in, n, out, out_cap);
}

/* The refine's dwell, in blocks: the floor in effect now
 * (set_refine_min_blocks() may have moved it since the last seed), over the
 * fine hand-over's dwell, or where that is off over the detection sizing
 * CarrierAcquisition's create() found; under the cap. */
static size_t
adr_refine_dwell (const dp_async_dsss_receiver_state_t *s)
{
  size_t n = s->fine_on ? s->fine.blocks : s->refine_det_blocks;
  if (n < s->refine_min_blocks)
    n = s->refine_min_blocks;
  /* CarrierAcquisition's own cap where it runs: it takes 0 as 1. */
  const size_t cap = s->ca ? s->ca->max_n_blocks : s->refine_max_n_blocks;
  return n > cap ? cap : n;
}

/* A dwell of n blocks in whole code periods, rounded up: what the fine
 * hand-over's refine counts. A block is a time, refine_n_fft samples at
 * refine_samples_per_symbol a symbol. Capped where a double still counts by
 * ones, which no stream reaches. */
static uint64_t
adr_dwell_periods (const dp_async_dsss_receiver_state_t *s, size_t n)
{
  const double block_s
      = (double)s->refine_n_fft
        / ((double)s->refine_samples_per_symbol * s->symbol_rate);
  const double samples
      = round ((double)n * block_s * s->chip_rate * (double)s->spc);
  const double periods
      = ceil (samples / ((double)s->code_len * s->spc) - 1e-9);
  return periods < 0x1p53 ? (uint64_t)periods : (uint64_t)1 << 53;
}

/* Set the refine stage's LO to a hit's Doppler, phase 0. The one place its
 * frequency is made: a seed's and a restored blob's must be the same bits. */
static void
adr_set_refine_lo (dp_async_dsss_receiver_state_t *s, double doppler_hz_est)
{
  dp_lo_init (&s->refine_lo, doppler_hz_est / (s->chip_rate * (double)s->spc));
}

/* Start the refine chain (the LO, the collection Dll and, where the fine
 * hand-over is off, the RateConverter and CarrierAcquisition) from a hand-off
 * phase and frequency, in place: every object is reset, and what depends on
 * the seed is set again. create(), reset() and every seed run this one
 * function, so a chain that has run before starts as a new one does. Allocates
 * nothing. */
static void
adr_seed_refine_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                       double doppler_hz_est)
{
  adr_set_refine_lo (s, doppler_hz_est);

  s->refine_dll->seed_chip = chip_phase;
  dp_dll_reset (s->refine_dll);
  /* Carrier->code aiding on the collection Dll too: without it the coupled
     code-rate Doppler drifts the code phase over the refine
     (~55 chips at a 50 kHz offset / 2.5 GHz over ~0.9 s), degrading the very
     despread stream the carrier is estimated from. Seeded off the coarse
     handoff Doppler (the refined value isn't known yet); the ~1 kHz coarse
     residual leaves only a small aiding error. Off when carrier_freq_hz==0. */
  dp_dll_set_rate_aid (s->refine_dll, s->carrier_freq_hz > 0.0
                                          ? doppler_hz_est / s->carrier_freq_hz
                                          : 0.0);

  if (s->ca)
    {
      dp_RateConverter_reset (s->refine_rc);
      dp_carrier_acq_reset (s->ca);
      s->ca->dwell_target = adr_refine_dwell (s);
    }
  s->refine_dwell_periods
      = s->fine_on ? adr_dwell_periods (s, adr_refine_dwell (s)) : 0;

  s->refine_samples_fed = 0;
  s->refine_periods     = 0;
  s->car_carry_len      = 0;
  s->refine_hist_len    = 0;
  s->refine_hist_head   = 0;
  s->fine_n             = 0;
  s->ho_src             = DP_ASYNC_DSSS_RX_HO_NONE;
  s->ep_free            = 1; /* a seed moves the epoch grid */
}

/* Allocate the refine chain and its scratch, once, at create(): its shape
 * depends only on the configuration, never on a seed. `s->refine_segments`
 * and the fine hand-over's design are assumed already set. The sub-object
 * allocations are small and internal, so they are trusted (the house "no error
 * handling for impossible scenarios" rule) -- this build cannot fail. */
static void
adr_build_refine_chain (dp_async_dsss_receiver_state_t *s)
{
  s->refine_dll = dp_xnn (
      dp_dll_create (s->code, s->code_len, s->spc, 0.0,
                     DP_ASYNC_DSSS_RX_DLL_BN, DP_ASYNC_DSSS_RX_DLL_ZETA,
                     DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING, s->refine_segments));

  /* The refine Dll's output, sized at the most one call can emit:
     adr_refine_period() feeds a code period's samples a call, and such a
     call holds two epoch ends whenever the boundary sits on its edge, so
     two periods' dumps. dp_dll_steps() stops emitting at max_out and drops
     the rest silently (#3282), so one period's capacity lost a whole period
     of partials there (#3281). Sized as the tracking path's is
     (adr_size_track_scratch()): tsamps, at most one dump a sample. */
  s->refine_dll_out_cap = s->tsamps;
  s->refine_dll_out_buf
      = dp_xmallocn (s->refine_dll_out_cap, sizeof (*s->refine_dll_out_buf));
  s->refine_at = dp_xmallocn (s->refine_dll_out_cap, sizeof *s->refine_at);

  /* The fine hand-over estimates from the dumps themselves (doppler#4006).
     Without it CarrierAcquisition does, at its own rate. */
  if (s->fine_on)
    return;
  const double partial_rate
      = s->chip_rate * (double)s->refine_segments / (double)s->code_len;
  const double target_rate
      = (double)s->refine_samples_per_symbol * s->symbol_rate;
  s->refine_rc
      = dp_xnn (dp_RateConverter_create (target_rate / partial_rate, 0));
  s->ca                = adr_new_carrier_acq (s, target_rate);
  s->refine_det_blocks = s->ca->dwell_target;

  /* The converter's output for that many dumps in one call, its rate times
     the input plus its own margin, as the tracking path's. */
  s->refine_rc_out_cap = (size_t)((double)s->tsamps * s->refine_rc->rate) + 64;
  s->refine_rc_out_buf
      = dp_xmallocn (s->refine_rc_out_cap, sizeof (*s->refine_rc_out_buf));
  s->refine_place
      = dp_xmallocn (s->refine_rc_out_cap, sizeof (*s->refine_place));
  adr_prime_rc (s->refine_rc, s->refine_segments, s->refine_dll_out_buf,
                s->refine_dll_out_cap, s->refine_rc_out_buf,
                s->refine_rc_out_cap);
}

static void
adr_free_refine_chain (dp_async_dsss_receiver_state_t *s)
{
  dp_carrier_acq_destroy (s->ca);
  dp_RateConverter_destroy (s->refine_rc);
  dp_dll_destroy (s->refine_dll);
  free (s->refine_dll_out_buf);
  free (s->refine_at);
  free (s->refine_rc_out_buf);
  free (s->refine_place);
  s->ca                 = NULL;
  s->refine_rc          = NULL;
  s->refine_dll         = NULL;
  s->refine_dll_out_buf = NULL;
  s->refine_at          = NULL;
  s->refine_rc_out_buf  = NULL;
  s->refine_place       = NULL;
}

static int adr_tlm_attach (dp_async_dsss_receiver_state_t *s);

/* The carrier loop, configured: carrier_nda at M = 2 through its composition
   API. The receiver wipes each period (dp_lo_mix_down) and hands it the Dll's
   window sum once a period (dp_carrier_nda_update), so its update period is
   the period's samples, and its arm (sps 8, n 1) is never stepped. The unit
   denominator divides the error by the window sum's signal power, averaged at
   DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA less the Dll's window noise, clamped below at
   the design point's share (car_gamma). The lock is the ratio of sums of
   I^2 - Q^2 over I^2 + Q^2 on blocks of car_blk updates (never 0: create()
   refuses a design it cannot size), at Pfa DP_ASYNC_DSSS_RX_CAR_LOCK_PFA.
   Every option is a valid configuration create() vouched for, so a refusal
   here is a defect. At third order it starts from @p norm_rate, cycles a
   sample squared. @p up and @p down are the lock's verify counts. */
static void
adr_init_carrier (const dp_async_dsss_receiver_state_t *s,
                  dp_carrier_nda_state_t *car, double norm_freq,
                  double norm_rate, uint32_t up, uint32_t down)
{
  /* Zeroed first, padding included: its blob is a whole-struct snapshot. */
  memset (car, 0, sizeof *car);
  dp_carrier_nda_init (car, s->bn_carrier, 0.707, norm_freq, 8, 1, 2);
  if (dp_carrier_nda_set_update_period (car, (double)s->tsamps) != DP_OK
      || dp_carrier_nda_set_denominator (car, DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA,
                                         s->car_gamma)
             != DP_OK
      || dp_carrier_nda_set_block_lock (
             car, s->car_blk, DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, up, down)
             != DP_OK)
    abort ();
  if (s->car_order == 3
      && (dp_carrier_nda_set_order (car, 3, s->bn_carrier) != DP_OK
          || dp_carrier_nda_set_rate_average (
                 car, DP_ASYNC_DSSS_RX_CAR_RATE_AVG_S * s->chip_rate * s->spc
                          / (double)s->tsamps)
                 != DP_OK
          || dp_carrier_nda_set_norm_rate (car, norm_rate) != DP_OK))
    abort ();
}

/* The verify counts of the code, carrier and timing locks: the three tests of
 * `locked` beside the symbol lock, at three quarters of its false-drop budget.
 * dp_lock_combine_size() sets them from how often each flag decides, which
 * the loops say, and how often a decision misses
 * (DP_ASYNC_DSSS_RX_*_LOCK_MISS). The carrier's are kept for
 * adr_seed_track_chain(), which builds that loop. With @p code_sized 0 the
 * code lock keeps the DLL's own rule and is left out. */
static void
adr_size_loop_locks (dp_async_dsss_receiver_state_t *s, int code_sized,
                     dp_dll_state_t *dll, dp_mpsk_receiver_state_t *rx)
{
  dp_carrier_nda_state_t car; /* the loop as it will be, for its interval */
  adr_init_carrier (s, &car, 0.0, 0.0, 1, 1);
  dp_lockdet_state_t *sync = &rx->l.timing.lock;
  if (dp_lockdet_set_rates (
          &car.lockdet, dp_carrier_nda_get_lock_interval (&car),
          DP_ASYNC_DSSS_RX_CAR_LOCK_MISS, DP_ASYNC_DSSS_RX_CAR_LOCK_PFA)
          != DP_OK
      || dp_lockdet_set_rates (
             sync, dp_ratesync_loop_lock_interval (&rx->l.timing),
             DP_ASYNC_DSSS_RX_SYNC_LOCK_MISS, DP_RATESYNC_LOCK_PFA)
             != DP_OK
      || (code_sized
          && dp_lockdet_set_rates (&dll->lock, dp_dll_get_lock_interval (dll),
                                   DP_ASYNC_DSSS_RX_CODE_LOCK_MISS,
                                   DP_ASYNC_DSSS_RX_CODE_LOCK_PFA)
                 != DP_OK))
    abort (); /* three constants, over times create() vouched for */
  /* Each with the rate of what its interval counts. */
  const dp_lock_flag_t flags[]
      = { { &car.lockdet, s->chip_rate * (double)s->spc },
          { sync, s->symbol_rate },
          { &dll->lock, s->chip_rate * (double)s->spc } };
  const size_t           n = code_sized ? 3 : 2;
  const dp_lock_budget_t budget
      = { .span    = DP_ASYNC_DSSS_RX_LOCK_SPAN_S,
          .drop    = DP_ASYNC_DSSS_RX_LOCK_DROP * (double)n
                     / DP_ASYNC_DSSS_RX_LOCK_TESTS,
          .declare = DP_ASYNC_DSSS_RX_LOCK_DECLARE };
  if (dp_lock_combine_size (flags, n, &budget).status != DP_OK)
    abort (); /* no miss rate here is one a run cannot beat */
  s->car_up   = car.lockdet.n_up;
  s->car_down = car.lockdet.n_down;
}

/* Allocate a live-tracking chain (Dll/RateConverter/MpskReceiver) for a
 * grid, without touching the one `s` holds. Its shape depends on the grid
 * and the configuration, never on a seed: adr_seed_track_chain() starts it.
 */
static void
adr_build_track_chain (dp_async_dsss_receiver_state_t *s, size_t segments,
                       size_t sps, int n, dp_dll_state_t **dll_out,
                       dp_RateConverter_state_t **rc_out,
                       dp_mpsk_receiver_state_t **rx_out)
{
  double partial_rate = s->chip_rate * (double)segments / (double)s->code_len;
  double target_rate  = (double)sps * s->symbol_rate;

  dp_dll_state_t *dll = dp_xnn (dp_dll_create (
      s->code, s->code_len, s->spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
      DP_ASYNC_DSSS_RX_DLL_ZETA, DP_ASYNC_DSSS_RX_DLL_SPACING, segments));
  /* The lock detector's looks, sized for THIS operating point rather than
     left at the DLL's default 20 partials: the symbol period in partials is
     known from configuration, so the detector's looks are the symbol-scale
     max-power windows (dp_dll_set_symbol_period, docs/design/
     async-dsss-receiver.md §3.7), and n_looks is det_n_noncoh over the
     window's coherent length at the design C/N0. Measured before this: at
     Es/N0 5.7 dB the default detector read "unlocked" 96% of the time on a
     loop that never lost the code (§12.3). A period under 2 partials (a
     very fast data clock) keeps per-partial looks and only sizes them. */
  int code_sized = 0; /* is the code lock's n_looks for this C/N0 */
  if (segments > 1)
    {
      double partials_per_symbol = adr_partials_per_symbol (
          segments, s->chip_rate, s->code_len, s->symbol_rate);
      /* Under 2 partials the tracker keeps per-partial looks; any longer
         period adr_track_chain_ok() vouched for, at create() and in
         configure_chain_raw(), so a refusal here is a defect, not a
         configuration. */
      if (partials_per_symbol >= 2.0
          && dp_dll_set_symbol_period (dll, partials_per_symbol) != DP_OK)
        abort ();
      size_t win  = dp_dll_get_symbol_window (dll);
      size_t look = (win ? win : 1) * (s->tsamps / segments);
      double amp
          = dp_det_cn0_to_snr (s->cn0_dbhz, s->chip_rate * (double)s->spc);
      int nl = dp_det_n_noncoh (amp, (int)look, 0.99, 1e-3, 4000);
      if (nl >= 1)
        {
          /* The verify counts are adr_size_loop_locks()'s, below. */
          (void)dp_dll_configure_lock (dll, DP_ASYNC_DSSS_RX_CODE_LOCK_PFA,
                                       (size_t)nl, 0.0);
          code_sized = 1;
        }
    }

  dp_RateConverter_state_t *rc
      = dp_xnn (dp_RateConverter_create (target_rate / partial_rate, 0));

  /* MpskReceiver's own carrier loop is off (bandwidth 0, frequency 0): the
     pre-despread loop has taken the carrier out, phase included, and leaves
     BPSK on the real axis, where the demodulator decides. A second loop would
     track the same phase again and add its own noise (doppler#982). Its lock
     detector still runs: it is the symbol lock. */
  /* DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING: 0.005 was chosen with Gardner
     (dsss_receiver_core.c's own dsss_rx_build_chain). What the in-phase
     DTTL does at it over the 415.1-B-1 frame is measured by
     validate_mpsk_receiver_dttl --gaps
     (docs/design/async-dsss-receiver.md, "The demodulator's loops"). */
  /* `n` is inside dp_ratesync_m_ok(): create() derives it
     (dp_mpsk_rx_derive_m_out) and configure_chain_raw() refuses outside it, so
     this create is never refused on `n` (doppler#2421). */
  /* Decision-directed timing (DTTL, on the in-phase rail alone at m = 2)
     from create, no handover
     (async-dsss-receiver-measurements.md D9 §3): this loop runs after the
     despread, behind the pre-despread carrier loop, so its decisions are
     good from its first symbols. */
  dp_mpsk_receiver_state_t *rx = dp_xnn (dp__mpsk_receiver_create_ted (
      s->m, (double)sps, (size_t)n, DP_MPSK_RX_PULSE_IANDD,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA, DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN, 0.0,
      DP_ASYNC_DSSS_RX_DEMOD_ZETA, DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING,
      DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH, 0.0, s->differential,
      DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
      DP_RATESYNC_TED_DTTL));
  /* The block test is of cos(2 phi), so BPSK's, the one order create()
     takes. */
  if (s->m == 2
      && dp__mpsk_receiver_set_block_lock (rx, s->sym_blk,
                                           DP_ASYNC_DSSS_RX_SYM_LOCK_PFA,
                                           s->sym_up, s->sym_down)
             != DP_OK)
    abort (); /* sized by create() */

  adr_size_loop_locks (s, code_sized, dll, rx);

  *dll_out = dll;
  *rc_out  = rc;
  *rx_out  = rx;
}

static void
adr_free_track_chain (dp_async_dsss_receiver_state_t *s)
{
  dp_mpsk_receiver_destroy (s->rx);
  dp_RateConverter_destroy (s->rc);
  dp_dll_destroy (s->dll);
  s->rx  = NULL;
  s->rc  = NULL;
  s->dll = NULL;
}

/* Attach the stored telemetry request (tlm, tlm_prefix, tlm_decim) to every
 * loop the receiver holds right now. set_telemetry calls it, and so does
 * each track-chain rebuild: a seed destroys the Dll, the resampler and the
 * symbol receiver and builds new ones, which would otherwise come up
 * detached. Every name is joined before the first registration, so an
 * overlong prefix is refused with the registry untouched; a child that
 * cannot register fails the whole attach. The refine's Dll is not
 * attached: what it collects is reported as the fine
 * estimate's sums, where they are formed (adr_refine_period()). */
static int
adr_tlm_attach (dp_async_dsss_receiver_state_t *s)
{
  dp_tlm_t   *t = s->tlm;
  const char *p = s->tlm_prefix;
  uint32_t    d = s->tlm_decim;
  char        car[DP_TLM_NAME_MAX], code[DP_TLM_NAME_MAX], rc[DP_TLM_NAME_MAX],
      demod[DP_TLM_NAME_MAX], acq[DP_TLM_NAME_MAX], sym_lock[DP_TLM_NAME_MAX],
      sym_locked[DP_TLM_NAME_MAX], st[DP_TLM_NAME_MAX],
      sym_num[DP_TLM_NAME_MAX], sym_den[DP_TLM_NAME_MAX],
      code_steer[DP_TLM_NAME_MAX], handover[DP_TLM_NAME_MAX],
      refused[DP_TLM_NAME_MAX], ref[DP_TLM_NAME_MAX], ph_car[DP_TLM_NAME_MAX],
      ph_code[DP_TLM_NAME_MAX], cn0[DP_TLM_NAME_MAX], ho_src[DP_TLM_NAME_MAX],
      had_lock[DP_TLM_NAME_MAX], coast[DP_TLM_NAME_MAX], hold[DP_TLM_NAME_MAX],
      release[DP_TLM_NAME_MAX], fine_hz[DP_TLM_NAME_MAX],
      fine_snr[DP_TLM_NAME_MAX], fine_n[DP_TLM_NAME_MAX],
      fine_i[DP_TLM_NAME_MAX], fine_q[DP_TLM_NAME_MAX],
      fine_fill[DP_TLM_NAME_MAX], fine_thr[DP_TLM_NAME_MAX],
      epoch_n[DP_TLM_NAME_MAX], acq_fill[DP_TLM_NAME_MAX],
      pol_known[DP_TLM_NAME_MAX], desp_i[DP_TLM_NAME_MAX],
      desp_q[DP_TLM_NAME_MAX];
  if (dp_tlm_name_join (car, p, "car") != DP_OK
      || dp_tlm_name_join (code, p, "code") != DP_OK
      || dp_tlm_name_join (rc, p, "rc") != DP_OK
      || dp_tlm_name_join (demod, p, "demod") != DP_OK
      || dp_tlm_name_join (acq, p, "acq") != DP_OK
      || dp_tlm_name_join (sym_lock, p, "sym.lock") != DP_OK
      || dp_tlm_name_join (sym_locked, p, "sym.locked") != DP_OK
      || dp_tlm_name_join (sym_num, p, "sym.num") != DP_OK
      || dp_tlm_name_join (sym_den, p, "sym.den") != DP_OK
      || dp_tlm_name_join (code_steer, p, "code.steer") != DP_OK
      || dp_tlm_name_join (st, p, "state") != DP_OK
      || dp_tlm_name_join (handover, p, "handover_hz") != DP_OK
      || dp_tlm_name_join (refused, p, "refused") != DP_OK
      || dp_tlm_name_join (ref, p, "ref") != DP_OK
      || dp_tlm_name_join (ph_car, p, "phase.car") != DP_OK
      || dp_tlm_name_join (ph_code, p, "phase.code") != DP_OK
      || dp_tlm_name_join (cn0, p, "cn0") != DP_OK
      || dp_tlm_name_join (ho_src, p, "ho_src") != DP_OK
      || dp_tlm_name_join (had_lock, p, "had_lock") != DP_OK
      || dp_tlm_name_join (coast, p, "coast") != DP_OK
      || dp_tlm_name_join (hold, p, "hold") != DP_OK
      || dp_tlm_name_join (release, p, "release") != DP_OK
      || dp_tlm_name_join (fine_hz, p, "ref_fine.hz") != DP_OK
      || dp_tlm_name_join (fine_snr, p, "ref_fine.snr_db") != DP_OK
      || dp_tlm_name_join (fine_n, p, "ref_fine.n") != DP_OK
      || dp_tlm_name_join (fine_i, p, "ref_fine.i") != DP_OK
      || dp_tlm_name_join (fine_q, p, "ref_fine.q") != DP_OK
      || dp_tlm_name_join (fine_fill, p, "ref_fine.fill") != DP_OK
      || dp_tlm_name_join (fine_thr, p, "ref_fine.thr_db") != DP_OK
      || dp_tlm_name_join (epoch_n, p, "epoch.n") != DP_OK
      || dp_tlm_name_join (acq_fill, p, "acq.fill") != DP_OK
      || dp_tlm_name_join (pol_known, p, "polarity_known") != DP_OK
      || dp_tlm_name_join (desp_i, p, "despread.i") != DP_OK
      || dp_tlm_name_join (desp_q, p, "despread.q") != DP_OK)
    return DP_ERR_INVALID;
  /* The searcher first: it is the one child whose attach allocates (a
     scratch context of its own, checked before it registers anything), so
     an out-of-memory refusal comes before any loop has put a name on the
     caller's table (#2846). The loops after it only register. */
  int r = s->acq ? dp_correlator_set_telemetry_on (s->acq, t, acq, d,
                                                   DP_TLM_OWN, NULL)
                 : DP_OK;
  if (r == DP_OK
      && (dp_tlm_event_attach (&s->tlm_call, t, DP_TLM_OWN, p, "call") < 0
          || dp_tlm_event_attach (&s->tlm_period, t, DP_TLM_OWN, p, "period")
                 < 0
          || dp_tlm_event_attach (&s->tlm_epoch, t, DP_TLM_OWN, p, "epoch") < 0
          || dp_tlm_event_attach (&s->tlm_sum, t, DP_TLM_OWN, p,
                                  "ref_fine.sum")
                 < 0
          || dp_tlm_event_attach (&s->tlm_estimate, t, DP_TLM_OWN, p,
                                  "ref_fine.estimate")
                 < 0
          || dp_tlm_event_attach (&s->tlm_status, t, DP_TLM_OWN, p, "status")
                 < 0
          || dp_tlm_event_attach (&s->tlm_desp, t, DP_TLM_OWN, p, "despread")
                 < 0
          || dp_tlm_event_attach (&s->tlm_decided, t, DP_TLM_OWN, p,
                                  "code.decision")
                 < 0))
    r = DP_ERR_INVALID;
  if (r == DP_OK)
    r = dp_carrier_nda_set_telemetry (&s->car, t, car, d);
  if (r == DP_OK)
    r = dp_dll_set_telemetry_on (s->dll, t, code, d, DP_TLM_OWN);
  /* The code loop's filter at its own cadence, each steer of the symbol
     aid (async-dsss-receiver-measurements.md §4.11 (as planned), B). */
  if (r == DP_OK)
    r = dp_dll_set_steer_telemetry_on (s->dll, t, code_steer, d, DP_TLM_OWN);
  if (r == DP_OK)
    r = dp_RateConverter_set_telemetry (s->rc, t, rc, d);
  if (r == DP_OK)
    r = dp_mpsk_receiver_set_telemetry_on (s->rx, t, demod, d, DP_TLM_OWN);
  /* CarrierAcquisition, where the refine runs it (the fine hand-over off):
     each test beside its threshold, while refining
     (dp_carrier_acq_set_telemetry()). */
  if (r == DP_OK && s->ca)
    r = dp_carrier_acq_set_telemetry_on (s->ca, t, ref, d, DP_TLM_OWN);
  /* The receiver's own decision, the one its users act on: the symbol-lock
     metric and the lockdet's flag, once per emitted symbol, which is the
     demodulator's test and so a part of its row. */
  if (r == DP_OK)
    {
      const int     sym   = s->rx->l.tlm.symbol.enable;
      const int32_t id[4] = { dp_tlm_probe_state (t, sym_locked, sym),
                              dp_tlm_probe_on (t, sym_lock, d, sym),
                              dp_tlm_probe_on (t, sym_num, d, sym),
                              dp_tlm_probe_on (t, sym_den, d, sym) };
      if (id[0] < 0 || id[1] < 0 || id[2] < 0 || id[3] < 0)
        r = DP_ERR_INVALID;
      else
        memcpy (s->rx->l.tlm.id_block, id, sizeof id);
    }
  /* Where the receiver is in its lifecycle, the Doppler its chain was built
     from, and its refused hits: once per steps() call, after it
     (dp_async_dsss_receiver_steps()). The rebuilds re-run this attach, and a
     registered name returns its own id, so these stay one series each. */
  if (r == DP_OK)
    {
      s->tlm_state    = dp_tlm_probe_state (t, st, s->tlm_status.enable);
      s->tlm_handover = dp_tlm_probe_state (t, handover, s->tlm_status.enable);
      s->tlm_refused  = dp_tlm_probe_state (t, refused, s->tlm_status.enable);
      if (s->tlm_state < 0 || s->tlm_handover < 0 || s->tlm_refused < 0)
        r = DP_ERR_INVALID;
    }
  /* What the code loop made of the signal, and how strong it found it: from
     its next decision on, for this loop may be a new one. */
  if (r == DP_OK)
    {
      s->tlm_desp_i = dp_tlm_probe_on (t, desp_i, d, s->tlm_desp.enable);
      s->tlm_desp_q = dp_tlm_probe_on (t, desp_q, d, s->tlm_desp.enable);
      s->tlm_cn0    = dp_tlm_probe_on (t, cn0, d, s->tlm_decided.enable);
      if (s->tlm_desp_i < 0 || s->tlm_desp_q < 0 || s->tlm_cn0 < 0)
        r = DP_ERR_INVALID;
      s->cn0_seen = dp_dll_get_lock_decisions (s->dll);
    }
  /* With the status: the hand-over's source and the loops' NCO phases. */
  if (r == DP_OK)
    {
      s->tlm_ho_src    = dp_tlm_probe_state (t, ho_src, s->tlm_status.enable);
      s->tlm_phase_car = dp_tlm_probe_on (t, ph_car, d, s->tlm_status.enable);
      s->tlm_phase_code
          = dp_tlm_probe_on (t, ph_code, d, s->tlm_status.enable);
      if (s->tlm_ho_src < 0 || s->tlm_phase_car < 0 || s->tlm_phase_code < 0)
        r = DP_ERR_INVALID;
    }
  /* The loop control the two flags drive: had_lock, the coast and the
     hold point's re-mark, once a code period where it is decided; and the
     release clock against its hold time, once a call. */
  if (r == DP_OK)
    {
      const int per   = s->tlm_period.enable;
      s->tlm_had_lock = dp_tlm_probe_state (t, had_lock, per);
      s->tlm_coast    = dp_tlm_probe_state (t, coast, per);
      s->tlm_hold     = dp_tlm_probe_state (t, hold, per);
      s->tlm_release  = dp_tlm_probe_state (t, release, s->tlm_status.enable);
      if (s->tlm_had_lock < 0 || s->tlm_coast < 0 || s->tlm_hold < 0
          || s->tlm_release < 0)
        r = DP_ERR_INVALID;
    }
  /* The fine hand-over's estimate, its snr_db and its sums, once at the
     refine's decision. */
  if (r == DP_OK)
    {
      s->tlm_fine_hz = dp_tlm_probe_on (t, fine_hz, d, s->tlm_estimate.enable);
      s->tlm_fine_snr
          = dp_tlm_probe_on (t, fine_snr, d, s->tlm_estimate.enable);
      s->tlm_fine_n = dp_tlm_probe_on (t, fine_n, d, s->tlm_estimate.enable);
      if (s->tlm_fine_hz < 0 || s->tlm_fine_snr < 0 || s->tlm_fine_n < 0)
        r = DP_ERR_INVALID;
    }
  /* The refine as it collects, and the epoch every record above belongs to
     (doppler#4079). */
  if (r == DP_OK)
    {
      s->tlm_fine_i    = dp_tlm_probe_on (t, fine_i, d, s->tlm_sum.enable);
      s->tlm_fine_q    = dp_tlm_probe_on (t, fine_q, d, s->tlm_sum.enable);
      s->tlm_fine_fill = dp_tlm_probe_on (t, fine_fill, d, s->tlm_sum.enable);
      s->tlm_fine_thr
          = dp_tlm_probe_on (t, fine_thr, d, s->tlm_estimate.enable);
      s->tlm_epoch_n = dp_tlm_probe_on (t, epoch_n, d, s->tlm_epoch.enable);
      if (s->tlm_fine_i < 0 || s->tlm_fine_q < 0 || s->tlm_fine_fill < 0
          || s->tlm_fine_thr < 0 || s->tlm_epoch_n < 0)
        r = DP_ERR_INVALID;
      if (r == DP_OK && s->acq)
        {
          s->tlm_acq_fill
              = dp_tlm_probe_on (t, acq_fill, d, s->tlm_status.enable);
          if (s->tlm_acq_fill < 0)
            r = DP_ERR_INVALID;
        }
    }
  if (r == DP_OK)
    {
      s->tlm_pol_known
          = dp_tlm_probe_state (t, pol_known, s->tlm_period.enable);
      if (s->tlm_pol_known < 0)
        r = DP_ERR_INVALID;
    }
  return r;
}

/* Detach every loop. The request itself is the caller's to clear. */
static void
adr_tlm_detach (dp_async_dsss_receiver_state_t *s)
{
  const char *p = s->tlm_prefix;
  (void)dp_carrier_nda_set_telemetry (&s->car, NULL, p, 1);
  (void)dp_dll_set_telemetry (s->dll, NULL, p, 1);
  (void)dp_dll_set_steer_telemetry (s->dll, NULL, p, 1);
  (void)dp_RateConverter_set_telemetry (s->rc, NULL, p, 1);
  (void)dp_mpsk_receiver_set_telemetry (s->rx, NULL, p, 1);
  if (s->acq)
    (void)dp_correlator_set_telemetry (s->acq, NULL, p, 1, NULL);
  if (s->ca)
    (void)dp_carrier_acq_set_telemetry (s->ca, NULL, p, 1);
  s->tlm_state = s->tlm_handover = s->tlm_refused = -1;
  s->tlm_ho_src = s->tlm_cn0 = s->tlm_phase_car = s->tlm_phase_code = -1;
  s->tlm_had_lock = s->tlm_coast = s->tlm_hold = s->tlm_release = -1;
  s->tlm_fine_hz = s->tlm_fine_snr = s->tlm_fine_n = -1;
  s->tlm_fine_i = s->tlm_fine_q = s->tlm_fine_fill = s->tlm_fine_thr = -1;
  s->tlm_epoch_n = s->tlm_acq_fill = -1;
  s->tlm_pol_known                 = -1;
  s->tlm_desp_i = s->tlm_desp_q = -1;
}

/* Input sample @p at, by the receiver's own count, on the context's index. One
   the context had not started at yet is on its first. */
static uint64_t
adr_tlm_place (const dp_async_dsss_receiver_state_t *s, double at)
{
  const int64_t n = (int64_t)at + s->tlm_off;
  return n > 0 ? (uint64_t)n : 0;
}

/* One event of the receiver's own on input sample @p at: the @p n probes
   @p id, with @p v. */
static void
adr_tlm_record (const dp_async_dsss_receiver_state_t *s,
                const dp_tlm_event_t *ev, double at, const int32_t *id,
                const double *v, size_t n)
{
  const size_t first = 0;
  dp_tlm_event_block (s->tlm, ev, adr_tlm_place (s, at), NULL);
  dp_tlm_event_take (s->tlm, ev, 1);
  dp_tlm_events (s->tlm, ev, id, n, &first, v, 1);
}

/* Whether one of the receiver's own events on input sample @p at can make a
   record, @p same being whether its states are as last reported. If not, it is
   counted. */
static int
adr_tlm_wanted (const dp_async_dsss_receiver_state_t *s,
                const dp_tlm_event_t *ev, double at, int same)
{
  const uint64_t n = adr_tlm_place (s, at);
  if (!same || dp_tlm_event_due (s->tlm, ev, n))
    return 1;
  dp_tlm_event_pass (s->tlm, ev, 1, n);
  return 0;
}

/* The search samples input before index @p i has made, adr_search_to_input()
   the other way round; below 0 before the search's origin. */
static double
adr_input_to_search (const dp_async_dsss_receiver_state_t *s, double i)
{
  const double n = i - (double)s->srch_origin;
  if (!s->srch_rs)
    return n;
  return floor ((n + dp_resamp_get_execute_delay (s->srch_rs)) * s->srch_ratio
                + 1e-9);
}

/* The first sample a live chain can start on at or past @p at: the smallest
 * ceil(k * period), k whole periods from the hand-off, that is >= at. With a
 * fractional period (17.5) the starts are 0, 18, 35, 53 ...; the phase
 * carries each one's fraction (adr_handover_phase()). The same rounding as
 * the hand-over's estimate, `ceil(k * period - 1e-9)`. The first guess is
 * within one of k, so each loop runs at most once or twice. */
static uint64_t
adr_period_start_at (double period, uint64_t at)
{
  uint64_t k = (uint64_t)floor ((double)at / period);
  while (k > 0 && (uint64_t)ceil ((double)(k - 1) * period - 1e-9) >= at)
    k--;
  while ((uint64_t)ceil ((double)k * period - 1e-9) < at)
    k++;
  return (uint64_t)ceil ((double)k * period - 1e-9);
}

/* The receiver's status on input sample @p p: where it is in its lifecycle,
   what its chain was built from, the hits refused so far, the release clock
   and, while the loops run, their NCOs' phases there. @p next is the first
   sample not run yet, @p seen the search samples the engine has
   taken: with them each value is @p p's own, whatever has been pushed since.
 */
static void
adr_status (dp_async_dsss_receiver_state_t *s, double p, double next,
            uint64_t seen)
{
  const int tracking = s->state == DP_ASYNC_DSSS_RX_TRACKING && p >= next;
  double    down     = (double)s->both_down_samples;
  /* Lost counts on by the call. */
  if (s->state == DP_ASYNC_DSSS_RX_LOST)
    down -= next - 1.0 - p;
  const int searching
      = s->state == DP_ASYNC_DSSS_RX_SEARCHING && s->tlm_acq_fill >= 0;
  /* The phases, or the fill, begin to report: their first value is wanted. */
  const int parts = tracking | searching << 1;
  if (parts != s->tlm_parts)
    dp_tlm_event_ask (s->tlm, &s->tlm_status);
  s->tlm_parts = parts;
  const double states[5]
      = { (double)s->state, s->doppler_hz_est, (double)s->refused_hits,
          (double)s->ho_src,
          s->fade_hold_samples ? down / (double)adr_release_limit (s) : 0.0 };
  s->tlm_state_was = s->state;
  if (!adr_tlm_wanted (s, &s->tlm_status, p,
                       memcmp (states, s->tlm_said, sizeof states) == 0))
    return;
  memcpy (s->tlm_said, states, sizeof states);
  /* What takes working out is worked out for a row that is wanted. */
  const int due
      = dp_tlm_event_due (s->tlm, &s->tlm_status, adr_tlm_place (s, p));
  const int phases = tracking && due;
  double    fill   = NAN;
  if (searching && due)
    {
      const double to   = adr_input_to_search (s, p + 1.0);
      const double back = (double)seen - to;
      fill = to < 0.0 ? 0.0 : dp__correlator_dwell_fill_at (s->acq, back);
    }
  const int32_t id[]  = { s->tlm_state,
                          s->tlm_handover,
                          s->tlm_refused,
                          s->tlm_ho_src,
                          s->tlm_release,
                          phases ? s->tlm_phase_car : -1,
                          phases ? s->tlm_phase_code : -1,
                          isnan (fill) ? -1 : s->tlm_acq_fill };
  const size_t  ahead = phases ? (size_t)(p - next) : 0;
  const double  v[]
      = { states[0],
          states[1],
          states[2],
          states[3],
          states[4],
          phases ? dp_carrier_nda_get_nco_phase_ahead (&s->car, ahead) : 0.0,
          phases ? dp_dll_get_code_phase_ahead (s->dll, ahead) : 0.0,
          fill };
  adr_tlm_record (s, &s->tlm_status, p, id, v, sizeof id / sizeof id[0]);
}

/* The status of each nominal code period, counted from the receiver's first
   sample, that begins before input sample @p upto and has not been reported.
   Called before anything that changes what it says, so each has the values in
   force on its own sample. */
static void
adr_status_upto (dp_async_dsss_receiver_state_t *s, double upto, double next,
                 uint64_t seen)
{
  if (!s->tlm)
    return;
  const double period = (double)s->code_len * s->spc;
  while ((double)s->tlm_due < upto)
    {
      adr_status (s, (double)s->tlm_due, next, seen);
      s->tlm_due = adr_period_start_at (period, s->tlm_due + 1);
    }
}

/* The status has periods to report again from the next input sample on. */
static void
adr_status_restart (dp_async_dsss_receiver_state_t *s)
{
  s->tlm_due
      = adr_period_start_at ((double)s->code_len * s->spc, s->samples_in);
  s->tlm_state_was = s->state;
}

/* The input samples behind a call's end whose status waits: a hand-over can
   still start there, and it is what says what the status is. */
static uint64_t
adr_status_wait (const dp_async_dsss_receiver_state_t *s)
{
  if (s->state == DP_ASYNC_DSSS_RX_SEARCHING)
    return s->srch_hist_cap;
  if (s->state == DP_ASYNC_DSSS_RX_REFINING && !s->fine_on)
    return s->refine_hist_cap;
  return 0;
}

/* The status goes on where the receiver the state is from stopped: the periods
   still waiting are due, none from before the state began, which the one
   before it told, and so is the change of state of a pooled receiver
   seeded since its last sample. Such a receiver takes seeds from outside alone
   and was idle before. A reset() since then looks like one long told. */
static void
adr_status_resume (dp_async_dsss_receiver_state_t *s)
{
  const uint64_t wait = adr_status_wait (s);
  const uint64_t back = s->state_samples < wait ? s->state_samples : wait;
  const int      seeded
      = s->refine ? DP_ASYNC_DSSS_RX_REFINING : DP_ASYNC_DSSS_RX_TRACKING;
  s->tlm_due
      = adr_period_start_at ((double)s->code_len * s->spc,
                             s->samples_in > back ? s->samples_in - back : 0);
  s->tlm_state_was = s->pooled && s->state == seeded && !s->state_samples
                         ? DP_ASYNC_DSSS_RX_IDLE
                         : s->state;
}

/* ── The epoch count, "<prefix>.epoch.n" (doppler#4079) ────────────────
 *
 * One number for every code period since the count began, whichever
 * despreader closed it, so records of the search, the refine and the
 * tracking loops share one axis. Runs only while attached, reads the
 * despreaders and writes nothing they read. */

/* The epochs one block of a despreader's input closed. */
typedef struct
{
  double wraps[3]; /* where the code NCO wrapped, input-sample times     */
  size_t n_wraps;  /* how many times it did                              */
  size_t n_closed; /* epochs the Dll closed, from what it emitted        */
  int    placed;   /* the two agree, so each close is one of the wraps   */
} adr_epochs_t;

/* The count starts over: number 0 is input sample @p at, the next one the
   receiver works on, which after a release is inside the call. */
static void
adr_epoch_restart (dp_async_dsss_receiver_state_t *s, uint64_t at)
{
  s->ep_n = s->ep_last = 0;
  s->ep_t              = (double)at;
  s->ep_free           = 1;
}

/* Report one close, observed on input sample @p on. @p t is where the code
   itself wrapped, an input-sample time, NaN when it cannot be placed. A placed
   epoch is numbered by its distance from the last placed one, in nominal
   periods, not by adding one: a despreader that starts over (the hand-over)
   may close the epoch its predecessor closed, or begin just after a boundary
   neither of them closed, and the count must say so. The one exception is a
   seed, which moves the grid by any fraction of a period: its first epoch is
   always a new one. */
static void
adr_epoch_close (dp_async_dsss_receiver_state_t *s, double t, double on)
{
  if (isfinite (t))
    {
      const double period = (double)s->code_len * s->spc;
      int64_t      step   = (int64_t)llround ((t - s->ep_t) / period);
      if (s->ep_free && step < 1)
        step = 1;
      s->ep_n += step;
      s->ep_t    = t;
      s->ep_last = s->ep_n;
      s->ep_free = 0;
    }
  else
    s->ep_last++;
  if (!adr_tlm_wanted (s, &s->tlm_epoch, on, 1))
    return;
  const double n = (double)s->ep_last;
  adr_tlm_record (s, &s->tlm_epoch, on, &s->tlm_epoch_n, &n, 1);
}

/* With no despreader running the count goes on by the nominal period, up to
   input sample @p upto. */
static void
adr_epoch_idle (dp_async_dsss_receiver_state_t *s, double upto)
{
  const double period = (double)s->code_len * s->spc;
  while (s->ep_t + period <= upto)
    adr_epoch_close (s, s->ep_t + period, ceil (s->ep_t + period));
  s->ep_free = 1;
}

/* A despreader's block starts at @p t0: if it is its first, the count first
   runs up to there. */
static void
adr_epoch_begin (dp_async_dsss_receiver_state_t *s, double t0)
{
  if (s->ep_free != 1)
    return;
  adr_epoch_idle (s, t0);
  s->ep_free = 2;
}

/* Report the @p e-th epoch the block closed, on input sample @p on. */
static void
adr_epoch_report (dp_async_dsss_receiver_state_t *s, const adr_epochs_t *ep,
                  size_t e, double on)
{
  adr_epoch_close (s, ep->placed ? ep->wraps[e] : NAN, on);
}

/* Size the track chain's per-period scratch for the chain just built. One
 * output per input sample bounds the Dll; the resampler's output is that
 * times its rate plus its own margin. Grow-only, so a regrid to a lower
 * rate leaves the larger buffer in place rather than churning. */
static void
adr_size_track_scratch (dp_async_dsss_receiver_state_t *s)
{
  size_t need_dll = s->tsamps;
  size_t need_rc  = (size_t)((double)s->tsamps * s->rc->rate) + 64;
  if (s->track_dll_out_cap < need_dll)
    {
      free (s->track_dll_out_buf);
      s->track_dll_out_buf
          = dp_xmallocn (need_dll, sizeof *s->track_dll_out_buf);
      free (s->track_at);
      s->track_at          = dp_xmallocn (need_dll, sizeof *s->track_at);
      s->track_dll_out_cap = need_dll;
    }
  if (s->track_rc_out_cap < need_rc)
    {
      free (s->track_rc_out_buf);
      s->track_rc_out_buf = dp_xmallocn (need_rc, sizeof *s->track_rc_out_buf);
      free (s->track_place);
      s->track_place      = dp_xmallocn (need_rc, sizeof *s->track_place);
      s->track_rc_out_cap = need_rc;
    }
}

/* ── Where a strobe sits inside its symbol (doppler#3177) ──────────────────
 *
 * Each symbol's strobe on the receiver's INPUT clock: where in the pushed
 * samples the decided symbol's energy sits. Read through
 * dp__async_dsss_receiver_get_strobes(); a symbol's record says only which
 * partial it came out on. The demodulator places its strobe on its own input,
 * which leaves out the code loop and the stream between them, so
 * three maps are composed here, each the one its stage owns:
 *
 * 1. MpskReceiver's strobe on ITS input (dp__mpsk_receiver_steps_at()):
 *    the terminal resampler's tick, less its cascade's group delay;
 * 2. the rate converter between the Dll and the demodulator, which nothing
 *    steers, so its output k carries partial k / rate - G (its own
 *    contract, dp_RateConverter_get_group_delay()), at the rate its stages
 *    really run at (adr_rc_rate()), since k counts from the hand-over;
 * 3. the Dll's partials on the input clock. Partial j of an epoch spans
 *    chips j to j + 1 segments of the code period that ends at the code
 *    NCO's wrap, so its centre sits (j + 0.5) / w of the way from the wrap
 *    before to that wrap. A wrap's time is read off the NCO's phase before
 *    and after each period, linear in between: the loop steers the rate by
 *    parts per million a period, so the line is good to far under a sample.
 *    This is the map that carries the code loop's own error onto the input
 *    clock -- the reason this exists.
 *
 * Every map only reads. Nothing here steers, and the symbols are the
 * chain's either way (test_async_dsss_receiver_core.c holds both). */

struct dp__adr_strobes
{
  double *ring;    /* each partial's centre, an input-sample time, by partial
                      mod cap                                                */
  size_t   cap;    /* a power of two, from the chain's delays at its build   */
  uint64_t n;      /* partials the Dll has emitted since                     */
  uint64_t rc_out; /* rate-converter outputs since                           */
  double   wrap_t; /* the code NCO's last wrap, an input-sample time: where
                      the epoch in progress began; NaN until one is seen     */
  double  rc_gd;   /* the rate converter's group delay, partials             */
  double  rc_rate; /* the rate it really runs at: adr_rc_rate()              */
  double *at;      /* the call's strobes, from its first sample              */
  size_t  at_cap;  /* grow-only                                              */
  size_t  at_n;    /* symbols the call has demodulated                       */
};

/* The outputs an input the rate converter really makes, which is not quite the
   rate it was asked for: its resampler steps by a word cut to 32 bits, and a
   residual rate within 1e-6 of 1 gets no resampler at all. Nothing in a
   block, and it grows with the count. Its other stages only divide, by a whole
   number that is what the two asked rates leave between them. */
static double
adr_rc_rate (const dp_RateConverter_state_t *rc)
{
  const int last = rc->n_stages - 1;
  if (rc->stage_types[last] != DP_RC_STAGE_RESAMP)
    return 1.0 / round (1.0 / rc->rate);
  const dp_resamp_state_t *r = rc->stage_ptrs[last];
  return dp_resamp_get_actual_rate (r)
         / round (dp_resamp_get_rate (r) / rc->rate);
}

/* Size the ring and start the maps for the chain just built. The ring must
   reach back as far as a strobe's content can lie behind the newest
   partial: the converter's group delay and count lag, the demodulator's
   group delay carried back through the converter's rate, two of its
   symbols, and two epochs of batching (an epoch's partials arrive at once,
   at its close). */
static void
adr_strobe_build (dp_async_dsss_receiver_state_t *s)
{
  struct dp__adr_strobes *p     = s->strobes;
  const double            rate  = s->rc->rate;
  const double            rc_gd = dp_RateConverter_get_group_delay (s->rc);
  const double rx_gd = dp_RateConverter_get_group_delay (s->rx->fe.c->rc);
  const double need  = rc_gd + dp_RateConverter_get_count_lag (s->rc)
                       + (rx_gd + 2.0 * (double)s->sps) / rate
                       + 2.0 * (double)s->segments + 16.0;
  size_t       cap   = 64;
  while ((double)cap < need)
    cap <<= 1;
  if (p->cap != cap)
    {
      free (p->ring);
      p->ring = dp_xmallocn (cap, sizeof *p->ring);
      p->cap  = cap;
    }
  p->n       = 0;
  p->rc_out  = 0;
  p->wrap_t  = NAN;
  p->rc_gd   = rc_gd;
  p->rc_rate = adr_rc_rate (s->rc);
}

/* Where one period's Dll call closed its epochs. @p t0 is the period's
   first sample on the input clock, @p n_out the partials it emitted. A period
   holds one wrap, or none or two as the code clock slides past the period
   grid; each epoch the call closed ends at one of them, in order. A count that
   does not match (a move across the wrap, which re-times an epoch) leaves
   them unplaced. */
static adr_epochs_t
adr_epochs (const dp_dll_state_t *dll, double t0, size_t n_out)
{
  const size_t w = dll->segments;
  adr_epochs_t ep;
  ep.n_wraps = dp_dll_get_code_wraps (dll, ep.wraps, 3);
  for (size_t i = 0; i < ep.n_wraps; i++)
    ep.wraps[i] += t0;
  ep.n_closed = n_out / w;
  ep.placed   = n_out % w == 0 && ep.n_closed == ep.n_wraps;
  return ep;
}

/* Place the partials one period's Dll call emitted (map 3), each epoch's
   between the wraps that bound it. Epochs that are not placed place their
   partials as NaN, never as a guess. */
static void
adr_strobe_partials (dp_async_dsss_receiver_state_t *s, const adr_epochs_t *ep,
                     size_t n_out)
{
  struct dp__adr_strobes *p = s->strobes;
  const size_t            w = s->segments;
  if (ep->placed)
    for (size_t e = 0; e < ep->n_wraps; e++)
      {
        const double start = p->wrap_t, end = ep->wraps[e];
        for (size_t j = 0; j < w; j++)
          p->ring[p->n++ & (p->cap - 1)]
              = start + ((double)j + 0.5) / (double)w * (end - start);
        p->wrap_t = end;
      }
  else
    {
      for (size_t k = 0; k < n_out; k++)
        p->ring[p->n++ & (p->cap - 1)] = NAN;
      if (ep->n_wraps)
        p->wrap_t = ep->wraps[ep->n_wraps - 1];
    }
}

/* The input-sample time of a strobe whose content sits at @p m on the
   demodulator's input (the converter's output count since the build,
   fractional): back through the converter (map 2), then between the
   partials (map 3). NaN when the partials it falls between are not in the
   ring, or were placed as NaN. It counts from the hand-over at the rate the
   converter really runs at, so the time does not drift however long the lock
   and whatever the symbol rate. */
static double
adr_strobe_time (const dp_async_dsss_receiver_state_t *s, double m)
{
  const struct dp__adr_strobes *p = s->strobes;
  if (!isfinite (m))
    return NAN;
  const double q = m / p->rc_rate - p->rc_gd;
  if (!(q >= 0.0))
    return NAN;
  const double f = floor (q);
  if (f + 1.0 >= (double)p->n)
    return NAN;
  const uint64_t j0 = (uint64_t)f;
  if (p->n - j0 > p->cap)
    return NAN;
  const double a = p->ring[j0 & (p->cap - 1)];
  const double b = p->ring[(j0 + 1) & (p->cap - 1)];
  return a + (q - f) * (b - a);
}

const double *
dp__async_dsss_receiver_get_strobes (
    const dp_async_dsss_receiver_state_t *state, size_t *n)
{
  *n = state->strobes->at_n;
  return state->strobes->at;
}

/* ── The frames in the symbols (doppler#4214) ──────────────────────────────
 *
 * A FrameReader fed with every symbol's sign, as demodulated: before the
 * code-only reference's flip, which may turn over inside a frame, since the
 * reader finds the sign of each frame from its marker. */
struct dp__adr_frames
{
  dp_frame_reader_state_t *reader;
  /* The newest symbol's centre on the input clock. A frame's start is counted
     back from its last symbol, not read at its first: the first frame of a
     signal can begin while the timing loop is still pulling in. */
  double place;
  bool   gather; /* the owner drops the rows, not each steps() */
};

/* One code period's symbols, places absolute. One at a time: a frame is given
   out with its last symbol, whose place is then the newest. A symbol centred
   at or past `end` was not sent: it and what follows are left out, and the
   answer is 1. */
static int
adr_frames_push (dp_async_dsss_receiver_state_t *s, const float _Complex *sym,
                 const double *at, size_t n, double end)
{
  struct dp__adr_frames *f = s->frames;
  if (!f)
    return 0;
  /* A symbol as long as it arrives: the Doppler changes it by as much as it
     does a chip, whose rate the code loop has (adr_live_chip_phase()). Not
     compensated, 20 parts in a million are a fifth of a symbol over the
     longest frame. */
  const double span = s->spc * s->chip_rate / s->symbol_rate
                      / (dp_dll_get_code_rate (s->dll) + s->dll->rate_aid);
  for (size_t k = 0; k < n; k++)
    {
      const uint8_t bit = crealf (sym[k]) < 0.0f;
      f->place          = isfinite (at[k]) ? at[k] : f->place + span;
      if (f->place >= end)
        return 1;
      const size_t got  = dp__frame_reader_push_on (f->reader, &bit, 1);
      const size_t rows = f->reader->n_row;
      for (size_t i = rows - got; i < rows; i++)
        {
          uint64_t    *start = &f->reader->row[i].at;
          const double t
              = f->place - ((double)(f->reader->at - *start) - 0.5) * span;
          *start = t > 0.0 ? (uint64_t)llround (t) : 0u;
        }
    }
  return 0;
}

static void
adr_frames_lost (dp_async_dsss_receiver_state_t *s)
{
  if (s->frames)
    dp__frame_reader_lost (s->frames->reader);
}

void
dp__async_dsss_receiver_gather_frames (dp_async_dsss_receiver_state_t *state)
{
  if (!state->frames)
    return;
  state->frames->gather = true;
  dp__frame_reader_drop_rows (state->frames->reader);
}

const dp_frame_reader_state_t *
dp__async_dsss_receiver_reader (const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? state->frames->reader : NULL;
}

static void
adr_frames_destroy (struct dp__adr_frames *f)
{
  if (!f)
    return;
  dp_frame_reader_destroy (f->reader);
  free (f);
}

int
dp__async_dsss_receiver_set_frame (dp_async_dsss_receiver_state_t *state,
                                   const dp_wfm_frame_desc_t      *frame,
                                   int max_errors, size_t target_errors,
                                   double conf, const char **why)
{
  struct dp__adr_frames *f = NULL;
  if (why)
    *why = NULL;
  if (frame)
    {
      /* It covers the marker too, so there is nothing to find here. */
      if (frame->n_stages && frame->stage[frame->n_stages - 1u].emit_num)
        {
          if (why)
            *why = "frame: it ends in a convolutional code, which hides its "
                   "marker: build the receiver with no frame (frame=None), "
                   "undo the code with a Viterbi, and give what comes out to "
                   "a FrameReader";
          return DP_ERR_INVALID;
        }
      dp_frame_reader_state_t *reader = dp_frame_reader_create (
          frame, max_errors, target_errors, conf, why);
      if (!reader)
        {
          /* The reader's sentence is on the setting it opens with, or on the
             frame. */
          const char *no = why && *why ? *why : "";
          if (strncmp (no, "out of memory", 13) == 0)
            *why = adr_no_memory; /* no argument is at fault */
          else if (strncmp (no, "max_errors", 10) == 0)
            (void)adr_refused (why, "max_errors is %d, and %s", max_errors,
                               no);
          else if (strncmp (no, "conf", 4) == 0)
            (void)adr_refused (why, "conf is %g, and %s", conf, no);
          else
            (void)adr_refused (why, "frame: %s", no);
          return DP_ERR_INVALID;
        }
      f         = dp_xcalloc (1, sizeof *f);
      f->reader = reader;
    }
  adr_frames_destroy (state->frames);
  state->frames = f;
  return DP_OK;
}

/* Room for the strobes of up to @p more symbols, after the call's so far. */
static double *
adr_strobe_room (dp_async_dsss_receiver_state_t *s, size_t more)
{
  struct dp__adr_strobes *p = s->strobes;
  if (p->at_cap < p->at_n + more)
    {
      double *at = dp_xmallocn (p->at_n + more, sizeof *at);
      if (p->at_n)
        memcpy (at, p->at, p->at_n * sizeof *at);
      free (p->at);
      p->at     = at;
      p->at_cap = p->at_n + more;
    }
  return p->at + p->at_n;
}

/* Start the live chain from a hand-over's phase, Doppler and rate, in place:
 * every loop is reset, and what depends on the seed is set again. create(),
 * reset(), a seed, the hand-over and a new grid all run this one function,
 * so a chain that has tracked before starts as a new one does. The loops
 * keep their telemetry attachment. Allocates nothing. */
static void
adr_seed_track_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                      double doppler_hz_est, double rate_hz_s)
{
  s->dll->seed_chip = chip_phase;
  dp_dll_reset (s->dll);
  /* The rule adr_rebuild_track_chain() sized: configure_lock_raw() retunes
     the pass it is called in, not the ones after it. */
  dp_dll_configure_lock_raw (s->dll, s->code_rule.up_thresh,
                             s->code_rule.down_thresh, s->code_n_looks,
                             s->code_lock_alpha, s->code_rule.n_up,
                             s->code_rule.n_down);
  /* Carrier->code aiding: the code-rate Doppler is coupled to the carrier
     offset through the same v/c, so feed the refined carrier estimate into
     the code NCO's rate. The discriminator alone cannot pull in that
     constant rate offset at low SNR (~24.6 chips/s at 20 kHz / 2.5 GHz), so
     unaided the code loop walks off even with a correct carrier. Off when
     carrier_freq_hz == 0 (a pure baseband offset with no clock dilation). */
  dp_dll_set_rate_aid (s->dll, s->carrier_freq_hz > 0.0
                                   ? doppler_hz_est / s->carrier_freq_hz
                                   : 0.0);

  /* The first hold point is the seed: no rate of the loop's own, and the
     aid (adr_track_period()). */
  dp_dll_hold_here (s->dll);

  dp_RateConverter_reset (s->rc);
  dp_mpsk_receiver_reset (s->rx);

  /* Per-CODE-PERIOD cadence (tsamps = one whole period), matching
   * dsss_receiver_core.c's own mechanism -- NOT once per dp_dll_steps()
   * partial. The carrier discriminator combines the whole period's coherent-
   * I&D partials (a non-data-aided squaring combine, adr_track_period()) into
   * one full-period error; a per-partial cadence would shrink each update's
   * integration by `segments`, too weak/noisy to steer a clean carrier
   * estimate. Pure PLL, no FLL (bn_fll = 0 below). */
  double                     front_end_rate = s->chip_rate * (double)s->spc;
  const dp_carrier_nda_tlm_t tlm            = s->car.tlm;
  adr_init_carrier (s, &s->car, doppler_hz_est / front_end_rate,
                    rate_hz_s / (front_end_rate * front_end_rate), s->car_up,
                    s->car_down); /* adr_size_loop_locks()'s counts */
  s->car.tlm = tlm;

  s->had_lock      = 0; /* a fresh chain pulls in before it may coast */
  s->car_carry_len = 0;
  s->cn0_seen      = dp_dll_get_lock_decisions (s->dll); /* none yet */
  adr_strobe_build (s);
}

/* Put a live chain of a new grid in place of the one held, and start it.
 * create() and configure_chain_raw() only: a seed keeps the grid, so it
 * restarts the chain it has (adr_seed_track_chain()). */
static void
adr_rebuild_track_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                         double doppler_hz_est, double rate_hz_s,
                         size_t segments, size_t sps, int n)
{
  dp_dll_state_t           *dll = NULL;
  dp_RateConverter_state_t *rc  = NULL;
  dp_mpsk_receiver_state_t *rx  = NULL;
  adr_frames_lost (
      s); /* the new chain's symbols do not follow the old one's */
  adr_build_track_chain (s, segments, sps, n, &dll, &rc, &rx);
  adr_free_track_chain (s);
  s->dll = dll;
  s->rc  = rc;
  s->rx  = rx;
  adr_size_settle (s);
  s->segments        = segments;
  s->sps             = sps;
  s->n               = n;
  s->code_rule       = dp_dll_get_lock_rule (dll);
  s->code_n_looks    = dll->n_looks;
  s->code_lock_alpha = dll->lock_alpha;
  adr_size_track_scratch (s);
  adr_prime_rc (s->rc, segments, s->track_dll_out_buf, s->track_dll_out_cap,
                s->track_rc_out_buf, s->track_rc_out_cap);
  adr_seed_track_chain (s, chip_phase, doppler_hz_est, rate_hz_s);
  /* The new loops report under the names the old ones did, so the
     attachment -- and every probe id -- survives. Same names, so nothing new
     registers and this cannot fill the table. */
  if (s->tlm)
    (void)adr_tlm_attach (s);
}

/* The residual-carrier estimator on a despread stream at `target_rate`
 * samples per second -- the refine chain's. The resolution is
 * refine_samples_per_symbol * symbol_rate / refine_n_fft, the design SNR the
 * derated C/N0's; adr_refine_dwell() floors its dwell at refine_min_blocks
 * (#1265,
 * docs/design/async-dsss-receiver-measurements.md §12.16: det_n_noncoh sized
 * it for detection at the derated C/N0, two blocks at 45 dB-Hz with the
 * shipped margin, while the estimate's noise the chain must pull in from is
 * 210 Hz there and 77 at seven), bounded by the give-up cap. */
static dp_carrier_acq_state_t *
adr_new_carrier_acq (const dp_async_dsss_receiver_state_t *s,
                     double                                target_rate)
{
  /* design_snr/resolution_hz: freq_refine.refine_seed_carrier_acq()'s own
   * formula, ported verbatim (see objects/async_dsss_receiver.toml's
   * refine_design_margin_db doc comment for why this empirical derating
   * is used as-is rather than re-derived). */
  double effective_cn0_dbhz = s->cn0_dbhz - s->refine_design_margin_db;
  double design_snr    = dp_det_cn0_to_snr (effective_cn0_dbhz, target_rate);
  double resolution_hz = (double)s->refine_samples_per_symbol * s->symbol_rate
                         / (double)s->refine_n_fft;
  dp_carrier_acq_state_t *ca = dp_xnn (dp_carrier_acq_create (
      target_rate, s->symbol_rate, resolution_hz, s->refine_zero_pad,
      DP_PSD_WINDOW_HANN, 0.0f, NULL, 0, s->pfa, s->pd, design_snr,
      s->refine_sequential, s->refine_max_n_blocks));
  return ca;
}

/* One of the refine's sums @p z of @p grp dumps, as a mean over them, on the
   input sample its last dump closed on; and, with an epoch's last, the part of
   the dwell that is in, NaN else. */
static void
adr_sum_record (const dp_async_dsss_receiver_state_t *s, float _Complex z,
                size_t grp, double at, double fill)
{
  const int32_t id[3] = { s->tlm_fine_i, s->tlm_fine_q, s->tlm_fine_fill };
  const double  v[3]  = { (double)crealf (z) / (double)grp,
                          (double)cimagf (z) / (double)grp, fill };
  /* The fill begins to report in mid-refine, and its first value is wanted.
     A refine is a few sums, so each is. */
  dp_tlm_event_ask (s->tlm, &s->tlm_sum);
  adr_tlm_record (s, &s->tlm_sum, at, id, v, isnan (fill) ? 2 : 3);
}

/* One code period, mixed down by the refine's LO, through refine_dll, and its
 * dumps to the estimator: the fine hand-over's sums, or where that is off
 * refine_rc -> CarrierAcquisition. `period` must be exactly s->tsamps samples.
 * dp_carrier_acq_steps() is documented as a no-op once ready (or the
 * give-up cap) is reached, so calling it past that point is harmless.
 *
 * `refine_dll` MUST oversample the epoch: with asynchronous data the
 * residual carrier rides a ~symbol_rate-wide data-modulated spectrum, and
 * CarrierAcquisition's PSDMF can only locate its centre if that spectrum is
 * sampled above its Nyquist. `dp_dll_lookback_segments(refine_max_error_db)`
 * splits each epoch into `refine_segments` coherent integrate-and-dump
 * windows -- each window is phase-coherent internally (what the per-block
 * FFT consumes), and the several windows per epoch raise the despread rate
 * to `refine_segments * epoch_rate`, comfortably above the data bandwidth
 * before refine_rc feeds the estimator. The degenerate `segments=1` (one
 * dump per epoch, ~epoch_rate ~= 1 sample/symbol here) undersamples that
 * spectrum: any nonzero coarse-handoff residual aliases, and the estimate
 * collapses to near-DC. See objects/async_dsss_receiver.toml's
 * refine_max_error_db comment. */
static void
adr_refine_period (dp_async_dsss_receiver_state_t *s,
                   const float _Complex *period, double t0)
{
  if (s->tlm)
    adr_epoch_begin (s, t0);
  dp_lo_mix_down (&s->refine_lo, period, s->tsamps, 0.0, s->car_wiped_buf,
                  s->tsamps);

  size_t n_dll = dp__dll_steps_at (
      s->refine_dll, s->car_wiped_buf, s->tsamps, s->refine_dll_out_buf,
      s->tlm ? s->refine_at : NULL, s->refine_dll_out_cap);
  if (n_dll == 0)
    return;
  const adr_epochs_t ep = adr_epochs (s->refine_dll, t0, n_dll);
  /* The fine hand-over's sums: the Dll's dumps (refine_segments an epoch,
     disjoint, adding up to the window) summed in groups to fine.k a
     period, raised to the M-th power (M = 2: squared), buffered. The
     summation is the anti-alias filter and the dump the decimator. */
  if (s->fine_on)
    {
      const size_t grp = s->refine_segments / (size_t)s->fine.k;
      const size_t add = n_dll / grp;
      if (s->fine_n + add > s->fine_cap)
        {
          /* Full: drop the oldest, so the buffer is the latest dwell. */
          const size_t drop = s->fine_n + add - s->fine_cap;
          memmove (s->fine_buf, s->fine_buf + drop,
                   (s->fine_n - drop) * sizeof *s->fine_buf);
          s->fine_n -= drop;
        }
      for (size_t i = 0; i + grp <= n_dll; i += grp)
        {
          float _Complex z = 0.0f;
          for (size_t j = 0; j < grp; j++)
            z += s->refine_dll_out_buf[i + j];
          s->fine_buf[s->fine_n++] = z * z;
          if (s->tlm)
            {
              /* The sum as collected, a mean over its dumps, so on the
                 Dll's own output level; then, with an epoch's last, how
                 much of the dwell is in and the epoch itself. */
              const double at = t0 + (double)s->refine_at[i + grp - 1];
              adr_sum_record (s, z, grp, at,
                              (i + grp) % s->refine_segments == 0
                                  ? (double)(s->refine_periods + 1)
                                        / (double)s->refine_dwell_periods
                                  : NAN);
              if ((i + grp) % s->refine_segments == 0)
                adr_epoch_report (s, &ep, i / s->refine_segments, at);
            }
        }
      return;
    }

  size_t n_rc
      = dp_RateConverter_execute (s->refine_rc, s->refine_dll_out_buf, n_dll,
                                  s->refine_rc_out_buf, s->refine_rc_out_cap);
  if (n_rc)
    {
      /* The whole period went in, so a block is tested on its last sample. */
      if (s->tlm)
        for (size_t k = 0; k < n_rc; k++)
          s->refine_place[k] = adr_tlm_place (s, t0 + (double)(s->tsamps - 1));
      dp_tlm_event_block (s->ca->tlm.ctx, &s->ca->tlm.dwell, 0,
                          s->refine_place);
      dp_carrier_acq_steps (s->ca, s->refine_rc_out_buf, n_rc);
    }
  if (s->tlm)
    for (size_t e = 0; e < ep.n_closed; e++)
      adr_epoch_report (
          s, &ep, e,
          t0 + (double)s->refine_at[(e + 1) * s->refine_segments - 1]);
}

/* The refine has decided: the fine hand-over's dwell is in, counted in code
 * periods; or, where that is off, CarrierAcquisition's estimate is ready or it
 * has given up at its block cap. The one test both the period loop below and
 * steps() ask, so the loop stops exactly where steps() hands over. */
static int
adr_refine_decided (const dp_async_dsss_receiver_state_t *s)
{
  if (s->fine_on)
    return s->refine_periods >= s->refine_dwell_periods;
  const dp_carrier_acq_state_t *ca = s->ca;
  const size_t cap = ca->sequential ? ca->max_n_blocks : ca->dwell_target;
  return ca->ready || ca->n_blocks >= cap;
}

int
dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state)
{
  return adr_refine_decided (state);
}

/* The live chain's first sample, counted from the hand-off, once the refine
 * has decided: the first at or past the dwell that is a whole number of code
 * periods. A whole period is zero net code phase on the nominal clock, so the
 * phase there is the hand-off's plus the dilation (adr_handover_phase()); any
 * other start is misaligned from its first sample. The period, code_len * spc
 * samples, need not be whole, and the phase carries what its fraction leaves.
 *
 * The fine hand-over counts the dwell in periods. CarrierAcquisition counts
 * blocks behind a RateConverter, which has no exact correspondence to raw
 * samples, so there it is the blocks' time (refine_n_fft samples a block, not
 * `ca->nfft`, the padded transform). */
static uint64_t
adr_refine_start (const dp_async_dsss_receiver_state_t *s)
{
  const double period = (double)s->code_len * s->spc;
  if (s->fine_on)
    return (uint64_t)ceil ((double)s->refine_dwell_periods * period - 1e-9);
  const double elapsed_s
      = (double)s->ca->n_blocks * (double)s->refine_n_fft
        / ((double)s->refine_samples_per_symbol * s->symbol_rate);
  const double dwell
      = (double)llround (elapsed_s * s->chip_rate * (double)s->spc);
  return (uint64_t)ceil (ceil (dwell / period - 1e-9) * period - 1e-9);
}

/* Keep a refine call's input in the hand-over's ring: its last
 * refine_hist_cap samples at most, so one bounded copy a call. */
static void
adr_refine_hist_push (dp_async_dsss_receiver_state_t *s,
                      const float _Complex *x, size_t x_len)
{
  const size_t cap = s->refine_hist_cap;
  if (x_len >= cap)
    {
      memcpy (s->refine_hist, x + x_len - cap, cap * sizeof *x);
      s->refine_hist_head = 0;
      s->refine_hist_len  = cap;
      return;
    }
  const size_t first
      = cap - s->refine_hist_head < x_len ? cap - s->refine_hist_head : x_len;
  memcpy (s->refine_hist + s->refine_hist_head, x, first * sizeof *x);
  memcpy (s->refine_hist, x + first, (x_len - first) * sizeof *x);
  s->refine_hist_head = (s->refine_hist_head + x_len) % cap;
  s->refine_hist_len
      = s->refine_hist_len + x_len < cap ? s->refine_hist_len + x_len : cap;
}

/* The ring's newest @p n samples, oldest first, into @p dst (n <= len). */
static void
adr_refine_hist_tail (const dp_async_dsss_receiver_state_t *s,
                      float _Complex *dst, size_t n)
{
  const size_t cap   = s->refine_hist_cap;
  const size_t start = (s->refine_hist_head + cap - n) % cap;
  const size_t first = cap - start < n ? cap - start : n;
  memcpy (dst, s->refine_hist + start, first * sizeof *dst);
  memcpy (dst + first, s->refine_hist, (n - first) * sizeof *dst);
}

/* Refine-stage entry point: buffer raw samples into whole `tsamps`-sample
 * periods (the shared car_carry_buf -- refine and track never run
 * concurrently) and run adr_refine_period() on each complete one, up to
 * the period the refine decides in. The rest of the call is the tracking
 * chain's: steps() feeds it the tail, so folding it here too would pay for
 * those samples twice (#2395). Returns how many of x the refine took: all
 * of them until it decides, up to the end of the period it decides in on
 * that call, and none after. */
static size_t
adr_process_refine (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
                    size_t x_len)
{
  size_t pos = 0;
  /* x[0] on the input clock, as adr_track_chain() counts it. */
  const double x0 = (double)(s->samples_in - x_len);

  if (s->car_carry_len > 0)
    {
      size_t       need = s->tsamps - s->car_carry_len;
      size_t       take = (need <= x_len) ? need : x_len;
      const double t0   = x0 - (double)s->car_carry_len;
      memcpy (s->car_carry_buf + s->car_carry_len, x, take * sizeof (*x));
      s->car_carry_len += take;
      pos = take;
      if (s->car_carry_len < s->tsamps)
        return pos;
      adr_refine_period (s, s->car_carry_buf, t0);
      s->refine_periods++;
      s->car_carry_len = 0;
    }

  while (pos + s->tsamps <= x_len && !adr_refine_decided (s))
    {
      adr_refine_period (s, x + pos, x0 + (double)pos);
      s->refine_periods++;
      pos += s->tsamps;
    }

  /* Decided: the rest of x is the tracking chain's tail, which steps()
     feeds it, and the track rebuild clears this buffer. Buffering it here
     would also overrun car_carry_buf, which holds at most one period: only
     a loop that consumed every whole period leaves less than one. */
  if (adr_refine_decided (s))
    {
      s->car_carry_len = 0;
      return pos;
    }
  size_t leftover = x_len - pos;
  if (leftover > 0)
    memcpy (s->car_carry_buf, x + pos, leftover * sizeof (*x));
  s->car_carry_len = leftover;
  return x_len;
}

/* One carrier-wiped code period through the Dll -> at most ONE
 * dp_carrier_nda_update() a period, on the period's code-period window (the
 * coherent sum the look-back picked, dp_dll_get_window_sum()): the M = 2
 * error removes the data with no sign decision, and the window does not
 * span a data transition. It runs PRE-despread, so despreading stays coherent:
 * the "unfreeze and track" step of coarse -> freeze -> refine -> track.
 * The Dll's emitted partials are the despread symbol stream this object
 * hands to RateConverter/MpskReceiver; they go to dll_out (capacity
 * max_out), and the count is returned. */
static size_t
adr_track_period (dp_async_dsss_receiver_state_t *s,
                  const float _Complex *period, double t0,
                  float _Complex *dll_out, size_t max_out, adr_epochs_t *ep)
{
  /* The coast (#1271). Once locked in this stint, BOTH flags down means
     the emitter is gone or faded, and both loops hold what they settled
     on with both flags up, their lock detectors still looking; one flag
     down is a degrade and the loops run. Left running on noise, a
     departed receiver's Dll free-runs at whatever its filter holds
     (measured: up to 90 chips per second), sweeps through every live
     emitter's code phase and can capture one that crosses slowly enough,
     its code flag then flickering on a neighbour and restarting the
     release clock for as long as it follows it. A genuine return lands
     on the held replica, lights a flag, and both loops run again on it;
     a neighbour that lights the code flag as it passes steers the loops
     for the blip and no more -- the hold point is marked with both flags
     up (the loops' hold_here()), so what a blip steers is dropped on
     re-entry (measured: a neighbour 2 kHz off crossing at 4 chips per
     second, 8-10 blips, no follow). Holding on ONE flag down was tried
     and measured wrong: two live emitters 475 Hz apart crossing at a chip
     per second degrade both receivers' symbol flags, and a code loop held
     through that cannot re-centre on its own emitter afterwards -- both
     flags then stay down for the rest of the watch, a false loss. Run,
     it rides the crossing out (code lock held in 5 of 6 trials). A
     strong neighbour that crosses slowly enough (at 415.1-B-1 and 10 dB, up
     to 2 kHz off; measurements 12.34) can lock the carrier, and to a
     receiver on its own that IS a return --
     the parallel controller, which knows that emitter is held, is where it
     is told apart (#1275). Before the first lock the loops must run: that is
     the pull-in. */
  const int code_up   = dp_dll_get_locked (s->dll),
            sym_up    = s->rx->l.car_lock.locked;
  int       code_mark = 0;
  if (code_up && sym_up)
    {
      s->had_lock = 1;
      dp_carrier_nda_hold_here (&s->car);
      /* With the carrier's aid the mark stays at the seed's, for good: the
         aid is the code's whole Doppler, so what the integrator holds is
         the loop's own swing or noise, and held through a dropout it walks
         the replica off (doppler#4086). A return is then pulled in from
         the seed's filter, with no rate in it.
         Without the aid only the integrator knows the clock, so the mark
         follows it from the first period with both flags up. Early in a lock
         the rate still swings, past a chip a second, and a dropout there is
         often lost; the seed's rate is no better, since it is off by all of
         the clock's offset (doppler#4090). */
      code_mark = s->carrier_freq_hz <= 0.0;
      if (code_mark)
        dp_dll_hold_here (s->dll);
    }
  const int car_coast = s->had_lock && !code_up && !sym_up;
  /* The error and the lock statistic begin to report again. */
  if (s->car.coast && !car_coast)
    dp_tlm_event_ask (s->car.tlm.ctx, &s->car.tlm.update);
  dp_carrier_nda_set_coast (&s->car, car_coast);
  dp_dll_set_coast (s->dll, car_coast);
  const unsigned flags = (s->had_lock != 0) | car_coast << 1 | code_mark << 2
                         | (s->ref_known != 0) << 3;
  if (s->tlm && s->tlm_coast >= 0
      && adr_tlm_wanted (s, &s->tlm_period, t0, flags == s->tlm_flags))
    {
      s->tlm_flags = flags;
      const int32_t id[4]
          = { s->tlm_had_lock, s->tlm_coast, s->tlm_hold, s->tlm_pol_known };
      const double v[4] = { (double)s->had_lock, (double)car_coast,
                            (double)code_mark, (double)s->ref_known };
      adr_tlm_record (s, &s->tlm_period, t0, id, v, 4);
    }
  /* The period's wipe-off, at the loop's last command. */
  dp_carrier_nda_wipeoff_block (&s->car, period, s->tsamps, s->car_wiped_buf);
  dp_tlm_event_block (s->dll->tlm.ctx, &s->dll->tlm.epoch,
                      adr_tlm_place (s, t0), NULL);
  dp_tlm_event_block (s->dll->tlm.steer_ctx, &s->dll->tlm.steer,
                      adr_tlm_place (s, t0), NULL);
  size_t n_out
      = dp__dll_steps_at (s->dll, s->car_wiped_buf, s->tsamps, dll_out,
                          s->tlm ? s->track_at : NULL, max_out);
  /* What the carrier's loop reports this period is on the sample its window
     was closed by: the last partial's. */
  if (n_out > 0 && s->car.tlm.ctx)
    {
      dp_tlm_event_block (
          s->car.tlm.ctx, &s->car.tlm.update,
          adr_tlm_place (s, t0 + (double)s->track_at[n_out - 1]), NULL);
      dp_tlm_event_take (s->car.tlm.ctx, &s->car.tlm.update, 1);
    }
  *ep = adr_epochs (s->dll, t0, n_out);
  adr_strobe_partials (s, ep, n_out);
  /* The Dll emits nothing until an epoch closes, then that epoch's dumps
     (or, with one segment, one output), so n_out > 0 is exactly "a new
     window sum exists" (dll_core.c's epoch close). A block that closes two
     epochs updates once, on the later sum. */
  const int update = n_out > 0 && !car_coast;
  if (update)
    {
      /* The carrier loop's update: the one coherent sum over the
         code-period window the Dll's look-back picked this period
         (dp_dll_get_window_sum()), a transition-free window whenever a
         symbol is at least a code period, which create() requires. Its
         M = 2 error Im(w^2) removes the BPSK data (d^2 = 1) with no sign
         decision, and is divided by the window's signal power: the
         running average of |w|^2 less the Dll's noise on the window
         sum's scale (dp_dll_get_window_noise()). The lock's ratio of sums
         is formed on the same w. */
      dp_carrier_nda_update (&s->car, dp_dll_get_window_sum (s->dll),
                             dp_dll_get_window_noise (s->dll));
      /* dp_carrier_nda_update() emits nothing: the composing caller flushes
         the loop's probes once per update. */
      if (s->car.tlm.ctx)
        dp_carrier_nda_tlm_flush (&s->car);
    }
  else
    {
      /* No update this period (a coast, or no epoch closed): the next
         period's wipe runs on the integrator, not on a repeat of the last
         update's proportional step. */
      dp_carrier_nda_hold (&s->car);
      /* A coasting loop still says what it holds, once an epoch as it does
         running. Its error and its lock statistic are not measured, so they
         are not reported. */
      if (n_out > 0 && s->car.tlm.ctx)
        {
          const int32_t id[2] = { s->car.tlm.id_freq, s->car.tlm.id_locked };
          const double  v[2]  = { dp_carrier_nda_get_norm_freq (&s->car),
                                  (double)s->car.lockdet.locked };
          const size_t  on    = 0;
          dp_tlm_events (s->car.tlm.ctx, &s->car.tlm.update, id, 2, &on, v, 1);
        }
    }
  /* Continuous carrier->code aiding: the pre-despread loop has the full
     carrier offset, so the code NCO's rate bias is refreshed from it every
     period, a coast's too: at third order the held carrier goes on moving at
     its rate, and a code left behind it drifts by half that rate times the
     time squared. It applies at the next period boundary (dp_dll_set_rate_aid
     only stores the field). Off when carrier_freq_hz == 0. */
  if (s->carrier_freq_hz > 0.0)
    dp_dll_set_rate_aid (s->dll, dp_carrier_nda_get_norm_freq (&s->car)
                                     * (s->chip_rate * (double)s->spc)
                                     / s->carrier_freq_hz);
  return n_out;
}

/* The estimate just made, fine_hz and fine_snr_db, of @p n sums, and the
   threshold it had to pass: all on the last sample of the dwell, which the
   refine's own counts say, so a restore between the two loses nothing. */
static void
adr_estimate_record (const dp_async_dsss_receiver_state_t *s, size_t n,
                     double thr)
{
  const int32_t id[4]
      = { s->tlm_fine_hz, s->tlm_fine_snr, s->tlm_fine_n, s->tlm_fine_thr };
  const double   v[4]  = { s->fine_hz, s->fine_snr_db, (double)n, thr };
  const uint64_t first = s->samples_in - s->refine_samples_fed;
  const uint64_t taken = s->refine_periods * (uint64_t)s->tsamps;
  adr_tlm_record (s, &s->tlm_estimate, (double)(first + taken - 1), id, v, 4);
}

/* The code lock's newest reading of the C/N0, dB-Hz: the probe's number and
 * the getter's. */
static double
adr_cn0_now (const dp_async_dsss_receiver_state_t *s)
{
  const double fs = s->chip_rate * (double)s->spc;
  /* No signal has no level in dB: 1 Hz stands for it. */
  const double snr = fmax (dp_dll_get_sample_snr (s->dll), 1.0 / fs);
  return dp_det_snr_to_cn0 (sqrt (snr), fs);
}

/* What the tracking Dll made of one period, its @p n_dll dumps in
 * track_dll_out_buf: the refine's sums, on the samples they closed on, and,
 * where the code lock has decided, the C/N0. */
static void
adr_despread_records (dp_async_dsss_receiver_state_t *s, size_t n_dll,
                      double t0)
{
  if (s->tlm_desp_i < 0)
    return;
  const size_t f   = s->fine_on ? (size_t)s->fine.k : 0;
  const size_t k   = f && s->segments % f == 0 ? f : s->segments;
  const size_t grp = s->segments / k;
  for (size_t i = 0; i + grp <= n_dll; i += grp)
    {
      const double on = t0 + (double)s->track_at[i + grp - 1];
      if (!adr_tlm_wanted (s, &s->tlm_desp, on, 1))
        continue;
      float _Complex z = 0.0f;
      for (size_t j = 0; j < grp; j++)
        z += s->track_dll_out_buf[i + j];
      const int32_t id[2] = { s->tlm_desp_i, s->tlm_desp_q };
      const double  v[2]  = { (double)crealf (z) / (double)grp,
                              (double)cimagf (z) / (double)grp };
      adr_tlm_record (s, &s->tlm_desp, on, id, v, 2);
    }
  const uint64_t decided = dp_dll_get_lock_decisions (s->dll);
  if (n_dll == 0 || decided == s->cn0_seen)
    return;
  s->cn0_seen     = decided;
  const double on = t0 + (double)s->track_at[n_dll - 1];
  if (!adr_tlm_wanted (s, &s->tlm_decided, on, 1))
    return;
  const double cn0 = adr_cn0_now (s);
  adr_tlm_record (s, &s->tlm_decided, on, &s->tlm_cn0, &cn0, 1);
}

/* One carrier-wiped code period through the live chain: the Dll's
 * partials, resampled to MpskReceiver's rate, demodulated into `out`. Every
 * stage streams (state carries across calls), so running the chain a period
 * at a time is the same computation as a block at a time -- and it is what
 * lets the scratch be sized once per build instead of per push (#1192).
 * Returns the symbols written. */
static size_t
adr_track_period_chain (dp_async_dsss_receiver_state_t *s,
                        const float _Complex *period, double t0,
                        float _Complex *out, double *at, size_t max_out)
{
  adr_epochs_t ep;
  adr_status_upto (s, t0 + (double)s->tsamps, t0, 0);
  if (s->tlm)
    adr_epoch_begin (s, t0);
  size_t n_dll = adr_track_period (s, period, t0, s->track_dll_out_buf,
                                   s->track_dll_out_cap, &ep);
  if (s->tlm)
    adr_despread_records (s, n_dll, t0);
  /* One partial at a time: what comes out belongs to the partial that went
     in, which is how a symbol knows the input it was observed on. */
  size_t n_rc = 0;
  for (size_t i = 0; i < n_dll; i++)
    {
      const size_t to
          = n_rc
            + dp_RateConverter_execute (s->rc, s->track_dll_out_buf + i, 1,
                                        s->track_rc_out_buf + n_rc,
                                        s->track_rc_out_cap - n_rc);
      if (s->tlm)
        for (size_t j = n_rc; j < to; j++)
          s->track_place[j] = adr_tlm_place (s, t0 + (double)s->track_at[i]);
      n_rc = to;
    }
  const uint64_t m0 = s->strobes->rc_out;
  s->strobes->rc_out += n_rc;
  /* The whole period at once. What the demodulator reports is placed by the
     partial each of its inputs came from. Each symbol's own place is on the
     demodulator's input (map 1), carried onto the receiver's below (maps 2
     and 3). */
  if (s->tlm && n_rc)
    dp_tlm_event_block (s->rx->l.tlm.ctx, &s->rx->l.tlm.symbol, 0,
                        s->track_place);
  const size_t n = dp__mpsk_receiver_steps_at (s->rx, s->track_rc_out_buf,
                                               n_rc, out, at, max_out);
  (void)dp_ratesync_loop_settle (&s->rx->l.timing, out, n, (int)s->car.coast);
  /* Last, so it closes the group of records the period's stages emitted. */
  if (s->tlm)
    for (size_t e = 0; e < ep.n_closed; e++)
      adr_epoch_report (s, &ep, e,
                        t0 + (double)s->track_at[(e + 1) * s->segments - 1]);
  for (size_t k = 0; k < n; k++)
    at[k] = adr_strobe_time (s, (double)m0 + at[k]);
  return n;
}

static void adr_ref_period (dp_async_dsss_receiver_state_t *s,
                            float _Complex *out, size_t n_out, int held);

/* The release rule of async-dsss-receiver.md section 10, run once a code
 * period on the flags as it left them: both lock flags down, without a
 * break, for longer than the hold time means the emitter is gone. One flag
 * down is a degrade and leaves the clock alone; either flag up restarts it.
 * With reacquire the rule is symbol lock alone, and the release goes back to
 * searching instead of parking the receiver in lost. Returns 1 when the
 * signal is to be let go.
 *
 * Once a period and not once a call, so that it does not depend on how the
 * input was cut: read at a call's end and counted by the call's length, a
 * call of a second let a good signal go for one low look at its end. */
static int
adr_release_clock (dp_async_dsss_receiver_state_t *s)
{
  if (s->fade_hold_samples == 0)
    return 0;
  if (s->rx->l.car_lock.locked
      || (!s->reacquire && dp_dll_get_locked (s->dll)))
    {
      s->both_down_samples = 0;
      return 0;
    }
  s->both_down_samples += s->tsamps;
  return s->both_down_samples > adr_release_limit (s);
}

/* Track over x, a code period at a time. *used is what it took of x: all of
 * it, or up to the period that let the signal go, with *gone set. */
static size_t
adr_track_chain (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
                 size_t x_len, float _Complex *out, size_t max_out,
                 size_t *used, int *gone)
{
  size_t emitted = 0;
  size_t pos     = 0;
  /* x[0] on the input clock: every tail this runs on ends where the call's
     input does (adr_steps_call()). */
  const double x0 = (double)(s->samples_in - x_len);
  double      *at = adr_strobe_room (s, max_out);

  if (s->car_carry_len > 0)
    {
      size_t       need = s->tsamps - s->car_carry_len;
      size_t       take = (need <= x_len) ? need : x_len;
      const double t0   = x0 - (double)s->car_carry_len;
      memcpy (s->car_carry_buf + s->car_carry_len, x, take * sizeof (*x));
      s->car_carry_len += take;
      pos   = take;
      *used = take;
      if (s->car_carry_len < s->tsamps)
        return 0;
      const int held = s->rx->l.car_lock.locked;
      emitted
          = adr_track_period_chain (s, s->car_carry_buf, t0, out, at, max_out);
      (void)adr_frames_push (s, out, at, emitted, INFINITY);
      adr_ref_period (s, out, emitted, held);
      s->car_carry_len = 0;
      *gone            = adr_release_clock (s);
    }

  while (!*gone && pos + s->tsamps <= x_len)
    {
      const int    held = s->rx->l.car_lock.locked;
      const size_t n    = adr_track_period_chain (s, x + pos, x0 + (double)pos,
                                                  out + emitted, at + emitted,
                                                  max_out - emitted);
      (void)adr_frames_push (s, out + emitted, at + emitted, n, INFINITY);
      adr_ref_period (s, out + emitted, n, held);
      emitted += n;
      pos += s->tsamps;
      *gone = adr_release_clock (s);
    }

  /* Let go: what is left of x is the next state's. */
  const size_t leftover = *gone ? 0 : x_len - pos;
  if (leftover > 0)
    memcpy (s->car_carry_buf, x + pos, leftover * sizeof (*x));
  s->car_carry_len = leftover;
  *used            = pos + leftover;

  for (size_t i = 0; i < emitted; i++)
    at[i] -= (double)s->call_in0;
  s->strobes->at_n += emitted;
  return emitted;
}

static size_t adr_chain_bound (const dp_async_dsss_receiver_state_t *s,
                               size_t                                x_len);

/* The symbols the chain still holds, into the frames: zeros go in behind the
 * input until a symbol comes out that lies past its end. They are no input,
 * so samples_in stands, and the release clock and the reference do not run.
 *
 * A chain fed NaN may give no symbol at all. No strobe's content lies further
 * back than the ring reaches (adr_strobe_build()), so that many partials
 * bring out all there is. */
static void
adr_drain (dp_async_dsss_receiver_state_t *s)
{
  const double    end  = (double)s->samples_in;
  const size_t    room = adr_chain_bound (s, s->tsamps);
  float _Complex *out  = dp_xmallocn (room, sizeof *out);
  double         *at   = adr_strobe_room (s, room);
  float _Complex *in   = s->car_carry_buf; /* what of a period has come */
  memset (in + s->car_carry_len, 0,
          (s->tsamps - s->car_carry_len) * sizeof *in);
  double t0   = end - (double)s->car_carry_len;
  int    past = 0;
  for (size_t fed = 0; !past && fed <= s->strobes->cap; fed += s->segments)
    {
      const size_t n = adr_track_period_chain (s, in, t0, out, at, room);
      past           = adr_frames_push (s, out, at, n, end);
      t0 += (double)s->tsamps;
      memset (in, 0, s->tsamps * sizeof *in);
    }
  s->car_carry_len   = 0;
  s->strobes->wrap_t = NAN; /* the last one lies past the input's end */
  free (out);
}

/* Restart the search: drain the engine, and owe its next dwell a start on
 * the block grid (adr_align_skip()). Every path back to a fresh search
 * comes through here, so no dwell starts off the grid. */
static void
adr_restart_search (dp_async_dsss_receiver_state_t *s, uint64_t at)
{
  dp_correlator_reset (s->acq);
  s->align_pending = true;
  /* The search's resampler restarts with it, at input index @p at (the
     next sample the search will see), so its timebase maps back from
     there. */
  if (s->srch_rs)
    dp_resamp_reset (s->srch_rs);
  s->srch_origin   = at;
  s->srch_n        = 0;
  s->srch_hist_len = 0;
}

/* The last srch_hist_cap input samples, kept across calls while searching
   (the hand-off reaches back into them, adr_steps()). */
static void
adr_hist_push (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
               size_t x_len)
{
  const size_t cap = s->srch_hist_cap;
  if (cap == 0)
    return;
  if (x_len >= cap)
    {
      memcpy (s->srch_hist, x + x_len - cap, cap * sizeof *x);
      s->srch_hist_len = cap;
      return;
    }
  const size_t keep
      = s->srch_hist_len + x_len > cap ? cap - x_len : s->srch_hist_len;
  memmove (s->srch_hist, s->srch_hist + s->srch_hist_len - keep,
           keep * sizeof *x);
  memcpy (s->srch_hist + keep, x, x_len * sizeof *x);
  s->srch_hist_len = keep + x_len;
}

/* The search timebase's index of search sample `n` past the resampler's
   origin: the origin in search samples plus n. The block grid the dwells
   align to is counted in it, so every receiver fed the same stream from
   create shares it. At the search rate already it is the input index. */
static uint64_t
adr_search_index (const dp_async_dsss_receiver_state_t *s, uint64_t n)
{
  return (uint64_t)llround ((double)s->srch_origin * s->srch_ratio) + n;
}

/* The input index (fractional) search sample `n` past the origin carries:
   resamp's own contract, `origin + n / ratio - delay`. */
static double
adr_search_to_input (const dp_async_dsss_receiver_state_t *s, uint64_t n)
{
  if (!s->srch_rs)
    return (double)(s->srch_origin + n);
  return (double)s->srch_origin + (double)n / s->srch_ratio
         - dp_resamp_get_execute_delay (s->srch_rs);
}

/* Of an @p x_len-sample tail ending at samples_in, how many to discard so
 * the engine's next sample is a multiple of one block, `coherent_bins *
 * code_bins` search samples, counted in the search timebase
 * (adr_search_index()). All of them while the boundary is
 * past the tail; the debt is paid when it is reached. */
static uint64_t
adr_align_owed (const dp_async_dsss_receiver_state_t *s)
{
  const uint64_t block
      = (uint64_t)s->acq->search->coherent_bins * s->acq->search->code_bins;
  const uint64_t pos = adr_search_index (s, s->srch_n);
  /* The first boundary past the resampler's start-up: the search samples
     before srch_warm carry the filter's transient (input before the
     restart is zeros to it), so a dwell starting in them would see a
     weaker signal than every later one. 0 at the search rate, where this
     is the next boundary at or after pos, as it always was. */
  const uint64_t ready  = adr_search_index (s, s->srch_warm);
  const uint64_t from   = ready > pos ? ready : pos;
  const uint64_t target = (from + block - 1) / block * block;
  return target - pos;
}

static size_t
adr_align_skip (dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  const uint64_t owed = adr_align_owed (s);
  if (owed > (uint64_t)x_len)
    return x_len;
  s->align_pending = false;
  return (size_t)owed;
}

/* One signal's code phase: the one key, dp_correlator_same_code_phase()
 * (correlation_core.h), which the pool's duplicate test calls too; here
 * over the receiver's own code length. */
static int
adr_same_code_phase (double a, double b, size_t code_len)
{
  return dp_correlator_same_code_phase (a, b, (double)code_len);
}

/* A dwell's peak list, strongest first, to the one this receiver takes.
 * Three rules, in order, then the survivors are counted to `rank`:
 *
 * 1. In the zone of a stronger peak (a neighbouring cell, or the same
 *    emitter in a neighbouring tile): that emitter, not a second one.
 * 2. Within reach of the stronger emitters' sidelobes: one emitter's list
 *    also holds its code's Doppler-offset sidelobes, up to dsl below it and
 *    hundreds of chips from its lag, where rule 1 cannot reach (design
 *    acq-surface.md §8). A peak is a second emitter only if its statistic
 *    exceeds what the stronger emitters' sidelobes can read AT ITS CELL by
 *    more than the detector's own gate. Noise riding on a sidelobe lifts
 *    it by no more than the noise's own magnitude, so a sidelobe passes
 *    only when that noise alone would have cleared the gate: the
 *    false-alarm rate the search already runs at. The bound
 *    (adr_sidelobe_bound()) is per cell: each stronger emitter's
 *    statistic on its own lag (dp_correlator_hit_t::test_stat_peak: the
 * straddle between two lag columns put back, since its sidelobes keep their
 *    level) times the code's cross-ambiguity from that emitter to this
 *    cell (dp_correlator_sidelobe_ratio()), which is dsl only at the worst
 * cells. Bounded by dsl everywhere, an emitter at the design floor was never
 *    taken beside any stronger one its sidelobes could reach.
 * 3. In an excluded zone: another receiver's signal. It is still an
 *    emitter, so it still counts in rule 2's bound.
 *
 * 1 and the hand-off in @p pick, or 0 when the list holds no peak at this
 * rank. */
/* Rule 2's bound at the cell of @p cand: what the stronger emitters'
 * sidelobes can read there, as a statistic (doppler#2554), each one its
 * on-lag statistic times its cross-ambiguity to this cell.
 *
 * Combining them: an emitter's Doppler-offset sidelobes land on its own
 * Doppler row in every other tile, f + k f_E: the slow-time transform resolves
 * the same phase advance per epoch in each tile (design acq-surface.md §8). On
 * a deep block (D > 1) over a code-only window those cells are fixed, so two
 * emitters on one row (modulo f_E) can stack their sidelobes on one cell
 * and the bound sums them. "One row" is the candidate's row and both its
 * neighbours: two emitters a few Hz apart quantize to ADJACENT rows, and
 * a cell their sidelobes stack on sits on one parent's row and a row from
 * the other (doppler#2556, review 5630995725), so half a row each side
 * dropped that parent. Summed over every emitter regardless of row, the
 * bound narrowed the near-far range with each emitter on the air. Off the row,
 * an emitter's sidelobe is down by the slow-time leakage as well, so the
 * strongest one bounds it.
 *
 * On a one-epoch search (D = 1) a native row is a whole tile, so rows
 * cannot be told apart, and the sum would read every emitter as stacked.
 * Measured there, two equal emitters on one carrier did not stack past the
 * gate under the strongest alone, while the sum left a true emitter 10 dB
 * below the strongest of six untaken (both on doppler#2554), so the
 * strongest alone bounds it. */
static double
adr_sidelobe_bound (const double *stat, const double *ratio, const bool *row,
                    size_t n, bool deep)
{
  double strongest = 0.0, on_row = 0.0;
  for (size_t j = 0; j < n; j++)
    {
      /* what emitter j's sidelobe can read at this cell */
      const double v = stat[j] * ratio[j];
      strongest      = fmax (strongest, v);
      if (row[j])
        on_row += v;
    }
  return deep ? fmax (strongest, on_row) : strongest;
}

/* The bound only grows with a ratio, and that is what this rests on. An
 * emitter's exact ratio (dp_correlator_sidelobe_ratio()) costs a row of
 * transforms when its cell has moved since it was last read, and the verdict
 * seldom turns on one. So each ratio starts as an interval, from the floor to
 * its ceiling (dp__search_sidelobe_ceiling()): the bound only grows with a
 * ratio, so a candidate dropped at every floor, or kept at every ceiling, has
 * its verdict. Between the two, the interval that weighs most is made exact
 * and the question asked again; with every one exact it is the rule itself,
 * so the verdict is always the rule's. */
bool
dp__async_dsss_receiver_is_sidelobe (const dp_async_dsss_receiver_state_t *s,
                                     const dp_correlator_hit_t        *cand,
                                     const dp_correlator_hit_t *const *em,
                                     const double *stat, size_t n, double gate)
{
  const double fe    = s->acq->search->chip_rate / (double)s->code_len;
  const double reach = 1.5 * s->acq->search->doppler_res_hz;
  const double f_c   = dp_correlator_bin_doppler_hz (s->acq, cand->row);
  const double test  = (double)cand->test_stat;
  const bool   deep  = s->acq->search->coherent_bins > 1;
  /* On a deep block the per-cell ambiguity is not yet the whole story: with
     data inside the block, a strong emitter's own data splatter adds to a
     cell, and a cell was measured at 0.134 of the emitter's peak where its
     ambiguity at that lag tops out at 0.116 over every Doppler offset. The
     code's worst sidelobe (dsl, 0.142 there) covers it, so a deep block
     keeps it as a floor until the splatter is modelled (doppler#2730). */
  const double floor_ratio
      = deep ? pow (10.0, dp_correlator_dsl_db (s->acq) / 20.0) : 0.0;
  double lo[DP_ASYNC_DSSS_RX_MAX_PEAKS], hi[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  bool   row[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  for (size_t j = 0; j < n; j++)
    {
      double d
          = fmod (f_c - dp_correlator_bin_doppler_hz (s->acq, em[j]->row), fe);
      d      = d < 0.0 ? d + fe : d;
      row[j] = fmin (d, fe - d) <= reach;
      lo[j]  = floor_ratio;
    }
  if (test - adr_sidelobe_bound (stat, lo, row, n, deep) <= gate)
    return true;
  for (size_t j = 0; j < n; j++)
    hi[j] = fmax (floor_ratio,
                  dp__search_sidelobe_ceiling (s->acq, em[j], cand));
  for (;;)
    {
      if (!(test - adr_sidelobe_bound (stat, hi, row, n, deep) <= gate))
        return false;
      size_t open = n;
      double most = 0.0;
      for (size_t j = 0; j < n; j++)
        if (stat[j] * (hi[j] - lo[j]) > most)
          {
            most = stat[j] * (hi[j] - lo[j]);
            open = j;
          }
      if (open == n)
        return true; /* every ratio is exact */
      lo[open] = hi[open] = fmax (
          floor_ratio, dp_correlator_sidelobe_ratio (s->acq, em[open], cand));
      if (test - adr_sidelobe_bound (stat, lo, row, n, deep) <= gate)
        return true;
    }
}

static int
adr_pick (const dp_async_dsss_receiver_state_t *s,
          const dp_correlator_hit_t *hits, size_t n_hits, double shift,
          dp_correlator_handoff_t *pick)
{
  const double gate = dp_correlator_gate_stat (s->acq);
  double       seen[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  /* The emitters so far, strongest first: statistic and Doppler. */
  double                     em_stat[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  const dp_correlator_hit_t *em_hit[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  size_t                     n_seen = 0, n_kept = 0, n_em = 0;
  for (size_t i = 0; i < n_hits; i++)
    {
      dp_correlator_handoff_t ho;
      dp_correlator_build_handoff (s->acq, &hits[i], s->code_len, &ho);
      /* Carried to the hand-off sample (adr_steps()): every phase this
         compares -- the others in the dwell, the exclusions a controller
         read off receivers fed the same stream -- is a phase at that
         sample, so the hit's is too. 0 at the search rate. */
      if (shift != 0.0)
        {
          double g = shift;
          if (s->carrier_freq_hz > 0.0)
            g *= 1.0 + ho.doppler_hz_est / s->carrier_freq_hz;
          ho.chip_phase = dp_fmod_pos (ho.chip_phase + g, (double)s->code_len);
        }
      int drop = 0;
      for (size_t j = 0; j < n_seen && !drop; j++)
        drop = adr_same_code_phase (ho.chip_phase, seen[j], s->code_len);
      seen[n_seen++] = ho.chip_phase;
      if (drop
          || dp__async_dsss_receiver_is_sidelobe (s, &hits[i], em_hit, em_stat,
                                                  n_em, gate))
        continue;
      /* An emitter's sidelobes keep their level when its own peak falls
         between two lag columns, so the bound they set is its statistic
         on its own lag (dp_correlator_hit_t::test_stat_peak), not as read:
         else a strong emitter's straddle lets its sidelobe pass for a second
         emitter, by more the stronger it is. */
      em_stat[n_em]  = (double)hits[i].test_stat_peak;
      em_hit[n_em++] = &hits[i];
      for (size_t j = 0; j < s->n_excl && !drop; j++)
        drop = adr_same_code_phase (ho.chip_phase, s->excl[j], s->code_len);
      if (drop)
        continue;
      if (n_kept++ == s->rank)
        {
          *pick = ho;
          return 1;
        }
    }
  return 0;
}

/* The release rule's time in input samples: it is a time, and the input rate
   is the one clock every state of this object is fed at. Reacquire's release
   is its only way back to searching, so one that never fires would leave the
   receiver tracking a signal long gone; checked in samples because a time that
   rounds to none of them (1e-9 s) is the clock turned off
   (adr_release_clock()). */
static bool
adr_fade_hold_ok (double fade_hold_s, double sample_rate, bool reacquire,
                  uint64_t *samples)
{
  if (!(fade_hold_s >= 0.0) || !(fade_hold_s * sample_rate < 0x1p53))
    return false;
  *samples = (uint64_t)llround (fade_hold_s * sample_rate);
  return !(reacquire && *samples == 0);
}

/* One receiver, or NULL with the refusing rule's sentence at @p why. Both
   creates come here through adr_create(). With `asking` it is only asked
   whether there would be one: it has no estimator, whose first run can take
   seconds, and is for adr_create() to destroy. `pooled` is a pool's receiver:
   it never searches, so the search's memory is not used here
   (dp__search_warm()), and its carrier loop is second order whatever its rate.
 */
static dp_async_dsss_receiver_state_t *
adr_build (const uint8_t *code, size_t code_len, double chip_rate,
           double symbol_rate, double sample_rate, int m, double cn0_dbhz,
           double pfa, double pd, double doppler_uncertainty, size_t segments,
           size_t sps, int differential, double refine_max_error_db,
           size_t refine_samples_per_symbol, double refine_design_margin_db,
           size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
           size_t refine_max_n_blocks, double carrier_freq_hz,
           double fade_hold_s, bool reacquire,
           const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
           int max_errors, size_t target_errors, double conf, bool pooled,
           bool asking, const char **why)
{
  const char *order = dp_bpsk_only_why (m);
  if (why)
    *why = order;
  if (order)
    return NULL;
  /* With no frame there is nothing these could mean. */
  if (!frame
      && (max_errors >= 0
          || (target_errors != 0 && target_errors != DP_BER_TARGET_ERRORS)
          || (conf != 0.0 && conf != DP_BER_CONF)))
    {
      if (why)
        *why = "max_errors, target_errors and conf are for reading frames, "
               "and there is no frame (frame=None): leave them alone, or give "
               "the frame";
      return NULL;
    }
  /* What a caller leaves at 0 is worked out from what they gave. */
  if (sample_rate == 0.0 && chip_rate == 0.0)
    sample_rate = DP_CCSDS_415_FS;
  if (chip_rate == 0.0)
    {
      if (carrier_freq_hz == 0.0)
        {
          if (why)
            *why = "chip_rate 0 takes the CCSDS 415 one, 31/21216 of the "
                   "carrier: give carrier_freq_hz, or the chip rate";
          return NULL;
        }
      if (!(carrier_freq_hz > 0.0 && isfinite (carrier_freq_hz)))
        {
          (void)adr_refused (why,
                             "carrier_freq_hz is %g Hz and must be the "
                             "carrier's frequency, above 0: the chip "
                             "rate comes from it",
                             carrier_freq_hz);
          return NULL;
        }
      chip_rate = dp_ccsds_415_chip_rate (carrier_freq_hz);
    }
  const bool cn0_given = cn0_dbhz != 0.0;
  if (!cn0_given && symbol_rate > 0.0)
    cn0_dbhz = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, symbol_rate);
  /* The frame's gap is the code-only window. */
  const size_t gap         = frame ? dp_wfm_frame_desc_gap (frame) : 0;
  const double code_only_s = gap ? (double)gap / symbol_rate : 0.0;
  /* symbol_rate becomes the carrier estimator's sample rate, which PSD
     refuses unless finite: refused here, at create, because that estimator
     is built under dp_xnn mid-stream (adr_new_carrier_acq), where a NULL
     aborts.  The negated form also refuses a NaN. */
  /* A carrier the code is coupled to is 0 (none) or above half the sample
     rate: the searcher's hand-off and both chains divide a Doppler by it,
     and a tiny one sent that to inf and a seed phase to NaN, which aborted
     under dp_xnn (doppler#2103). */
  /* Samples a chip at the caller's rate: any value of at least one. The
     search runs at its own, smooth rate (below). */
  if (sample_rate == 0.0 && chip_rate > 0.0 && isfinite (chip_rate))
    sample_rate = 2.0 * chip_rate; /* the default: two samples a chip */
  if (!(chip_rate > 0.0 && isfinite (chip_rate)))
    {
      (void)adr_refused (why,
                         "chip_rate is %g chips/s and must be above 0, or "
                         "0 for the CCSDS 415 one",
                         chip_rate);
      return NULL;
    }
  if (!(sample_rate > 0.0 && isfinite (sample_rate)))
    {
      (void)adr_refused (why,
                         "sample_rate is %g samples/s and must be above "
                         "0, or 0 for the default",
                         sample_rate);
      return NULL;
    }
  const double spc = sample_rate / chip_rate;
  if (!(spc >= 1.0))
    {
      (void)adr_refused (why,
                         "sample_rate is %.6g samples/s, below the "
                         "chip_rate of %.6g chips/s: it needs at least "
                         "one sample a chip",
                         sample_rate, chip_rate);
      return NULL;
    }
  if (!code || code_len < 1)
    {
      (void)adr_refused (why, "code is empty and must have at least 2 chips");
      return NULL;
    }
  if (!(symbol_rate > 0.0 && isfinite (symbol_rate)))
    {
      (void)adr_refused (why,
                         "symbol_rate is %g symbols/s and must be above "
                         "0",
                         symbol_rate);
      return NULL;
    }
  {
    const struct
    {
      const char *name;
      size_t      given;
    } counts[] = { { "refine_samples_per_symbol", refine_samples_per_symbol },
                   { "refine_n_fft", refine_n_fft },
                   { "refine_zero_pad", refine_zero_pad } };
    for (size_t i = 0; i < sizeof counts / sizeof *counts; i++)
      if (counts[i].given < 1)
        {
          (void)adr_refused (why, "%s is 0 and must be at least 1",
                             counts[i].name);
          return NULL;
        }
  }
  if (!dp_correlator_carrier_freq_ok (carrier_freq_hz,
                                      chip_rate * (double)spc))
    {
      (void)adr_refused (why,
                         "carrier_freq_hz is %g Hz and must be 0 for "
                         "none, or above half the sample rate, %.6g Hz",
                         carrier_freq_hz, 0.5 * chip_rate * (double)spc);
      return NULL;
    }
  uint64_t fade_hold_samples = 0;
  if (!adr_fade_hold_ok (fade_hold_s, sample_rate, reacquire,
                         &fade_hold_samples))
    {
      if (fade_hold_s >= 0.0 && fade_hold_s * sample_rate < 1.0)
        (void)adr_refused (why,
                           "fade_hold_s is %g s and must be at least one "
                           "sample long with reacquire on: a receiver "
                           "that never lets go never searches again. "
                           "Give reacquire=False for one that holds "
                           "on for ever",
                           fade_hold_s);
      else
        (void)adr_refused (why,
                           "fade_hold_s is %g s and must be from 0 to "
                           "%.4g",
                           fade_hold_s, adr_round_down (0x1p53 / sample_rate));
      return NULL;
    }
  /* The carrier estimator built mid-stream under dp_xnn
     (adr_new_carrier_acq) refuses a pfa or pd outside (0, 1), so they are
     refused here, at create (doppler#2103). */
  if (!(pfa > 0.0 && pfa < 1.0) || !(pd > 0.0 && pd < 1.0))
    {
      const int is_pfa = !(pfa > 0.0 && pfa < 1.0);
      (void)adr_refused (why, "%s is %g and must be above 0 and below 1",
                         is_pfa ? "pfa" : "pd", is_pfa ? pfa : pd);
      return NULL;
    }
  /* The carrier error's code-period window holds only while a symbol is at
     least a code period: then some window of one period is free of
     transitions, which the look-back finds (dp_dll_get_window_sum()). */
  if (!(symbol_rate * (double)code_len <= chip_rate))
    {
      (void)adr_symbol_rate_refused (symbol_rate, chip_rate, code_len, why);
      return NULL;
    }
  /* The code-only window in whole epochs, design async-dsss-receiver.md §2.3:
     floor(W * chip_rate / sf) - 1 epochs fit at ANY chip phase, and under
     two (no window, or less than two epochs of one) is the epoch-by-epoch
     search. The engine refuses a bad doppler_rate itself; a window too
     long to count in epochs is refused here, before the cast. */
  const double window_epochs
      = floor (code_only_s * chip_rate / (double)code_len) - 1.0;
  if (!(window_epochs < 0x1p52))
    {
      (void)adr_symbol_rate_refused (symbol_rate, chip_rate, code_len, why);
      return NULL;
    }
  const size_t code_only_epochs
      = window_epochs > 1.0 ? (size_t)window_epochs : 1;
  /* Each Dll this receiver builds -- the refine collector and the tracker,
     both created mid-stream under dp_xnn -- meets the Dll's own domain now,
     so a configuration the Dll refuses (a 1-chip code, whose early and late
     taps would coincide) is refused here rather than aborting the process
     mid-stream, and so is a symbol period its aid would refuse
     (adr_track_chain_ok(), doppler#2103). */
  {
    const size_t refine_segments = dp_dll_lookback_segments (
        (size_t)floor ((double)code_len * spc + 1e-9), refine_max_error_db);
    if (!adr_code_loop_ok (code_len, spc, DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING,
                           refine_segments, why)
        || !adr_track_chain_ok (code_len, chip_rate, symbol_rate, segments,
                                sps, spc, why))
      return NULL;
  }

  /* The carrier loop, from the design C/N0 alone, decided before anything
     is built: its bandwidth by the loop-SNR rule
     (dp_async_dsss_receiver_carrier_bn()), its update SNR and its block
     lock's non-coherent count
     (dp_async_dsss_receiver_carrier_lock_n_noncoh()). A design C/N0 whose
     update SNR is not finite and positive (an absurd finite cn0_dbhz overflows
     or underflows it), whose rule bandwidth the loop filter refuses, or at
     which no block up to DP_CARRIER_NDA_BLOCK_MAX_LEN reaches
     DP_ASYNC_DSSS_RX_CAR_LOCK_PD against DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, builds
     no receiver: the receiver chooses the lock's rates, so it does not accept
     an unsized flag (carrier_nda's own EMA lock stays that object's
     default). Refused here, before the search is sized, so a refused
     design is refused at once. */
  const double car_bn
      = dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len);
  const double car_gamma = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  if (!(isfinite (car_gamma) && car_gamma > 0.0)
      || !dp_loop_filter_params_ok (car_bn, 0.707, 1.0))
    {
      if (cn0_given)
        (void)adr_refused (
            why, isfinite (cn0_dbhz) ? ADR_CN0_WHY : ADR_CN0_NAN, cn0_dbhz);
      else
        (void)adr_refused (why, ADR_FLOOR_WHY, symbol_rate, cn0_dbhz);
      return NULL;
    }
  /* The carrier loop's order (docs/design/async-dsss-receiver.md, "The
     carrier loop's order"): third where a rate is named and there is a fine
     estimate to start it from, second otherwise and in a pool. The locks are
     sized for it here, once: it is most of what a create costs. Only a refine
     that turns out to have no design changes the order, below. */
  int          car_order = !pooled && refine && doppler_rate > 0.0 ? 3 : 2;
  const double most      = dp_async_dsss_receiver_max_doppler_rate (
      cn0_dbhz, chip_rate, code_len, refine);
  /* A rate past the most this loop could hold is refused below, with its
     reason: no angle to size for. */
  const double rest
      = car_order == 2 && doppler_rate > 0.0 && doppler_rate <= most
            ? adr_rest_phase (cn0_dbhz, chip_rate, code_len, doppler_rate)
            : 0.0;
  adr_ratio_locks_t locks;
  if (!adr_size_ratio_locks (cn0_dbhz, chip_rate, code_len, segments,
                             symbol_rate, spc, car_order, rest, &locks))
    {
      if (rest == 0.0 && cn0_given)
        (void)adr_refused (why, ADR_CN0_WHY, cn0_dbhz);
      else if (rest == 0.0)
        (void)adr_refused (why, ADR_FLOOR_WHY, symbol_rate, cn0_dbhz);
      else if (why)
        *why = adr_rest_why;
      return NULL;
    }

  dp_async_dsss_receiver_state_t *obj = dp_xcalloc (1, sizeof (*obj));
  obj->tlm_desp_i = obj->tlm_desp_q = -1; /* detached */
  obj->tlm_state = obj->tlm_handover = obj->tlm_refused = -1;
  obj->tlm_fine_hz = obj->tlm_fine_snr = obj->tlm_fine_n = -1;
  obj->tlm_fine_i = obj->tlm_fine_q = obj->tlm_fine_fill = -1;
  obj->tlm_fine_thr = obj->tlm_epoch_n = -1;
  obj->tlm_acq_fill                    = -1;
  obj->tlm_ho_src = obj->tlm_cn0 = obj->tlm_phase_car = obj->tlm_phase_code
      = -1;
  obj->tlm_had_lock = obj->tlm_coast = obj->tlm_hold = obj->tlm_release = -1;

  obj->code = dp_xmalloc (code_len);
  memcpy (obj->code, code, code_len);
  obj->code_len = code_len;

  /* The search runs at the caller's rate when its period is a whole number
     of samples (an awkward length such as 2 * 1,023 = 2 * 3 * 11 * 31 is
     read on a padded lag grid), else where one code period is a power of
     two samples (dp_correlator_search_period()), resampled from the caller's
     rate: 2,048 for 1,023 chips at 11 MSa/s over 5 Mcps. The searcher checks
     its own domain (pfa, pd, C/N0 ...), so its refusal is this create's, not
     an abort under dp_xnn (doppler#2103). */
  const size_t n_period
      = dp_correlator_search_period (code_len, sample_rate, chip_rate);
  const double search_rate = chip_rate * (double)n_period / (double)code_len;
  obj->srch_ratio          = search_rate / sample_rate;
  obj->acq                 = n_period ? dp__search_create_continuous (
                                            obj->code, code_len, search_rate, chip_rate,
                                            symbol_rate, cn0_dbhz, doppler_uncertainty, pfa,
                                            pd, 0 /* noise_mode=mean */, code_only_epochs,
                                            doppler_rate, why)
                                      : NULL;
  if (obj->acq && fabs (obj->srch_ratio - 1.0) > 1e-12)
    {
      obj->srch_rs = dp_resamp_create (obj->srch_ratio);
      if (!obj->srch_rs)
        {
          dp_correlator_destroy (obj->acq);
          obj->acq = NULL;
        }
      else
        {
          /* The rate it runs at, not the one asked for: a position is
             counted from the search's start, and in minutes the two part by
             a chip. */
          obj->srch_ratio = dp_resamp_get_actual_rate (obj->srch_rs);
          obj->srch_hist_cap
              = (size_t)ceil (dp_resamp_get_execute_delay (obj->srch_rs)) + 3;
          /* The filter's span, twice its delay, in search samples. */
          obj->srch_warm
              = (size_t)ceil (2.0 * dp_resamp_get_execute_delay (obj->srch_rs)
                              * obj->srch_ratio)
                + 1;
          obj->srch_hist
              = dp_xmallocn (obj->srch_hist_cap, sizeof *obj->srch_hist);
        }
    }
  if (!obj->acq)
    {
      /* The searcher's sentence names the argument; it says "Correlator". */
      static const char own[] = "Correlator: ";
      if (n_period == 0)
        (void)adr_refused (why,
                           "sample_rate is %.6g samples/s, too high for "
                           "a search over one code period: lower it",
                           sample_rate);
      else if (why && *why && strncmp (*why, own, sizeof own - 1) == 0)
        *why += sizeof own - 1;
      else if (why)
        *why = adr_no_memory;
      free (obj->code);
      free (obj);
      return NULL;
    }
  /* The default count, planned and not started: a pool sets each of its
     receivers to 1 straight after this, and N receivers must not each
     start and stop workers on the way (#4037). */
  dp__search_plan_threads (
      obj->acq, dp_threads_resolve (0, DP_ASYNC_DSSS_RX_SEARCH_THREADS));
  /* A physically-coupled carrier moves the code too: the searcher's
     hand-off advances its hit's phase by the drift over half its dwell
     (#1254), and a coherent block aligns its epochs (#1256). The same
     carrier the tracking Dll's aid uses. */
  /* The carrier rebuilds the searcher's map, so it can fail: a receiver
     without the carrier it was asked for is not built. */
  if (carrier_freq_hz > 0.0
      && dp_correlator_set_carrier_freq_hz (obj->acq, carrier_freq_hz)
             != DP_OK)
    {
      /* The search resampler and its history may be built by now; destroy
         frees whatever the zeroed object holds. */
      dp_async_dsss_receiver_destroy (obj);
      if (why)
        *why = adr_no_memory;
      return NULL;
    }
  /* A dwell's whole peak list, for adr_pick() to rank. Its first entry is
     the one-peak detector's pick, so rank 0 with no exclusions takes what
     max_peaks 1 took. */
  /* The carrier loop, as decided above: the refine rule below and every
     chain this receiver builds read it. */
  obj->bn_carrier = car_bn;
  obj->car_gamma  = car_gamma;
  /* With no refine the search's Doppler is the hand-over, and the carrier
     loop pulls in from it only while half the search's Doppler row is
     inside the loop's acquisition bound (async-dsss-receiver.md §4.4).
     Both are fixed here: the row is chip_rate / (code_len * D) and the
     bound bn * chip_rate / (2 * code_len)
     (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ), so the rule is D >= 1 / bn at any
     chip rate, compared in whole bins because at D = 1 / bn the two are equal.
     Outside it a seed would hand the loop a residual it cannot pull in, so the
     receiver is not built. */
  if (!refine
      && obj->acq->search->coherent_bins
             < DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (obj->bn_carrier))
    {
      dp_async_dsss_receiver_destroy (obj);
      if (why)
        *why = "with refine off the search has to be deeper than this design "
               "gives: turn refine on, or give it a frame with a longer gap "
               "or a lower doppler_rate";
      return NULL;
    }
  (void)dp_correlator_set_max_peaks (obj->acq, DP_ASYNC_DSSS_RX_MAX_PEAKS,
                                     NULL);
  /* One emitter, one listed peak: a zone over every Doppler bin of every
     roll, so a strong emitter's own lag -- its slow-time sidelobes, its
     roll aliases, its data's spread inside a coherent dwell -- cannot take
     the list's slots from a weaker one elsewhere (doppler#3067), and the
     zone removes only what the pick drops anyway (doppler#3060). Half the
     pick's key wide, not the whole key: the zone is a lag, and with a
     carrier set the key carries each hit's code phase on by its own
     Doppler's dilation, off the lag grid, so a zone as wide as the key
     masks pairs two lags apart that the key keeps -- for several dwells
     when their Dopplers are close (#3071, measured at +/- 2 kHz). Half the
     key keeps the zone inside it; an emitter off the grid by half a lag
     then shows its shoulder once a dwell, which the bench does not see. */
  (void)dp_correlator_set_peak_zone (
      obj->acq, 1, DP_CORRELATOR_SAME_PHASE_CHIPS / 2.0, NULL);
  /* A deep block bounds rule 2 with the code's worst sidelobe as a floor
     (dp__async_dsss_receiver_is_sidelobe()), which the searcher computes on
     the first read.
     Read it here, so that sweep is this create's cost and never a stall
     inside push(); a one-epoch search never reads it. */
  if (obj->acq->search->coherent_bins > 1)
    (void)dp_correlator_dsl_db (obj->acq);
  obj->spc          = spc;
  obj->m            = m;
  obj->differential = differential;
  obj->chip_rate    = chip_rate;
  obj->symbol_rate  = symbol_rate;
  obj->cn0_dbhz     = cn0_dbhz;
  obj->pfa          = pfa;
  obj->pd           = pd;
  adr_enter (obj, DP_ASYNC_DSSS_RX_SEARCHING);

  obj->fade_hold_s       = fade_hold_s;
  obj->reacquire         = reacquire;
  obj->refine            = refine;
  obj->fade_hold_samples = fade_hold_samples;
  obj->sample_rate       = sample_rate;
  obj->code_only_s       = code_only_s;
  obj->doppler_rate      = doppler_rate;
  /* Sample 0 is on every block boundary: at the search rate the first
     dwell owes nothing. A resampled search owes its filter's start-up. */
  obj->samples_in    = 0;
  obj->align_pending = obj->srch_warm > 0;

  obj->refine_max_error_db       = refine_max_error_db;
  obj->refine_samples_per_symbol = refine_samples_per_symbol;
  obj->refine_design_margin_db   = refine_design_margin_db;
  obj->refine_n_fft              = refine_n_fft;
  obj->refine_zero_pad           = refine_zero_pad;
  obj->refine_sequential         = refine_sequential;
  obj->refine_max_n_blocks       = refine_max_n_blocks;
  obj->refine_min_blocks         = DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS;
  obj->carrier_freq_hz           = carrier_freq_hz;

  /* tsamps (one code period, samples) is fixed for this object's entire
   * lifetime -- refine_segments is likewise fixed (depends only on
   * tsamps/refine_max_error_db, both construction-time invariants), so
   * both the shared carry scratch and refine_segments are computed ONCE
   * here, never per-rebuild. */
  /* The refine and track stages run in blocks of whole samples; a period
     that is not a whole number of them uses its floor (the partials close
     on the code NCO's phase, so a block need not be exactly a period), and
     the hand-off carries the exact fraction (adr_handover_phase()). */
  obj->tsamps = (size_t)floor ((double)code_len * spc + 1e-9);
  obj->refine_segments
      = dp_dll_lookback_segments (obj->tsamps, refine_max_error_db);
  obj->car_wiped_buf = dp_xmallocn (obj->tsamps, sizeof (*obj->car_wiped_buf));
  obj->car_carry_buf = dp_xmallocn (obj->tsamps, sizeof (*obj->car_carry_buf));
  obj->car_carry_len = 0;
  obj->strobes       = dp_xmallocn (1, sizeof *obj->strobes);
  memset (obj->strobes, 0, sizeof *obj->strobes);

  /* The fine hand-over, designed at the design point: the code's share of
     sign-changing boundaries (the replica's loss), the seed's error bound
     (below: the right emitter's seed error, capped by the span), the
     code error the search's grid leaves (half a search sample), a refine
     block's length, the receiver's pfa and DP_ASYNC_DSSS_RX_FINE_P_HO. Off
     where the design refuses (M other than 2, a bound no divisor of
     refine_segments covers, or no dwell under the cap). One it refuses for
     its cost is refused here too, when there is a refine to run it: the
     receiver would stall its caller at every hand-over (doppler#3785). */
  {
    size_t flips = 0;
    for (size_t i = 0; i < code_len; i++)
      flips += (code[i] & 1u) != (code[(i + 1) % code_len] & 1u);
    const double block_s = (double)refine_n_fft
                           / ((double)refine_samples_per_symbol * symbol_rate);
    /* The seed's error bound, for a hit on the right emitter: the data
       spectrum's main lobe (a dwell partly in data smears the peak to
       anywhere inside +-symbol_rate, its first nulls) plus the search's
       row, capped by the span's worst pair (the seed and the truth each
       inside +-doppler_uncertainty), which bounds any peak. Not the span
       alone: a span bound asks a wide span for a K no divisor of
       refine_segments covers, and turns the fine hand-over off where the
       coarse seed is worst (docs/design/async-dsss-receiver.md, "The
       seed's error bound"). A seed further off than this aliases by
       K / (M T); the tone check passes it, and the carrier loop never
       locks (doppler#3262). */
    double row = 0.0;
    (void)dp_correlator_get_doppler_res_hz (obj->acq, &row);
    const double e_seed = fmin (2.0 * doppler_uncertainty, symbol_rate + row);
    const double p_flip = (double)flips / (double)code_len;
    const double eps    = 0.5 / (spc * (obj->srch_rs ? obj->srch_ratio : 1.0));
    const double T_c    = (double)code_len / chip_rate;
    const int parts0 = adr_fine_parts (obj->refine_segments, m, T_c, e_seed);
    const size_t longest
        = asking && parts0
              ? adr_why_blocks (parts0, T_c, block_s, refine_max_n_blocks)
              : refine_max_n_blocks;
    obj->fine_on
        = dp_async_dsss_receiver_fine_design (
              cn0_dbhz, chip_rate, code_len, p_flip, symbol_rate, m,
              obj->refine_segments, e_seed, doppler_rate, eps, block_s, pfa,
              DP_ASYNC_DSSS_RX_FINE_P_HO, longest, &obj->fine)
          == DP_OK;
    if (asking && refine && !obj->fine_on)
      {
        /* Too long to look for, or it has none: not a value to name. */
        dp_async_dsss_receiver_destroy (obj);
        return NULL;
      }
    obj->fine_hz = obj->fine_snr_db = NAN;
    if (!obj->fine_on && obj->fine.too_costly && refine)
      {
        const int at_floor = cn0_dbhz >= adr_floor_cn0 (symbol_rate) - 0.1;
        /* A design that costs too much at one block is refused for the
           block's length, which is refine_n_fft's alone. Halved until one is
           taken. */
        dp_async_dsss_receiver_fine_t one = { .too_costly = 0 };
        if (why)
          (void)dp_async_dsss_receiver_fine_design (
              cn0_dbhz, chip_rate, code_len, p_flip, symbol_rate, m,
              obj->refine_segments, e_seed, doppler_rate, eps, block_s, pfa,
              DP_ASYNC_DSSS_RX_FINE_P_HO, 1, &one);
        if (one.too_costly)
          {
            size_t n = refine_n_fft / 2;
            for (; at_floor && n; n /= 2)
              {
                const double b = block_s * (double)n / (double)refine_n_fft;
                const size_t most
                    = adr_why_blocks (parts0, T_c, b, refine_max_n_blocks);
                if (most
                    && dp_async_dsss_receiver_fine_design (
                           cn0_dbhz, chip_rate, code_len, p_flip, symbol_rate,
                           m, obj->refine_segments, e_seed, doppler_rate, eps,
                           b, pfa, DP_ASYNC_DSSS_RX_FINE_P_HO, most, &one)
                           == DP_OK)
                  break;
              }
            if (at_floor && n)
              (void)adr_refused (why,
                                 "refine_n_fft is %zu, a block so long that "
                                 "the fine estimate costs too much at each "
                                 "hand-over: %zu does not",
                                 refine_n_fft, n);
            else
              (void)adr_refused (why,
                                 "refine_n_fft is %zu, a block so long that "
                                 "the fine estimate costs too much at each "
                                 "hand-over: lower it",
                                 refine_n_fft);
            dp_async_dsss_receiver_destroy (obj);
            return NULL;
          }
        /* Which tolerance would do is not a matter of size: the cost goes by
           the parts of a period, and those by the count's divisors (#3980).
           So the next ones are tried, up to 3 dB, half the power, but only
           where the parts are fewer than any refused, and the first taken is
           named. Not under the floor, where one try can take seconds. */
        double takes = 0.0;
        int    parts = parts0;
        for (int i = (int)floor (fmax (refine_max_error_db, 0.0) * 100.0) + 1;
             why && at_floor && takes == 0.0 && i <= 300; i++)
          {
            const size_t n
                = dp_dll_lookback_segments (obj->tsamps, (double)i / 100.0);
            const int k = adr_fine_parts (n, m, T_c, e_seed);
            if (k == 0 || k >= parts)
              continue;
            parts                           = k;
            dp_async_dsss_receiver_fine_t f = { .too_costly = 0 };
            if (dp_async_dsss_receiver_fine_design (
                    cn0_dbhz, chip_rate, code_len, p_flip, symbol_rate, m, n,
                    e_seed, doppler_rate, eps, block_s, pfa,
                    DP_ASYNC_DSSS_RX_FINE_P_HO,
                    adr_why_blocks (k, T_c, block_s, refine_max_n_blocks), &f)
                == DP_OK)
              takes = (double)i / 100.0;
          }
        if (takes > 0.0)
          (void)adr_refused (why,
                             "refine_max_error_db is %g dB, and the fine "
                             "estimate it asks for costs too much at "
                             "each hand-over: %.2f does not",
                             refine_max_error_db, takes);
        else if (!cn0_given)
          (void)adr_refused (why, ADR_FLOOR_FINE_WHY, symbol_rate, cn0_dbhz);
        else
          (void)adr_refused (why,
                             "refine_max_error_db is %g dB, and the fine "
                             "estimate costs too much at each hand-over "
                             "for this design: raise cn0_dbhz",
                             refine_max_error_db);
        dp_async_dsss_receiver_destroy (obj);
        return NULL;
      }
    if (obj->fine_on && !asking)
      {
        const double T = (double)code_len / chip_rate;
        /* The dwell's sums and a period's spare. A refine that runs
           longer (set_refine_min_blocks()'s floor the longer) slides the
           buffer, so the estimate is the latest dwell's, never older. */
        obj->fine_cap
            = adr_fine_cap (obj->fine.blocks, obj->fine.k, T, block_s);
        obj->fine_buf = dp_xmallocn (obj->fine_cap, sizeof *obj->fine_buf);
        obj->fine_ppe
            = dp_xnn (dp_ppe_create (obj->fine_cap, obj->fine.max_rate));
        /* One estimate on zeros, its result dropped: the estimator's memory
           is first used here and not by the push that starts tracking
           (doppler#4048). In both creates, since a pool's receivers hand over
           too; those run it on one thread, so only the other create asks for
           the searcher's count here, and has the hand-over's threads up. It
           keeps no running state, and fine_n is still 0. */
        if (!pooled)
          (void)dp_ppe_set_threads (obj->fine_ppe,
                                    obj->acq->search->threads_req);
        memset (obj->fine_buf, 0, obj->fine_cap * sizeof *obj->fine_buf);
        (void)dp_ppe_estimate (obj->fine_ppe, obj->fine_buf, obj->fine_cap);
      }
  }
  const int no_fine = car_order == 3 && !obj->fine_on;
  if (no_fine)
    car_order = 2;
  obj->car_order = car_order;
  if (car_order == 2 && doppler_rate > 0.0)
    {
      /* A second-order loop rests off the signal's phase under a rate. The
         loop says where, and the locks are sized for that angle. */
      const double top = dp_async_dsss_receiver_max_doppler_rate (
          cn0_dbhz, chip_rate, code_len, refine && obj->fine_on);
      const int held = doppler_rate <= top;
      if (!held
          || (no_fine
              && !adr_size_ratio_locks (
                  cn0_dbhz, chip_rate, code_len, segments, symbol_rate, spc, 2,
                  adr_rest_phase (cn0_dbhz, chip_rate, code_len, doppler_rate),
                  &locks)))
        {
          dp_async_dsss_receiver_destroy (obj);
          if (!held && !cn0_given && top < DP_CCSDS_415_R_ENV_HZ_S)
            (void)adr_refused (why, ADR_FLOOR_RATE_WHY, symbol_rate,
                               doppler_rate, cn0_dbhz);
          else if (why)
            *why = held ? adr_rest_why
                        : adr_rate_why (doppler_rate, top, pooled, refine);
          return NULL;
        }
    }
  obj->car_blk  = locks.car_blk;
  obj->sym_blk  = locks.sym_blk;
  obj->sym_up   = locks.sym_up;
  obj->sym_down = locks.sym_down;
  /* Placeholder chains (phase 0, no Doppler) -- always allocated, seeded
   * for real the moment a hit fires (fixed shape, same rationale
   * dsss_receiver_core.c's own state struct doc comment gives). */
  adr_build_refine_chain (obj);
  adr_seed_refine_chain (obj, 0.0, 0.0);
  adr_rebuild_track_chain (obj, 0.0, 0.0, 0.0, segments, sps, adr_m_out (sps));

  obj->seed_chip_phase     = 0.0;
  obj->seed_doppler_hz_est = 0.0;
  obj->doppler_hz_est      = 0.0;
  obj->cn0_dbhz_est        = 0.0;

  /* How far past its estimate the refine can decide, from the
     configuration (the field's comment has the terms). The refine's
     RateConverter is the same at every rebuild: its rate is fixed here.
     Allocated last, so everything the search and tracking use is where it
     was before the ring. */
  {
    const double period  = (double)code_len * spc;
    const double partial = period / (double)obj->refine_segments;
    const double lag = obj->refine_rc
                           ? dp_RateConverter_get_count_lag (obj->refine_rc)
                           : 0.0;
    obj->refine_hist_cap = (size_t)ceil (lag * partial + partial + period
                                         + (double)obj->tsamps);
    obj->refine_hist
        = dp_xmallocn (obj->refine_hist_cap, sizeof *obj->refine_hist);
    obj->refine_hist_len  = 0;
    obj->refine_hist_head = 0;
  }
  /* The store holds what one call of a code period can produce, so a call of
     up to a period always consumes, even into one slot (#2469). */
  obj->hold_len = 0;
  obj->hold_cap = adr_chain_bound (obj, obj->tsamps);
  obj->hold_buf = dp_xmallocn (obj->hold_cap, sizeof *obj->hold_buf);
  /* The code-only reference is off until configure_reference() turns it
     on (ref_span 0 means no ring and no flip). */
  obj->ref_win   = 0;
  obj->ref_span  = 0;
  obj->ref_k     = 0;
  obj->ref_buf   = NULL;
  obj->ref_len   = 0;
  obj->ref_head  = 0;
  obj->ref_pol   = 1;
  obj->ref_known = 0;
  obj->ref_trans = 0;
  obj->steps_buf = NULL;
  obj->steps_cap = 0;
  obj->consumed  = 0;
  if (dp__async_dsss_receiver_set_frame (obj, frame, max_errors, target_errors,
                                         conf, why)
      != DP_OK)
    {
      dp_async_dsss_receiver_destroy (obj);
      return NULL;
    }
  /* Too short a gap says nothing about the symbols' sign, and is refused:
     they then come as they are demodulated, as with no gap. */
  if (gap)
    (void)dp_async_dsss_receiver_configure_reference (obj, gap);
  if (!pooled)
    dp__search_warm (obj->acq);
  return obj;
}

/* Both creates: adr_build(), and for a refusal with a sentence one more
   question. Too low a cn0_dbhz fails by whichever rule meets it first, the
   lock, the rate or the fine estimate's cost, so its sentence can name an
   argument the caller never gave. Where the same design is built at the
   CCSDS 415 floor, cn0_dbhz is what was wrong, and that is a value that
   works. Not for a doppler_rate past a limit that holds the 415 link's own:
   there the rate is what was asked too much of. */
static dp_async_dsss_receiver_state_t *
adr_create (const uint8_t *code, size_t code_len, double chip_rate,
            double symbol_rate, double sample_rate, int m, double cn0_dbhz,
            double pfa, double pd, double doppler_uncertainty, size_t segments,
            size_t sps, int differential, double refine_max_error_db,
            size_t refine_samples_per_symbol, double refine_design_margin_db,
            size_t refine_n_fft, size_t refine_zero_pad,
            bool refine_sequential, size_t refine_max_n_blocks,
            double carrier_freq_hz, double fade_hold_s, bool reacquire,
            const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
            int max_errors, size_t target_errors, double conf, bool pooled,
            const char **why)
{
#define ADR_BUILD(cn0, asking, reason)                                        \
  adr_build (code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0,     \
             pfa, pd, doppler_uncertainty, segments, sps, differential,       \
             refine_max_error_db, refine_samples_per_symbol,                  \
             refine_design_margin_db, refine_n_fft, refine_zero_pad,          \
             refine_sequential, refine_max_n_blocks, carrier_freq_hz,         \
             fade_hold_s, reacquire, frame, doppler_rate, refine, max_errors, \
             target_errors, conf, pooled, asking, reason)
  dp_async_dsss_receiver_state_t *s = ADR_BUILD (cn0_dbhz, false, why);
  if (s || !why || *why == adr_no_memory || cn0_dbhz == 0.0
      || !isfinite (cn0_dbhz) || !(symbol_rate > 0.0))
    return s;
  if (*why == adr_rate_text && adr_rate_most >= DP_CCSDS_415_R_ENV_HZ_S)
    return NULL;
  const double floor_cn0 = adr_floor_cn0 (symbol_rate);
  if (fabs (cn0_dbhz - floor_cn0) <= 0.1)
    return NULL;
  s = ADR_BUILD (floor_cn0, true, NULL);
#undef ADR_BUILD
  if (s)
    (void)adr_refused (why,
                       "cn0_dbhz is %g dB-Hz, too %s to build this receiver "
                       "for: %.1f works, or 0 for the CCSDS 415 floor at this "
                       "symbol rate",
                       cn0_dbhz, cn0_dbhz < floor_cn0 ? "low" : "high",
                       floor_cn0);
  dp_async_dsss_receiver_destroy (s);
  return NULL;
}

dp_async_dsss_receiver_state_t *
dp_async_dsss_receiver_create_why (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double fade_hold_s, bool reacquire,
    const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
    int max_errors, size_t target_errors, double conf, const char **why)
{
  return adr_create (
      code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz, pfa,
      pd, doppler_uncertainty, segments, sps, differential,
      refine_max_error_db, refine_samples_per_symbol, refine_design_margin_db,
      refine_n_fft, refine_zero_pad, refine_sequential, refine_max_n_blocks,
      carrier_freq_hz, fade_hold_s, reacquire, frame, doppler_rate, refine,
      max_errors, target_errors, conf, false, why);
}

dp_async_dsss_receiver_state_t *
dp_async_dsss_receiver_create (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double fade_hold_s, bool reacquire,
    const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
    int max_errors, size_t target_errors, double conf)
{
  return dp_async_dsss_receiver_create_why (
      code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz, pfa,
      pd, doppler_uncertainty, segments, sps, differential,
      refine_max_error_db, refine_samples_per_symbol, refine_design_margin_db,
      refine_n_fft, refine_zero_pad, refine_sequential, refine_max_n_blocks,
      carrier_freq_hz, fade_hold_s, reacquire, frame, doppler_rate, refine,
      max_errors, target_errors, conf, NULL);
}

dp_async_dsss_receiver_state_t *
dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double fade_hold_s, bool reacquire,
    const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
    int max_errors, size_t target_errors, double conf, const char **why)
{
  return adr_create (
      code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz, pfa,
      pd, doppler_uncertainty, segments, sps, differential,
      refine_max_error_db, refine_samples_per_symbol, refine_design_margin_db,
      refine_n_fft, refine_zero_pad, refine_sequential, refine_max_n_blocks,
      carrier_freq_hz, fade_hold_s, reacquire, frame, doppler_rate, refine,
      max_errors, target_errors, conf, true, why);
}

/* The receiver at the 415.1-B-1 point: its arguments are
   dp_ccsds_415_rx()'s table, the one place they are written, and a
   refusal is that function's sentence. */
dp_async_dsss_receiver_state_t *
dp_async_dsss_receiver_create_ccsds415 (const uint8_t *code, size_t code_len,
                                        double carrier_freq_hz,
                                        double sample_rate, double symbol_rate,
                                        bool precompensated, const char **why)
{
  dp_ccsds_415_rx_t a;
  if (dp_ccsds_415_rx (&a, code_len, carrier_freq_hz, sample_rate, symbol_rate,
                       precompensated, why)
      != 0)
    return NULL;
  return dp_async_dsss_receiver_create_why (
      code, code_len, a.chip_rate, a.symbol_rate, a.sample_rate, a.m,
      a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz,
      a.fade_hold_s, a.reacquire, dp_ccsds_415_frame_default (),
      a.doppler_rate, a.refine, -1, DP_BER_TARGET_ERRORS, DP_BER_CONF, why);
}

int
dp_async_dsss_receiver_set_fade_hold_s (dp_async_dsss_receiver_state_t *state,
                                        double fade_hold_s)
{
  uint64_t samples = 0;
  if (!adr_fade_hold_ok (fade_hold_s, state->sample_rate, state->reacquire,
                         &samples))
    return DP_ERR_INVALID;
  state->fade_hold_s       = fade_hold_s;
  state->fade_hold_samples = samples;
  return DP_OK;
}

double
dp_async_dsss_receiver_get_fade_hold_s (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->fade_hold_s;
}

int
dp_async_dsss_receiver_get_max_errors (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? dp_frame_reader_get_max_errors (state->frames->reader)
                       : -1;
}

size_t
dp_async_dsss_receiver_get_target_errors (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? state->frames->reader->meter->target_errors : 0;
}

double
dp_async_dsss_receiver_get_conf (const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? state->frames->reader->meter->conf : 0.0;
}

void
dp_async_dsss_receiver_destroy (dp_async_dsss_receiver_state_t *state)
{
  if (!state)
    return;
  adr_free_track_chain (state);
  adr_free_refine_chain (state);
  free (state->track_dll_out_buf);
  free (state->track_rc_out_buf);
  free (state->track_at);
  free (state->track_place);
  free (state->car_wiped_buf);
  free (state->car_carry_buf);
  free (state->hold_buf);
  free (state->ref_buf);
  free (state->steps_buf);
  dp_correlator_destroy (state->acq);
  dp_resamp_destroy (state->srch_rs);
  free (state->srch_place);
  free (state->srch_buf);
  free (state->srch_hist);
  free (state->refine_hist);
  if (state->strobes) /* a create that refuses comes here before it is */
    {
      free (state->strobes->ring);
      free (state->strobes->at);
    }
  free (state->strobes);
  free (state->fine_buf);
  dp_ppe_destroy (state->fine_ppe);
  adr_frames_destroy (state->frames);
  free (state->code);
  free (state);
}

static int adr_unheld (const dp_async_dsss_receiver_state_t *s);

/* No pick is left; the blob writes the whole table. */
static void
adr_drop_picks (dp_async_dsss_receiver_state_t *s)
{
  s->n_picks = 0;
  memset (s->pick_phase, 0, sizeof s->pick_phase);
  memset (s->pick_doppler, 0, sizeof s->pick_doppler);
  memset (s->pick_cn0, 0, sizeof s->pick_cn0);
  memset (s->pick_at, 0, sizeof s->pick_at);
}

/* reset(), with the search's next sample at `at`: a release inside a call
 * leaves the rest of the call to it. */
static void
adr_reset_at (dp_async_dsss_receiver_state_t *state, uint64_t at)
{
  adr_restart_search (state, at);
  adr_drop_picks (state); /* what the old search found and nobody took */
  adr_epoch_restart (state, at);
  adr_seed_refine_chain (state, 0.0, 0.0);
  adr_seed_track_chain (state, 0.0, 0.0, 0.0);
  adr_enter (state, adr_unheld (state));
  state->seed_chip_phase     = 0.0;
  state->seed_doppler_hz_est = 0.0;
  state->doppler_hz_est      = 0.0;
  state->cn0_dbhz_est        = 0.0;
  state->refused_hits        = 0;
  /* reset() discards held symbols, as it discards the carry */
  state->hold_len = 0;
  state->consumed = 0;
  /* A new stream: the reference's window and its polarity start over, and
     the symbol phase restarts with the stream's first output. The window
     length stays (configuration). */
  state->ref_len   = 0;
  state->ref_head  = 0;
  state->ref_pol   = 1;
  state->ref_known = 0;
  state->ref_trans = 0;
}

/* The signal is gone; the next sample is `at`: search again, or wait in lost
   for a reset(). */
static void
adr_let_go (dp_async_dsss_receiver_state_t *state, uint64_t at)
{
  if (state->reacquire)
    adr_reset_at (state, at);
  else
    adr_enter (state, DP_ASYNC_DSSS_RX_LOST);
}

void
dp_async_dsss_receiver_reset (dp_async_dsss_receiver_state_t *state)
{
  adr_reset_at (state, state->samples_in);
  /* A new stream: no frame of the old one is left, and no count. */
  if (state->frames)
    {
      dp_frame_reader_reset (state->frames->reader);
      state->frames->place = 0.0;
    }
}

int
dp_async_dsss_receiver_set_telemetry (dp_async_dsss_receiver_state_t *state,
                                      dp_tlm_t *tlm, const char *prefix,
                                      uint32_t decim)
{
  if (!tlm)
    {
      adr_tlm_detach (state);
      state->tlm = NULL;
      return DP_OK;
    }
  const char  *p   = prefix ? prefix : "rx";
  const size_t len = strlen (p);
  if (decim == 0 || len >= DP_TLM_NAME_MAX)
    return DP_ERR_INVALID;
  /* A refusal leaves the receiver as it was, as a leaf's does: the dry run
     below moves every loop off whatever context it was on, so keep the
     request it replaces and put it back on any refusal. */
  dp_tlm_t *const old_tlm   = state->tlm;
  const uint32_t  old_decim = state->tlm_decim;
  char            old_prefix[DP_TLM_NAME_MAX];
  memcpy (old_prefix, state->tlm_prefix, sizeof old_prefix);
  memcpy (state->tlm_prefix, p, len + 1);
  state->tlm_decim = decim;
  /* Every name must fit before ANY registers on the caller's context. The
     loops join their own names, so the one test that cannot drift from what
     they will register is to let them: attach to a scratch context first,
     and to the caller's only if that took every probe. Without it a prefix
     that fits the carrier's names and not the demodulator's leaves the
     carrier's in the caller's table, unused (#1897). The scratch then
     knows every name the attach needs, so it also answers whether the
     caller's table has room for the ones it lacks. */
  /* A refusal says why. Out of memory -- the scratch itself, or a child
     whose own attach could not allocate (acq builds a scratch too) -- is
     DP_ERR_MEMORY; everything else is the argument's (#2846). */
  int       rc      = DP_ERR_INVALID;
  dp_tlm_t *scratch = dp_tlm_create (1);
  int       fits    = 0;
  if (scratch)
    {
      state->tlm  = scratch;
      const int a = adr_tlm_attach (state);
      fits        = a == DP_OK && dp_tlm_has_room_for (tlm, scratch);
      if (a == DP_ERR_MEMORY)
        rc = DP_ERR_MEMORY;
      adr_tlm_detach (state);
      dp_tlm_destroy (scratch);
    }
  else
    rc = DP_ERR_MEMORY;
  if (fits)
    {
      state->tlm  = tlm;
      const int a = adr_tlm_attach (state);
      if (a == DP_OK)
        {
          adr_epoch_restart (state, state->samples_in);
          adr_status_restart (state);
          return DP_OK;
        }
      if (a == DP_ERR_MEMORY)
        rc = DP_ERR_MEMORY;
      /* Whole or nothing: a half-attached receiver would report some loops
         and not others with no way to tell from the context. */
      adr_tlm_detach (state);
    }
  /* Refused: restore the previous request. Its names are already in its
     context, so re-registering them takes no slot and cannot fail. */
  memcpy (state->tlm_prefix, old_prefix, sizeof old_prefix);
  state->tlm_decim = old_decim;
  state->tlm       = old_tlm;
  if (old_tlm)
    (void)adr_tlm_attach (state);
  return rc;
}

/* The most the tracking chain can produce from one call of x_len samples.
 * The derivation is the header's (dp_async_dsss_receiver_steps_max_out());
 * each term is a stage's own bound, so a stage that changes moves it. */
static size_t
adr_chain_bound (const dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  size_t h = s->tsamps - 1;
  if (s->refine_hist_cap > h)
    h = s->refine_hist_cap;
  if (s->srch_hist_cap > h)
    h = s->srch_hist_cap;
  size_t run;
  if (!dp_size_add (x_len, h, &run))
    return SIZE_MAX;
  const size_t parts = dp_dll_steps_max_out (s->dll, run);
  if (parts == SIZE_MAX)
    return SIZE_MAX;
  const double ratio = s->rc->rate;
  /* The hand-overs: one, and with a release that searches again one more for
     every hold time the call is long, since a signal handed over inside it is
     let go only past one. */
  const double n_ho
      = 1.0
        + (s->reacquire && !s->pooled
               ? floor ((double)x_len / (double)(s->fade_hold_samples + 1))
               : 0.0);
  /* the stream's partials, the RateConverter's +1, and each hand-over's
     fresh Dll close and fresh RateConverter output */
  const double p = ceil (ratio * (double)parts) + 1.0
                   + n_ho * (ceil ((double)s->segments * ratio) + 1.0);
  size_t       bound;
  return dp_size_from_double (p, &bound) ? bound : SIZE_MAX;
}

size_t
dp__async_dsss_receiver_events_max (const dp_async_dsss_receiver_state_t *s,
                                    size_t x_len, size_t calls)
{
  size_t run;
  if (!dp_size_add (s->tsamps - 1, x_len, &run)
      || !dp_size_add (s->refine_hist_cap, run, &run)
      || !dp_size_add (s->srch_hist_cap, run, &run))
    return SIZE_MAX;
  const size_t parts = dp_dll_steps_max_out (s->dll, run);
  if (parts == SIZE_MAX)
    return SIZE_MAX;
  const double ratio = fmax (s->rc->rate, 1.0);
  size_t       bound;
  return dp_size_from_double (ceil (ratio * (double)(parts + s->segments))
                                  + 2.0 + (double)calls,
                              &bound)
             ? bound
             : SIZE_MAX;
}

/* P(x_len): the chain's bound, or 0 in a state that cannot reach the chain
 * within a call: a search-only receiver reports its hits and never seeds,
 * a pooled one waits idle for a seed between calls, and lost (without
 * reacquire) leaves only through reset(). */
static size_t
adr_steps_bound (const dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  if (s->state == DP_ASYNC_DSSS_RX_IDLE || s->state == DP_ASYNC_DSSS_RX_LOST
      || (s->state == DP_ASYNC_DSSS_RX_SEARCHING && s->pick_want))
    return 0;
  return adr_chain_bound (s, x_len);
}

size_t
dp_async_dsss_receiver_steps_max_out (dp_async_dsss_receiver_state_t *state,
                                      size_t                          x_len)
{
  size_t n;
  if (!dp_size_add (state->hold_len, adr_steps_bound (state, x_len), &n))
    return SIZE_MAX;
  return n;
}

size_t
dp_async_dsss_receiver_get_consumed (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->consumed;
}

size_t
dp_async_dsss_receiver_get_window_len (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_win;
}

int
dp_async_dsss_receiver_get_polarity_known (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_known;
}

int
dp_async_dsss_receiver_get_polarity (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_pol;
}

int
dp_async_dsss_receiver_seed_ok (const dp_async_dsss_receiver_state_t *state,
                                double chip_phase, double doppler_hz_est)
{
  /* A Doppler is reportable only below half the sample rate, which is what
     dp_correlator_carrier_freq_ok() relies on to keep doppler / carrier
     finite; a seed near 1e308 sent the hand-off's phase to NaN (doppler#2103).
     The comparisons are written so a NaN fails them. */
  return isfinite (chip_phase) && chip_phase >= 0.0
         && chip_phase < (double)state->code_len
         && fabs (doppler_hz_est)
                < 0.5 * state->chip_rate * (double)state->spc;
}

int
dp_async_dsss_receiver_seed (dp_async_dsss_receiver_state_t *state,
                             double chip_phase, double doppler_hz_est,
                             double cn0_dbhz_est)
{
  /* Only a receiver with nothing to lose takes a seed: a searching one.
   * Lost is deliberately refused too -- reset() releases it, so a stale
   * hold is never silently overwritten. */
  if (state->state != DP_ASYNC_DSSS_RX_SEARCHING
      && state->state != DP_ASYNC_DSSS_RX_IDLE)
    return DP_ERR_INVALID;
  if (!dp_async_dsss_receiver_seed_ok (state, chip_phase, doppler_hz_est))
    return DP_ERR_INVALID;

  /* With no refine the seed is the hand-over: the live chain is built at
     the seed's own sample, the next one this receiver is fed, from the
     seed's phase and Doppler -- the hand-over at zero samples of refine
     (adr_handover_phase()) -- and the refine chain is neither rebuilt nor
     run. */
  if (!state->refine)
    {
      adr_seed_track_chain (state, chip_phase, doppler_hz_est, 0.0);
      adr_enter (state, DP_ASYNC_DSSS_RX_TRACKING);
      state->ho_src = DP_ASYNC_DSSS_RX_HO_SEED; /* the seed is the hand-over */
    }
  else
    {
      adr_seed_refine_chain (state, chip_phase, doppler_hz_est);
      adr_enter (state, DP_ASYNC_DSSS_RX_REFINING);
    }
  state->seed_chip_phase     = chip_phase;
  state->seed_doppler_hz_est = doppler_hz_est;
  state->doppler_hz_est      = doppler_hz_est;
  state->cn0_dbhz_est        = cn0_dbhz_est;
  return DP_OK;
}

/* The state a receiver that holds nothing is in: its own search, or, pooled,
 * idle until the controller seeds it (docs/design/async-dsss-receiver.md
 * §6). */
static int
adr_unheld (const dp_async_dsss_receiver_state_t *s)
{
  return s->pooled ? DP_ASYNC_DSSS_RX_IDLE : DP_ASYNC_DSSS_RX_SEARCHING;
}

/* Pick k's phase carried from its sample (pick_at) to `to`, as adr_pick()
   carries a hit: dilated with a carrier, and exactly the stored phase when
   the two samples are the same. */
static double
adr_pick_phase_at (const dp_async_dsss_receiver_state_t *s, size_t k,
                   uint64_t to)
{
  const double shift = (double)(to - s->pick_at[k]) / s->spc;
  if (shift == 0.0)
    return s->pick_phase[k];
  double g = shift;
  if (s->carrier_freq_hz > 0.0)
    g *= 1.0 + s->pick_doppler[k] / s->carrier_freq_hz;
  return dp_fmod_pos (s->pick_phase[k] + g, (double)s->code_len);
}

/* A search-only receiver's dwell (set_search_only()): the pick for ranks 0
 * … pick_want - 1, each survivor kept with its phase at the sample after
 * this call. The hits' phases are carried there from the dwell's end, t,
 * by adr_pick()'s own shift; the exclusions, from the sample they were
 * set at (excl_at), are carried there too, nominally -- a holder's own
 * Doppler dilation over one call is a hundredth of a chip at 20 ppm, far
 * inside the one-chip key. */
static void
adr_collect_picks (dp_async_dsss_receiver_state_t *s,
                   const dp_correlator_hit_t *hits, size_t n_hits, double t)
{
  const double L   = (double)s->code_len;
  const double end = (double)s->samples_in; /* the sample after the call */
  /* The exclusions name the sample they were set at (excl_at), which a
     controller setting them before every call makes this call's first;
     one set calls earlier is carried over those calls too. */
  const double ex_sh = (end - (double)s->excl_at) / s->spc;
  double       saved[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS];
  memcpy (saved, s->excl, sizeof saved);
  for (size_t k = 0; k < s->n_excl; k++)
    s->excl[k] = dp_fmod_pos (s->excl[k] + ex_sh, L);
  const size_t rank = s->rank;
  for (size_t r = 0;
       r < s->pick_want && s->n_picks < DP_ASYNC_DSSS_RX_MAX_PEAKS; r++)
    {
      dp_correlator_handoff_t ho;
      s->rank = r;
      if (!adr_pick (s, hits, n_hits, (end - t) / s->spc, &ho))
        break;
      if (!dp_async_dsss_receiver_seed_ok (s, ho.chip_phase,
                                           ho.doppler_hz_est))
        {
          s->refused_hits++;
          continue;
        }
      /* A dwell before this one, not yet taken, may have picked the same
         signal: its slot takes this dwell's fresher estimate, so a list
         taken after several dwells holds each signal once. */
      size_t slot = s->n_picks;
      for (size_t q = 0; q < s->n_picks && slot == s->n_picks; q++)
        if (adr_same_code_phase (adr_pick_phase_at (s, q, s->samples_in),
                                 ho.chip_phase, s->code_len))
          slot = q;
      s->pick_phase[slot]   = ho.chip_phase;
      s->pick_doppler[slot] = ho.doppler_hz_est;
      s->pick_cn0[slot]     = ho.cn0_dbhz_est;
      s->pick_at[slot]      = s->samples_in; /* `end`'s sample */
      if (slot == s->n_picks)
        s->n_picks++;
    }
  s->rank = rank;
  memcpy (s->excl, saved, sizeof saved);
}

/* The input sample each of the next @p n search samples is on, for the
   records of the dwells they end: the last one before the sample a live chain
   built on a hit there starts at, so a dwell and the state it leads to are on
   the same sample. */
static void
adr_search_places (dp_async_dsss_receiver_state_t *s, size_t n)
{
  if (n > s->srch_place_cap)
    {
      free (s->srch_place);
      s->srch_place     = dp_xmallocn (n, sizeof *s->srch_place);
      s->srch_place_cap = n;
    }
  for (size_t j = 0; j < n; j++)
    s->srch_place[j] = adr_tlm_place (
        s, ceil (adr_search_to_input (s, s->srch_n + j + 1) - 1e-9) - 1.0);
}

int
dp__async_dsss_receiver_dwell_ends_in (const dp_async_dsss_receiver_state_t *s,
                                       size_t x_len)
{
  if (s->state != DP_ASYNC_DSSS_RX_SEARCHING)
    return 0;
  /* What the call adds to the search: the samples made of its input, less
     those a restarted search still runs out to the block grid. */
  const double made = adr_input_to_search (s, (double)(s->samples_in + x_len))
                      - (double)s->srch_n
                      - (s->align_pending ? (double)adr_align_owed (s) : 0.0);
  return made > 0.0 && dp__search_dwell_ends_in (s->acq, (size_t)made);
}

/* steps()'s body. A hit, a refused hand-over, a decided refine or a release
 * hands the rest of the call to itself here, so a call may pass through
 * several states; the public steps() below reports once, after all of them. */
static size_t
adr_steps (dp_async_dsss_receiver_state_t *state, const float _Complex *x,
           size_t x_len, float _Complex *out, size_t max_out)
{
  if (x_len == 0)
    return 0;
  state->state_samples += x_len;

  if (state->state == DP_ASYNC_DSSS_RX_LOST)
    state->both_down_samples += x_len; /* since the flags dropped */
  if (state->state == DP_ASYNC_DSSS_RX_LOST)
    return 0; /* consumed and discarded: the feeding loop has no case */
  if (state->state == DP_ASYNC_DSSS_RX_IDLE)
    return 0; /* a pooled receiver waits for the controller's seed */

  if (state->state == DP_ASYNC_DSSS_RX_SEARCHING)
    {
      /* The search's samples: x itself when the caller feeds the search
       * rate, else x resampled to it (srch_rs). Every search sample below
       * is counted in srch_n, the search timebase, and a hit's position is
       * mapped back to the input with adr_search_to_input(). At the search
       * rate already the two timebases are one and this loop is exactly
       * the search it replaces: no sample moves, no phase is added. */
      const float _Complex *y  = x;
      size_t                ny = x_len;
      if (state->srch_rs)
        {
          const size_t need
              = (size_t)ceil ((double)x_len * state->srch_ratio) + 4;
          if (need > state->srch_cap)
            {
              free (state->srch_buf);
              state->srch_buf = dp_xmallocn (need, sizeof *state->srch_buf);
              state->srch_cap = need;
            }
          ny = dp_resamp_execute (state->srch_rs, x, x_len, state->srch_buf,
                                  state->srch_cap);
          y  = state->srch_buf;
        }
      const uint64_t in0 = state->samples_in - x_len; /* x[0]'s index */
      size_t         yp  = 0;
      if (state->tlm)
        adr_search_places (state, ny);
      while (yp < ny)
        {
          /* A restarted search first runs out to the block grid. */
          if (state->align_pending)
            {
              const size_t skip = adr_align_skip (state, ny - yp);
              yp += skip;
              state->srch_n += skip;
              if (yp == ny)
                break;
            }
          /* The engine's own position and the hit's, one timebase, and the
           * same fail-closed bound -- the rule and why are at
           * dsss_receiver_core.c's steps(), which hands off the same way. */
          const uint64_t      before = dp_correlator_position (state->acq);
          dp_correlator_hit_t hits[DP_ASYNC_DSSS_RX_MAX_PEAKS];
          dp_correlator_tlm_t *const w = &state->acq->search->tlm;
          if (w->ctx)
            dp_tlm_event_block (w->ctx, &w->dwell, 0, state->srch_place + yp);
          size_t n_hits = dp_correlator_push (
              state->acq, y + yp, ny - yp, hits, DP_ASYNC_DSSS_RX_MAX_PEAKS);
          /* It counted search samples: where it has come to, in input's. */
          const size_t upto = yp + dp_correlator_consumed (state->acq);
          if (w->ctx && upto)
            dp_tlm_event_block (w->ctx, &w->dwell,
                                state->srch_place[upto - 1] + 1, NULL);
          /* With room for a whole dwell's list the push reports ONE dwell,
             every peak sharing its samples_consumed, and may frame on past
             it to the next dwell boundary. The hand-off resumes at the
             dwell's end; a search that goes on resumes where the ENGINE
             stopped, dp_correlator_consumed(), so no sample is pushed twice.
           */
          const uint64_t at = n_hits ? hits[0].samples_consumed - before : 0;
          if (n_hits == 0 || at == 0 || at > (uint64_t)(ny - yp))
            {
              state->srch_n += ny - yp;
              break;
            }
          const size_t taken = dp_correlator_consumed (state->acq);

          /* A hit is a seed the object made for itself -- the same path an
           * outside detection takes. The list is filtered first
           * (adr_pick(): exclusions, duplicates, rank); a dwell with no
           * peak at this receiver's rank seeds nothing and the search goes
           * on. dp_correlator_build_handoff() folds the phase into [0,
           * code_len), but not the Doppler: a hit at or past fs/2 is outside
           * the seed domain. Such a hit is refused as a seed and counted in
           * refused_hits, and the search goes on, as it would after no
           * hit. */
          /* The dwell ends at search sample srch_n + at, which carries input
           * index t (adr_search_to_input()). The live chain starts at
           * ceil(t), reaching back into the history when that is behind
           * this call (it holds the resampler's whole lag, so the clamp is
           * a guard, not a path), and every phase is carried from t to it:
           * (i0 - t) / spc chips, which adr_pick() applies, dilated, to
           * each hit before it compares any. The gap is the resampler's
           * lag, a few samples, and 0 at the search rate. */
          const double t    = adr_search_to_input (state, state->srch_n + at);
          double       i0   = ceil (t - 1e-9);
          const double back = (double)in0 - (double)state->srch_hist_len;
          if (i0 < back)
            i0 = back;
          if (i0 > (double)state->samples_in)
            i0 = (double)state->samples_in;
          if (state->pick_want)
            {
              /* The controller's search: report, never seed (§5). */
              adr_collect_picks (state, hits, n_hits, t);
              state->srch_n += taken;
              yp += taken;
              continue;
            }
          dp_correlator_handoff_t ho;
          const int               picked
              = adr_pick (state, hits, n_hits, (i0 - t) / state->spc, &ho);
          if (!picked
              || !dp_async_dsss_receiver_seed_ok (state, ho.chip_phase,
                                                  ho.doppler_hz_est))
            {
              if (picked)
                {
                  adr_status_upto (state, i0, 0.0, state->srch_n + taken);
                  state->refused_hits++;
                }
              state->srch_n += taken;
              yp += taken;
              continue;
            }
          const double phase = ho.chip_phase;
          adr_status_upto (state, i0, 0.0, state->srch_n + taken);
          state->srch_n += ny - yp;
          /* Accepted: the domain was just checked, and the receiver is
             searching, so the seed cannot refuse for either reason. */
          (void)dp_async_dsss_receiver_seed (state, phase, ho.doppler_hz_est,
                                             ho.cn0_dbhz_est);
          if (state->tlm)
            adr_status (state, i0 - 1.0, i0, 0);
          if (i0 >= (double)in0)
            {
              const size_t off = (size_t)((uint64_t)i0 - in0);
              return adr_steps (state, x + off, x_len - off, out, max_out);
            }
          const size_t need = (size_t)(in0 - (uint64_t)i0);
          /* Trusted, like every allocation on this path: a sum that does
             not fit aborts, and so does the byte product (dp_xmallocn). */
          size_t join_len;
          if (!dp_size_add (need, x_len, &join_len))
            abort ();
          float _Complex *join = dp_xmallocn (join_len, sizeof *join);
          memcpy (join, state->srch_hist + state->srch_hist_len - need,
                  need * sizeof *join);
          memcpy (join + need, x, x_len * sizeof *join);
          const size_t n_out = adr_steps (state, join, join_len, out, max_out);
          free (join);
          return n_out;
        }
      adr_hist_push (state, x, x_len);
      return 0;
    }

  if (state->state == DP_ASYNC_DSSS_RX_REFINING)
    {
      const uint64_t before = state->refine_samples_fed; /* x[0]'s index */
      state->refine_samples_fed += x_len;
      const size_t taken = adr_process_refine (state, x, x_len);

      if (!adr_refine_decided (state))
        {
          adr_refine_hist_push (state, x, x_len);
          return 0; /* still refining, no output yet */
        }

      /* The live chain starts there whatever the chunking (#2974), and it is
       * known before the estimate is made: a call that decides, or finds the
       * refine decided, without reaching it returns here, and the estimate
       * runs once, on the call that does. The fine hand-over decides after
       * whole blocks of tsamps samples, up to a period's fraction a period
       * short of the start: 430 samples at 11 MSa/s and 2.2 GHz.
       *
       * CarrierAcquisition's refine is the other way round. Its estimate
       * ignores the chain's lag (the Dll's framing, the RateConverter's), so
       * it decides at D, up to that lag past the start -- 7 samples at 2.5
       * samples a chip, 231 at 3 samples a chip and 3000 sym/s -- and the
       * start can lie in input an earlier call passed. The ring holds the
       * last refine_hist_cap samples before this call, the most that refine
       * can decide past its estimate (the field's comment derives it), so
       * the start is reached at every chunking.
       *
       * The fallback, for a refine whose lag the cap does not cover (a
       * refine Dll drifting on noise; no signal geometry measured): a
       * start before D - cap, the oldest sample held at every chunking,
       * moves on to the first ceil(k * period) at or past it, k whole
       * periods, the fraction carried in the phase. Where the cap covers the
       * lag that point is at or before the estimate, so the estimate stands. A
       * call that took nothing (the refine decided before it) holds a start at
       * or past its first sample, so it needs nothing older. */
      const double   period = (double)state->code_len * state->spc;
      uint64_t       samples_consumed_refine = adr_refine_start (state);
      const uint64_t fed_total               = state->refine_samples_fed;
      uint64_t       held                    = before;
      if (taken)
        {
          const uint64_t d   = before + (uint64_t)taken;
          const uint64_t cap = (uint64_t)state->refine_hist_cap;
          /* The ring holds min(before, cap) samples behind x (set_state
             takes no other count), so a start at or past this is held. */
          held = d > cap ? d - cap : 0;
        }
      const uint64_t held_start = adr_period_start_at (period, held);
      if (samples_consumed_refine < held_start)
        samples_consumed_refine = held_start;
      if (samples_consumed_refine > fed_total)
        {
          adr_refine_hist_push (state, x, x_len);
          return 0; /* the live chain's first sample is still to come */
        }
      const int ca_ready = state->ca && state->ca->ready;
      double    refined_doppler_hz_est
          = state->seed_doppler_hz_est
            + (ca_ready ? state->ca->residual_hz : 0.0); /* else unrefined */
      double refined_rate_hz_s = 0.0; /* nothing but the fine one has it */
      int    ho_src
          = ca_ready ? DP_ASYNC_DSSS_RX_HO_DATA : DP_ASYNC_DSSS_RX_HO_SEED;
      /* The fine estimate, when its check passes: the squared sums' tone
         is at M times the residual against the refine's LO (the seed),
         located by PolynomialPhaseEstimator, in cycles a sum, at fine.k
         sums a code period. The check is the peak's peak-to-mean against
         what noise alone passes at the receiver's pfa. Where it does
         not pass, the seed is refused below. */
      state->fine_hz = state->fine_snr_db = NAN;
      if (state->fine_on && state->fine_n >= 4)
        {
          /* What the searcher was asked for, wherever it was last set: at
             create, by set_threads() or from a blob. */
          (void)dp_ppe_set_threads (state->fine_ppe,
                                    state->acq->search->threads_req);
          const dp_ppe_result_t r = dp_ppe_estimate (
              state->fine_ppe, state->fine_buf, state->fine_n);
          const double T = (double)state->code_len / state->chip_rate;
          /* The frequency handed over is the tone's at the buffer's end
             (the estimator's rate is the chirp's, cycles a sum squared,
             from the first sum). */
          const double thr = dp_ppe_noise_threshold_db (
              state->fine_ppe, state->fine_n, state->pfa);
          const double f_end
              = r.freq_norm + r.rate_norm * (double)(state->fine_n - 1);
          state->fine_hz
              = f_end * (double)state->fine.k / T / (double)state->m;
          state->fine_snr_db = r.snr_db;
          if (r.snr_db >= thr)
            {
              refined_doppler_hz_est
                  = state->seed_doppler_hz_est + state->fine_hz;
              /* The same line's rate, so that the two describe one: 0 where
                 the estimate searched none. */
              const double sum_hz = (double)state->fine.k / T;
              refined_rate_hz_s
                  = r.rate_norm * sum_hz * sum_hz / (double)state->m;
              ho_src = DP_ASYNC_DSSS_RX_HO_FINE;
            }
          if (state->tlm)
            adr_estimate_record (state, state->fine_n, thr);
        }
      const size_t tail_len = (size_t)(fed_total - samples_consumed_refine);
      const float _Complex *tail;
      float _Complex       *join = NULL;
      if (tail_len > x_len)
        {
          /* Behind this call: the ring's newest samples, which end at
             x[0]. */
          const size_t need = tail_len - x_len;
          join              = dp_xmallocn (tail_len, sizeof *join);
          adr_refine_hist_tail (state, join, need);
          memcpy (join + need, x, x_len * sizeof *join);
          tail = join;
        }
      else
        tail = x + (x_len - tail_len);
      /* This call is the refine's too, so the ring keeps every refine
         sample, the hand-over's included: it always holds
         min(refine_samples_fed, cap), the one count set_state accepts. */
      adr_refine_hist_push (state, x, x_len);

      /* The code phase the live chain starts from: the seed's, ADVANCED by
       * the clock dilation over the refine. A whole number of periods is
       * zero net advance only on an undilated clock; at 20 ppm the code
       * runs 100 chips/s ahead, 1.2 chips over a 12 ms refine and 5 over
       * 53 ms, and a live Dll seeded 1.5 chips off is outside its pull-in
       * -- nothing downstream locked (doppler#1249). The refine-stage
       * Dll's own tracked phase is NOT the answer: at the floor it wanders
       * by 13 chips over the same 53 ms (measured), where the dilation
       * model from the refined Doppler is within a tenth of a chip. Off
       * when carrier_freq_hz == 0: no carrier, no dilation to model. */
      /* The live chain's Dll is built under dp_xnn, which aborts on a
         non-finite init phase or one outside [0, code_len): a refined value
         failing that takes the failed-refine path, the seed's own Doppler
         and phase (doppler#2103). What survives is then held to the seed
         domain, the same test a hit is (#2461 #122): a refined Doppler at or
         past fs/2 is no Doppler this receiver can report, so the hand-over
         is refused like a hit -- counted in refused_hits, the search reset,
         and the rest of this call searched. */
      double handover_chip_phase
          = adr_handover_phase (state, refined_doppler_hz_est,
                                refined_rate_hz_s, samples_consumed_refine);
      if (!isfinite (refined_doppler_hz_est) || !isfinite (handover_chip_phase)
          || handover_chip_phase < 0.0
          || handover_chip_phase >= (double)state->code_len)
        {
          refined_doppler_hz_est = state->seed_doppler_hz_est;
          refined_rate_hz_s      = 0.0;
          ho_src                 = DP_ASYNC_DSSS_RX_HO_SEED;
          handover_chip_phase    = adr_handover_phase (
              state, refined_doppler_hz_est, 0.0, samples_consumed_refine);
        }
      /* A receiver with the fine hand-over never tracks the bare seed: the
         estimate looked and found no signal, which is how a false
         detection ends (doppler#3791). Handed over, it held the receiver
         until its release, or for good with none. Without the fine hand-over
         the seed still stands in. */
      const int declined
          = state->fine_on && ho_src == DP_ASYNC_DSSS_RX_HO_SEED;
      const double start = (double)(state->samples_in - tail_len);
      adr_status_upto (state, start, start, 0);
      if (declined
          || !dp_async_dsss_receiver_seed_ok (state, handover_chip_phase,
                                              refined_doppler_hz_est))
        {
          /* Refused, as a hit outside the domain is. Not reset(): that
             would zero the refusal count this increments. The tail is the
             search's; entering searching restarts state_samples, so the
             recursion counts it once. */
          state->refused_hits++;
          /* The refused Doppler is not left readable: searching reads the
             estimates as reset() leaves them. */
          state->seed_doppler_hz_est = 0.0;
          state->doppler_hz_est      = 0.0;
          adr_restart_search (state, state->samples_in - tail_len);
          adr_enter (state, adr_unheld (state));
        }
      else
        {
          adr_seed_track_chain (state, handover_chip_phase,
                                refined_doppler_hz_est, refined_rate_hz_s);
          adr_enter (state, DP_ASYNC_DSSS_RX_TRACKING);
          state->doppler_hz_est = refined_doppler_hz_est;
          state->ho_src         = ho_src;
        }
      if (state->tlm)
        adr_status (state, start - 1.0, start, state->srch_n);
      const size_t n_out = adr_steps (state, tail, tail_len, out, max_out);
      free (join);
      return n_out;
    }

  size_t       used = 0;
  int          gone = 0;
  const size_t n_out
      = adr_track_chain (state, x, x_len, out, max_out, &used, &gone);
  if (!gone)
    return n_out;
  /* What is due before it, then the release on its period's last sample. */
  const uint64_t end = state->samples_in - (x_len - used);
  adr_status_upto (state, (double)end, (double)end, 0);
  adr_let_go (state, end);
  if (state->tlm)
    adr_status (state, (double)end - 1.0, (double)end, state->srch_n);
  /* The same call goes on in the state the release left. */
  return n_out
         + adr_steps (state, x + used, x_len - used, out + n_out,
                      max_out - n_out);
}

/* One call's work as it was before the store: every symbol it produces is
   written to `out`, which holds `max_out`, the call's bound plus one. */
static size_t
adr_steps_call (dp_async_dsss_receiver_state_t *state, const float _Complex *x,
                size_t x_len, float _Complex *out, size_t max_out)
{
  /* Counted up front: every tail adr_steps() recurses on ends where this
     call's input ends, so a tail of t samples starts at samples_in - t. */
  state->samples_in += x_len;
  state->call_in0      = state->samples_in - x_len;
  state->strobes->at_n = 0;
  if (state->tlm)
    {
      dp_tlm_event_take (state->tlm, &state->tlm_call, x_len);
      state->tlm_off
          = (int64_t)(state->tlm->enables[state->tlm_call.enable].first
                      - state->call_in0);
    }
  /* A state the caller changed since: a seed from outside, a reset. */
  if (state->tlm && x_len && state->state != state->tlm_state_was)
    {
      state->tlm_due = adr_period_start_at (
          (double)state->code_len * state->spc, state->call_in0);
      /* No period of a tracking is left to say that its sign went with it. */
      if (state->tlm_state_was == DP_ASYNC_DSSS_RX_TRACKING)
        {
          const double known = (double)state->ref_known;
          adr_tlm_record (state, &state->tlm_period, (double)state->call_in0,
                          &state->tlm_pol_known, &known, 1);
        }
      adr_status (state, (double)state->call_in0, (double)state->call_in0,
                  state->srch_n);
    }
  size_t n_out = adr_steps (state, x, x_len, out, max_out);
  if (state->tlm && x_len)
    {
      const double in   = (double)state->samples_in;
      const double wait = (double)adr_status_wait (state);
      const int    st   = state->state;
      /* No despreader: the count goes on, less the samples a hit can still
         reach back into, so where it stops never depends on the push. */
      if (st != DP_ASYNC_DSSS_RX_REFINING && st != DP_ASYNC_DSSS_RX_TRACKING)
        adr_epoch_idle (state, in - (double)state->srch_hist_cap);
      /* The status too, and it waits as long for a hand-over that can start
         behind the call. */
      adr_status_upto (state, in - wait, in - (double)state->car_carry_len,
                       state->srch_n);
    }
  return n_out;
}

/* The receiver's own call, in the shape the store calls it. */
static size_t
adr_steps_call_cb (void *ctx, const float _Complex *x, size_t x_len,
                   float _Complex *out, size_t max_out)
{
  return adr_steps_call (ctx, x, x_len, out, max_out);
}

/* The code-only reference's decision ring. It keeps the RAW outputs, before
   any flip, so the window's sign is the receiver's own and not the flip's. */
/* A decision is the sign of the real part: BPSK's two symbols on one axis. */
static int
adr_ref_dec (float _Complex v)
{
  return crealf (v) >= 0.0f;
}

/* Append one raw output and keep ref_trans, the count of adjacent pairs
   whose decisions differ among the ring's live entries, exact in integers.
   Once the ring is full the oldest entry leaves first, with its pair to the
   next one; the new entry then pairs with the newest live one. */
static void
adr_ref_push (dp_async_dsss_receiver_state_t *s, float _Complex v)
{
  const size_t W = s->ref_span;
  if (s->ref_len == W)
    s->ref_trans -= adr_ref_dec (s->ref_buf[s->ref_head])
                    != adr_ref_dec (s->ref_buf[(s->ref_head + 1) % W]);
  if (s->ref_len > 0)
    s->ref_trans += adr_ref_dec (s->ref_buf[(s->ref_head + W - 1) % W])
                    != adr_ref_dec (v);
  s->ref_buf[s->ref_head] = v;
  s->ref_head             = (s->ref_head + 1) % W;
  if (s->ref_len < W)
    s->ref_len++;
}

/* Declare a window when the ring is full, its transitions are below the
   threshold (an O(1) test on the running count), and its summed real parts
   carry at least DP_ASYNC_DSSS_RX_REF_SIGN_FRAC of their total magnitude. The
   sum is taken exactly, over the ring oldest first, and only on a candidate,
   so a silent or cancelling ring is refused with no float drift to decide
   it.

   The polarity is the sign of that sum. The library's bit-to-symbol map is
   1 - 2b (bit 0 is +1, bit 1 is -1), and the code-only window is bit 0, so
   an upright lock reads the window positive. A window that sums negative is
   an inverted lock, and the outputs from there on are multiplied by -1. */
static void
adr_ref_detect (dp_async_dsss_receiver_state_t *s)
{
  if (s->ref_len < s->ref_span || s->ref_trans >= s->ref_k)
    return;
  double sum = 0.0, total = 0.0;
  for (size_t i = 0; i < s->ref_span; i++)
    {
      const double re
          = (double)crealf (s->ref_buf[(s->ref_head + i) % s->ref_span]);
      sum += re;
      total += fabs (re);
    }
  if (!(total > 0.0)
      || fabs (sum) < (double)DP_ASYNC_DSSS_RX_REF_SIGN_FRAC * total)
    return;
  s->ref_pol   = sum < 0.0 ? -1 : 1;
  s->ref_known = 1;
}

/* The running transition count of a ring with `len` live entries, from its
   positional contents: what push() maintains, recomputed on set_state(). */
static size_t
adr_ref_trans_of (const dp_async_dsss_receiver_state_t *s)
{
  const size_t W = s->ref_span, len = s->ref_len;
  size_t       n = 0;
  if (len < 2)
    return 0;
  for (size_t i = 0; i + 1 < len; i++)
    n += adr_ref_dec (s->ref_buf[(s->ref_head + W - len + i) % W])
         != adr_ref_dec (s->ref_buf[(s->ref_head + W - len + i + 1) % W]);
  return n;
}

/* The outputs of one code period, in order. The receiver emits one output per
   symbol (measured: a 4275-symbol record gives 3879 outputs once locked), so
   each output is a decision. The last sign found is applied to every output
   from that detection on.

   A signal that was lost comes back with either sign, so what was read before
   says nothing: with the symbol flag down as the period begins (@p held 0) or
   ends, the ring is emptied and the sign is not known. The next window then
   lies wholly after the flag. Once a period and not once a call, so that
   neither depends on how the input was cut. */
static void
adr_ref_period (dp_async_dsss_receiver_state_t *s, float _Complex *out,
                size_t n_out, int held)
{
  if (!s->ref_span)
    return;
  for (size_t k = 0; k < n_out; k++)
    {
      adr_ref_push (s, out[k]);
      adr_ref_detect (s);
      if (s->ref_pol < 0)
        out[k] = -out[k];
    }
  if (!held || !s->rx->l.car_lock.locked)
    s->ref_len = s->ref_head = s->ref_trans = 0, s->ref_known = 0;
}

int
dp_async_dsss_receiver_configure_reference (
    dp_async_dsss_receiver_state_t *state, size_t window_len)
{
  if (window_len == 1)
    return DP_ERR_INVALID;
  if (window_len == 0)
    {
      free (state->ref_buf);
      state->ref_buf   = NULL;
      state->ref_win   = 0;
      state->ref_span  = 0;
      state->ref_k     = 0;
      state->ref_len   = 0;
      state->ref_head  = 0;
      state->ref_pol   = 1;
      state->ref_known = 0;
      state->ref_trans = 0;
      adr_size_settle (state);
      return DP_OK;
    }
  const size_t span = window_len < DP_ASYNC_DSSS_RX_REF_SPAN
                          ? window_len
                          : (size_t)DP_ASYNC_DSSS_RX_REF_SPAN;
  uint32_t     k    = 0;
  if (dp_det_transition_threshold (span, DP_ASYNC_DSSS_RX_REF_PE,
                                   DP_ASYNC_DSSS_RX_REF_TARGET, &k, NULL)
      != DP_OK)
    return DP_ERR_INVALID;
  /* The threshold above refused before anything changed, so the old ring
     is released only here, once the new one is in hand. */
  free (state->ref_buf);
  state->ref_buf   = dp_xcallocn (span, 1, sizeof *state->ref_buf);
  state->ref_win   = window_len;
  state->ref_span  = span;
  state->ref_k     = (size_t)k;
  state->ref_len   = 0;
  state->ref_head  = 0;
  state->ref_pol   = 1;
  state->ref_known = 0;
  state->ref_trans = 0;
  adr_size_settle (state);
  return DP_OK;
}

void
dp__async_dsss_receiver_release (dp_async_dsss_receiver_state_t *state)
{
  adr_reset_at (state, state->samples_in);
}

void
dp__async_dsss_receiver_end_after (dp_async_dsss_receiver_state_t *state,
                                   const float _Complex *x, size_t x_len)
{
  /* No loop writes a record of what follows: it runs past the input's end.
     The names stay in the context, so taking them up again needs no room
     (set_telemetry() puts back a request the same way). */
  dp_tlm_t *const tlm = state->tlm;
  if (tlm)
    {
      adr_tlm_detach (state);
      state->tlm = NULL;
    }
  if (x_len)
    {
      size_t room;
      if (!dp_size_add (adr_steps_bound (state, x_len), 1, &room))
        abort (); /* as a count that does not fit does in dp_xmallocn() */
      float _Complex *out = dp_xmallocn (room, sizeof *out);
      (void)adr_steps_call (state, x, x_len, out, room);
      free (out);
    }
  if (state->state == DP_ASYNC_DSSS_RX_TRACKING && state->frames)
    {
      adr_drain (state);
      /* Before the signal is let go, which would count a frame under way. */
      dp_frame_reader_end (state->frames->reader);
    }
  if (state->state == DP_ASYNC_DSSS_RX_TRACKING
      || state->state == DP_ASYNC_DSSS_RX_REFINING
      || state->state == DP_ASYNC_DSSS_RX_SEARCHING)
    {
      /* A search has heard the signal that is over, and would find it in what
         comes next. What steps() has to say of its last call stays. */
      const size_t held = state->hold_len, consumed = state->consumed;
      if (state->state == DP_ASYNC_DSSS_RX_TRACKING)
        adr_let_go (state, state->samples_in);
      else
        adr_reset_at (state, state->samples_in);
      state->hold_len = held;
      state->consumed = consumed;
    }
  if (tlm)
    {
      state->tlm = tlm;
      (void)adr_tlm_attach (state);
    }
}

void
dp_async_dsss_receiver_end (dp_async_dsss_receiver_state_t *state)
{
  if (state->frames && !state->frames->gather)
    dp__frame_reader_drop_rows (state->frames->reader);
  dp__async_dsss_receiver_end_after (state, NULL, 0);
}

/* ── the frames, which are the reader's ───────────────────────────────── */

size_t
dp_async_dsss_receiver_frames_max_out (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? dp_frame_reader_frames_max_out (state->frames->reader)
                       : 0;
}

size_t
dp_async_dsss_receiver_frames (const dp_async_dsss_receiver_state_t *state,
                               size_t n, dp_frame_reader_row_t *out,
                               size_t max_out)
{
  return state->frames
             ? dp_frame_reader_frames (state->frames->reader, n, out, max_out)
             : 0;
}

static const char adr_no_frame[]
    = "this receiver was built with no frame (frame=None), so it reads none";

size_t
dp_async_dsss_receiver_frame_data_max_out (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames
             ? dp_frame_reader_frame_data_max_out (state->frames->reader)
             : 0;
}

size_t
dp_async_dsss_receiver_frame_data (const dp_async_dsss_receiver_state_t *state,
                                   size_t i, uint8_t *out, size_t max_out,
                                   const char **why)
{
  if (state->frames)
    return dp_frame_reader_frame_data (state->frames->reader, i, out, max_out,
                                       why);
  if (why)
    *why = adr_no_frame;
  return 0;
}

size_t
dp_async_dsss_receiver_frame_bits_max_out (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames
             ? dp_frame_reader_frame_bits_max_out (state->frames->reader)
             : 0;
}

size_t
dp_async_dsss_receiver_frame_bits (const dp_async_dsss_receiver_state_t *state,
                                   size_t i, uint8_t *out, size_t max_out,
                                   const char **why)
{
  if (state->frames)
    return dp_frame_reader_frame_bits (state->frames->reader, i, out, max_out,
                                       why);
  if (why)
    *why = adr_no_frame;
  return 0;
}

const dp_wfm_frame_desc_t *
dp_async_dsss_receiver_frame_desc (const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? &state->frames->reader->d : NULL;
}

dp_rate_interval_t
dp_async_dsss_receiver_fer (const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? dp_frame_reader_fer (state->frames->reader)
                       : dp_ber_confidence (0, 0, DP_BER_CONF);
}

size_t
dp_async_dsss_receiver_get_good_frames (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames
             ? dp_frame_reader_get_good_frames (state->frames->reader)
             : 0;
}

size_t
dp_async_dsss_receiver_get_bad_frames (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? dp_frame_reader_get_bad_frames (state->frames->reader)
                       : 0;
}

int
dp_async_dsss_receiver_get_enough (const dp_async_dsss_receiver_state_t *state)
{
  return state->frames ? dp_frame_reader_get_enough (state->frames->reader)
                       : 0;
}

size_t
dp_async_dsss_receiver_steps (dp_async_dsss_receiver_state_t *state,
                              const float _Complex *x, size_t x_len,
                              float _Complex *out, size_t max_out)
{
  if (state->frames && !state->frames->gather)
    dp__frame_reader_drop_rows (state->frames->reader);
  return dp_sym_hold_steps (state->hold_buf, &state->hold_len, state->hold_cap,
                            &state->steps_buf, &state->steps_cap,
                            &state->consumed, adr_steps_bound (state, x_len),
                            adr_steps_call_cb, state, x, x_len, out, max_out);
}

int
dp_async_dsss_receiver_configure_search_raw (
    dp_async_dsss_receiver_state_t *state, size_t doppler_bins,
    size_t n_noncoh)
{
  const int rc = dp_correlator_configure_search_raw (state->acq, doppler_bins,
                                                     n_noncoh, NULL);
  /* An accepted search config drains the engine (dp_correlator_reset()), so
     its next dwell starts on the block grid like any restarted search's. */
  if (rc == 0)
    state->align_pending = true;
  return rc;
}

int
dp_async_dsss_receiver_set_threads (dp_async_dsss_receiver_state_t *state,
                                    int                             n)
{
  return dp_correlator_set_threads (state->acq, n);
}

int
dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                   bool                            on)
{
  state->pooled = on;
  if (on && state->state == DP_ASYNC_DSSS_RX_SEARCHING)
    adr_enter (state, DP_ASYNC_DSSS_RX_IDLE);
  else if (!on && state->state == DP_ASYNC_DSSS_RX_IDLE)
    {
      adr_restart_search (state, state->samples_in);
      adr_enter (state, DP_ASYNC_DSSS_RX_SEARCHING);
    }
  return DP_OK;
}

int
dp_async_dsss_receiver_set_search_only (dp_async_dsss_receiver_state_t *state,
                                        size_t n_picks)
{
  if (n_picks > DP_ASYNC_DSSS_RX_MAX_PEAKS)
    return DP_ERR_INVALID;
  state->pick_want = n_picks;
  if (n_picks == 0)
    state->n_picks = 0;
  else
    {
      /* A list of picks is held to rule 2, which reads this table: make it
         now, not inside a push. */
      const dp_correlator_hit_t cell = { 0 };
      (void)dp__search_sidelobe_ceiling (state->acq, &cell, &cell);
    }
  return DP_OK;
}

size_t
dp_async_dsss_receiver_take_picks (dp_async_dsss_receiver_state_t *state,
                                   double *chip_phase, double *doppler_hz,
                                   double *cn0_dbhz, size_t max)
{
  const size_t n = state->n_picks < max ? state->n_picks : max;
  for (size_t k = 0; k < n; k++)
    {
      /* Carried from its call's end to the sample after the last fed:
         nothing when it is taken right after that call. */
      chip_phase[k] = adr_pick_phase_at (state, k, state->samples_in);
      doppler_hz[k] = state->pick_doppler[k];
      cn0_dbhz[k]   = state->pick_cn0[k];
    }
  adr_drop_picks (state);
  return n;
}

int
dp_async_dsss_receiver_set_rank (dp_async_dsss_receiver_state_t *state,
                                 size_t                          rank)
{
  if (rank >= DP_ASYNC_DSSS_RX_MAX_PEAKS)
    return DP_ERR_INVALID;
  state->rank = rank;
  return DP_OK;
}

size_t
dp_async_dsss_receiver_get_rank (const dp_async_dsss_receiver_state_t *state)
{
  return state->rank;
}

int
dp_async_dsss_receiver_set_exclusions (dp_async_dsss_receiver_state_t *state,
                                       const double *phases, size_t phases_len)
{
  if (phases_len > DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS || (phases_len && !phases))
    return DP_ERR_INVALID;
  for (size_t i = 0; i < phases_len; i++)
    if (!isfinite (phases[i]))
      return DP_ERR_INVALID;
  /* Checked whole, then committed: a refusal leaves the list as it was. */
  const double cl = (double)state->code_len;
  for (size_t i = 0; i < phases_len; i++)
    state->excl[i] = dp_fmod_pos (phases[i], cl);
  for (size_t i = phases_len; i < DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS; i++)
    state->excl[i] = 0.0;
  state->n_excl  = phases_len;
  state->excl_at = state->samples_in; /* the sample they name */
  return DP_OK;
}

size_t
dp_async_dsss_receiver_get_n_exclusions (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->n_excl;
}

int
dp_async_dsss_receiver_get_threads (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->acq->search->threads;
}

size_t
dp_async_dsss_receiver_get_carrier_lock_n_noncoh (
    const dp_async_dsss_receiver_state_t *state)
{
  return (size_t)state->car_blk;
}

size_t
dp_async_dsss_receiver_get_coherent_bins (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->acq->search->coherent_bins;
}

int
dp_async_dsss_receiver_set_refine_min_blocks (
    dp_async_dsss_receiver_state_t *state, size_t n_blocks)
{
  state->refine_min_blocks = n_blocks;
  return DP_OK;
}

void
dp_async_dsss_receiver_configure_lock_raw (
    dp_async_dsss_receiver_state_t *state, double up_thresh,
    double down_thresh, size_t n_looks, double alpha, uint32_t n_up,
    uint32_t n_down)
{
  dp_dll_configure_lock_raw (state->dll, up_thresh, down_thresh, n_looks,
                             alpha, n_up, n_down);
}

/* The carrier the live chain holds, Hz: the pre-despread carrier loop's, the
 * one carrier tracker there is. status() reports it and configure_chain_raw()
 * re-seeds a rebuilt chain from it (doppler#1261, #2414), so the two cannot
 * disagree. */
static double
adr_tracked_doppler_hz (const dp_async_dsss_receiver_state_t *s)
{
  return dp_carrier_nda_get_norm_freq (&s->car) * s->chip_rate
         * (double)s->spc;
}

int
dp_async_dsss_receiver_configure_chain_raw (
    dp_async_dsss_receiver_state_t *state, size_t segments, size_t sps, int n)
{
  /* The new grid's chain is checked as create() checked the first, before
     anything is rebuilt: a period past what the Dll's aid takes, or an `n`
     MpskReceiver refuses, would abort the rebuild under dp_xnn (doppler#2103,
     #2421). A negative `n` is refused before the cast. */
  /* Held symbols belong to the grid that made them and size its store: a
     grid change while any are held is refused, so the caller drains first
     and none is dropped (#2469). */
  if (state->hold_len || n < 0
      || !dp_mpsk_rx_m_out_ok ((double)sps, (size_t)n, 0)
      || !adr_track_chain_ok (state->code_len, state->chip_rate,
                              state->symbol_rate, segments, sps, state->spc,
                              NULL))
    return -1;

  /* Read before the rebuild: the carrier the loop holds (#2414). The phase is
     the stream's next sample's, not the Dll's: the rebuild drops the samples
     the old chain carried, so the new chain's first sample is the stream's
     next (#3063). */
  double       chip_phase     = adr_live_chip_phase (state);
  double       doppler_hz_now = adr_tracked_doppler_hz (state);
  const double fs             = state->chip_rate * (double)state->spc;
  const double rate_hz_now
      = dp_carrier_nda_get_norm_rate (&state->car) * fs * fs;

  adr_rebuild_track_chain (state, chip_phase, doppler_hz_now, rate_hz_now,
                           segments, sps, n);
  /* The store follows the grid: the chain's bound at a code period on the
     new one. Nothing is held (refused above), so it is resized empty. */
  const size_t cap = adr_chain_bound (state, state->tsamps);
  state->hold_buf
      = dp_xreallocn (state->hold_buf, cap, sizeof *state->hold_buf);
  state->hold_cap = cap;
  return 0;
}

int
dp_async_dsss_receiver_get_tracking (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_TRACKING;
}
int
dp_async_dsss_receiver_get_refining (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_REFINING;
}
dp_async_dsss_receiver_status_t
dp_async_dsss_receiver_status (const dp_async_dsss_receiver_state_t *s)
{
  /* Where the emitter is NOW. Once tracking (and held where it was in
   * lost) the estimate is the carrier loop's, the one
   * configure_chain_raw() re-seeds a rebuilt chain from (doppler#1261).
   * While refining it is the seed, the
   * frequency the refine's LO was set to; searching has no emitter. */
  double fs = s->chip_rate * (double)s->spc;
  double doppler_hz;
  switch (s->state)
    {
    case DP_ASYNC_DSSS_RX_TRACKING:
    case DP_ASYNC_DSSS_RX_LOST:
      doppler_hz = adr_tracked_doppler_hz (s);
      break;
    case DP_ASYNC_DSSS_RX_REFINING:
      doppler_hz = dp_lo_get_norm_freq (&s->refine_lo) * fs;
      break;
    default:
      doppler_hz = 0.0;
    }
  dp_async_dsss_receiver_status_t r = {
    .state                 = s->state,
    .doppler_hz            = doppler_hz,
    .chip_phase            = dp_async_dsss_receiver_get_chip_phase (s),
    .code_rate             = dp_async_dsss_receiver_get_code_rate (s),
    .cn0_dbhz_est          = s->cn0_dbhz_est,
    .code_locked           = dp_async_dsss_receiver_get_code_locked (s),
    .locked                = dp_async_dsss_receiver_get_locked (s),
    .symbol_locked         = dp_async_dsss_receiver_get_symbol_locked (s),
    .carrier_locked        = dp_carrier_nda_get_locked (&s->car),
    .demod_carrier_locked  = s->rx ? dp_mpsk_receiver_get_locked (s->rx) : 0,
    .sync_locked           = s->rx ? dp_mpsk_receiver_get_sync_locked (s->rx)
                                         && s->rx->l.timing.settled
                                   : 0,
    .lock_metric           = dp_async_dsss_receiver_get_lock_metric (s),
    .lock_threshold        = dp_async_dsss_receiver_get_lock_threshold (s),
    .car_last_error        = dp_async_dsss_receiver_get_car_last_error (s),
    .mpsk_last_error       = dp_async_dsss_receiver_get_mpsk_last_error (s),
    .state_samples         = s->state_samples,
    .both_down_samples     = s->both_down_samples,
    .refused_hits          = s->refused_hits,
    .carrier_lock_n_noncoh = s->car_blk,
    .polarity_known        = dp_async_dsss_receiver_get_polarity_known (s),
  };
  return r;
}

int
dp_async_dsss_receiver_get_lost (const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_LOST;
}
double
dp_async_dsss_receiver_get_doppler_hz (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->doppler_hz_est;
}
double
dp_async_dsss_receiver_get_cn0_dbhz_est (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->cn0_dbhz_est;
}
double
dp_async_dsss_receiver_get_cn0_dbhz_now (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_TRACKING ? adr_cn0_now (state) : 0.0;
}
size_t
dp_async_dsss_receiver_get_segments (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->segments;
}
size_t
dp_async_dsss_receiver_get_sps (const dp_async_dsss_receiver_state_t *state)
{
  return state->sps;
}
int
dp_async_dsss_receiver_get_n (const dp_async_dsss_receiver_state_t *state)
{
  return state->n;
}
double
dp_async_dsss_receiver_get_chip_phase (
    const dp_async_dsss_receiver_state_t *state)
{
  /* Refining has no live Dll yet: the signal it holds is the seed's, at the
     seed's phase advanced by the clock dilation since -- the one formula
     the hand-over starts the live chain from. A controller excludes this
     phase, so it must name the signal, not read 0 (#2525). */
  if (state->state == DP_ASYNC_DSSS_RX_REFINING)
    return adr_handover_phase (state, state->seed_doppler_hz_est, 0.0,
                               state->refine_samples_fed);
  return adr_live_chip_phase (state);
}
double
dp_async_dsss_receiver_get_code_rate (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_code_rate (state->dll);
}
double
dp_async_dsss_receiver_get_lock (const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock (state->rx);
}

int
dp_async_dsss_receiver_get_locked (const dp_async_dsss_receiver_state_t *state)
{
  return adr_all_locked (state);
}

int
dp_async_dsss_receiver_get_symbol_locked (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx ? dp_mpsk_receiver_get_locked (state->rx) : 0;
}

double
dp_async_dsss_receiver_get_lock_metric (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx ? dp_mpsk_receiver_get_lock (state->rx) : 0.0;
}

double
dp_async_dsss_receiver_get_lock_threshold (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx->l.car_lock.up_thresh;
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_sym_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock_rule (state->rx);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_car_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_get_lock_rule (&state->car);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_code_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_lock_rule (state->dll);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_demod_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock_rule (state->rx);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_demod_sync_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_sync_lock_rule (state->rx);
}

int
dp_async_dsss_receiver_get_handover_source (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ho_src;
}

int
dp_async_dsss_receiver_get_code_locked (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_locked (state->dll);
}

double
dp_async_dsss_receiver_get_settle_time (
    const dp_async_dsss_receiver_state_t *state)
{
  /* The carrier loop as adr_seed_track_chain() builds it, so the answer is
     the same before the first hand-over as after it. */
  dp_carrier_nda_state_t car;
  adr_init_carrier (state, &car, 0.0, 0.0, 1, 1);
  const double fs = state->chip_rate * (double)state->spc;
  return dp_carrier_nda_settle_time (
             &car, DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (state->segments))
             / fs * state->symbol_rate
         + dp_mpsk_receiver_get_settle_time (state->rx);
}

double
dp_async_dsss_receiver_get_car_last_error (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_loop_error (
      dp_carrier_nda_get_last_error (&state->car));
}

double
dp_async_dsss_receiver_get_car_nco_freq (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_get_nco_freq (&state->car);
}

double
dp_async_dsss_receiver_get_mpsk_last_error (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_last_error (state->rx);
}

size_t
dp_async_dsss_receiver_state_bytes (const dp_async_dsss_receiver_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (dp_async_dsss_receiver_extra_t)
         + dp_correlator_state_bytes (s->acq)
         + dp_lo_state_bytes (&s->refine_lo)
         + dp_dll_state_bytes (s->refine_dll)
         + (s->ca ? dp_RateConverter_state_bytes (s->refine_rc)
                        + dp_carrier_acq_state_bytes (s->ca)
                  : 0)
         + dp_carrier_nda_state_bytes (&s->car) + dp_dll_state_bytes (s->dll)
         + dp_RateConverter_state_bytes (s->rc)
         + dp_mpsk_receiver_state_bytes (s->rx)
         + (s->srch_rs ? dp_resamp_state_bytes (s->srch_rs) : 0)
         + s->srch_hist_cap * sizeof (float _Complex)
         + s->tsamps * sizeof (float _Complex)
         + s->refine_hist_cap * sizeof (float _Complex)
         + s->fine_cap * sizeof (float _Complex)
         + s->hold_cap * sizeof (float _Complex)
         + s->ref_span * sizeof (float _Complex)
         + s->strobes->cap * sizeof (double)
         + (s->frames ? dp_frame_reader_state_bytes (s->frames->reader) : 0);
}

void
dp_async_dsss_receiver_get_state (const dp_async_dsss_receiver_state_t *s,
                                  void                                 *blob)
{
  DP_GET_OPEN (DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
               DP_ASYNC_DSSS_RECEIVER_STATE_VERSION,
               dp_async_dsss_receiver_state_bytes (s));
  dp_async_dsss_receiver_extra_t extra = {
    .state               = (uint8_t)s->state,
    .seed_chip_phase     = s->seed_chip_phase,
    .seed_doppler_hz_est = s->seed_doppler_hz_est,
    .doppler_hz_est      = s->doppler_hz_est,
    .cn0_dbhz_est        = s->cn0_dbhz_est,
    .segments            = (uint64_t)s->segments,
    .sps                 = (uint64_t)s->sps,
    .n                   = (uint64_t)s->n,
    .refine_segments     = (uint64_t)s->refine_segments,
    .refine_samples_fed  = s->refine_samples_fed,
    .car_carry_len       = (uint64_t)s->car_carry_len,
    .state_samples       = s->state_samples,
    .both_down_samples   = s->both_down_samples,
    .had_lock            = (uint8_t)(s->had_lock != 0),
    .refused_hits        = s->refused_hits,
    .refine_min_blocks   = (uint64_t)s->refine_min_blocks,
    .samples_in          = s->samples_in,
    .align_pending       = (uint64_t)(s->align_pending != 0),
    .rank                = (uint64_t)s->rank,
    .n_excl              = (uint64_t)s->n_excl,
    .srch_origin         = s->srch_origin,
    .srch_n              = s->srch_n,
    .srch_hist_len       = (uint64_t)s->srch_hist_len,
    .pooled              = (uint64_t)(s->pooled != 0),
    .pick_want           = (uint64_t)s->pick_want,
    .n_picks             = (uint64_t)s->n_picks,
    .refine_hist_cap     = (uint64_t)s->refine_hist_cap,
    .refine_hist_len     = (uint64_t)s->refine_hist_len,
    .excl_at             = s->excl_at,
    .ho_src              = (uint64_t)s->ho_src,
    .fine_n              = (uint64_t)s->fine_n,
    .hold_cap            = (uint64_t)s->hold_cap,
    .hold_len            = (uint64_t)s->hold_len,
    .fade_hold_s         = s->fade_hold_s,
  };
  memcpy (extra.pick_at, s->pick_at, sizeof extra.pick_at);
  memcpy (extra.excl, s->excl, sizeof extra.excl); /* tail kept zeroed */
  memcpy (extra.pick_phase, s->pick_phase, sizeof extra.pick_phase);
  memcpy (extra.pick_doppler, s->pick_doppler, sizeof extra.pick_doppler);
  memcpy (extra.pick_cn0, s->pick_cn0, sizeof extra.pick_cn0);
  extra.ref_win              = (uint64_t)s->ref_win;
  extra.ref_len              = (uint64_t)s->ref_len;
  extra.ref_head             = (uint64_t)s->ref_head;
  extra.ref_pol              = (int64_t)s->ref_pol;
  extra.ref_known            = (uint64_t)(s->ref_known != 0);
  extra.refine_periods       = s->refine_periods;
  extra.refine_dwell_periods = s->refine_dwell_periods;
  extra.place_n              = s->strobes->n;
  extra.place_rc_out         = s->strobes->rc_out;
  extra.place_wrap_t         = s->strobes->wrap_t;
  dp_w_bytes (&_w, &extra, sizeof extra);
  /* The partials' places, positionally, as their count indexes them; what
     this chain has not written yet as zeros. */
  {
    const struct dp__adr_strobes *p    = s->strobes;
    const size_t                  live = p->n < p->cap ? (size_t)p->n : p->cap;
    dp_w_bytes (&_w, p->ring, live * sizeof *p->ring);
    dp_w_zeros (&_w, (p->cap - live) * sizeof *p->ring);
  }
  DP_W_CHILD (&_w, dp_correlator, s->acq);
  DP_W_CHILD (&_w, dp_lo, &s->refine_lo);
  DP_W_CHILD (&_w, dp_dll, s->refine_dll);
  /* CarrierAcquisition's half, where create built it: like the search
     resampler below, this instance's layout. */
  if (s->ca)
    {
      DP_W_CHILD (&_w, dp_RateConverter, s->refine_rc);
      DP_W_CHILD (&_w, dp_carrier_acq, s->ca);
    }
  DP_W_CHILD (&_w, dp_carrier_nda, &s->car);
  DP_W_CHILD (&_w, dp_dll, s->dll);
  DP_W_CHILD (&_w, dp_RateConverter, s->rc);
  DP_W_CHILD (&_w, dp_mpsk_receiver, s->rx);
  /* The search resampler, when there is one: create fixed whether there
     is (the rates), so the blob's layout is this instance's. */
  if (s->srch_rs)
    DP_W_CHILD (&_w, dp_resamp, s->srch_rs);
  /* The hand-off history's live samples, then zeros. */
  dp_w_cf32 (&_w, s->srch_hist, s->srch_hist_len);
  dp_w_zeros (&_w,
              (s->srch_hist_cap - s->srch_hist_len) * sizeof (float _Complex));
  /* The carry's live samples, then zeros: the rest of the buffer is an
     earlier period's or dp_xmalloc's, not state (#2076's sibling). */
  dp_w_cf32 (&_w, s->car_carry_buf, s->car_carry_len);
  dp_w_zeros (&_w, (s->tsamps - s->car_carry_len) * sizeof (float _Complex));
  /* The hand-over's ring, oldest first, then zeros. */
  {
    const size_t cap   = s->refine_hist_cap;
    const size_t len   = s->refine_hist_len;
    const size_t start = (s->refine_hist_head + cap - len) % cap;
    const size_t first = cap - start < len ? cap - start : len;
    dp_w_cf32 (&_w, s->refine_hist + start, first);
    dp_w_cf32 (&_w, s->refine_hist, len - first);
    dp_w_zeros (&_w, (cap - len) * sizeof (float _Complex));
  }
  /* The fine hand-over's sums, then zeros. */
  dp_w_cf32 (&_w, s->fine_buf, s->fine_n);
  dp_w_zeros (&_w, (s->fine_cap - s->fine_n) * sizeof (float _Complex));
  /* The held symbols, oldest first, then zeros. */
  dp_w_cf32 (&_w, s->hold_buf, s->hold_len);
  dp_w_zeros (&_w, (s->hold_cap - s->hold_len) * sizeof (float _Complex));
  /* The reference ring, positionally, as its head indexes it. */
  if (s->ref_span)
    dp_w_cf32 (&_w, s->ref_buf, s->ref_span);
  /* Not the newest symbol's place: the next symbol sets it anew. */
  if (s->frames)
    DP_W_CHILD (&_w, dp_frame_reader, s->frames->reader);
}

/* Is c the carrier loop create() builds for s (adr_build_track_chain)? The
   blob's reject keys for the carrier children. bn is compared to the rule's
   value: a caller that retuned the live loop's bandwidth through
   dp_carrier_nda_set_bn() (the pull-in harness's --bn-carrier) has a loop
   this receiver did not build, and its blob is refused. */
static int
adr_carrier_is_built (const dp_async_dsss_receiver_state_t *s,
                      const dp_carrier_nda_state_t         *c)
{
  return c->m == 2 && c->t_upd == (double)s->tsamps
         && c->den == DP_CARRIER_NDA_DEN_UNIT
         && c->den_alpha == DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA
         && c->den_gamma == s->car_gamma && c->blk_len == s->car_blk
         && c->blk_pfa == DP_ASYNC_DSSS_RX_CAR_LOCK_PFA
         && c->bn == s->bn_carrier && c->zeta == 0.707
         && c->order == s->car_order;
}

/* Skip one child sub-blob on a peek reader, checking its envelope (magic,
   version, endian, size) as the child's own set_state would open: a
   clobbered header is refused here, before any child commits. The child's
   own set_state is the authority on its envelope; this restates its
   MAGIC and VERSION as a pre-check (no child exposes a validate-only
   entry), and must be kept in step with it. A payload the child refuses
   after its envelope passes is the composite case, doppler#2104. */
static int
adr_peek_child (dp_reader_t *pk, size_t bytes, uint32_t magic,
                uint16_t version)
{
  const void *c = dp_r_reserve (pk, bytes);
  return c && dp_state_validate (c, bytes, magic, version) == DP_OK;
}

int
dp_async_dsss_receiver_set_state (dp_async_dsss_receiver_state_t *s,
                                  const void                     *blob)
{
  DP_SET_OPEN (DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
               DP_ASYNC_DSSS_RECEIVER_STATE_VERSION,
               dp_async_dsss_receiver_state_bytes (s));
  dp_async_dsss_receiver_extra_t extra;
  dp_r_bytes (&_r, &extra, sizeof extra);
  const size_t place_bytes = s->strobes->cap * sizeof *s->strobes->ring;
  const void  *place       = dp_r_reserve (&_r, place_bytes);
  if (extra.segments != (uint64_t)s->segments || extra.sps != (uint64_t)s->sps
      || extra.n != (uint64_t)s->n
      || extra.refine_segments != (uint64_t)s->refine_segments
      || extra.car_carry_len >= (uint64_t)s->tsamps
      || extra.state > DP_ASYNC_DSSS_RX_LOST || extra.pooled > 1
      || extra.ho_src > DP_ASYNC_DSSS_RX_HO_FINE || extra.fine_n > s->fine_cap
      || (extra.state == DP_ASYNC_DSSS_RX_IDLE && !extra.pooled)
      || (extra.state == DP_ASYNC_DSSS_RX_SEARCHING && extra.pooled)
      || extra.pick_want > DP_ASYNC_DSSS_RX_MAX_PEAKS
      || extra.n_picks > DP_ASYNC_DSSS_RX_MAX_PEAKS || extra.align_pending > 1
      || extra.rank >= DP_ASYNC_DSSS_RX_MAX_PEAKS
      || extra.n_excl > DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS
      || extra.srch_origin > extra.samples_in
      || extra.srch_hist_len > (uint64_t)s->srch_hist_cap
      || extra.refine_hist_cap != (uint64_t)s->refine_hist_cap
      || extra.hold_cap != (uint64_t)s->hold_cap
      || extra.hold_len > extra.hold_cap
      /* The reference: its window is a layout key, its phase counts the
         receiver's own symbol, its polarity is +-1, and a window is only
         found on a full ring. Off means nothing is held. */
      || extra.ref_win != (uint64_t)s->ref_win
      || extra.ref_len > (uint64_t)s->ref_span
      || (s->ref_span ? extra.ref_head >= (uint64_t)s->ref_span
                      : extra.ref_head != 0)
      || (extra.ref_pol != 1 && extra.ref_pol != -1) || extra.ref_known > 1
      || (extra.ref_known && extra.ref_len < (uint64_t)s->ref_span)
      || (!s->ref_span && (extra.ref_known || extra.ref_pol != 1))
      || extra.refine_hist_len
             != (extra.refine_samples_fed < extra.refine_hist_cap
                     ? extra.refine_samples_fed
                     : extra.refine_hist_cap))
    return DP_ERR_INVALID;
  /* The refine's clock. The dwell is one a floor can give, from the fine
     hand-over's own to the cap; and the periods counted are the ones the
     samples fed make: exactly, less the carry, until the dwell is in, and
     at most that once it is. A count of more would decide on a short
     buffer, one of less late, with the hand-over's code phase wrong. */
  if (s->fine_on
          ? extra.refine_dwell_periods < adr_dwell_periods (s, s->fine.blocks)
                || extra.refine_dwell_periods
                       > adr_dwell_periods (s, s->refine_max_n_blocks)
                || extra.refine_periods > extra.refine_dwell_periods
          : extra.refine_dwell_periods != 0)
    return DP_ERR_INVALID;
  if (extra.refine_periods > extra.refine_samples_fed / s->tsamps)
    return DP_ERR_INVALID;
  if (s->fine_on && extra.state == DP_ASYNC_DSSS_RX_REFINING
      && extra.refine_periods < extra.refine_dwell_periods
      && extra.refine_samples_fed
             != extra.refine_periods * s->tsamps + extra.car_carry_len)
    return DP_ERR_INVALID;
  /* The places' counts are of this chain: a partial takes at least one
     sample, the rate converter makes at most ceil (rate n) + 1 of n of them
     at the rate it really runs at (the asked one is short of that after some
     hours, or minutes at a slow symbol rate), and a wrap lies in what was fed,
     or none has been seen (NaN). */
  if (extra.place_n > extra.samples_in
      || (double)extra.place_rc_out
             > ceil (s->strobes->rc_rate * (double)extra.place_n) + 1.0
      || (!isnan (extra.place_wrap_t)
          && !(isfinite (extra.place_wrap_t)
               && extra.place_wrap_t <= (double)extra.samples_in)))
    return DP_ERR_INVALID;
  /* The samples the exclusions and picks name are ones already fed, and an
     untaken slot's is zero, as take_picks() leaves it. */
  if (extra.excl_at > extra.samples_in)
    return DP_ERR_INVALID;
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_PEAKS; i++)
    if (i < extra.n_picks ? extra.pick_at[i] > extra.samples_in
                          : extra.pick_at[i] != 0)
      return DP_ERR_INVALID;
  /* Only what set_exclusions() can leave: folded phases, a zeroed tail. */
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS; i++)
    if (i < extra.n_excl
            ? !(extra.excl[i] >= 0.0 && extra.excl[i] < (double)s->code_len)
            : extra.excl[i] != 0.0)
      return DP_ERR_INVALID;
  /* Only what the picks can hold: folded phases, the seed domain's
     Dopplers, a zeroed tail. */
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_PEAKS; i++)
    if (i < extra.n_picks
            ? !dp_async_dsss_receiver_seed_ok (s, extra.pick_phase[i],
                                               extra.pick_doppler[i])
                  || !isfinite (extra.pick_cn0[i])
            : (extra.pick_phase[i] != 0.0 || extra.pick_doppler[i] != 0.0
               || extra.pick_cn0[i] != 0.0))
      return DP_ERR_INVALID;
  /* A reacquire receiver never enters lost (its release resets it to
     searching), so lost is no state it can be in, and nothing would take
     it out: refused, as a state the object cannot reach. */
  if (s->reacquire && extra.state == DP_ASYNC_DSSS_RX_LOST)
    return DP_ERR_INVALID;
  /* Likewise refining, for a receiver built without the refine. */
  if (!s->refine && extra.state == DP_ASYNC_DSSS_RX_REFINING)
    return DP_ERR_INVALID;
  /* The seed fields are only ever what seed() accepted (or the zeros reset
     leaves), so a blob outside the seed domain is forged. Refused here,
     before any child is decoded: a NaN phase reached dp_xnn in the refine
     chain's Dll create (doppler#2103, through set_state). */
  if (!dp_async_dsss_receiver_seed_ok (s, extra.seed_chip_phase,
                                       extra.seed_doppler_hz_est))
    return DP_ERR_INVALID;
  /* The two carrier children decode into copies and commit only when each
     is the loop create() builds: M = 2, an update a period, the unit
     denominator at the design point's gamma, the block lock create()
     sized, and the rule's bn and the build's zeta. Their configuration is
     not this blob's to change (car_gamma, car_blk and bn_carrier are
     create()'s, restored by it): a blob from a receiver built at another
     C/N0 has the same size and would restore a different loop, and one
     with an update a sample would run the control tsamps times too large.
     They are checked BEFORE any child commits, on a peek reader that also
     checks every other child's envelope on its way past, so a carrier the
     receiver did not build, or any child sub-blob with a clobbered header,
     is refused with the receiver as it was. A child whose envelope passes
     and whose own payload check refuses still commits the children ahead
     of it: the composite case, doppler#2104. */
  uint64_t fade_hold_samples = 0;
  if (!adr_fade_hold_ok (extra.fade_hold_s, s->sample_rate, s->reacquire,
                         &fade_hold_samples))
    return DP_ERR_INVALID;
  dp_carrier_nda_state_t car = s->car;
  {
    dp_reader_t pk = _r;
    if (!adr_peek_child (&pk, dp_correlator_state_bytes (s->acq),
                         DP_CORRELATOR_STATE_MAGIC,
                         DP_CORRELATOR_STATE_VERSION)
        || !adr_peek_child (&pk, dp_lo_state_bytes (&s->refine_lo),
                            DP_LO_STATE_MAGIC, DP_LO_STATE_VERSION)
        || !adr_peek_child (&pk, dp_dll_state_bytes (s->refine_dll),
                            DP_DLL_STATE_MAGIC, DP_DLL_STATE_VERSION)
        || (s->ca
            && (!adr_peek_child (&pk,
                                 dp_RateConverter_state_bytes (s->refine_rc),
                                 DP_RC_STATE_MAGIC, DP_RC_STATE_VERSION)
                || !adr_peek_child (&pk, dp_carrier_acq_state_bytes (s->ca),
                                    DP_CARRIER_ACQ_STATE_MAGIC,
                                    DP_CARRIER_ACQ_STATE_VERSION))))
      return DP_ERR_INVALID;
    DP_R_CHILD (&pk, dp_carrier_nda, &car);
    if (!adr_carrier_is_built (s, &car))
      return DP_ERR_INVALID;
    if (!adr_peek_child (&pk, dp_dll_state_bytes (s->dll), DP_DLL_STATE_MAGIC,
                         DP_DLL_STATE_VERSION)
        || !adr_peek_child (&pk, dp_RateConverter_state_bytes (s->rc),
                            DP_RC_STATE_MAGIC, DP_RC_STATE_VERSION)
        || !adr_peek_child (&pk, dp_mpsk_receiver_state_bytes (s->rx),
                            DP_MPSK_RECEIVER_STATE_MAGIC,
                            DP_MPSK_RECEIVER_STATE_VERSION)
        || (s->srch_rs
            && !adr_peek_child (&pk, dp_resamp_state_bytes (s->srch_rs),
                                DP_RESAMP_STATE_MAGIC,
                                DP_RESAMP_STATE_VERSION)))
      return DP_ERR_INVALID;
  }
  /* The frames, at the blob's end, before all else: the reader refuses
     another description before it changes anything. */
  if (s->frames)
    {
      if (dp_frame_reader_set_state (
              s->frames->reader,
              (const char *)blob + dp_async_dsss_receiver_state_bytes (s)
                  - dp_frame_reader_state_bytes (s->frames->reader))
          != DP_OK)
        return DP_ERR_INVALID;
    }
  DP_R_CHILD (&_r, dp_correlator, s->acq);
  /* The LO's blob is its phase alone: its frequency is the seed's, checked
     above, and set before the phase it restores. */
  adr_set_refine_lo (s, extra.seed_doppler_hz_est);
  DP_R_CHILD (&_r, dp_lo, &s->refine_lo);
  DP_R_CHILD (&_r, dp_dll, s->refine_dll);
  if (s->ca)
    {
      DP_R_CHILD (&_r, dp_RateConverter, s->refine_rc);
      DP_R_CHILD (&_r, dp_carrier_acq, s->ca);
    }
  /* The carrier, already decoded and checked: skipped here. */
  if (!dp_r_reserve (&_r, dp_carrier_nda_state_bytes (&s->car)))
    return DP_ERR_INVALID;
  s->car = car;
  DP_R_CHILD (&_r, dp_dll, s->dll);
  DP_R_CHILD (&_r, dp_RateConverter, s->rc);
  DP_R_CHILD (&_r, dp_mpsk_receiver, s->rx);
  if (s->srch_rs)
    DP_R_CHILD (&_r, dp_resamp, s->srch_rs);
  if (s->srch_hist_cap)
    dp_r_cf32 (&_r, s->srch_hist, s->srch_hist_cap);
  dp_r_cf32 (&_r, s->car_carry_buf, s->tsamps);
  dp_r_cf32 (&_r, s->refine_hist, s->refine_hist_cap);
  if (s->fine_cap)
    dp_r_cf32 (&_r, s->fine_buf, s->fine_cap);
  dp_r_cf32 (&_r, s->hold_buf, s->hold_cap);
  if (s->ref_span)
    dp_r_cf32 (&_r, s->ref_buf, s->ref_span);
  memcpy (s->strobes->ring, place, place_bytes);
  s->strobes->n           = extra.place_n;
  s->strobes->rc_out      = extra.place_rc_out;
  s->strobes->wrap_t      = extra.place_wrap_t;
  s->strobes->at_n        = 0;
  s->ref_len              = (size_t)extra.ref_len;
  s->ref_head             = (size_t)extra.ref_head;
  s->ref_pol              = (int)extra.ref_pol;
  s->ref_known            = (int)extra.ref_known;
  s->ref_trans            = adr_ref_trans_of (s);
  s->hold_len             = (size_t)extra.hold_len;
  s->fade_hold_s          = extra.fade_hold_s;
  s->fade_hold_samples    = fade_hold_samples;
  s->fine_n               = (size_t)extra.fine_n;
  s->refine_hist_len      = (size_t)extra.refine_hist_len;
  s->refine_hist_head     = s->refine_hist_len % s->refine_hist_cap;
  s->state                = extra.state;
  s->seed_chip_phase      = extra.seed_chip_phase;
  s->seed_doppler_hz_est  = extra.seed_doppler_hz_est;
  s->doppler_hz_est       = extra.doppler_hz_est;
  s->cn0_dbhz_est         = extra.cn0_dbhz_est;
  s->refine_samples_fed   = extra.refine_samples_fed;
  s->refine_periods       = extra.refine_periods;
  s->refine_dwell_periods = extra.refine_dwell_periods;
  s->car_carry_len        = (size_t)extra.car_carry_len;
  s->state_samples        = extra.state_samples;
  s->both_down_samples    = extra.both_down_samples;
  s->had_lock             = extra.had_lock;
  s->refused_hits         = extra.refused_hits;
  s->refine_min_blocks    = (size_t)extra.refine_min_blocks;
  s->samples_in           = extra.samples_in;
  s->rank                 = (size_t)extra.rank;
  s->n_excl               = (size_t)extra.n_excl;
  memcpy (s->excl, extra.excl, sizeof s->excl);
  s->align_pending = extra.align_pending != 0;
  s->srch_origin   = extra.srch_origin;
  s->srch_n        = extra.srch_n;
  s->srch_hist_len = (size_t)extra.srch_hist_len;
  s->pooled        = extra.pooled != 0;
  s->pick_want     = (size_t)extra.pick_want;
  s->n_picks       = (size_t)extra.n_picks;
  memcpy (s->pick_phase, extra.pick_phase, sizeof s->pick_phase);
  memcpy (s->pick_doppler, extra.pick_doppler, sizeof s->pick_doppler);
  memcpy (s->pick_cn0, extra.pick_cn0, sizeof s->pick_cn0);
  memcpy (s->pick_at, extra.pick_at, sizeof s->pick_at);
  s->excl_at = extra.excl_at;
  s->ho_src  = (int)extra.ho_src;
  /* The blob does not carry the epoch count, which starts over here. */
  adr_epoch_restart (s, s->samples_in);
  s->cn0_seen = dp_dll_get_lock_decisions (s->dll);
  adr_status_resume (s);
  return DP_OK;
}
